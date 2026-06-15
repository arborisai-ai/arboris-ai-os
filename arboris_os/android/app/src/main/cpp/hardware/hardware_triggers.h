// =============================================================================
// ARBORIS AI OS — Hardware Triggers
// Contingência Inercial (ASensorManager) + Haptologia (Sound2Hap / Dirac)
// =============================================================================
#pragma once

#include <cstdint>
#include <atomic>
#include <functional>

namespace arboris::hardware {

// Padrão de agitação para contingência inercial
struct ShakePattern {
    float threshold_g = 3.0f;       // Aceleração mínima (em g) para detectar shake
    uint32_t min_shakes = 3;        // Número mínimo de oscilações
    uint32_t window_ms = 1500;      // Janela temporal para detecção
};

// Configuração do gatilho háptico
struct HapticConfig {
    float frequency_hz = 230.0f;    // Frequência do atuador linear
    float amplitude = 0.8f;         // Amplitude [0, 1]
    uint32_t duration_ms = 50;      // Duração do pulso (Dirac → curto)
};

// Callbacks
using ShakeCallback = std::function<void()>;

// ---------------------------------------------------------------------------
// Motor de Hardware — Sensores + Haptics
// ---------------------------------------------------------------------------
class HardwareTriggers {
public:
    static HardwareTriggers& Instance();

    // Ciclo de vida
    bool Initialize();
    void Shutdown();

    // Contingência inercial: detectar shake para pipeline recovery
    void SetShakeCallback(ShakeCallback callback);
    void SetShakePattern(const ShakePattern& pattern);

    // Haptologia: enviar pulso de Dirac no atuador
    void FireDiracPulse(const HapticConfig& config = {});
    void FireLivenessPulse(float confidence);

    // Polling (chamado do tick loop)
    void ProcessSensorEvents();

private:
    HardwareTriggers() = default;
    ~HardwareTriggers() = default;

    // Estado dos sensores
    struct SensorState {
        float accel[3] = {0.0f, 0.0f, 0.0f};
        float gyro[3] = {0.0f, 0.0f, 0.0f};
        int64_t last_event_ns = 0;
    } sensor_state_;

    // Estado do shake detector
    struct ShakeDetector {
        float peak_values[16] = {0.0f};
        int64_t peak_times[16] = {0};
        uint32_t peak_index = 0;
    } shake_detector_;

    ShakePattern shake_pattern_;
    ShakeCallback shake_callback_;

    // ASensorManager handles (opaque pointers)
    void* sensor_manager_ = nullptr;
    void* accel_sensor_ = nullptr;
    void* gyro_sensor_ = nullptr;
    void* sensor_queue_ = nullptr;
    int sensor_looper_id_ = 0;

    std::atomic<bool> initialized_{false};

    // Métodos internos
    void DetectShake(float magnitude, int64_t timestamp);
    void TriggerSwapchainRecovery();
};

} // namespace arboris::hardware
