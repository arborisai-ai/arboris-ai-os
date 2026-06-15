#include <jni.h>
#include <android/hardware_buffer_jni.h>
#include "../arboris_core.h"

extern "C" JNIEXPORT void JNICALL
Java_ai_arboris_os_camera_CameraCfiBypass_nForwardHardwareBuffer(
    JNIEnv* env, 
    jobject /* thiz */, 
    jlong /* engine_ptr */, 
    jobject hardware_buffer_obj
) {
    if (!hardware_buffer_obj) return;
    AHardwareBuffer* buffer = AHardwareBuffer_fromHardwareBuffer(env, hardware_buffer_obj);
    if (buffer) {
        // Encaminhar para o pipeline Vulkan e anexação de textura
        ArborisKernel::Instance().AttachCameraSurface(buffer);
    }
}
