#pragma once

#include <android/sensor.h>
#include <android/looper.h>
#include <algorithm>
#include <cmath>
#include <android/log.h>

namespace arboris::hardware {

class ChronosInertialController {
private:
    ASensorManager* sensor_manager = nullptr;
    const ASensor* gyro_sensor = nullptr;
    ASensorEventQueue* event_queue = nullptr;
    
    float target_velocity = 0.0f;
    float current_velocity = 0.0f;
    float inertia_accumulator = 0.0f;
    bool initialized = false;

public:
    ChronosInertialController() = default;

    void initialize(ALooper* looper) {
        if (initialized) return;

        // Pacote unificado do Arboris OS conforme a regra 9
        sensor_manager = ASensorManager_getInstanceForPackage("ai.arboris.os");
        if (!sensor_manager) {
            __android_log_print(ANDROID_LOG_ERROR, "ChronosInertial", "Falha ao obter ASensorManager.");
            return;
        }

        gyro_sensor = ASensorManager_getDefaultSensor(sensor_manager, ASENSOR_TYPE_GYROSCOPE);
        if (!gyro_sensor) {
            __android_log_print(ANDROID_LOG_WARN, "ChronosInertial", "Giroscópio físico não disponível no chassi.");
            return;
        }

        // Criar fila de eventos sem bloqueio de thread
        event_queue = ASensorManager_createEventQueue(
            sensor_manager, 
            looper, 
            1, // Identificador de fila ativa LOOPER_ID_USER
            nullptr, 
            nullptr
        );
        
        if (event_queue) {
            ASensorEventQueue_enableSensor(event_queue, gyro_sensor);
            ASensorEventQueue_setEventRate(event_queue, gyro_sensor, 8333); // 120Hz nominal em microssegundos
            initialized = true;
            __android_log_print(ANDROID_LOG_INFO, "ChronosInertial", "ChronosInertialController ativado com sucesso a 120Hz.");
        }
    }

    // Processamento estrito sob o critério de Antigravidade Institucional
    float compute_inertial_delta(float touch_pan_velocity) {
        if (initialized && event_queue) {
            ASensorEvent event;
            // Esvaziamento do buffer do sensor de hardware sem travar a pipeline (Zero-Copy/No-Block)
            while (ASensorEventQueue_getEvents(event_queue, &event, 1) > 0) {
                if (event.type == ASENSOR_TYPE_GYROSCOPE) {
                    // Captura do vetor de rotação angular do chassi físico (Eixo Y)
                    target_velocity += event.vector.y * 0.05f; 
                }
            }
        }

        // Fusão sensorial: Input de toque + Velocidade angular do Giroscópio
        target_velocity += touch_pan_velocity * 0.02f;
        
        // Amortecimento viscoso para simular resistência física do "Vidro Líquido"
        current_velocity += (target_velocity - current_velocity) * 0.12f;
        target_velocity *= 0.88f; // Desaceleração natural

        inertia_accumulator += current_velocity;
        return inertia_accumulator;
    }

    ~ChronosInertialController() {
        if (initialized && sensor_manager && event_queue) {
            ASensorEventQueue_disableSensor(event_queue, gyro_sensor);
            ASensorManager_destroyEventQueue(sensor_manager, event_queue);
        }
    }
};

} // namespace arboris::hardware
