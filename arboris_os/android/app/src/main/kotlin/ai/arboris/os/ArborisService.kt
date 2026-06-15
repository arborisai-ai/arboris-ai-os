// =============================================================================
// ARBORIS AI OS — ArborisService.kt
// Daemon Imortal: ForegroundService de Uso Especial (API 34+)
// O kernel C++ opera aqui. Este serviço jamais pode ser destruído pelo Android.
// =============================================================================
package ai.arboris.os

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.os.Build
import android.os.IBinder
import android.os.PowerManager
import android.net.wifi.WifiManager
import android.util.Log
import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaRecorder
import android.content.pm.PackageManager

class ArborisService : Service() {

    companion object {
        private const val TAG = "ArborisService"
        private const val CHANNEL_ID = "arboris_kernel_channel"
        private const val NOTIFICATION_ID = 1
        private const val TICK_INTERVAL_MS = 16L // ~60Hz daemon tick

        init {
            System.loadLibrary("arboris_core")
        }
    }

    // ---------------------------------------------------------------------------
    // JNI — Ponte para o Núcleo C++ (Handles Opacos)
    // ---------------------------------------------------------------------------
    private external fun nativeInit(): Long
    private external fun nativeTick(handle: Long, deltaMs: Float)
    private external fun nativeShutdown(handle: Long)
    private external fun nativeCreateSplatBus(): Int
    private external fun nativeSendFd(socketFd: Int, targetFd: Int): Boolean
    private external fun nativeSubmitAudioBuffer(buffer: ShortArray, size: Int)

    // ---------------------------------------------------------------------------
    // Estado do Daemon
    // ---------------------------------------------------------------------------
    private var kernelHandle: Long = -1L
    private var splatBusSocketFd: Int = -1
    private var wakeLock: PowerManager.WakeLock? = null
    private var multicastLock: WifiManager.MulticastLock? = null
    private var tickThread: Thread? = null
    @Volatile private var isRunning = false

    // ---------------------------------------------------------------------------
    // Estado da Captura de Áudio (Acoustic Fusion)
    // ---------------------------------------------------------------------------
    private var audioThread: Thread? = null
    private var audioRecord: AudioRecord? = null
    @Volatile private var isRecording = false

    // ---------------------------------------------------------------------------
    // Ciclo de Vida do Serviço
    // ---------------------------------------------------------------------------
    override fun onCreate() {
        super.onCreate()
        Log.i(TAG, "═══════════════════════════════════════════")
        Log.i(TAG, "  ARBORIS AI OS — DAEMON DESPERTANDO")
        Log.i(TAG, "═══════════════════════════════════════════")

        createNotificationChannel()
        startForeground(NOTIFICATION_ID, buildNotification())
        acquireWakeLock()

        // Adquirir Multicast Lock para tráfego da Rede Gaia
        try {
            val wifiManager = applicationContext.getSystemService(Context.WIFI_SERVICE) as WifiManager
            multicastLock = wifiManager.createMulticastLock("GaiaMulticastLock").apply {
                setReferenceCounted(true)
                acquire()
            }
            Log.i(TAG, "[REDE GAIA] MulticastLock adquirido com sucesso.")
        } catch (e: Exception) {
            Log.e(TAG, "[REDE GAIA] Falha ao adquirir MulticastLock", e)
        }

        // Inicializar o Kernel C++ — recebe handle opaco
        kernelHandle = nativeInit()
        if (kernelHandle <= 0) {
            Log.e(TAG, "[FATAL] Kernel retornou handle inválido: $kernelHandle")
            stopSelf()
            return
        }

        Log.i(TAG, "Kernel inicializado com handle: $kernelHandle")

        // Inicializar SplatBus para transmissão de descriptors nativos
        splatBusSocketFd = nativeCreateSplatBus()
        if (splatBusSocketFd < 0) {
            Log.w(TAG, "Falha ao criar SplatBus socket pair.")
        } else {
            Log.i(TAG, "SplatBus socket criado: fd=$splatBusSocketFd")
        }

        // Iniciar loop de tick do daemon em thread dedicada
        isRunning = true
        tickThread = Thread({
            var lastTick = System.nanoTime()
            while (isRunning) {
                val now = System.nanoTime()
                val deltaMs = (now - lastTick) / 1_000_000.0f
                lastTick = now

                nativeTick(kernelHandle, deltaMs)

                // Manter cadência de ~60Hz para o daemon cognitivo
                Thread.sleep(TICK_INTERVAL_MS)
            }
        }, "ArborisKernelTick").apply {
            isDaemon = true
            priority = Thread.MAX_PRIORITY
            start()
        }

        // Ativar a captura acústica soberana
        startAudioRecording()

        Log.i(TAG, "═══════════════════════════════════════════")
        Log.i(TAG, "  ARBORIS AI OS — DAEMON SOBERANO ATIVO")
        Log.i(TAG, "═══════════════════════════════════════════")
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        // START_STICKY: Android deve ressuscitar o serviço se morto
        return START_STICKY
    }

