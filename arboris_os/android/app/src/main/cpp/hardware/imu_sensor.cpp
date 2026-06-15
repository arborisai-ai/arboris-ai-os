#include "hardware/imu_sensor.h"
#include <chrono>
#include <cmath>

namespace arboris { namespace hardware {

ImuSensor& ImuSensor::Instance() {
    static ImuSensor instance;
    return instance;
}

ImuSensor::~ImuSensor() {
    Shutdown();
}

bool ImuSensor::Initialize() {
    LOGI("[IMU] Inicializando Sovereign Sensor Feed...");

    sensor_manager_ = ASensorManager_getInstanceForPackage("ai.arboris.os");
    if (!sensor_manager_) {
        LOGE("[IMU-CRITICAL] Falha ao obter ASensorManager via ASensorManager_getInstanceForPackage!");
        return false;
    }

    accel_sensor_ = ASensorManager_getDefaultSensor(sensor_manager_, ASENSOR_TYPE_ACCELEROMETER);
    mag_sensor_ = ASensorManager_getDefaultSensor(sensor_manager_, ASENSOR_TYPE_MAGNETIC_FIELD);
    gyro_sensor_ = ASensorManager_getDefaultSensor(sensor_manager_, ASENSOR_TYPE_GYROSCOPE);

    if (!accel_sensor_) {
        LOGW("[IMU] Acelerometro nao detectado no hardware.");
    }
    if (!mag_sensor_) {
        LOGW("[IMU] Magnetometro nao detectado no hardware.");
    }
    if (!gyro_sensor_) {
        LOGW("[IMU] Giroscópio nao detectado no hardware.");
    }

    // Inicializa Filtro de Kalman 1D para Heading
    // Q (Process Noise) = 0.0001f para filtrar variabilidade do magnetometro
    // R (Measurement Noise) = 0.03f para amortecer interferencia magnetica de alta frequencia
    heading_filter_.Initialize(0.0f, 0.0001f, 0.03f);

    if (accel_sensor_ || mag_sensor_ || gyro_sensor_) {
        is_running_ = true;
        sensor_thread_ = std::thread(&ImuSensor::SensorLoop, this);
        LOGI("[IMU] Thread Sovereign Sensor Feed iniciada com sucesso.");
        return true;
    }

    LOGE("[IMU-FATAL] Nenhum sensor de telemetria disponivel!");
    return false;
}

void ImuSensor::Shutdown() {
    if (is_running_.exchange(false)) {
        LOGI("[IMU] Desligando thread de telemetria nativa...");
        if (sensor_thread_.joinable()) {
            sensor_thread_.join();
        }
        LOGI("[IMU] Thread de telemetria desativada.");
    }
}

const CompassState* ImuSensor::GetLatestCompassState() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return &compass_state_;
}

int ImuSensor::SensorCallback(int fd, int events, void* data) {
    if (data != nullptr) {
        auto* sensor = static_cast<ImuSensor*>(data);
        sensor->ProcessSensorEvents();
    }
    return 1;
}

void ImuSensor::ProcessSensorEvents() {
    if (event_queue_ == nullptr) return;
    ASensorEvent event;
    while (ASensorEventQueue_getEvents(event_queue_, &event, 1) > 0) {
        if (event.type == ASENSOR_TYPE_ACCELEROMETER) {
            accel_data_[0] = event.acceleration.x;
            accel_data_[1] = event.acceleration.y;
            accel_data_[2] = event.acceleration.z;
            has_accel_ = true;
        } else if (event.type == ASENSOR_TYPE_MAGNETIC_FIELD) {
            mag_data_[0] = event.magnetic.x;
            mag_data_[1] = event.magnetic.y;
            mag_data_[2] = event.magnetic.z;
            has_mag_ = true;
        } else if (event.type == ASENSOR_TYPE_GYROSCOPE) {
            gyro_data_[0] = event.vector.x;
            gyro_data_[1] = event.vector.y;
            gyro_data_[2] = event.vector.z;
            has_gyro_ = true;
        }

        if (has_accel_ && has_mag_ && has_gyro_) {
            ProcessSensorFusion();
        }
    }
}

void ImuSensor::SensorLoop() {
    ALooper* looper = ALooper_prepare(0);
    if (!looper) {
        LOGE("[IMU-CRITICAL] Falha ao instanciar ALooper na thread de telemetria!");
        return;
    }

    event_queue_ = ASensorManager_createEventQueue(sensor_manager_, looper, LOOPER_ID_SENSORS, SensorCallback, this);
    if (!event_queue_) {
        LOGE("[IMU-CRITICAL] Falha ao criar ASensorEventQueue!");
        return;
    }

    // Registrar e configurar amostragem a 120Hz (8333 microsegundos)
    if (accel_sensor_) {
        ASensorEventQueue_enableSensor(event_queue_, accel_sensor_);
        ASensorEventQueue_setEventRate(event_queue_, accel_sensor_, 8333);
        LOGI("[IMU] Acelerometro NDK ativo a 120Hz.");
    }
    if (mag_sensor_) {
        ASensorEventQueue_enableSensor(event_queue_, mag_sensor_);
        ASensorEventQueue_setEventRate(event_queue_, mag_sensor_, 8333);
        LOGI("[IMU] Magnetometro NDK ativo a 120Hz.");
    }
    if (gyro_sensor_) {
        ASensorEventQueue_enableSensor(event_queue_, gyro_sensor_);
        ASensorEventQueue_setEventRate(event_queue_, gyro_sensor_, 8333);
        LOGI("[IMU] Giroscopio NDK ativo a 120Hz.");
    }

    constexpr int timeout_ms = 8; // Ciclo agressivo de polling para baixa latência
    while (is_running_.load(std::memory_order_relaxed)) {
        ALooper_pollOnce(timeout_ms, nullptr, nullptr, nullptr);
    }

    // Desabilitar e destruir fila de sensores de forma limpa
    if (accel_sensor_) {
        ASensorEventQueue_disableSensor(event_queue_, accel_sensor_);
    }
    if (mag_sensor_) {
        ASensorEventQueue_disableSensor(event_queue_, mag_sensor_);
    }
    if (gyro_sensor_) {
        ASensorEventQueue_disableSensor(event_queue_, gyro_sensor_);
    }
    ASensorManager_destroyEventQueue(sensor_manager_, event_queue_);
    event_queue_ = nullptr;
}

void ImuSensor::ProcessSensorFusion() {
    // 1. Atualizar limites de auto-calibração do magnetômetro (Hard-Iron spherical normalization)
    for (int i = 0; i < 3; ++i) {
        if (mag_data_[i] < mag_min_[i]) mag_min_[i] = mag_data_[i];
        if (mag_data_[i] > mag_max_[i]) mag_max_[i] = mag_data_[i];
    }

    // Calcular compensação de offset dinâmica
    float mx_offset = (mag_max_[0] + mag_min_[0]) * 0.5f;
    float my_offset = (mag_max_[1] + mag_min_[1]) * 0.5f;
    float mz_offset = (mag_max_[2] + mag_min_[2]) * 0.5f;

    // Coletar leituras instantâneas e compensar Hard-Iron Bias
    float ax = accel_data_[0];
    float ay = accel_data_[1];
    float az = accel_data_[2];

    float mx = mag_data_[0] - mx_offset;
    float my = mag_data_[1] - my_offset;
    float mz = mag_data_[2] - mz_offset;

    // 2. Atualizar Madgwick Filter (6DOF) a 120Hz
    madgwick_filter_.update(gyro_data_[0], gyro_data_[1], gyro_data_[2], ax, ay, az);
    Quaternion madg_q = madgwick_filter_.getOrientation();

    // 3. Extrair Pitch e Roll ultra-estáveis a partir do Quatérnio Unitário do Madgwick
    // roll (x-axis rotation)
    float sinr_cosp = 2.0f * (madg_q.w * madg_q.x + madg_q.y * madg_q.z);
    float cosr_cosp = 1.0f - 2.0f * (madg_q.x * madg_q.x + madg_q.y * madg_q.y);
    float roll = std::atan2(sinr_cosp, cosr_cosp);

    // pitch (y-axis rotation)
    float sinp = 2.0f * (madg_q.w * madg_q.y - madg_q.z * madg_q.x);
    float pitch = 0.0f;
    if (std::abs(sinp) >= 1.0f) {
        pitch = std::copysign(M_PI / 2.0f, sinp); // clamp to 90 degrees
    } else {
        pitch = std::asin(sinp);
    }

    // 4. Projeção horizontal do magnetômetro (Tilt Compensation com Pitch/Roll de atitude)
    float cos_p = std::cos(pitch);
    float sin_p = std::sin(pitch);
    float cos_r = std::cos(roll);
    float sin_r = std::sin(roll);

    float x_h = mx * cos_p + my * sin_r * sin_p + mz * cos_r * sin_p;
    float y_h = my * cos_r - mz * sin_r;

    // Rumo magnético bruto (Heading)
    float heading_raw = std::atan2(-y_h, x_h);

    // 5. Estabilização pelo Filtro de Kalman 1D Circular
    float heading_filtered = heading_filter_.Update(heading_raw);

    // 6. Conversão de Euler (Yaw/Pitch/Roll) para Quatérnio 3D Alvo
    // Yaw = heading_filtered
    float cy = std::cos(heading_filtered * 0.5f);
    float sy = std::sin(heading_filtered * 0.5f);
    float cp = std::cos(pitch * 0.5f);
    float sp = std::sin(pitch * 0.5f);
    float cr = std::cos(roll * 0.5f);
    float sr = std::sin(roll * 0.5f);

    float target_qw = cr * cp * cy + sr * sp * sy;
    float target_qx = sr * cp * cy - cr * sp * sy;
    float target_qy = cr * sp * cy + sr * cp * sy;
    float target_qz = cr * cp * sy - sr * sp * cy;

    // 7. Amortecimento LTI por Interpolação Esférica (Slerp)
    float cur_qx, cur_qy, cur_qz, cur_qw;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        cur_qx = compass_state_.qx;
        cur_qy = compass_state_.qy;
        cur_qz = compass_state_.qz;
        cur_qw = compass_state_.qw;
    }

