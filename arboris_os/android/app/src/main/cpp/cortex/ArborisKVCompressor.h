// =============================================================================
// ARBORIS AI OS — ArborisKVCompressor
// Compressão Extrema de Contexto (Fusão TurboQuant + SmallKV)
// Matemática: Walsh-Hadamard Transform (SIMD), QJL 1-bit e Jaccard Pruning
// =============================================================================
#pragma once

#include <vector>
#include <cstdint>
#include <cstddef>

namespace arboris::cortex {

// Estrutura de um Token do KV Cache
struct KVToken {
    uint32_t token_id;
    std::vector<float> key;
    std::vector<float> value;
    float importance_score;
};

// Vetor comprimido (1-bit Key, INT4 Value)
struct CompressedKVToken {
    uint32_t token_id;
    std::vector<uint8_t> qjl_key_1bit; // 1-bit empacotado em uint8_t
    std::vector<uint8_t> val_int4;     // Valores quantizados INT4
    float residual_error;
};

class ArborisKVCompressor {
public:
    static ArborisKVCompressor& Instance();

    // Rotaciona e Quantiza um Token via PolarQuant + QJL
    CompressedKVToken CompressToken(const KVToken& token);

    // Descompressão atômica de chaves QJL 1-Bit
    static std::vector<float> DecompressKey1Bit(const std::vector<uint8_t>& packed_key, size_t size, float scale_factor);

    // Avalia similaridade Jaccard na matriz de atenção e executa a poda (SmallKV)
    void ExecuteJaccardPruning(std::vector<CompressedKVToken>& cache, float jaccard_threshold = 0.35f);

    // Orquestração Dinâmica (KV Pareto)
    void OptimizeCacheMemory(std::vector<CompressedKVToken>& cache, size_t target_vram_bytes);

private:
    ArborisKVCompressor() = default;

    // Transformada de Walsh-Hadamard com ARM NEON SIMD (in-place)
    void FastWalshHadamardTransform_NEON(float* data, size_t size);

    // Quantized Johnson-Lindenstrauss (QJL) a 1-bit
    void QuantizeKey1Bit(const float* rotated_key, size_t size, std::vector<uint8_t>& out_1bit, float& out_residual);

    // Compressão assimétrica INT4 para os Valores (V)
    void QuantizeValueINT4(const float* value, size_t size, std::vector<uint8_t>& out_int4);
};

} // namespace arboris::cortex
