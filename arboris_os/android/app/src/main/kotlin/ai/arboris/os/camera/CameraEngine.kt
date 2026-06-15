package ai.arboris.os.camera

class CameraEngine {
    companion object {
        @JvmStatic
        external fun nativeProcessFrameFields(r: Float, g: Float, b: Float)

        @JvmStatic
        external fun nativeProcessFrameWithTracking(
            r: Float, g: Float, b: Float,
            faceX: Float, faceY: Float, faceSize: Float, faceDetected: Boolean
        )

        @JvmStatic
        external fun nativeGetFaceTrackerConfig(outConfig: IntArray)
    }
}
