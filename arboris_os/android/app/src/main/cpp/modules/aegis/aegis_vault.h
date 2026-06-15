#ifndef ARBORIS_AEGIS_VAULT_H
#define ARBORIS_AEGIS_VAULT_H

#include <vector>
#include <stdint.h>

namespace ai {
namespace arboris {
namespace os {
namespace aegis {

// Estrutura parametrizada pelo GGM (Generalizable Gaussian Model)
struct DisentangledSplat {
    float pos_mu[4];     // Posição média µ = (x,y,z,t) - Dinâmica 4DGS
    float covariance[16]; // Matriz de Covariância Σ em R4x4
    float chroma[3];     // Componente desmembrado de Cor
    float noise_delta;   // Registro da perturbação
};

class AegisVault {
public:
    static AegisVault& Instance();
    
    // Inicia o processo do Despertar separando GGM e aplicando ruído adversário FGSM
    bool ForgeDigitalTwin(float* spz_data_ptr, uint32_t num_splats);

private:
    AegisVault() = default;
    
    // Injeção de Ruído Matemático nas Matrizes de Cor
    void ApplyFastGradientSignMethod(std::vector<DisentangledSplat>& splats, float epsilon);
};

} // namespace aegis
} // namespace os
} // namespace arboris
} // namespace ai

#endif // ARBORIS_AEGIS_VAULT_H