    // Calcular produto escalar para rotação pelo menor caminho
    float cos_omega = cur_qx * target_qx + cur_qy * target_qy + cur_qz * target_qz + cur_qw * target_qw;
    
    float final_target_qx = target_qx;
    float final_target_qy = target_qy;
    float final_target_qz = target_qz;
    float final_target_qw = target_qw;

    if (cos_omega < 0.0f) {
        cos_omega = -cos_omega;
        final_target_qx = -final_target_qx;
        final_target_qy = -final_target_qy;
        final_target_qz = -final_target_qz;
        final_target_qw = -final_target_qw;
    }

    // Evitar std::sqrt(negativo) devido a erros de precisão do float
    if (cos_omega > 1.0f) {
        cos_omega = 1.0f;
    }

    // Coeficiente de amortecimento LTI cinético a 120Hz (alpha ~ 0.065f)
    constexpr float alpha = 0.065f;

    float res_qx, res_qy, res_qz, res_qw;
    if (cos_omega > 0.9995f) {
        // Interpolação Linear Simples (Lerp) para evitar divisão por zero
        res_qx = cur_qx + alpha * (final_target_qx - cur_qx);
        res_qy = cur_qy + alpha * (final_target_qy - cur_qy);
        res_qz = cur_qz + alpha * (final_target_qz - cur_qz);
        res_qw = cur_qw + alpha * (final_target_qw - cur_qw);
    } else {
        // Slerp exato
        float sin_omega = std::sqrt(1.0f - cos_omega * cos_omega);
        float omega = std::atan2(sin_omega, cos_omega);
        float scale0 = std::sin((1.0f - alpha) * omega) / sin_omega;
        float scale1 = std::sin(alpha * omega) / sin_omega;

        res_qx = scale0 * cur_qx + scale1 * final_target_qx;
        res_qy = scale0 * cur_qy + scale1 * final_target_qy;
        res_qz = scale0 * cur_qz + scale1 * final_target_qz;
        res_qw = scale0 * cur_qw + scale1 * final_target_qw;
    }

    // Normalização final do quatérnio resultante
    float res_norm = std::sqrt(res_qx * res_qx + res_qy * res_qy + res_qz * res_qz + res_qw * res_qw);
    if (res_norm > 0.0001f) {
        res_qx /= res_norm;
        res_qy /= res_norm;
        res_qz /= res_norm;
        res_qw /= res_norm;
    } else {
        res_qx = 0.0f;
        res_qy = 0.0f;
        res_qz = 0.0f;
        res_qw = 1.0f;
    }

    // 8. Gravar estado final de forma atômica
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        compass_state_.qx = res_qx;
        compass_state_.qy = res_qy;
        compass_state_.qz = res_qz;
        compass_state_.qw = res_qw;
        compass_state_.heading = heading_filtered;
        compass_state_.pitch = pitch;
        compass_state_.roll = roll;
        
        auto now = std::chrono::steady_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        compass_state_.timestamp = static_cast<uint32_t>(ms);
    }
}

}}
