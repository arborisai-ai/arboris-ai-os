#pragma once
#include <arm_neon.h>
#include <vector>
#include <cstdint>

namespace arboris::neural {

struct CompressedKVBlock {
    std::vector<uint8_t> keys_1bit;  // QJL 1-Bit Sign Extraction
    std::vector<uint8_t> values_int4; // Asymmetric INT4 packed
    float scale;
    float zero_point;
};

class TurboQuant {
public:
    // Aplica a Transformada Fast Walsh-Hadamard in-place usando registradores NEON de 128-bit
    static void FastWalshHadamardTransform_NEON(float* data, size_t size);
    
    // Comprime as Chaves (Keys) para 1-bit (Sinal) e Valores para INT4
    static CompressedKVBlock QuantizeKVPareto(const float* keys, const float* values, size_t dim);
};

} // namespace arboris::neural
