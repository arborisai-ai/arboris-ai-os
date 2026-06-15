#include "hardware_triggers.h"
#include "../arboris_core.h"
#include "../vulkan/vulkan_context.h"
#include <android/sensor.h>
#include <android/looper.h>
#include <android/log.h>
#include <cmath>
#include <chrono>

extern "C" { 
    __attribute__((weak)) void ArborisHaptic_vibrate(float f, float a, uint32_t d) { 
        LOGI("[HW-STUB] ArborisHaptic_vibrate: freq=%.2f, amp=%.2f, dur=%u", f, a, d); 
    } 
}

namespace arboris::hardware {

HardwareTriggers& HardwareTriggers::Instance() { 
    static HardwareTriggers inst; 
    return inst; 
}

bool HardwareTriggers::Initialize() {
    if (initialized_.load()) return true;
    auto* mgr = ASensorManager_getInstanceForPackage("ai.arboris.os");
    if (!mgr) { LOGE("[HW] Falha ao obter ASensorManager."); return false; }
    sensor_manager_ = mgr;
    auto* accel = ASensorManager_getDefaultSensor(mgr, ASENSOR_TYPE_ACCELEROMETER);
    if (accel) accel_sensor_ = const_cast<ASensor*>(accel); else LOGW("[HW] Acelerômetro não disponível.");
    auto* gyro = ASensorManager_getDefaultSensor(mgr, ASENSOR_TYPE_GYROSCOPE);
    if (gyro) gyro_sensor_ = const_cast<ASensor*>(gyro); else LOGW("[HW] Giroscópio não disponível.");
    
    ALooper* looper = ALooper_forThread(); 
    if (!looper) looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    
    sensor_looper_id_ = 42;
    auto* queue = ASensorManager_createEventQueue(mgr, looper, sensor_looper_id_, nullptr, nullptr);
    if (!queue) { LOGE("[HW] Falha ao criar sensor event queue."); return false; }
    sensor_queue_ = queue;
    
    if (accel_sensor_) { 
        ASensorEventQueue_enableSensor(queue, static_cast<ASensor*>(accel_sensor_)); 
        ASensorEventQueue_setEventRate(queue, static_cast<ASensor*>(accel_sensor_), 10000); 
    }
    if (gyro_sensor_) { 
        ASensorEventQueue_enableSensor(queue, static_cast<ASensor*>(gyro_sensor_)); 
        ASensorEventQueue_setEventRate(queue, static_cast<ASensor*>(gyro_sensor_), 10000); 
    }
    
    initialized_.store(true); 
    LOGI("[HW] ••• HARDWARE TRIGGERS ATIVOS •••"); 
    return true;
}

void HardwareTriggers::Shutdown() {
    if (!initialized_.load()) return;
    auto* q = static_cast<ASensorEventQueue*>(sensor_queue_);
    auto* m = static_cast<ASensorManager*>(sensor_manager_);
    if (q) {
        if (accel_sensor_) ASensorEventQueue_disableSensor(q, static_cast<ASensor*>(accel_sensor_));
        if (gyro_sensor_) ASensorEventQueue_disableSensor(q, static_cast<ASensor*>(gyro_sensor_));
        ASensorManager_destroyEventQueue(m, q);
    }
    sensor_queue_ = nullptr; 
    accel_sensor_ = nullptr; 
    gyro_sensor_ = nullptr; 
    sensor_manager_ = nullptr; 
    initialized_.store(false); 
    LOGI("[HW] Hardware Triggers encerrados.");
}

void HardwareTriggers::ProcessSensorEvents() {
    if (!initialized_.load() || !sensor_queue_) return;
    auto* q = static_cast<ASensorEventQueue*>(sensor_queue_);
    ASensorEvent ev;
    while (ASensorEventQueue_getEvents(q, &ev, 1) > 0) {
        if (ev.type == ASENSOR_TYPE_ACCELEROMETER) {
            sensor_state_.accel[0] = ev.acceleration.x; 
            sensor_state_.accel[1] = ev.acceleration.y; 
            sensor_state_.accel[2] = ev.acceleration.z;
            sensor_state_.last_event_ns = ev.timestamp;
            float mag = std::sqrt(ev.acceleration.x*ev.acceleration.x + ev.acceleration.y*ev.acceleration.y + ev.acceleration.z*ev.acceleration.z);
            float excess = std::abs(mag - 9.81f); 
            float g_force = excess / 9.81f; 
            DetectShake(g_force, ev.timestamp);
        } else if (ev.type == ASENSOR_TYPE_GYROSCOPE) {
            sensor_state_.gyro[0] = ev.gyro.x; 
            sensor_state_.gyro[1] = ev.gyro.y; 
            sensor_state_.gyro[2] = ev.gyro.z;
        }
    }
}

void HardwareTriggers::DetectShake(float magnitude, int64_t timestamp) {
    if (magnitude < shake_pattern_.threshold_g) return;
    auto& sd = shake_detector_;
    sd.peak_values[sd.peak_index % 16] = magnitude; 
    sd.peak_times[sd.peak_index % 16] = timestamp; 
    sd.peak_index++;
    
    int64_t win = static_cast<int64_t>(shake_pattern_.window_ms) * 1000000LL;
    uint32_t count = 0;
    for (uint32_t i = 0; i < 16; i++) { 
        if (timestamp - sd.peak_times[i] < win && sd.peak_values[i] >= shake_pattern_.threshold_g) {
            count++;
        }
    }
    
    if (count >= shake_pattern_.min_shakes) {
        LOGI("[HW] ••• SHAKE DETECTADO (%u oscilações) •••", count);
        sd.peak_index = 0;
        for (int i = 0; i < 16; i++) { 
            sd.peak_values[i] = 0; 
            sd.peak_times[i] = 0; 
        }
        TriggerSwapchainRecovery(); 
        if (shake_callback_) shake_callback_();
    }
}

void HardwareTriggers::TriggerSwapchainRecovery() {
    LOGI("[HW] Executando contingência inercial...");
    auto& vk = vulkan::VulkanContext::Instance();
    if (vk.IsInitialized()) {
        if (vk.RecreateSwapchain()) { 
            LOGI("[HW] Pipeline recuperado."); 
            FireDiracPulse({230.0f, 0.5f, 30}); 
        } else { 
            LOGW("[HW] Falha na recuperação do Swapchain."); 
        }
    }
}

void HardwareTriggers::SetShakeCallback(ShakeCallback cb) { shake_callback_ = cb; }
void HardwareTriggers::SetShakePattern(const ShakePattern& p) { shake_pattern_ = p; }

void HardwareTriggers::FireDiracPulse(const HapticConfig& c) {
    LOGI("[HW] Dirac Pulse: %.0fHz amp=%.2f", c.frequency_hz, c.amplitude);
    ArborisHaptic_vibrate(c.frequency_hz, c.amplitude, c.duration_ms);
}

void HardwareTriggers::FireLivenessPulse(float c) {
    if (c < 0.7f) return;
    HapticConfig cfg = {230.0f, c * 0.8f, static_cast<uint32_t>(50 * c)};
    FireDiracPulse(cfg);
}

} // namespace arboris::hardware
