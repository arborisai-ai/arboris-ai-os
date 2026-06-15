#pragma once

#include <thread>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include <android/hardware_buffer.h>
#include "../dart_api_dl.h"

namespace arboris::neural {

// Estrutura de coordenadas volumétricas [x, y, z, w, h, d] injetada no Éter Vivo
struct InpaintedBoundingBox {
    float x, y, z;
    float width, height, depth;
};

class NpuNeuralEngine {
public:
    static NpuNeuralEngine& Instance() {
        static NpuNeuralEngine instance;
        return instance;
    }

    void Initialize(const std::string& model_path);
    void SetDartPort(Dart_Port port);
    void IngestCameraFrame(AHardwareBuffer* buffer);
    void Start();
    void Stop();
    bool IsRunning() const { return m_running.load(); }

private:
    NpuNeuralEngine();
    ~NpuNeuralEngine();
    NpuNeuralEngine(const NpuNeuralEngine&) = delete;
    NpuNeuralEngine& operator=(const NpuNeuralEngine&) = delete;

    void NeuralInferenceLoop();
    void DispatchUpdate(const std::string& reasoning, const InpaintedBoundingBox& bbox);

    // Threads e locks
    std::thread m_thread;
    std::atomic<bool> m_running;
    std::mutex m_mutex;
    Dart_Port m_port;

    // Estado da NPU física
    bool m_use_neon_fallback;
    void* m_tflite_handle;
    void* m_nnapi_handle;

    // Ring-buffer circular para frames de câmera em zero-copy
    AHardwareBuffer* m_pending_buffer;
    std::mutex m_frame_mutex;

    // Buffer de luma processado
    std::vector<uint8_t> m_luma_buffer;
    uint32_t m_luma_width;
    uint32_t m_luma_height;
};

} // namespace arboris::neural
