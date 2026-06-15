// =============================================================================
// TurboQuant — Compressão de KV Cache (INT2/INT4 Assimétrica)
// Pareto-optimal compression para economia de VRAM em dispositivos móveis.
// =============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>

namespace arboris::turboquant {

// ---------------------------------------------------------------------------
// Configuração de Quantização
// ---------------------------------------------------------------------------
enum class QuantLevel : uint8_t {
    INT2 = 2,   // Compressão máxima (~7.1x)
    INT4 = 4,   // Balanço qualidade/tamanho (~4.9x)
    INT8 = 8,   // Alta fidelidade (~2x)
};

struct QuantConfig {
    QuantLevel level = QuantLevel::INT4;
    bool asymmetric = true;         // Quantização assimétrica (melhor para KV)
    float pareto_threshold = 0.1f;  // Chaves com entropia > threshold mantêm INT8
};

// Bloco quantizado na memória
struct QuantizedBlock {
    std::vector<uint8_t> data;      // Dados comprimidos
    float scale;                     // Fator de escala
    float zero_point;                // Ponto zero (assimétrico)
    uint32_t original_count;         // Número de floats originais
    QuantLevel level;                // Nível de quantização usado
};

// ---------------------------------------------------------------------------
// API Pública
// ---------------------------------------------------------------------------
void Initialize();
void Shutdown();
void CompactIfNeeded();

// Quantizar um buffer de float32 para INT2/INT4/INT8
QuantizedBlock Quantize(const float* data, size_t count, const QuantConfig& config);

// Desquantizar de volta para float32
void Dequantize(const QuantizedBlock& block, float* output, size_t max_count);

// Estatísticas de compressão
float GetCompressionRatio();
size_t GetOriginalBytes();
size_t GetCompressedBytes();

} // namespace arboris::turboquant
