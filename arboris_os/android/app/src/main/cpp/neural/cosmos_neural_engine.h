#pragma once
#include <thread>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include <android/hardware_buffer.h>
#include "../dart_api_dl.h"

namespace arboris::neural {

class CosmosNeuralEngine {
public:
    static CosmosNeuralEngine& Instance() {
        static CosmosNeuralEngine instance;
        return instance;
    }

    void RegisterPort(Dart_Port port);
    void Start();
    void Stop();
    void ProcessFrame(AHardwareBuffer* buffer);
    bool IsRunning() const { return m_running.load(); }

private:
    CosmosNeuralEngine();
    ~CosmosNeuralEngine();

    void WorkerLoop();
    void DispatchUpdate(const std::string& reasoning, const std::vector<float>& coordinates);

    std::thread m_thread;
    std::atomic<bool> m_running;
    std::mutex m_mutex;
    Dart_Port m_port;
};

} // namespace arboris::neural
