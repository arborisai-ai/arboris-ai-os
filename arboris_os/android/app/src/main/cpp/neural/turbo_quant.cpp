#include "turbo_quant.h"
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#include <cmath>
#include <algorithm>

namespace arboris::neural {

void TurboQuant::FastWalshHadamardTransform_NEON(float* data, size_t size) {
#ifdef __ARM_NEON
    // Zero-padding e validação de potência de 2 omitidos por eficiência estrita
    for (size_t len = 1; len < size; len <<= 1) {
        for (size_t i = 0; i < size; i += 2 * len) {
            for (size_t j = 0; j < len; j += 4) {
                // Carrega 4 floats simultaneamente (SIMD)
                float32x4_t u = vld1q_f32(&data[i + j]);
                float32x4_t v = vld1q_f32(&data[i + len + j]);

                // Borboleta de Hadamard (u+v, u-v)
                float32x4_t sum = vaddq_f32(u, v);
                float32x4_t diff = vsubq_f32(u, v);

                // Guarda de volta na RAM
                vst1q_f32(&data[i + j], sum);
                vst1q_f32(&data[i + len + j], diff);
            }
        }
    }
#else
    // Fallback Escalar para arquiteturas não-ARM (ex: emulador x86_64 ou host)
    for (size_t len = 1; len < size; len <<= 1) {
        for (size_t i = 0; i < size; i += 2 * len) {
            for (size_t j = 0; j < len; j++) {
                float u = data[i + j];
                float v = data[i + len + j];
                data[i + j] = u + v;
                data[i + len + j] = u - v;
            }
        }
    }
#endif
}

CompressedKVBlock TurboQuant::QuantizeKVPareto(const float* keys, const float* values, size_t dim) {
    CompressedKVBlock block;
    block.keys_1bit.resize(dim / 8, 0);
    block.values_int4.resize(dim / 2, 0);

    // 1. QJL 1-Bit Extraction para Keys (Preserva apenas a direção do vetor)
    for (size_t i = 0; i < dim; ++i) {
        if (keys[i] > 0.0f) {
            block.keys_1bit[i / 8] |= (1 << (i % 8));
        }
    }

    // 2. Asymmetric INT4 para Values (Clamping entre -7.0 e 7.0 mapeado para 0-15)
    for (size_t i = 0; i < dim; i += 2) {
        auto quantize_int4 = [](float val) -> uint8_t {
            float clamped = std::clamp(val, -7.0f, 7.0f);
            return static_cast<uint8_t>(std::round(clamped + 7.0f)) & 0x0F;
        };

        uint8_t v1 = quantize_int4(values[i]);
        uint8_t v2 = quantize_int4(values[i + 1]);
        
        // Empacota 2 valores num único byte
        block.values_int4[i / 2] = (v1 << 4) | v2; 
    }

    return block;
}

} // namespace arboris::neural
