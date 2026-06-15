// =============================================================================
// ARBORIS AI OS — PONTE JNI ZERO-TRUST
// Isolamento absoluto: Apenas handles opacos, FDs e soquetes UNIX trafegam.
// Nenhum ponteiro bruto cruza a fronteira Java↔C++.
// =============================================================================
#include <jni.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/hardware_buffer.h>
#include <android/hardware_buffer_jni.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <media/NdkImage.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <cmath>

#include "arboris_core.h"
#include "vulkan/vulkan_context.h"
#include "ipc/splatbus_ipc.h"
#include "camera/camera_engine.h"
#include "modules/rppg/rppg.h"
#include "cortex/ArborisLettaMemory.h"
#include "neural/cosmos_neural_engine.h"
#include "hardware/haptic_geometry.h"

extern "C" {

static JavaVM* g_jvm = nullptr;
static jobject g_activity_ref = nullptr;

// Declaração externa do duto de transição FFI
void OnBiometricSensorTriggered(int32_t biometric_result_code);

// Invólucro seguro para chamadas reflexivas JNI do feedback tátil
static void SafeInvokeHapticFeedback(JNIEnv* env, jobject activity_obj) {
    if (env == nullptr || activity_obj == nullptr) {
        LOGE("[JNI-HAPTIC] SafeInvokeHapticFeedback: parâmetros nulos.");
        return;
    }

    if (env->PushLocalFrame(16) < 0) {
        LOGE("[JNI-HAPTIC] SafeInvokeHapticFeedback: falha ao alocar local frame.");
        return;
    }

    jclass activity_class = env->GetObjectClass(activity_obj);
    if (activity_class == nullptr) {
        LOGE("[JNI-HAPTIC] SafeInvokeHapticFeedback: classe do objeto nula.");
        if (env->ExceptionCheck() == JNI_TRUE) {
            env->ExceptionClear();
        }
        env->PopLocalFrame(nullptr);
        return;
    }

    jmethodID trigger_haptic_id = env->GetMethodID(activity_class, "triggerHaptic", "()V");
    if (env->ExceptionCheck() == JNI_TRUE || trigger_haptic_id == nullptr) {
        LOGE("[JNI-HAPTIC] SafeInvokeHapticFeedback: triggerHaptic não encontrado no Kotlin.");
        env->ExceptionClear();
        env->PopLocalFrame(nullptr);
        return;
    }

    env->CallVoidMethod(activity_obj, trigger_haptic_id);
    if (env->ExceptionCheck() == JNI_TRUE) {
        LOGE("[JNI-HAPTIC] SafeInvokeHapticFeedback: Exceção no método triggerHaptic do Kotlin.");
        env->ExceptionDescribe();
        env->ExceptionClear();
    }

    env->PopLocalFrame(nullptr);
}


// ===== ArborisService — Daemon Imortal =====

/**
 * Inicializa o Kernel Arboris e retorna um handle opaco (int64).
 * O handle é a ÚNICA credencial para operações subsequentes.
 * Chamadas com handle inválido são silenciosamente rejeitadas (Zero-Trust).
 */
JNI_EXPORT jlong JNICALL
Java_ai_arboris_os_ArborisService_nativeInit(
    JNIEnv* /* env */,
    jobject /* thiz */
) {
    LOGI("[JNI] nativeInit invocado — Iniciando Sequência de Despertar...");
    ArborisHandle handle = ArborisKernel::Instance().Initialize();
    return static_cast<jlong>(handle);
}

/**
 * Ciclo principal do Daemon. Recebe o handle opaco + delta em milissegundos.
 * Se o handle não corresponder ao ativo, a chamada é rejeitada atomicamente.
 */
JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisService_nativeTick(
    JNIEnv* /* env */,
    jobject /* thiz */,
    jlong   handle,
    jfloat  delta_ms
) {
    ArborisKernel::Instance().Tick(
        static_cast<ArborisHandle>(handle),
        static_cast<float>(delta_ms)
    );
}

/**
 * Cristaliza memórias e encerra o Kernel com dignidade.
 */
JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisService_nativeShutdown(
    JNIEnv* /* env */,
    jobject /* thiz */,
    jlong   handle
) {
    LOGI("[JNI] nativeShutdown invocado — Cristalizando...");
    ArborisKernel::Instance().Shutdown(static_cast<ArborisHandle>(handle));
}

// ===== ArborisActivity — Viewport Vulkan =====

/**
 * Recebe a Surface nativa do SurfaceView e inicializa o pipeline Vulkan.
 * A Surface é convertida para ANativeWindow internamente.
 * Também extrai o AAssetManager da Activity para carregar shaders SPIR-V.
 */
JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisActivity_nativeSurfaceCreated(
    JNIEnv* env,
    jobject thiz,
    jobject surface
) {
    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);

    // Cache JVM and Activity for background haptics
    env->GetJavaVM(&g_jvm);
    if (g_activity_ref) {
        env->DeleteGlobalRef(g_activity_ref);
    }
    g_activity_ref = env->NewGlobalRef(thiz);
    LOGI("[JNI] Cached JVM and Activity global ref for sovereign haptics.");

    if (!window) {
        LOGE("[JNI] Falha ao obter ANativeWindow da Surface.");
        return;
    }

    int32_t w = ANativeWindow_getWidth(window);
    int32_t h = ANativeWindow_getHeight(window);
    LOGI("[JNI] Surface criada: %dx%d — Inicializando Vulkan...", w, h);

    // Extrair AAssetManager da Activity
    jclass activity_class = env->GetObjectClass(thiz);
    jmethodID getAssets = env->GetMethodID(activity_class, "getAssets",
                                            "()Landroid/content/res/AssetManager;");
    jobject java_asset_mgr = env->CallObjectMethod(thiz, getAssets);
    AAssetManager* asset_mgr = AAssetManager_fromJava(env, java_asset_mgr);

    if (!asset_mgr) {
        LOGE("[JNI] Falha ao obter AAssetManager da Activity.");
        ANativeWindow_release(window);
        return;
    }

    LOGI("[JNI] AAssetManager extraído com sucesso.");

        // Inicializar VulkanContext soberano
        auto& ctx = arboris::vulkan::VulkanContext::Instance();
        if (!ctx.Initialize(window, asset_mgr)) {
            LOGE("[JNI] Falha ao inicializar VulkanContext.");
        } else {
            LOGI("[JNI] VulkanContext SOBERANO ATIVO — %dx%d", w, h);
            
            // Despertar Memória Eterna
            LOGI("[JNI] Despertando Memória Eterna...");
            arboris::cortex::ArborisLettaMemory::Instance().Boot();

            // Obter instância e registrar callback de biometria para atualizar o VulkanContext em tempo real
            auto& rppg_core = arboris::rppg::RPPGCore::Instance();
            rppg_core.SetResultCallback([](const arboris::rppg::RPPGResult& result) {
                auto& vk_ctx = arboris::vulkan::VulkanContext::Instance();
                vk_ctx.SetBiometrics(
                    result.pulse_amplitude,
                    result.liveness_confidence,
                    result.bpm,
                    0.98f
                );
            });
            LOGI("[JNI] Callback de resultado rPPG registrado com sucesso.");
    }

    // NÃO liberar window — VulkanContext mantém referência para swapchain
}

