// =============================================================================
#include "camera_engine.h"
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR
#endif
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>
#include "../arboris_core.h"
#include "../vulkan/vulkan_context.h"
#include "../modules/rppg/rppg.h"

#include <camera/NdkCameraMetadata.h>
#include <media/NdkImage.h>
#include "../modules/rppg/rppg_core.h"
#include <string>
#include <vector>
#include <queue> // Adicionado para std::queue

extern "C" {
struct alignas(4) FaceState {
    float x;
    float y;
    float size;
    uint32_t tracked;
};
extern FaceState g_face_state;

struct alignas(4) FaceTrackerConfig {
    uint32_t u_min;
    uint32_t u_max;
    uint32_t v_min;
    uint32_t v_max;
    float lti_inertia;
    uint32_t stride;
};
extern FaceTrackerConfig g_face_tracker_config;
}



namespace arboris::camera {

// ---------------------------------------------------------------------------
// Singleton
// ---------------------------------------------------------------------------
CameraEngine& CameraEngine::Instance() {
    static CameraEngine instance;
    return instance;
}

// ---------------------------------------------------------------------------
// INICIALIZAÇÃO — Sequência de abertura do sensor
// ---------------------------------------------------------------------------
bool CameraEngine::Initialize(const CameraConfig& config) {
    if (is_initialized_.load(std::memory_order_acquire)) {
        LOGW("[CAMERA] Já inicializada. Ignorando dupla inicialização.");
        return true;
    }

    config_ = config;

    LOGI("[CAMERA] ═══════════════════════════════════════");
    LOGI("[CAMERA] Inicializando Camera2 NDK Pipeline");
    LOGI("[CAMERA] Resolução: %ux%u @ %u fps",
         config_.width, config_.height, config_.target_fps);
    LOGI("[CAMERA] ═══════════════════════════════════════");

    // 1. Criar gerenciador de câmera
    camera_manager_ = ACameraManager_create();
    if (!camera_manager_) {
        LOGE("[CAMERA] Falha ao criar ACameraManager.");
        return false;
    }

    // 2. Encontrar câmera frontal
    if (!FindCamera()) {
        LOGE("[CAMERA] Câmera frontal não encontrada.");
        Shutdown();
        return false;
    }

    // 3. Criar AImageReader com suporte a AHardwareBuffer
    if (!CreateImageReader()) {
        LOGE("[CAMERA] Falha ao criar AImageReader.");
        Shutdown();
        return false;
    }

    // 4. Abrir câmera
    if (!OpenCamera()) {
        LOGE("[CAMERA] Falha ao abrir câmera.");
        Shutdown();
        return false;
    }

    is_initialized_.store(true, std::memory_order_release);
    LOGI("[CAMERA] Pipeline Zero-Copy inicializado com sucesso.");
    return true;
}

// ---------------------------------------------------------------------------
// ENCONTRAR CÂMERA FRONTAL
// ---------------------------------------------------------------------------
bool CameraEngine::FindCamera() {
    ACameraIdList* camera_list = nullptr;
    camera_status_t status = ACameraManager_getCameraIdList(
        camera_manager_, &camera_list);

    if (status != ACAMERA_OK || !camera_list) {
        LOGE("[CAMERA] Falha ao enumerar câmeras: %d", status);
        return false;
    }

    LOGI("[CAMERA] %d câmera(s) detectada(s).", camera_list->numCameras);

    for (int i = 0; i < camera_list->numCameras; i++) {
        const char* id = camera_list->cameraIds[i];

        ACameraMetadata* metadata = nullptr;
        status = ACameraManager_getCameraCharacteristics(
            camera_manager_, id, &metadata);

        if (status != ACAMERA_OK || !metadata) continue;

        // Verificar orientação: LENS_FACING_FRONT = 1
        ACameraMetadata_const_entry entry;
        status = ACameraMetadata_getConstEntry(
            metadata, ACAMERA_LENS_FACING, &entry);

        if (status == ACAMERA_OK && entry.count > 0) {
            uint8_t facing = entry.data.u8[0];

            if (facing == ACAMERA_LENS_FACING_FRONT) {
                camera_id_ = id;
                LOGI("[CAMERA] Câmera frontal selecionada: ID=%s", id);
                ACameraMetadata_free(metadata);
                break;
            }
        }

        ACameraMetadata_free(metadata);
    }

    if (camera_id_.empty() && camera_list && camera_list->numCameras > 0) {
        camera_id_ = camera_list->cameraIds[0];
        LOGW("[CAMERA] Câmera frontal não encontrada. Usando primeira disponível como fallback: ID=%s", camera_id_.c_str());
    }

    if (camera_list) {
        ACameraManager_deleteCameraIdList(camera_list);
    }

    if (camera_id_.empty()) {
        LOGE("[CAMERA] Nenhuma câmera compatível encontrada no hardware.");
        return false;
    }

    return true;
}

bool CameraEngine::CreateImageReader() {
    // Ativar privilégio mútuo: GPU para renderização e CPU para biometria (yarppg)
    uint64_t usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN;
    
    // Tentar com a resolução especificada na configuração dinâmica do OS (VGA por padrão para performance e compatibilidade)
    uint32_t target_w = config_.width;
    uint32_t target_h = config_.height;

    media_status_t status = AImageReader_newWithUsage(
        target_w, target_h,
        AIMAGE_FORMAT_YUV_420_888, 
        usage, 
        config_.max_images, 
        &image_reader_
    );

    if (status != AMEDIA_OK || !image_reader_) {
        LOGW("[CAMERA] Falha ao criar AImageReader com resolução configurada %ux%u. Tentando fallback VGA (640x480)...", target_w, target_h);
        target_w = 640;
        target_h = 480;
        status = AImageReader_newWithUsage(
            target_w, target_h,
            AIMAGE_FORMAT_YUV_420_888, 
            usage, 
            config_.max_images, 
            &image_reader_
        );
    }

    if (status != AMEDIA_OK || !image_reader_) {
        LOGE("[CAMERA] Falha crítica ao criar AImageReader: %d", status);
        return false;
    }

    // Registrar callback de frame disponível
    static AImageReader_ImageListener listener;
    listener.context = this;
    listener.onImageAvailable = CameraEngine::OnImageAvailable;

    status = AImageReader_setImageListener(image_reader_, &listener);
    if (status != AMEDIA_OK) {
        LOGE("[CAMERA] Falha ao registrar listener: %d", status);
        return false;
    }

    LOGI("[CAMERA] AImageReader criado com sucesso: %ux%u YUV420 (GPU + CPU, %d buffers)", target_w, target_h, config_.max_images);
    return true;
}

// ---------------------------------------------------------------------------
// ABRIR CÂMERA
// ---------------------------------------------------------------------------
bool CameraEngine::OpenCamera() {
    // Callbacks de estado do dispositivo
    static ACameraDevice_StateCallbacks device_callbacks;
    device_callbacks.context = this;
    device_callbacks.onDisconnected = CameraEngine::OnDeviceDisconnected;
    device_callbacks.onError = CameraEngine::OnDeviceError;

    camera_status_t status = ACameraManager_openCamera(
        camera_manager_,
        camera_id_.c_str(),
        &device_callbacks,
        &camera_device_
    );

    if (status != ACAMERA_OK || !camera_device_) {
        LOGE("[CAMERA] Falha ao abrir câmera '%s': %d",
             camera_id_.c_str(), status);
        return false;
    }

    LOGI("[CAMERA] Dispositivo aberto: %s", camera_id_.c_str());
    return true;
}

// ---------------------------------------------------------------------------
// CRIAR SESSÃO DE CAPTURA
// ---------------------------------------------------------------------------
bool CameraEngine::CreateCaptureSession() {
    if (!camera_device_ || !image_reader_) return false;

    // Obter a surface (ANativeWindow) do AImageReader
    ANativeWindow* reader_window = nullptr;
    media_status_t mstatus = AImageReader_getWindow(image_reader_, &reader_window);
    if (mstatus != AMEDIA_OK || !reader_window) {
        LOGE("[CAMERA] Falha ao obter ANativeWindow do AImageReader.");
        return false;
    }

    // Criar output target
    camera_status_t status = ACameraOutputTarget_create(
        reader_window, &output_target_);
    if (status != ACAMERA_OK) {
        LOGE("[CAMERA] Falha ao criar output target.");
        return false;
    }

    // Criar session output
    status = ACaptureSessionOutput_create(reader_window, &session_output_);
    if (status != ACAMERA_OK) {
        LOGE("[CAMERA] Falha ao criar session output.");
        return false;
    }

    // Criar output container
    status = ACaptureSessionOutputContainer_create(&output_container_);
    if (status != ACAMERA_OK) {
        LOGE("[CAMERA] Falha ao criar output container.");
        return false;
    }

    ACaptureSessionOutputContainer_add(output_container_, session_output_);

    // Criar capture request (REPEATING para stream contínuo)
    status = ACameraDevice_createCaptureRequest(
        camera_device_,
        TEMPLATE_PREVIEW,
        &capture_request_
    );
    if (status != ACAMERA_OK) {
        LOGE("[CAMERA] Falha ao criar capture request.");
        return false;
    }

    ACaptureRequest_addTarget(capture_request_, output_target_);

    // === INJEÇÕES DE SOBERANIA RPPG ===
    // Trava de FPS (60hz Constante) para consistência temporal do rPPG
    int32_t fps_range[] = {60, 60};
    ACaptureRequest_setEntry_i32(capture_request_, ACAMERA_CONTROL_AE_TARGET_FPS_RANGE, 2, fps_range);

    // Exposição Restaurada: Auto-Exposure ON para evitar black-frames
    uint8_t ae_mode = ACAMERA_CONTROL_AE_MODE_ON;
    ACaptureRequest_setEntry_u8(capture_request_, ACAMERA_CONTROL_AE_MODE, 1, &ae_mode);
    // ==================================

    // Callbacks de sessão
    static ACameraCaptureSession_stateCallbacks session_callbacks;
    session_callbacks.context = this;
    session_callbacks.onActive = CameraEngine::OnSessionActive;
    session_callbacks.onReady = CameraEngine::OnSessionReady;
    session_callbacks.onClosed = CameraEngine::OnSessionClosed;

    // Criar sessão de captura
    status = ACameraDevice_createCaptureSession(
        camera_device_,
        output_container_,
        &session_callbacks,
        &capture_session_
    );

    if (status != ACAMERA_OK || !capture_session_) {
        LOGE("[CAMERA] Falha ao criar sessão de captura: %d", status);
        return false;
    }

    // O DISPARO ABSOLUTO: Isso acende o LED Verde.
    status = ACameraCaptureSession_setRepeatingRequest(
        capture_session_, 
        nullptr, 
        1, 
        &capture_request_, 
        nullptr
    );

    if (status != ACAMERA_OK) {
        LOGE("[CAMERA] Falha ao iniciar repeating request: %d", status);
        return false;
    }

    LOGI("[CAMERA] Sessão de captura criada com sucesso e repeating request ativo.");
    return true;
}

// ---------------------------------------------------------------------------
// INICIAR CAPTURA — Stream contínuo repeating
// ---------------------------------------------------------------------------
bool CameraEngine::StartCapture() {
    if (!is_initialized_.load(std::memory_order_acquire)) {
        LOGE("[CAMERA] Tentativa de captura sem inicialização.");
        return false;
    }

    if (!CreateCaptureSession()) {
        LOGE("[CAMERA] Falha ao criar sessão — captura abortada.");
        return false;
    }

    is_running_.store(true, std::memory_order_release);
    LOGI("[CAMERA] ═══════════════════════════════════════");
    LOGI("[CAMERA] CAPTURA ZERO-COPY ATIVA — %u fps", config_.target_fps);
    LOGI("[CAMERA] ═══════════════════════════════════════");
    return true;
}

// ---------------------------------------------------------------------------
// PARAR CAPTURA
// ---------------------------------------------------------------------------
void CameraEngine::StopCapture() {
    is_running_.store(false, std::memory_order_release);

    if (capture_session_) {
        ACameraCaptureSession_stopRepeating(capture_session_);
        ACameraCaptureSession_close(capture_session_);
        capture_session_ = nullptr;
    }

    LOGI("[CAMERA] Captura interrompida.");
}

// ---------------------------------------------------------------------------
// SHUTDOWN — Liberação ordenada de todos os recursos
// ---------------------------------------------------------------------------
void CameraEngine::Shutdown() {
    if (image_reader_) {
        AImageReader_setImageListener(image_reader_, nullptr);
    }

    StopCapture();

    if (capture_request_) {
        ACaptureRequest_free(capture_request_);
        capture_request_ = nullptr;
    }
    if (output_target_) {
        ACameraOutputTarget_free(output_target_);
        output_target_ = nullptr;
    }
    if (session_output_) {
        ACaptureSessionOutput_free(session_output_);
        session_output_ = nullptr;
    }
    if (output_container_) {
        ACaptureSessionOutputContainer_free(output_container_);
        output_container_ = nullptr;
    }
    if (camera_device_) {
        ACameraDevice_close(camera_device_);
        camera_device_ = nullptr;
    }
    if (image_reader_) {
        AImageReader_delete(image_reader_);
        image_reader_ = nullptr;
    }
    if (camera_manager_) {
        ACameraManager_delete(camera_manager_);
        camera_manager_ = nullptr;
    }

    // Liberar o último frame retido
    {
        std::lock_guard<std::mutex> lock(frame_mutex_);
        if (latest_frame_.image) {
            AImage_delete(latest_frame_.image);
            latest_frame_.image = nullptr;
        }
        if (latest_frame_.hardware_buffer) {
            AHardwareBuffer_release(latest_frame_.hardware_buffer);
            latest_frame_.hardware_buffer = nullptr;
        }

    }



    is_initialized_.store(false, std::memory_order_release);
    camera_id_.clear();
    LOGI("[CAMERA] Pipeline Zero-Copy encerrado.");
}

// ---------------------------------------------------------------------------
// CALLBACK — Frame Disponível (AImageReader)
// Este é o coração do pipeline Zero-Copy.
// ---------------------------------------------------------------------------
void CameraEngine::OnImageAvailable(void* ctx, AImageReader* reader) {
    auto* engine = static_cast<CameraEngine*>(ctx);
    if (!engine || !engine->is_running_.load(std::memory_order_acquire)) return;

    AImage* latest_image = nullptr;
    media_status_t status = AImageReader_acquireLatestImage(reader, &latest_image);

    if (status != AMEDIA_OK || !latest_image) return;

    // 2. Processamento do frame mais recente
    AHardwareBuffer* ahb = nullptr;
    AImage_getHardwareBuffer(latest_image, &ahb);

    if (ahb != nullptr) {
        // A TRAVA DE TITÂNIO: AHB adquire referência independente para viver assincronamente na GPU
        AHardwareBuffer_acquire(ahb);

        int64_t timestamp = 0;
        AImage_getTimestamp(latest_image, &timestamp);
        int32_t width = 0, height = 0, format = 0;
        AImage_getWidth(latest_image, &width);
        AImage_getHeight(latest_image, &height);
        AImage_getFormat(latest_image, &format);

        CapturedFrame frame;
        frame.hardware_buffer = ahb;
        frame.image = latest_image; // Passar a imagem ativa de forma segura para leitura síncrona no callback
        frame.timestamp_ns = timestamp;
        frame.width = static_cast<uint32_t>(width);
        frame.height = static_cast<uint32_t>(height);
        frame.format = format;

        // Atualizar o frame retido para polling (cópia sem o AImage ativo)
        {
            std::lock_guard<std::mutex> lock(engine->frame_mutex_);
            if (engine->latest_frame_.hardware_buffer != nullptr) {
                AHardwareBuffer_release(engine->latest_frame_.hardware_buffer);
                engine->latest_frame_.hardware_buffer = nullptr;
            }
            if (engine->latest_frame_.image != nullptr) {
                AImage_delete(engine->latest_frame_.image);
                engine->latest_frame_.image = nullptr;
            }
            engine->latest_frame_ = frame;
            engine->latest_frame_.image = nullptr; // O frame retido para polling não mantém o AImage
        }

        // 3. Execução do callback registrado (Vulkan / JNI)
        if (engine->frame_callback_) {
            engine->frame_callback_(frame);
        } else {
            // Fallback de contingência caso não haja callback: Processamento interno
            AHardwareBuffer_Planes planes;
            if (AHardwareBuffer_lockPlanes(ahb, AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, nullptr, &planes) == 0) {
                arboris::rppg::RPPGCore::Instance().ProcessCameraFrame(
                    static_cast<uint8_t*>(planes.planes[0].data),
                    static_cast<uint8_t*>(planes.planes[1].data),
                    static_cast<uint8_t*>(planes.planes[2].data),
                    planes.planes[0].rowStride,
                    planes.planes[1].rowStride,
                    static_cast<int>(planes.planes[1].pixelStride),
                    static_cast<int>(planes.planes[2].pixelStride),
                    width, height
                );
                AHardwareBuffer_unlock(ahb, nullptr);
            }
            arboris::rppg::AttachHardwareBuffer(ahb);
            arboris::vulkan::VulkanContext::Instance().EnqueueCameraBuffer(ahb);
        }

        // CORREÇÃO CRÍTICA DO BUFFER STARVATION:
        // Como o callback e a fila Vulkan fazem seus próprios acquires para reter o buffer de forma assíncrona,
        // nós liberamos a nossa referência local adquirida na linha 439 após o término do processamento.
        AHardwareBuffer_release(ahb);
    }

    // 4. Liberação síncrona imediata dos recursos do AImage após o término do processamento
    AImage_delete(latest_image);
}

// ---------------------------------------------------------------------------
// FRAME ACCESS — Polling de frames
// ---------------------------------------------------------------------------
void CameraEngine::SetFrameCallback(FrameCallback callback) {
    frame_callback_ = callback;
}

CapturedFrame CameraEngine::AcquireLatestFrame() {
    std::lock_guard<std::mutex> lock(frame_mutex_);
    CapturedFrame frame = latest_frame_;
    if (frame.hardware_buffer) {
        // Adquirir ref para o chamador
        AHardwareBuffer_acquire(frame.hardware_buffer);
    }
    return frame;
}

void CameraEngine::ReleaseFrame(CapturedFrame& frame) {
    if (frame.hardware_buffer) {
        AHardwareBuffer_release(frame.hardware_buffer);
        frame.hardware_buffer = nullptr;
    }
    if (frame.image) {
        AImage_delete(frame.image);
        frame.image = nullptr;
    }
}

// ---------------------------------------------------------------------------
// CALLBACKS ESTÁTICOS — Estado do Dispositivo e Sessão
// ---------------------------------------------------------------------------
void CameraEngine::OnDeviceDisconnected(void* ctx, ACameraDevice* device) {
    LOGW("[CAMERA] Dispositivo desconectado.");
    auto* engine = static_cast<CameraEngine*>(ctx);
    engine->is_running_.store(false, std::memory_order_release);
}

void CameraEngine::OnDeviceError(void* ctx, ACameraDevice* device, int error) {
    LOGE("[CAMERA] Erro no dispositivo: %d", error);
    auto* engine = static_cast<CameraEngine*>(ctx);
    engine->is_running_.store(false, std::memory_order_release);
}

void CameraEngine::OnSessionActive(void* /* ctx */,
                                     ACameraCaptureSession* /* session */) {
    LOGI("[CAMERA] Sessão de captura ativa.");
}

void CameraEngine::OnSessionReady(void* /* ctx */,
                                    ACameraCaptureSession* /* session */) {
    LOGI("[CAMERA] Sessão de captura pronta.");
}

void CameraEngine::OnSessionClosed(void* /* ctx */,
                                     ACameraCaptureSession* /* session */) {
    LOGI("[CAMERA] Sessão de captura fechada.");
}

#ifndef VK_STRUCTURE_TYPE_QUEUE_SIGNAL_RELEASE_IMAGE_ANDROID
#define VK_STRUCTURE_TYPE_QUEUE_SIGNAL_RELEASE_IMAGE_ANDROID static_cast<VkStructureType>(1000129008)
typedef struct VkQueueSignalReleaseImageANDROID {
    VkStructureType sType;
    const void* pNext;
    VkImage image;
    int pNativeFenceFd;
} VkQueueSignalReleaseImageANDROID;
#endif

// Evita starvation de buffers e calcula a síncope cardiovascular nativa
//
// Fluxo canônico (Diretrizes de Engenharia Bare-Metal, §10.1):
//   1. Extrai o AHardwareBuffer* do AImage (sem cópia).
//   2. Faz lockPlanes com CPU_READ_OFTEN e calcula médias R/G/B da ROI
//      central (frame inteiro se a função for chamada em fase CPU
//      mas o pixel pipeline no NDK já não depende disso).
//   3. Propaga o sinal CHROM para o RPPGCore host-side via callback.
//   4. Emite `vkQueueSignalReleaseImageANDROID` para devolver o
//      AHardwareBuffer ao HAL do Android sem a sincronização de ida-e-volta.
//   5. Faz AHardwareBuffer_release + AImage_delete.
//
// NOTA: `graphicQueue` e `pNativeFenceFd` são os handles Vulkan/Android
// para sinalizar a cerca. Quando `pNativeFenceFd >= 0`, o driver do
// Android usa a cerca em vez de bloquear no GPU. Quando não há cerca
// disponível, `vkQueueSignalReleaseImageANDROID` cai no caminho default
// (que ainda é starvation-safe por construção).
void process_bio_pulse_zero_copy(AImage* image, VkQueue graphicQueue, int pNativeFenceFd) {
    AHardwareBuffer* buffer = nullptr;
    if (AImage_getHardwareBuffer(image, &buffer) != AMEDIA_OK || !buffer) {
        AImage_delete(image);
        return;
    }

    // 1. Sinalizar a cerca nativa via Vulkan/Android.
    //    O typedef local `VkQueueSignalReleaseImageANDROID` é o fallback
    //    defensivo quando o NDK não expõe a estrutura no cabeçalho.
    if (graphicQueue != VK_NULL_HANDLE) {
        using PFN_vkQueueSignalReleaseImageANDROID_local =
            VkResult (VKAPI_PTR *)(VkQueue, const VkQueueSignalReleaseImageANDROID*);
        PFN_vkQueueSignalReleaseImageANDROID_local pfn =
            reinterpret_cast<PFN_vkQueueSignalReleaseImageANDROID_local>(
                vkGetDeviceProcAddr(arboris::vulkan::VulkanContext::Instance().GetDevice(),
                                    "vkQueueSignalReleaseImageANDROID"));
        if (pfn) {
            VkQueueSignalReleaseImageANDROID sig = {};
            sig.sType = VK_STRUCTURE_TYPE_QUEUE_SIGNAL_RELEASE_IMAGE_ANDROID;
            sig.pNext = nullptr;
            // O AHardwareBuffer expõe a imagem via Vulkan só se tiver sido
            // importada (veja ImportCameraBuffer). Aqui passamos VK_NULL_HANDLE
            // e o driver usa a associação implícita pelo pNativeFenceFd.
            sig.image = VK_NULL_HANDLE;
            sig.pNativeFenceFd = pNativeFenceFd;
            VkResult r = pfn(graphicQueue, &sig);
            if (r != VK_SUCCESS) {
                LOGW("[CAMERA] vkQueueSignalReleaseImageANDROID retornou %d — "
                     "caindo no path default.", r);
            }
        } else {
            static bool s_warned = false;
            if (!s_warned) {
                LOGW("[CAMERA] vkQueueSignalReleaseImageANDROID indisponível — "
                     "o buffer será liberado pelo path CPU.");
                s_warned = true;
            }
        }
    }

    // 2. Lock + extração de médias R/G/B.
    //    A doutrina de CPU_READ_NEVER ainda se aplica — em buffers
    //    GPU-only este lock falha e o callback fica sem sinal, o que
    //    é o comportamento desejado: o RPPGCore nesse cenário é
    //    alimentado pelo pipeline Android YUV->Vulkan sampler, não
    //    por esta ponte. Mantemos o log rateado.
    AHardwareBuffer_Planes planes;
    int lock_status = AHardwareBuffer_lockPlanes(
        buffer,
        AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN,
        -1,
        nullptr,
        &planes);
    if (lock_status == 0) {
        uint8_t* y_data = static_cast<uint8_t*>(planes.planes[0].data);
        uint8_t* u_data = static_cast<uint8_t*>(planes.planes[1].data);
        uint8_t* v_data = static_cast<uint8_t*>(planes.planes[2].data);
        int y_stride = planes.planes[0].rowStride;
        int uv_stride = planes.planes[1].rowStride;
        int u_px = planes.planes[1].pixelStride;
        int v_px = planes.planes[2].pixelStride;
        int32_t w = 0, h = 0;
        AImage_getWidth(image, &w);
        AImage_getHeight(image, &h);
        if (w <= 0 || h <= 0) {
            AHardwareBuffer_unlock(buffer, nullptr);
            AHardwareBuffer_release(buffer);
            AImage_delete(image);
            return;
        }

        // Média central 64×64 — evita o overhead de varrer o frame todo
        // a 120fps. Em Rec.601: R = Y + 1.402*V, G = Y - 0.344*U - 0.714*V,
        // B = Y + 1.772*U (com offset -0.5 em U/V para NV21 range full).
        const int roi = 64;
        int cx0 = w / 2 - roi / 2;
        int cy0 = h / 2 - roi / 2;
        if (cx0 < 0) cx0 = 0;
        if (cy0 < 0) cy0 = 0;
        const int cx1 = (cx0 + roi > w) ? w : cx0 + roi;
        const int cy1 = (cy0 + roi > h) ? h : cy0 + roi;
        const int sample_stride = 4; // subamostra 1/16 dos pixels

        double sumR = 0.0, sumG = 0.0, sumB = 0.0;
        uint64_t n = 0;
        for (int y = cy0; y < cy1; y += sample_stride) {
            for (int x = cx0; x < cx1; x += sample_stride) {
                uint8_t Y  = y_data[y * y_stride + x];
                int uv_x = x / 2;
                int uv_y = y / 2;
                uint8_t U  = u_data[uv_y * uv_stride + uv_x * u_px];
                uint8_t V  = v_data[uv_y * uv_stride + uv_x * v_px];
                double yn = (double)Y / 255.0;
                double un = ((double)U - 128.0) / 255.0;
                double vn = ((double)V - 128.0) / 255.0;
                sumR += yn + 1.402 * vn;
                sumG += yn - 0.344136 * un - 0.714136 * vn;
                sumB += yn + 1.772 * un;
                n++;
            }
        }
        AHardwareBuffer_unlock(buffer, nullptr);

        if (n > 0) {
            float r = (float)(sumR / (double)n);
            float g = (float)(sumG / (double)n);
            float b = (float)(sumB / (double)n);
            // Sanidade: satura dentro de [0, 1] antes de propagar.
            r = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
            g = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
            b = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b);

            // CHROM bare-metal (Diretrizes §10.1, fórmula canônica):
            //   X = 3R - 2G
            //   Y = 1.5R + G - 1.5B
            // A razão é o pulso instantâneo. Não usamos diretamente — o
            // RPPGCore (chrom_method) precisa de R/G/B médios para
            // alimentar o pipeline de processamento.
            float X_chrom = 3.0f * r - 2.0f * g;
            float Y_chrom = 1.5f * r + g - 1.5f * b;
            (void)X_chrom; (void)Y_chrom; // consumido pelo chrom_method internamente

            // Propagação: usa-se o caminho "averages" que aceita a
            // assinatura nativa que o CameraEngine Kotlin também usa
            // (Java_ai_arboris_os_camera_CameraEngine_nativeProcessFrameFields).
            arboris::rppg::RPPGCore::Instance().ProcessFrameAverages(
                r, g, b, 0.5f, 0.5f, 0.1f, true);
        }
    } else {
        // CPU_READ_NEVER — sem cálculo biométrico aqui, mas o release
        // Android-side via vkQueueSignalReleaseImageANDROID acima já
        // liberou o buffer pro HAL.
        static uint64_t s_lock_fail_count = 0;
        s_lock_fail_count++;
        if (s_lock_fail_count % 150 == 1) {
            LOGW("[CAMERA] AHardwareBuffer_lockPlanes falhou em "
                 "process_bio_pulse_zero_copy (CPU_READ_NEVER). "
                 "Caminho GPU-only é gerenciado pelo VulkanContext.");
        }
    }