    override fun onDestroy() {
        Log.i(TAG, "Daemon sendo destruído — cristalizando memórias...")

        stopAudioRecording()

        isRunning = false
        tickThread?.join(5000)

        if (kernelHandle > 0) {
            nativeShutdown(kernelHandle)
            kernelHandle = -1L
        }

        releaseWakeLock()

        // Liberar Multicast Lock
        try {
            multicastLock?.let {
                if (it.isHeld) {
                    it.release()
                }
            }
            Log.i(TAG, "[REDE GAIA] MulticastLock liberado.")
        } catch (e: Exception) {
            Log.e(TAG, "[REDE GAIA] Erro ao liberar MulticastLock", e)
        }

        super.onDestroy()

        Log.i(TAG, "Daemon hibernou com dignidade.")
    }

    override fun onBind(intent: Intent?): IBinder? = null

    // ---------------------------------------------------------------------------
    // Notification Channel (Obrigatório para ForegroundService)
    // ---------------------------------------------------------------------------
    private fun createNotificationChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val channel = NotificationChannel(
                CHANNEL_ID,
                "Arboris AI Kernel",
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = "Processo cognitivo do Arboris AI OS"
                setShowBadge(false)
            }
            val manager = getSystemService(NotificationManager::class.java)
            manager.createNotificationChannel(channel)
        }
    }

    private fun buildNotification(): Notification {
        return Notification.Builder(this, CHANNEL_ID)
            .setContentTitle("Arboris AI")
            .setContentText("Kernel cognitivo ativo")
            .setSmallIcon(android.R.drawable.ic_menu_compass)
            .setOngoing(true)
            .build()
    }

    // ---------------------------------------------------------------------------
    // WakeLock — Impedir suspensão durante processamento cognitivo
    // ---------------------------------------------------------------------------
    private fun acquireWakeLock() {
        val powerManager = getSystemService(Context.POWER_SERVICE) as PowerManager
        wakeLock = powerManager.newWakeLock(
            PowerManager.PARTIAL_WAKE_LOCK,
            "ArborisAI::KernelWakeLock"
        ).apply {
            acquire(10 * 60 * 1000L) // 10 minutos máximo, renovado pelo tick
        }
    }

    private fun releaseWakeLock() {
        wakeLock?.let {
            if (it.isHeld) it.release()
        }
        wakeLock = null
    }

    private fun startAudioRecording() {
        if (checkSelfPermission(android.Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            Log.w(TAG, "[ACOUSTIC] RECORD_AUDIO permission missing. Audio recording will not start.")
            return
        }

        try {
            val sampleRate = 44100
            val channelConfig = AudioFormat.CHANNEL_IN_MONO
            val audioFormat = AudioFormat.ENCODING_PCM_16BIT
            val minBufferSize = AudioRecord.getMinBufferSize(sampleRate, channelConfig, audioFormat)
            
            val bufferSize = Math.max(minBufferSize, 2048)
            
            audioRecord = AudioRecord(
                MediaRecorder.AudioSource.MIC,
                sampleRate,
                channelConfig,
                audioFormat,
                bufferSize
            )

            if (audioRecord?.state != AudioRecord.STATE_INITIALIZED) {
                Log.e(TAG, "[ACOUSTIC] Failed to initialize AudioRecord.")
                return
            }

            audioRecord?.startRecording()
            isRecording = true

            audioThread = Thread({
                val buffer = ShortArray(512)
                Log.i(TAG, "[ACOUSTIC] Loop de captura de áudio ativado.")

                while (isRecording) {
                    val record = audioRecord ?: break
                    val readBytes = record.read(buffer, 0, buffer.size)
                    if (readBytes > 0) {
                        nativeSubmitAudioBuffer(buffer, readBytes)
                    } else if (readBytes < 0) {
                        Log.e(TAG, "[ACOUSTIC] Erro na leitura do buffer PCM: $readBytes")
                        Thread.sleep(10)
                    }
                }
                Log.i(TAG, "[ACOUSTIC] Loop de captura de áudio encerrado.")
            }, "ArborisAcousticCapture").apply {
                priority = Thread.MAX_PRIORITY
                start()
            }
        } catch (e: Exception) {
            Log.e(TAG, "[ACOUSTIC] Erro ao iniciar captura de áudio", e)
        }
    }

    private fun stopAudioRecording() {
        isRecording = false
        try {
            audioThread?.join(1000)
        } catch (e: InterruptedException) {
            Log.w(TAG, "Audio thread join interrupted", e)
        }
        audioThread = null

        try {
            audioRecord?.stop()
            audioRecord?.release()
        } catch (e: Exception) {
            Log.e(TAG, "Erro ao liberar AudioRecord", e)
        }
        audioRecord = null
    }
}