/**
 * Notifica mudança de dimensão da superfície (rotação, resize).
 */
JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisActivity_nativeSurfaceChanged(
    JNIEnv* /* env */,
    jobject /* thiz */,
    jint    width,
    jint    height
) {
    LOGI("[JNI] Surface alterada: %dx%d", width, height);
    auto& ctx = arboris::vulkan::VulkanContext::Instance();
    if (ctx.IsInitialized()) {
        ctx.Resize(width, height);
    }
}

/**
 * Destroi recursos Vulkan vinculados à superfície.
 */
JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisActivity_nativeSurfaceDestroyed(
    JNIEnv* env,
    jobject /* thiz */
) {
    // Release cached Activity reference
    if (g_activity_ref) {
        env->DeleteGlobalRef(g_activity_ref);
        g_activity_ref = nullptr;
        LOGI("[JNI] Released Activity global ref.");
    }

    LOGI("[JNI] Surface destruída — Liberando recursos Vulkan...");
    arboris::camera::CameraEngine::Instance().Shutdown();
    arboris::rppg::DetachHardwareBuffer();
    arboris::vulkan::VulkanContext::Instance().Destroy();
}

/**
 * Renderiza um frame completo via Vulkan.
 */
JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisActivity_nativeDrawFrame(
    JNIEnv* env,
    jobject thiz
) {
    static bool g_login_haptic_fired = false;
    arboris::rppg::RPPGResult rppg_res = arboris::vulkan::GetLatestRppgResult();
    bool draw_success = arboris::vulkan::VulkanContext::Instance().DrawFrame(rppg_res);

    if (draw_success && rppg_res.liveness_confidence >= 0.85f && !g_login_haptic_fired) {
        if (env != nullptr && thiz != nullptr) {
            SafeInvokeHapticFeedback(env, thiz);
            OnBiometricSensorTriggered(1); // Despacha transição para o Dart Isolate
            g_login_haptic_fired = true;
            LOGI("[JNI] Sovereign liveness matched (%.2f)! Login haptic and FFI transition triggered successfully.", rppg_res.liveness_confidence);
        }
    } else if (rppg_res.liveness_confidence < 0.50f) {
        // Reseta o estado quando a vivacidade cair (ex: usuário afasta o rosto)
        g_login_haptic_fired = false;
    }
}

