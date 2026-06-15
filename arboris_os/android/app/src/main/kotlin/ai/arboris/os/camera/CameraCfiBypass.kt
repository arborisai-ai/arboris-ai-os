package ai.arboris.os.camera

import android.media.ImageReader
import android.hardware.HardwareBuffer
import android.os.Handler

class CameraCfiBypass {
    private var nativeEnginePtr: Long = 0

    fun setupCameraPipeline(reader: ImageReader) {
        setupCameraPipeline(reader, null)
    }

    fun setupCameraPipeline(reader: ImageReader, handler: Handler?) {
        reader.setOnImageAvailableListener({ reqReader ->
            val image = reqReader.acquireLatestImage() ?: return@setOnImageAvailableListener
            val buffer = image.hardwareBuffer
            
            if (buffer != null) {
                // Doutrina Zero-Copy: buffer configurado como USAGE_GPU_SAMPLED_IMAGE
                nForwardHardwareBuffer(nativeEnginePtr, buffer)
                buffer.close()
            }
            image.close() // Liberação atômica instantânea contra Buffer Starvation
        }, handler)
    }

    private external fun nForwardHardwareBuffer(enginePtr: Long, buffer: HardwareBuffer)
}
