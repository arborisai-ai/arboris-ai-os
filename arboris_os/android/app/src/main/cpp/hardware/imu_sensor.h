#pragma once

#include <array>
#include <mutex>
#include <atomic>
#include <thread>
#include <cmath>
#include "../arboris_core.h"
#include <android/sensor.h>
#include <android/looper.h>
#include "imu_kalman_madgwick.h"

namespace arboris { namespace hardware {

// Identificador para o looper de sensores
constexpr int LOOPER_ID_SENSORS = 100;

// Struct de estado da Bússola espelhada no Dart FFI (Zero-Copy)
struct alignas(4) CompassState {
    float qx, qy, qz, qw;  // Quatérnio 3D estabilizado via Slerp + LTI
    float heading;         // Heading (rumo) em radianos filtrado pelo Kalman
    float pitch;           // Inclinação Pitch em radianos
    float roll;            // Inclinação Roll em radianos
    uint32_t timestamp;    // Timestamp do evento
};

// Filtro de Kalman 1D de alto desempenho para estabilização de rumo circular
class KalmanFilter1D {
public:
    void Initialize(float initial_value, float process_noise_q, float measurement_noise_r) {
        x_ = initial_value;
        p_ = 1.0f;
        q_ = process_noise_q;
        r_ = measurement_noise_r;
        initialized_ = true;
    }

    float Update(float measurement) {
        if (!initialized_) {
            x_ = measurement;
            p_ = 1.0f;
            initialized_ = true;
            return x_;
        }

        // Predição do estado
        p_ = p_ + q_;

        // Ganho de Kalman
        float gain = p_ / (p_ + r_);

        // Diferença circular de ângulos para evitar wrap-around em [-pi, pi]
        float diff = measurement - x_;
        while (diff < -M_PI) diff += 2.0f * M_PI;
        while (diff > M_PI) diff -= 2.0f * M_PI;

        // Atualização do estado e covariância
        x_ = x_ + gain * diff;
        p_ = (1.0f - gain) * p_;

        // Normalização
        while (x_ < -M_PI) x_ += 2.0f * M_PI;
        while (x_ > M_PI) x_ -= 2.0f * M_PI;

        return x_;
    }

private:
    float x_ = 0.0f;
    float p_ = 0.0f;
    float q_ = 0.0f;
    float r_ = 0.0f;
    bool initialized_ = false;
};

class ImuSensor {
public:
    static ImuSensor& Instance();

    bool Initialize();
    void Shutdown();
    
    // Retorna o ponteiro para o estado atualizado (Zero-Copy)
    const CompassState* GetLatestCompassState() const;

private:
    ImuSensor() = default;
    ~ImuSensor();
    ImuSensor(const ImuSensor&) = delete;
    ImuSensor& operator=(const ImuSensor&) = delete;

    void SensorLoop();
    void ProcessSensorEvents();
    void ProcessSensorFusion();

    static int SensorCallback(int fd, int events, void* data);

    // Sensores NDK
    ASensorManager* sensor_manager_ = nullptr;
    const ASensor* accel_sensor_ = nullptr;
    const ASensor* mag_sensor_ = nullptr;
    const ASensor* gyro_sensor_ = nullptr;
    ASensorEventQueue* event_queue_ = nullptr;
    
    std::atomic<bool> is_running_{false};
    std::thread sensor_thread_;

    // Telemetria bruta e limites para auto-calibração (Hard-Iron)
    float accel_data_[3] = {0.0f, 0.0f, 9.8f};
    float mag_data_[3] = {0.0f, 0.0f, 0.0f};
    float gyro_data_[3] = {0.0f, 0.0f, 0.0f};
    float mag_min_[3] = {99999.0f, 99999.0f, 99999.0f};
    float mag_max_[3] = {-99999.0f, -99999.0f, -99999.0f};
    bool has_accel_ = false;
    bool has_mag_ = false;
    bool has_gyro_ = false;

    // Filtro de Kalman para estabilizar Yaw/Heading
    KalmanFilter1D heading_filter_;
    
    // Filtro Madgwick para estabilizar Pitch/Roll (6DOF)
    MadgwickImuFilter madgwick_filter_;
    
    // Estado final da bússola tridimensional
    mutable std::mutex state_mutex_;
    CompassState compass_state_{0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0};
};

}}