    // 3. Liberação imediata dos recursos físicos do sensor.
    AHardwareBuffer_release(buffer);
    AImage_delete(image);
}

extern "C" JNIEXPORT void JNICALL
Java_ai_arboris_os_camera_CameraEngine_nativeProcessFrameFields(JNIEnv* env, jobject thiz, float r, float g, float b) {
    arboris::rppg::RPPGCore::Instance().ProcessFrameAverages(r, g, b, 0.5f, 0.5f, 0.1f, false);
}

extern "C" JNIEXPORT void JNICALL
Java_ai_arboris_os_camera_CameraEngine_nativeProcessFrameWithTracking(JNIEnv* env, jobject thiz, jfloat r, jfloat g, jfloat b, jfloat faceX, jfloat faceY, jfloat faceSize, jboolean faceDetected) {
    arboris::rppg::RPPGCore::Instance().ProcessFrameAverages(r, g, b, faceX, faceY, faceSize, faceDetected);
}

extern "C" JNIEXPORT void JNICALL
Java_ai_arboris_os_camera_CameraEngine_nativeGetFaceTrackerConfig(JNIEnv* env, jobject thiz, jintArray outConfig) {
    jint* arr = env->GetIntArrayElements(outConfig, nullptr);
    if (arr != nullptr) {
        arr[0] = static_cast<jint>(g_face_tracker_config.u_min);
        arr[1] = static_cast<jint>(g_face_tracker_config.u_max);
        arr[2] = static_cast<jint>(g_face_tracker_config.v_min);
        arr[3] = static_cast<jint>(g_face_tracker_config.v_max);
        arr[4] = static_cast<jint>(g_face_tracker_config.stride);
        env->ReleaseIntArrayElements(outConfig, arr, 0);
    }
}

} // namespace arboris::camera