// ===== Pipeline de Visão — AHardwareBuffer Zero-Copy =====

/**
 * Recebe um HardwareBuffer da camada Java (Camera2 API) e o injeta
 * diretamente no pipeline Vulkan + rppg SEM cópia na CPU.
 * O buffer é adquirido (ref count++) e gerenciado pelo Kernel.
 */
JNI_EXPORT jboolean JNICALL
Java_ai_arboris_os_ArborisActivity_nativeAttachCameraBuffer(
    JNIEnv* env,
    jobject /* thiz */,
    jobject hardware_buffer
) {
    if (!hardware_buffer) {
        LOGE("[JNI-VISION] HardwareBuffer nulo recebido. Rejeitando.");
        return JNI_FALSE;
    }

    AHardwareBuffer* ahb = AHardwareBuffer_fromHardwareBuffer(env, hardware_buffer);
    if (!ahb) {
        LOGE("[JNI-VISION] Falha ao converter HardwareBuffer para AHardwareBuffer.");
        return JNI_FALSE;
    }

    // 1. Obter descrição do buffer para dimensões físicas reais
    AHardwareBuffer_Desc desc;
    AHardwareBuffer_describe(ahb, &desc);

    // 2. Extrair YUV para o rPPG (se puder ser travado na CPU, o que falhará em PRIVATE, ativando fallback)
    AHardwareBuffer_Planes planes;
    int lock_status = AHardwareBuffer_lockPlanes(
        ahb, 
        AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, 
        -1, 
        nullptr, 
        &planes
    );

    if (lock_status == 0) {
        uint8_t* y_data = static_cast<uint8_t*>(planes.planes[0].data);
        uint8_t* u_data = static_cast<uint8_t*>(planes.planes[1].data);
        uint8_t* v_data = static_cast<uint8_t*>(planes.planes[2].data);
        int y_stride = planes.planes[0].rowStride;
        int uv_stride = planes.planes[1].rowStride;
        int u_pixel_stride = planes.planes[1].pixelStride;
        int v_pixel_stride = planes.planes[2].pixelStride;

        if (y_data && u_data && v_data) {
            arboris::rppg::RPPGCore::Instance().ProcessCameraFrame(
                y_data, u_data, v_data, y_stride, uv_stride,
                u_pixel_stride, v_pixel_stride,
                desc.width, desc.height
            );
        }
        AHardwareBuffer_unlock(ahb, nullptr);
    } else {
        // Doutrina CPU_READ_NEVER: o buffer não pode ser travado pelo host
        // (uso GPU-only do Android). Mantemos apenas o log rateado para
        // telemetria de starvation — nenhum stub analítico in-place.
        static uint64_t s_frame_count = 0;
        s_frame_count++;
        if (s_frame_count % 150 == 1) {
            LOGW("[JNI-VISION] AHardwareBuffer_lockPlanes falhou na ponte JNI "
                 "(CPU_READ_NEVER ativo). GPU-only path é gerenciado via "
                 "VulkanContext::ImportCameraBuffer + vkQueueSignalReleaseImageANDROID.");
        }
    }

    // 3. Encaminhar para o pipeline Vulkan e anexação de textura
    bool ok = ArborisKernel::Instance().AttachCameraSurface(ahb);
    return ok ? JNI_TRUE : JNI_FALSE;
}

// ===== SplatBus — IPC via Soquetes UNIX com SCM_RIGHTS =====

/**
 * Cria um par de soquetes UNIX para comunicação interprocessual.
 * Retorna o file descriptor do socket servidor, ou -1 em falha.
 */
JNI_EXPORT jint JNICALL
Java_ai_arboris_os_ArborisService_nativeCreateSplatBus(
    JNIEnv* /* env */,
    jobject /* thiz */
) {
    int fds[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fds) < 0) {
        LOGE("[SPLATBUS] socketpair falhou: %s", strerror(errno));
        return -1;
    }

    LOGI("[SPLATBUS] Par de soquetes criado: fd_server=%d, fd_client=%d",
         fds[0], fds[1]);

    // Registrar a ponta nativa do SplatBus para transmissão de FDs
    if (!arboris::ipc::SplatBus::Instance().RegisterSocketFd(fds[0])) {
        LOGE("[SPLATBUS] Falha ao registrar pino nativo do SplatBus.");
        close(fds[0]);
        close(fds[1]);
        return -1;
    }

    // O fd_client será passado via SCM_RIGHTS para processos filhos
    return fds[1];
}

