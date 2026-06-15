// =============================================================================
// TurboQuant — Implementação de Compressão KV Cache
// =============================================================================
#include "turboquant.h"
#include "../../../cpp/arboris_core.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <atomic>

namespace arboris::turboquant {

static struct {
    std::atomic<size_t> total_original_bytes{0};
    std::atomic<size_t> total_compressed_bytes{0};
    std::atomic<bool> initialized{false};
} g_state;

void Initialize() {
    g_state.total_original_bytes.store(0);
    g_state.total_compressed_bytes.store(0);
    g_state.initialized.store(true);
    LOGI("[TurboQuant] Compressor KV inicializado.");
}

void Shutdown() {
    LOGI("[TurboQuant] Ratio final: %.2fx (%zu → %zu bytes)",
         GetCompressionRatio(),
         g_state.total_original_bytes.load(),
         g_state.total_compressed_bytes.load());
    g_state.initialized.store(false);
}

void CompactIfNeeded() {
    // Heurística: compacta se uso de memória excedeu threshold
    // A ser conectado ao monitor de VRAM na Forja 2
}

QuantizedBlock Quantize(const float* data, size_t count, const QuantConfig& config) {
    QuantizedBlock block;
    block.original_count = static_cast<uint32_t>(count);
    block.level = config.level;

    if (count == 0 || !data) return block;

    // Encontrar min/max para quantização assimétrica
    float min_val = data[0], max_val = data[0];
    for (size_t i = 1; i < count; i++) {
        if (data[i] < min_val) min_val = data[i];
        if (data[i] > max_val) max_val = data[i];
    }

    // Número de níveis de quantização
    uint32_t levels = (1u << static_cast<uint8_t>(config.level)) - 1;

    float range = max_val - min_val;
    if (range < 1e-10f) range = 1e-10f;

    if (config.asymmetric) {
        block.scale = range / static_cast<float>(levels);
        block.zero_point = min_val;
    } else {
        float abs_max = std::max(std::abs(min_val), std::abs(max_val));
        block.scale = (2.0f * abs_max) / static_cast<float>(levels);
        block.zero_point = -abs_max;
    }

    // Quantizar valores
    uint8_t bits = static_cast<uint8_t>(config.level);

    if (bits == 4) {
        // INT4: 2 valores por byte
        size_t packed_size = (count + 1) / 2;
        block.data.resize(packed_size, 0);

        for (size_t i = 0; i < count; i++) {
            float normalized = (data[i] - block.zero_point) / block.scale;
            uint8_t q = static_cast<uint8_t>(
                std::clamp(std::round(normalized), 0.0f, 15.0f));

            if (i % 2 == 0) {
                block.data[i / 2] |= (q & 0x0F);
            } else {
                block.data[i / 2] |= ((q & 0x0F) << 4);
            }
        }
    } else if (bits == 2) {
        // INT2: 4 valores por byte
        size_t packed_size = (count + 3) / 4;
        block.data.resize(packed_size, 0);

        for (size_t i = 0; i < count; i++) {
            float normalized = (data[i] - block.zero_point) / block.scale;
            uint8_t q = static_cast<uint8_t>(
                std::clamp(std::round(normalized), 0.0f, 3.0f));

            size_t byte_idx = i / 4;
            size_t bit_offset = (i % 4) * 2;
            block.data[byte_idx] |= ((q & 0x03) << bit_offset);
        }
    } else {
        // INT8: 1 valor por byte
        block.data.resize(count);
        for (size_t i = 0; i < count; i++) {
            float normalized = (data[i] - block.zero_point) / block.scale;
            block.data[i] = static_cast<uint8_t>(
                std::clamp(std::round(normalized), 0.0f, 255.0f));
        }
    }

    // Atualizar estatísticas
    size_t orig = count * sizeof(float);
    size_t comp = block.data.size() + sizeof(float) * 2 + sizeof(uint32_t);
    g_state.total_original_bytes.fetch_add(orig);
    g_state.total_compressed_bytes.fetch_add(comp);

    return block;
}

void Dequantize(const QuantizedBlock& block, float* output, size_t max_count) {
    size_t count = std::min(static_cast<size_t>(block.original_count), max_count);
    uint8_t bits = static_cast<uint8_t>(block.level);

    if (bits == 4) {
        for (size_t i = 0; i < count; i++) {
            uint8_t q;
            if (i % 2 == 0) {
                q = block.data[i / 2] & 0x0F;
            } else {
                q = (block.data[i / 2] >> 4) & 0x0F;
            }
            output[i] = block.zero_point + static_cast<float>(q) * block.scale;
        }
    } else if (bits == 2) {
        for (size_t i = 0; i < count; i++) {
            size_t byte_idx = i / 4;
            size_t bit_offset = (i % 4) * 2;
            uint8_t q = (block.data[byte_idx] >> bit_offset) & 0x03;
            output[i] = block.zero_point + static_cast<float>(q) * block.scale;
        }
    } else {
        for (size_t i = 0; i < count; i++) {
            output[i] = block.zero_point +
                         static_cast<float>(block.data[i]) * block.scale;
        }
    }
}

float GetCompressionRatio() {
    size_t orig = g_state.total_original_bytes.load();
    size_t comp = g_state.total_compressed_bytes.load();
    if (comp == 0) return 1.0f;
    return static_cast<float>(orig) / static_cast<float>(comp);
}

size_t GetOriginalBytes()    { return g_state.total_original_bytes.load(); }
size_t GetCompressedBytes()  { return g_state.total_compressed_bytes.load(); }

} // namespace arboris::turboquant
