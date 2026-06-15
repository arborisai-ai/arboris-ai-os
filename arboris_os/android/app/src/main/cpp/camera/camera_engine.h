// =============================================================================
// ARBORIS AI OS — Camera Engine (Camera2 NDK)
// Pipeline Zero-Copy: Camera2 → AHardwareBuffer → VkImage
// Isolamento Cromático: Canal G extraído na HAL para otimização rPPG.
// =============================================================================
#pragma once

#include <cstdint>
#include <atomic>
#include <functional>
#include <mutex>
#include <queue>
#include <condition_variable>

#include <camera/NdkCameraManager.h>
#include <camera/NdkCameraDevice.h>
#include <camera/NdkCameraCaptureSession.h>
#include <camera/NdkCaptureRequest.h>
#include <media/NdkImageReader.h>
#include <android/hardware_buffer.h>

namespace arboris::camera {

// ---------------------------------------------------------------------------
// Configuração do Sensor
// ---------------------------------------------------------------------------
struct CameraConfig {
    uint32_t width       = 640;
    uint32_t height      = 480;
    int32_t  max_images  = 3;       // Ring buffer de AHardwareBuffers (Triplo Buffering)
    bool     front_facing = true;   // Câmera frontal para biometria
    uint32_t target_fps  = 30;      // 30fps para rPPG (suficiente para CHROM)
};

// Frame capturado — ponteiro para o AHardwareBuffer (Zero-Copy)
struct CapturedFrame {
    AHardwareBuffer* hardware_buffer = nullptr;
    AImage* image = nullptr;
    int64_t timestamp_ns = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    int32_t format = 0;
};

// Callback para notificação de frame pronto
using FrameCallback = std::function<void(const CapturedFrame& frame)>;

// ---------------------------------------------------------------------------
// Motor de Câmera Soberano
// ---------------------------------------------------------------------------
class CameraEngine {
public:
    static CameraEngine& Instance();

    // Ciclo de vida
    bool Initialize(const CameraConfig& config);
    void Shutdown();
    bool IsRunning() const { return is_running_.load(std::memory_order_acquire); }

    // Registro de callback para recepção de frames
    void SetFrameCallback(FrameCallback callback);

    // Controle de captura
    bool StartCapture();
    void StopCapture();

    // Acesso ao último frame (para polling — alternativa ao callback)
    CapturedFrame AcquireLatestFrame();
    void ReleaseFrame(CapturedFrame& frame);

private:
    CameraEngine() = default;
    ~CameraEngine() = default;
    CameraEngine(const CameraEngine&) = delete;
    CameraEngine& operator=(const CameraEngine&) = delete;

    // Camera2 NDK handles
    ACameraManager*              camera_manager_  = nullptr;
    ACameraDevice*               camera_device_   = nullptr;
    ACaptureSessionOutput*       session_output_  = nullptr;
    ACaptureSessionOutputContainer* output_container_ = nullptr;
    ACameraCaptureSession*       capture_session_ = nullptr;
    ACaptureRequest*             capture_request_ = nullptr;
    ACameraOutputTarget*         output_target_   = nullptr;

    // Image Reader para ingestão de frames
    AImageReader*                image_reader_    = nullptr;

    // Estado
    std::atomic<bool> is_running_{false};
    std::atomic<bool> is_initialized_{false};
    uint64_t frame_count_{0};
    CameraConfig config_;
    std::string camera_id_;

    // Callback e frame mais recente
    FrameCallback frame_callback_;
    std::mutex frame_mutex_;
    CapturedFrame latest_frame_;
    std::condition_variable image_cond_var_;

    // Métodos internos
    bool FindCamera();
    bool OpenCamera();
    bool CreateImageReader();
    bool CreateCaptureSession();

    // Callbacks estáticos do Camera2 NDK
    static void OnDeviceDisconnected(void* ctx, ACameraDevice* device);
    static void OnDeviceError(void* ctx, ACameraDevice* device, int error);
    static void OnSessionActive(void* ctx, ACameraCaptureSession* session);
    static void OnSessionReady(void* ctx, ACameraCaptureSession* session);
    static void OnSessionClosed(void* ctx, ACameraCaptureSession* session);
    static void OnImageAvailable(void* ctx, AImageReader* reader);
};

} // namespace arboris::camera
