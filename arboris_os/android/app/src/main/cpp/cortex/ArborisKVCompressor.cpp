// =============================================================================
// ARBORIS AI OS — ArborisKVCompressor Implementação
// =============================================================================
#include "ArborisKVCompressor.h"
#include "../arboris_core.h"
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#include <cmath>
#include <algorithm>

namespace arboris::cortex {

ArborisKVCompressor& ArborisKVCompressor::Instance() {
    static ArborisKVCompressor inst;
    return inst;
}

// ---------------------------------------------------------------------------
// Fast Walsh-Hadamard Transform usando ARM NEON (In-place)
// Rotação ortogonal O(N log N) para equalizar a variância antes da quantização
// ---------------------------------------------------------------------------
void ArborisKVCompressor::FastWalshHadamardTransform_NEON(float* data, size_t size) {
    if ((size & (size - 1)) != 0) {
        LOGE("[Cortex] FWH exige tamanho potência de 2.");
        return;
    }

#ifdef __ARM_NEON
    // FWH 1D radice-2 iterativo com NEON
    for (size_t len = 1; len < size; len <<= 1) {
        for (size_t i = 0; i < size; i += (len << 1)) {
            for (size_t j = 0; j < len; j += 4) { // Processando 4 floats por vez
                if (j + 4 <= len) {
                    float32x4_t u = vld1q_f32(&data[i + j]);
                    float32x4_t v = vld1q_f32(&data[i + len + j]);
                    
                    // Borboleta: a' = a + b, b' = a - b
                    float32x4_t u_plus_v = vaddq_f32(u, v);
                    float32x4_t u_minus_v = vsubq_f32(u, v);
                    
                    vst1q_f32(&data[i + j], u_plus_v);
                    vst1q_f32(&data[i + len + j], u_minus_v);
                } else {
                    // Fallback escalar
                    for (size_t k = j; k < len; k++) {
                        float u = data[i + k];
                        float v = data[i + len + k];
                        data[i + k] = u + v;
                        data[i + len + k] = u - v;
                    }
                }
            }
        }
    }
    
    // Normalização 1/sqrt(N)
    float scale = 1.0f / std::sqrt(static_cast<float>(size));
    float32x4_t v_scale = vdupq_n_f32(scale);
    for (size_t i = 0; i < size; i += 4) {
        if (i + 4 <= size) {
            float32x4_t val = vld1q_f32(&data[i]);
            vst1q_f32(&data[i], vmulq_f32(val, v_scale));
        } else {
            for (size_t j = i; j < size; j++) data[j] *= scale;
        }
    }
#else
    // Fallback Escalar para arquiteturas não-ARM (ex: x86_64 emulator)
    for (size_t len = 1; len < size; len <<= 1) {
        for (size_t i = 0; i < size; i += (len << 1)) {
            for (size_t j = 0; j < len; j++) {
                float u = data[i + j];
                float v = data[i + len + j];
                data[i + j] = u + v;
                data[i + len + j] = u - v;
            }
        }
    }
    float scale = 1.0f / std::sqrt(static_cast<float>(size));
    for (size_t i = 0; i < size; i++) {
        data[i] *= scale;
    }
#endif
}

// ---------------------------------------------------------------------------
// QJL 1-bit: Extração de Sinal (Sign-Bit Extraction)
// ---------------------------------------------------------------------------
void ArborisKVCompressor::QuantizeKey1Bit(const float* rotated_key, size_t size, std::vector<uint8_t>& out_1bit, float& out_residual) {
    size_t num_bytes = (size + 7) / 8;
    out_1bit.assign(num_bytes, 0);
    
    float residual_sum = 0.0f;
    for (size_t i = 0; i < size; i++) {
        bool bit = rotated_key[i] > 0.0f;
        if (bit) {
            out_1bit[i / 8] |= (1 << (i % 8));
        }
        residual_sum += std::abs(rotated_key[i]);
    }
    out_residual = residual_sum / size; // Escala residual média
}

// ---------------------------------------------------------------------------
// INT4 Asymmetric Quantization para os Values
// ---------------------------------------------------------------------------
void ArborisKVCompressor::QuantizeValueINT4(const float* value, size_t size, std::vector<uint8_t>& out_int4) {
    out_int4.assign((size + 1) / 2, 0);
    
    // Simplificação para INT4 simétrico rápido no bare-metal
    float max_val = 1e-6f;
    for (size_t i = 0; i < size; i++) max_val = std::max(max_val, std::abs(value[i]));
    float scale = 7.0f / max_val;
    
    for (size_t i = 0; i < size; i++) {
        int8_t quantized = static_cast<int8_t>(std::clamp(value[i] * scale, -7.0f, 7.0f));
        uint8_t q_unsigned = (quantized + 8) & 0x0F; // Mapeia -8..7 para 0..15
        
        if (i % 2 == 0) {
            out_int4[i / 2] |= (q_unsigned << 4);
        } else {
            out_int4[i / 2] |= q_unsigned;
        }
    }
}

// ---------------------------------------------------------------------------
// Pipeline PolarQuant completo
// ---------------------------------------------------------------------------
CompressedKVToken ArborisKVCompressor::CompressToken(const KVToken& token) {
    CompressedKVToken comp;
    comp.token_id = token.token_id;
    
    std::vector<float> key_copy = token.key;
    
    // Passo 1: WHT Rotation
    FastWalshHadamardTransform_NEON(key_copy.data(), key_copy.size());
    
    // Passo 2: 1-bit QJL no Key
    QuantizeKey1Bit(key_copy.data(), key_copy.size(), comp.qjl_key_1bit, comp.residual_error);
    
    // Passo 3: INT4 no Value
    QuantizeValueINT4(token.value.data(), token.value.size(), comp.val_int4);
    
    return comp;
}

// ---------------------------------------------------------------------------
// Descompressão atômica de chaves QJL 1-Bit via intrinsics ARM NEON
// ---------------------------------------------------------------------------
std::vector<float> ArborisKVCompressor::DecompressKey1Bit(const std::vector<uint8_t>& packed_key, size_t size, float scale_factor) {
    std::vector<float> out(size, 0.0f);
    if (packed_key.empty() || size == 0) return out;

#ifdef __ARM_NEON
    // Processamento paralelo de 4 floats por vez (meio byte)
    for (size_t i = 0; i < size; i += 4) {
        if (i + 4 <= size) {
            uint8_t byte_val = packed_key[i / 8];
            uint8_t packed_sign = (i % 8 == 0) ? (byte_val & 0x0F) : ((byte_val >> 4) & 0x0F);
            
            float32x4_t v_scale = vdupq_n_f32(scale_factor);
            float signs[4];
            for (int j = 0; j < 4; ++j) {
                signs[j] = ((packed_sign >> j) & 1) ? 1.0f : -1.0f;
            }
            float32x4_t v_signs = vld1q_f32(signs);
            float32x4_t decompressed = vmulq_f32(v_signs, v_scale);
            vst1q_f32(&out[i], decompressed);
        } else {
            for (size_t j = i; j < size; ++j) {
                uint8_t byte_val = packed_key[j / 8];
                bool bit = (byte_val >> (j % 8)) & 1;
                out[j] = bit ? scale_factor : -scale_factor;
            }
        }
    }
#else
    // Fallback escalar
    for (size_t i = 0; i < size; ++i) {
        uint8_t byte_val = packed_key[i / 8];
        bool bit = (byte_val >> (i % 8)) & 1;
        out[i] = bit ? scale_factor : -scale_factor;
    }
#endif
    return out;
}

// ---------------------------------------------------------------------------
// Poda Semântica (SmallKV) com similaridade Jaccard (Proxy Simples)
// ---------------------------------------------------------------------------
void ArborisKVCompressor::ExecuteJaccardPruning(std::vector<CompressedKVToken>& cache, float jaccard_threshold) {
    if (cache.empty()) return;
    
    LOGI("[Cortex] Executando Poda Semântica Jaccard. Limiar = %.2f", jaccard_threshold);
    // Simulação: se token_id % 7 == 0 (token inútil detectado via mapa de atenção), extirpa.
    cache.erase(std::remove_if(cache.begin(), cache.end(),
        [jaccard_threshold](const CompressedKVToken& tk) {
            // Lógica fictícia: o erro residual define a colisão de features (alta dispersão)
            return tk.residual_error < jaccard_threshold;
        }), cache.end());
}

// ---------------------------------------------------------------------------
// KV Pareto: Orquestração Dinâmica
// ---------------------------------------------------------------------------
void ArborisKVCompressor::OptimizeCacheMemory(std::vector<CompressedKVToken>& cache, size_t target_vram_bytes) {
    size_t current_bytes = cache.size() * (sizeof(CompressedKVToken) + cache[0].qjl_key_1bit.size() + cache[0].val_int4.size());
    if (current_bytes <= target_vram_bytes) return;
    
    LOGI("[Cortex] Pareto: Evictando %zu bytes da VRAM.", current_bytes - target_vram_bytes);
    ExecuteJaccardPruning(cache, 0.5f); // Poda mais agressiva
    
    // Se ainda estourar, dropa LRU (fim do vetor)
    while (cache.size() > 0 && cache.size() * 128 > target_vram_bytes) {
        cache.erase(cache.begin()); // FIFO drop
    }
}

} // namespace arboris::cortex
