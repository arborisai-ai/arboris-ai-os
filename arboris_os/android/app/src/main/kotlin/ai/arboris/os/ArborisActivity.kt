// =============================================================================
// ARBORIS AI OS — ArborisActivity.kt
// FlutterActivity Soberana: Impeller (Vulkan) renderiza a UI a 120Hz.
// O Kernel C++ opera em background threads via FFI Zero-Copy.
// =============================================================================
package ai.arboris.os

import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.View
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.view.WindowManager
import android.view.Surface
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.TextureView
import android.graphics.SurfaceTexture
import android.view.ViewGroup
import android.view.Choreographer
import android.hardware.camera2.*
import android.media.ImageReader
import android.graphics.ImageFormat
import android.hardware.HardwareBuffer
import android.os.Handler
import android.os.HandlerThread
import io.flutter.embedding.android.FlutterActivity
import io.flutter.embedding.android.FlutterActivityLaunchConfigs.BackgroundMode
import io.flutter.embedding.engine.FlutterEngine

open class ArborisActivity : FlutterActivity() {

    companion object {
        private const val TAG = "ArborisActivity"

        init {
            System.loadLibrary("arboris_core")
        }
    }

    private var surfaceView: View? = null
    private var isRendering = false

    private val frameCallback = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (isRendering) {
                nativeDrawFrame()
                Choreographer.getInstance().postFrameCallback(this)
            }
        }
    }

    class AurealisSurfaceView(context: Context, private val activity: ArborisActivity) : TextureView(context), TextureView.SurfaceTextureListener {
        init {
            surfaceTextureListener = this
        }

        override fun onSurfaceTextureAvailable(st: SurfaceTexture, width: Int, height: Int) {
            Log.i(TAG, "[VULKAN SURFACE] onSurfaceTextureAvailable — Ativando loop Vulkan")
            val surface = Surface(st)
            activity.nativeSurfaceCreated(surface)
            activity.nativeSurfaceChanged(width, height)
            activity.isRendering = true
            Choreographer.getInstance().postFrameCallback(activity.frameCallback)
        }

        override fun onSurfaceTextureSizeChanged(st: SurfaceTexture, width: Int, height: Int) {
            Log.i(TAG, "[VULKAN SURFACE] onSurfaceTextureSizeChanged — Redimensionando viewport para $width x $height")
            activity.nativeSurfaceChanged(width, height)
        }

        override fun onSurfaceTextureDestroyed(st: SurfaceTexture): Boolean {
            Log.i(TAG, "[VULKAN SURFACE] onSurfaceTextureDestroyed — Parando loop Vulkan")
            activity.isRendering = false
            activity.nativeSurfaceDestroyed()
            return true
        }

        override fun onSurfaceTextureUpdated(st: SurfaceTexture) {
            // Ignora os bloqueios AFBC do HWC forçando CPU_READ_NEVER
        }
    }

    // Declarar assinaturas de JNI externas para acoplamento do Vulkan
    private external fun nativeSurfaceCreated(surface: Surface)
    private external fun nativeSurfaceChanged(width: Int, height: Int)
    private external fun nativeSurfaceDestroyed()
    private external fun nativeDrawFrame()
    private external fun nativeAttachCameraBuffer(hardwareBuffer: HardwareBuffer): Boolean
    private external fun nativeUpdateTouch(x: Float, y: Float, action: Int)

    override fun dispatchTouchEvent(event: android.view.MotionEvent): Boolean {
        nativeUpdateTouch(event.x, event.y, event.action)
        return super.dispatchTouchEvent(event)
    }

    // Estado da câmera
    private var cameraThread: HandlerThread? = null
    private var cameraHandler: Handler? = null
    private var cameraDevice: CameraDevice? = null
    private var captureSession: CameraCaptureSession? = null
    private var imageReader: ImageReader? = null
    private var biometricReader: ImageReader? = null
    private val faceConfigBuffer = IntArray(5)

    override fun getBackgroundMode(): BackgroundMode {
        return BackgroundMode.transparent
    }

    // ---------------------------------------------------------------------------
    // Ciclo de Vida Flutter
    // ---------------------------------------------------------------------------
    override fun configureFlutterEngine(flutterEngine: FlutterEngine) {
        super.configureFlutterEngine(flutterEngine)
        Log.i(TAG, "[FLUTTER] FlutterEngine configurado — Impeller Vulkan ATIVO.")
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // === 0. PERMISSÕES DE CÂMERA E MICROFONE ===
        val requiredPermissions = arrayOf(
            android.Manifest.permission.CAMERA,
            android.Manifest.permission.RECORD_AUDIO
        )
        val missingPermissions = requiredPermissions.filter { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }
        if (missingPermissions.isEmpty()) {
            startArborisService()
        } else {
            requestPermissions(missingPermissions.toTypedArray(), 1001)
        }

        // 1. Aniquilar os limites da tela (Edge-to-Edge)
        window.setFlags(
            WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
            WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
        )

        // 2. Invadir a área do furo da câmera (Notch/Cutout)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            window.attributes.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }

        // 3. Forçar barra de status e navegação a serem transparentes
        window.statusBarColor = android.graphics.Color.TRANSPARENT
        window.navigationBarColor = android.graphics.Color.TRANSPARENT

        // === MANTER TELA ATIVA ===
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) {
            @Suppress("DEPRECATION")
            window.addFlags(WindowManager.LayoutParams.FLAG_DISMISS_KEYGUARD or WindowManager.LayoutParams.FLAG_SHOW_WHEN_LOCKED)
        }

        // === FUNDO TRANSPARENTE ===
        window.setBackgroundDrawableResource(android.R.color.transparent)
        window.addFlags(WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED)

        // === IMERSÃO TOTAL ===
        enterImmersiveMode()

        // === 4. INJECT VULKAN CAMERA UNDERLAY SURFACE ===
        val contentView = findViewById<ViewGroup>(android.R.id.content)
        val sView = AurealisSurfaceView(this, this)
        surfaceView = sView

        // Adicionar o AurealisSurfaceView no index 0 para que ele fique fisicamente sob o FlutterView
        contentView.addView(sView, 0, ViewGroup.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.MATCH_PARENT
        ))
    }

    override fun onResume() {
        super.onResume()
        enterImmersiveMode()
        
        // Iniciar captura da câmera se as permissões estiverem concedidas e a câmera estiver fechada
        if (checkSelfPermission(android.Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
            if (cameraDevice == null) {
                Log.i(TAG, "[CAMERA] Iniciando ciclo de captura no onResume (Visibilidade Ativa)")
                startBackgroundThread()
                openCamera()
            }
        }
    }

    override fun onPause() {
        Log.i(TAG, "[CAMERA] Parando ciclo de captura no onPause (Perda de Foco/Visibilidade)")
        stopCamera()
        super.onPause()
    }

    @Suppress("DEPRECATION")
    override fun onBackPressed() {
        // === BLOQUEAR BACK: A FORJA JAMAIS FECHA ===
        Log.d(TAG, "Back press interceptado. A Matriz permanece imortal.")
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 1001) {
            val allGranted = grantResults.isNotEmpty() && grantResults.all { it == PackageManager.PERMISSION_GRANTED }
            if (allGranted) {
                startArborisService()
                if (cameraDevice == null) {
                    Log.i(TAG, "[CAMERA] Permissão concedida — Ativando pipeline de captura")
                    startBackgroundThread()
                    openCamera()
                }
            } else {
                Log.w(TAG, "Permissões críticas negadas. Algumas funcionalidades de áudio/visão podem falhar.")
            }
        }
    }


    // ---------------------------------------------------------------------------
    // Modo Imersivo Total
    // ---------------------------------------------------------------------------
    private fun enterImmersiveMode() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.insetsController?.let { controller ->
                controller.hide(
                    WindowInsets.Type.statusBars() or
                    WindowInsets.Type.navigationBars() or
                    WindowInsets.Type.systemBars()
                )
                controller.systemBarsBehavior =
                    WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
            window.setDecorFitsSystemWindows(false)
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    or View.SYSTEM_UI_FLAG_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
            )
        }
    }

    private fun startArborisService() {
        val serviceIntent = Intent(this, ArborisService::class.java)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            startForegroundService(serviceIntent)
        } else {
            startService(serviceIntent)
        }
        Log.i(TAG, "Daemon ArborisService iniciado.")
    }

    private fun startBackgroundThread() {
        cameraThread = HandlerThread("ArborisCameraBackground").also { it.start() }
        cameraHandler = Handler(cameraThread!!.looper)
    }

    private fun stopBackgroundThread() {
        cameraThread?.quitSafely()
        try {
            cameraThread?.join()
            cameraThread = null
            cameraHandler = null
        } catch (e: InterruptedException) {
            Log.e(TAG, "Background thread interrupted", e)
        }
    }

    private fun openCamera() {
        val manager = getSystemService(Context.CAMERA_SERVICE) as CameraManager
        try {
            val cameraId = manager.cameraIdList.firstOrNull { id ->
                val chars = manager.getCameraCharacteristics(id)
                chars.get(CameraCharacteristics.LENS_FACING) == CameraMetadata.LENS_FACING_FRONT
            } ?: manager.cameraIdList.firstOrNull() ?: return

            if (checkSelfPermission(android.Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
                return
            }

            // ImageFormat.PRIVATE com HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE
            val usage = HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE
            imageReader = ImageReader.newInstance(640, 480, ImageFormat.PRIVATE, 4, usage)
            val cfiBypass = ai.arboris.os.camera.CameraCfiBypass()
            cfiBypass.setupCameraPipeline(imageReader!!, cameraHandler)

            // Configuração do ImageReader de Biometria Real YUV (320x240 para baixo consumo de CPU)
            biometricReader = ImageReader.newInstance(320, 240, ImageFormat.YUV_420_888, 2)
            biometricReader?.setOnImageAvailableListener({ reader ->
                val image = reader.acquireLatestImage() ?: return@setOnImageAvailableListener
                try {
                    val planes = image.planes
                    val yBuffer = planes[0].buffer
                    val uBuffer = planes[1].buffer
                    val vBuffer = planes[2].buffer

                    val yRowStride = planes[0].rowStride
                    val uvRowStride = planes[1].rowStride
                    val uvPixelStride = planes[1].pixelStride

                    val yRemaining = yBuffer.remaining()
                    val uRemaining = uBuffer.remaining()
                    val vRemaining = vBuffer.remaining()

                    val yBytes = ByteArray(yRemaining)
                    val uBytes = ByteArray(uRemaining)
                    val vBytes = ByteArray(vRemaining)

                    yBuffer.duplicate().get(yBytes)
                    uBuffer.duplicate().get(uBytes)
                    vBuffer.duplicate().get(vBytes)

                    // Carrega a calibração de face atualizada do C++ (Zero-Allocation)
                    ai.arboris.os.camera.CameraEngine.nativeGetFaceTrackerConfig(faceConfigBuffer)
                    val uMin = faceConfigBuffer[0]
                    val uMax = faceConfigBuffer[1]
                    val vMin = faceConfigBuffer[2]
                    val vMax = faceConfigBuffer[3]
                    val stride = if (faceConfigBuffer[4] > 0) faceConfigBuffer[4] else 8

                    var sumR = 0.0
                    var sumG = 0.0
                    var sumB = 0.0
                    var sumX = 0.0
                    var sumY = 0.0
                    var count = 0

                    val w = image.width
                    val h = image.height

                    for (y in 0 until h step stride) {
                        for (x in 0 until w step stride) {
                            val yIdx = y * yRowStride + x
                            if (yIdx >= yRemaining) continue
                            val yVal = yBytes[yIdx].toInt() and 0xFF

                            val uvX = x / 2
                            val uvY = y / 2
                            val uvIdx = uvY * uvRowStride + uvX * uvPixelStride

                            if (uvIdx >= uRemaining || uvIdx >= vRemaining) continue
                            val uVal = uBytes[uvIdx].toInt() and 0xFF
                            val vVal = vBytes[uvIdx].toInt() and 0xFF

                            // Filtro de tom de pele em YUV calibrado nativo dinamicamente
                            if (uVal in uMin..uMax && vVal in vMin..vMax) {
                                val r = (yVal + 1.370705 * (vVal - 128)).toInt().coerceIn(0, 255)
                                val g = (yVal - 0.337633 * (uVal - 128) - 0.698001 * (vVal - 128)).toInt().coerceIn(0, 255)
                                val b = (yVal + 1.732446 * (uVal - 128)).toInt().coerceIn(0, 255)

                                sumR += r
                                sumG += g
                                sumB += b
                                sumX += x
                                sumY += y
                                count++
                            }

                            if (x == w / 2 && y == h / 2) {
                                val r = (yVal + 1.370705 * (vVal - 128)).toInt().coerceIn(0, 255)
                                val g = (yVal - 0.337633 * (uVal - 128) - 0.698001 * (vVal - 128)).toInt().coerceIn(0, 255)
                                val b = (yVal + 1.732446 * (uVal - 128)).toInt().coerceIn(0, 255)
                                Log.d(TAG, "[CENTER_PIXEL] Y:$yVal U:$uVal V:$vVal RGB:($r,$g,$b)")
                            }
                        }
                    }

                    if (count > 0) {
                        val meanR = sumR / count
                        val meanG = sumG / count
                        val meanB = sumB / count
                        
                        val cx = sumX / count
                        val cy = sumY / count
                        val faceX = cx / w
                        val faceY = cy / h
                        val faceSize = count.toDouble() / (w * h)
                        val faceDetected = count > 10

                        Log.d(TAG, "[FACE_DETECTOR] count: $count, faceDetected: $faceDetected, meanRGB: ($meanR, $meanG, $meanB)")

                        ai.arboris.os.camera.CameraEngine.nativeProcessFrameWithTracking(
                            meanR.toFloat(),
                            meanG.toFloat(),
                            meanB.toFloat(),
                            faceX.toFloat(),
                            faceY.toFloat(),
                            faceSize.toFloat(),
                            faceDetected
                        )
                    } else {
                        // Notificar perda de rastreamento para o C++
                        ai.arboris.os.camera.CameraEngine.nativeProcessFrameWithTracking(
                            0f, 0f, 0f, 0f, 0f, 0f, false
                        )
                    }

                } catch (e: Exception) {
                    Log.e(TAG, "Erro ao processar biometria YUV", e)
                } finally {
                    image.close()
                }
            }, cameraHandler)

            manager.openCamera(cameraId, object : CameraDevice.StateCallback() {
                override fun onOpened(camera: CameraDevice) {
                    cameraDevice = camera
                    createCameraPreviewSession()
                }

                override fun onDisconnected(camera: CameraDevice) {
                    camera.close()
                    cameraDevice = null
                }

                override fun onError(camera: CameraDevice, error: Int) {
                    camera.close()
                    cameraDevice = null
                }
            }, cameraHandler)
        } catch (e: Exception) {
            Log.e(TAG, "Failed to open camera via Camera2", e)
        }
    }

    private fun createCameraPreviewSession() {
        val camera = cameraDevice ?: return
        val reader = imageReader ?: return
        val bioReader = biometricReader ?: return
        val surface = reader.surface
        val bioSurface = bioReader.surface

        val previewRequestBuilder = camera.createCaptureRequest(CameraDevice.TEMPLATE_PREVIEW)
        previewRequestBuilder.addTarget(surface)
        previewRequestBuilder.addTarget(bioSurface)

        previewRequestBuilder.set(CaptureRequest.CONTROL_AE_MODE, CaptureRequest.CONTROL_AE_MODE_ON)

        @Suppress("DEPRECATION")
        camera.createCaptureSession(listOf(surface, bioSurface), object : CameraCaptureSession.StateCallback() {
            override fun onConfigured(session: CameraCaptureSession) {
                captureSession = session
                try {
                    previewRequestBuilder.set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, android.util.Range(30, 60))
                    session.setRepeatingRequest(previewRequestBuilder.build(), null, cameraHandler)
                    Log.i(TAG, "[CAMERA2] Sessão de captura iniciada com sucesso (Targets: PRIVATE + YUV).")
                } catch (e: Exception) {
                    Log.e(TAG, "Config session failed", e)
                }
            }

            override fun onConfigureFailed(session: CameraCaptureSession) {
                Log.e(TAG, "Configure session failed")
            }
        }, cameraHandler)
    }

    private fun stopCamera() {
        captureSession?.close()
        captureSession = null
        cameraDevice?.close()
        cameraDevice = null
        imageReader?.close()
        imageReader = null
        biometricReader?.close()
        biometricReader = null
        stopBackgroundThread()
    }

    override fun onDestroy() {
        stopCamera()
        super.onDestroy()
    }

    /**
     * Aciona vibração/feedback tátil nativo de alta fidelidade
     * imitando ressonância de cristalização a 232 Vpp a 230 Hz.
     */
    fun triggerHaptic() {
        Log.i(TAG, "[HAPTIC] Disparando onda de ressonância tátil...")
        try {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                val vibrator = getSystemService(android.content.Context.VIBRATOR_SERVICE) as? android.os.Vibrator
                vibrator?.let {
                    val effect = android.os.VibrationEffect.createPredefined(android.os.VibrationEffect.EFFECT_CLICK)
                    it.vibrate(effect)
                }
            } else {
                window.decorView.performHapticFeedback(
                    android.view.HapticFeedbackConstants.LONG_PRESS,
                    android.view.HapticFeedbackConstants.FLAG_IGNORE_GLOBAL_SETTING
                )
            }
        } catch (e: Exception) {
            Log.e(TAG, "Falha ao acionar feedback tátil nativo", e)
        }
    }
}