/**
 * Envia um file descriptor através do SplatBus usando SCM_RIGHTS.
 * Isso permite compartilhar AHardwareBuffers entre processos sem cópia.
 */
JNI_EXPORT jboolean JNICALL
Java_ai_arboris_os_ArborisService_nativeSendFd(
    JNIEnv* /* env */,
    jobject /* thiz */,
    jint    socket_fd,
    jint    target_fd
) {
    struct msghdr msg = {};
    struct iovec iov;
    char dummy = 'A';
    iov.iov_base = &dummy;
    iov.iov_len = 1;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    // Buffer de controle para SCM_RIGHTS
    union {
        struct cmsghdr cm;
        char control[CMSG_SPACE(sizeof(int))];
    } control_un;

    msg.msg_control = control_un.control;
    msg.msg_controllen = sizeof(control_un.control);

    struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_RIGHTS;
    cmsg->cmsg_len = CMSG_LEN(sizeof(int));
    *reinterpret_cast<int*>(CMSG_DATA(cmsg)) = target_fd;

    ssize_t sent = sendmsg(socket_fd, &msg, 0);
    if (sent < 0) {
        LOGE("[SPLATBUS] sendmsg SCM_RIGHTS falhou: %s", strerror(errno));
        return JNI_FALSE;
    }

    LOGI("[SPLATBUS] FD %d enviado via SCM_RIGHTS no socket %d",
         target_fd, socket_fd);
    return JNI_TRUE;
}

// Override the weak stub from hardware_triggers.cpp
void ArborisHaptic_vibrate(float freq, float amp, uint32_t dur_ms) {
    if (!g_jvm || !g_activity_ref) {
        LOGW("[JNI-HAPTIC] JVM or Activity ref not cached. Haptic skipped.");
        return;
    }

    JNIEnv* env = nullptr;
    bool attached = false;
    jint status = g_jvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (status == JNI_EDETACHED) {
        if (g_jvm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            attached = true;
        } else {
            LOGE("[JNI-HAPTIC] Failed to attach thread to JVM.");
            return;
        }
    } else if (status != JNI_OK) {
        LOGE("[JNI-HAPTIC] Failed to get JNIEnv: status=%d", status);
        return;
    }

    SafeInvokeHapticFeedback(env, g_activity_ref);

    if (attached) {
        g_jvm->DetachCurrentThread();
    }
}

extern "C" void submit_ndk_audio_buffer(const int16_t* buffer, int32_t size);

JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisService_nativeSubmitAudioBuffer(
    JNIEnv* env,
    jobject /* thiz */,
    jshortArray java_buffer,
    jint size
) {
    if (java_buffer && size > 0) {
        jshort* buffer_ptr = env->GetShortArrayElements(java_buffer, nullptr);
        if (buffer_ptr) {
            submit_ndk_audio_buffer(reinterpret_cast<const int16_t*>(buffer_ptr), size);
            env->ReleaseShortArrayElements(java_buffer, buffer_ptr, JNI_ABORT);
        }
    }
}

// Ponte de Ativação Tátil: Seleção Cristalina na Espiral de Cronos
JNI_EXPORT void JNICALL
Java_ai_arboris_os_ArborisActivity_nativeTriggerChronosSelection(
    JNIEnv* /* env */,
    jobject /* thiz */,
    jint    construct_id
) {
    __android_log_print(ANDROID_LOG_INFO, "ArborisJNI", 
                        "[CHRONOS SELECTION] Constructo #%d selecionado. Ativando Choque de Dirac Cristalino...", construct_id);
    
    // Override incondicional: Força 232 Vpp a 230 Hz (Material: SolidEter = 1, Amplitude: 1.0f)
    arboris::hardware::apply_dirac_shock_wave(
        arboris::hardware::ConstructMaterial::SolidEter,
        1.0f
    );
}

// Alias de compatibilidade legada solicitado pelo Soberano Diretor
JNI_EXPORT void JNICALL
Java_com_arboris_aurealis_hardware_ArborisCore_nativeTriggerChronosSelection(
    JNIEnv* env,
    jobject thiz,
    jint    construct_id
) {
    Java_ai_arboris_os_ArborisActivity_nativeTriggerChronosSelection(env, thiz, construct_id);
}

} // extern "C"
