#include "ltc_network.h"
#include <cmath>
#include <algorithm>

namespace ai {
namespace arboris {
namespace os {
namespace rppg {

LTCNetwork& LTCNetwork::Instance() {
    static LTCNetwork instance;
    return instance;
}

LTCNetwork::LTCNetwork() : is_initialized_(false), state_membrane_(0.0f), tau_(0.5f), kinetic_threshold_(10.0f) {}

void LTCNetwork::Initialize(float base_tau, float kinetic_threshold) {
    tau_ = base_tau;
    kinetic_threshold_ = kinetic_threshold;
    state_membrane_ = 0.0f;
    is_initialized_ = true;
}

float LTCNetwork::InferPulseAmplitude(float raw_amplitude, float delta_time_ms, float face_movement_delta) {
    if (!is_initialized_) return raw_amplitude;

    // Equação Diferencial Liquid Time Constant simplificada
    // dx/dt = - [1/tau + f(I)]x + f(I) * I
    // Onde tau varia (liquefaz) baseado no movimento facial (f(I))
    
    // Calcula um modificador de tempo fluido com base na velocidade do rosto
    // Se rosto se move muito, a constante de tempo cai drasticamente amortecendo picos
    float liquid_modifier = 1.0f + std::min(face_movement_delta / kinetic_threshold_, 5.0f);
    float current_tau = tau_ / liquid_modifier;
    
    // Euler integration para estado da membrana
    float dt = delta_time_ms / 1000.0f; // s
    float leakage = state_membrane_ / current_tau;
    float input_drive = raw_amplitude * (1.0f - std::exp(-liquid_modifier));
    
    // Update
    float dx_dt = -leakage + input_drive;
    state_membrane_ += dx_dt * dt;
    
    // O sinal final é o estado atual da membrana do nó LTC
    return state_membrane_;
}

} // namespace rppg
} // namespace os
} // namespace arboris
} // namespace ai
