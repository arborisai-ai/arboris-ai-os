#include "cosmos_neural_engine.h"
#include "npu_neural_engine.h"
#include <android/log.h>

#define LOG_TAG "CosmosNeuralEngine"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace arboris::neural {

CosmosNeuralEngine::CosmosNeuralEngine() : m_running(false), m_port(0) {
    LOGI("[COSMOS] CosmosNeuralEngine instanciada. Inicializando NPU física...");
    NpuNeuralEngine::Instance().Initialize("assets/models/cosmos_reason_transfer.tflite");
}

CosmosNeuralEngine::~CosmosNeuralEngine() {
    Stop();
}

void CosmosNeuralEngine::RegisterPort(Dart_Port port) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_port = port;
    NpuNeuralEngine::Instance().SetDartPort(port);
}

void CosmosNeuralEngine::Start() {
    if (m_running.load()) {
        LOGW("[COSMOS] CosmosNeuralEngine já está rodando.");
        return;
    }
    m_running.store(true);
    NpuNeuralEngine::Instance().Start();
    LOGI("[COSMOS] Engine NPU real iniciada via CosmosNeuralEngine.");
}

void CosmosNeuralEngine::Stop() {
    if (!m_running.load()) return;
    m_running.store(false);
    NpuNeuralEngine::Instance().Stop();
    LOGI("[COSMOS] Engine NPU real interrompida.");
}

void CosmosNeuralEngine::ProcessFrame(AHardwareBuffer* buffer) {
    if (m_running.load() && buffer) {
        NpuNeuralEngine::Instance().IngestCameraFrame(buffer);
    }
}

// Stubs mantidos apenas para compatibilidade caso declarados em outras partes internas
void CosmosNeuralEngine::WorkerLoop() {}
void CosmosNeuralEngine::DispatchUpdate(const std::string&, const std::vector<float>&) {}

} // namespace arboris::neural
