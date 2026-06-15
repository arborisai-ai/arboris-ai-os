#ifndef ARBORIS_LTC_NETWORK_H
#define ARBORIS_LTC_NETWORK_H

#include <vector>

namespace ai {
namespace arboris {
namespace os {
namespace rppg {

// Liquid Time Constant (LTC) Neural Network Node estático
// Implementa uma equação diferencial simples para filtragem e estabilização de sinais rPPG
class LTCNetwork {
public:
    static LTCNetwork& Instance();
    
    // Inicializa a malha com taxa de decaimento (tau) base e threshold cinético
    void Initialize(float base_tau, float kinetic_threshold);
    
    // Aplica a inferência do neurônio líquido para o pulso bruto recebido do CHROM
    // Retorna a amplitude estabilizada
    float InferPulseAmplitude(float raw_amplitude, float delta_time_ms, float face_movement_delta);

private:
    LTCNetwork();
    
    bool is_initialized_;
    float state_membrane_; // Voltagem da membrana do nó (x)
    float tau_;            // Constante de tempo base
    float kinetic_threshold_;
};

} // namespace rppg
} // namespace os
} // namespace arboris
} // namespace ai

#endif // ARBORIS_LTC_NETWORK_H
