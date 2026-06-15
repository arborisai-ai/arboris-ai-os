// TurboQuant — KV Pareto Optimizer (Translation Unit)
#include "turboquant.h"
#include <cmath>
#include <algorithm>
#include <vector>

namespace arboris::turboquant::pareto {

// Calcula a entropia de Shannon de um bloco de floats
float ComputeEntropy(const float* data, size_t count) {
    if (count == 0) return 0.0f;

    // Histograma simplificado com 256 bins
    constexpr int BINS = 256;
    int histogram[BINS] = {};

    float min_val = data[0], max_val = data[0];
    for (size_t i = 1; i < count; i++) {
        if (data[i] < min_val) min_val = data[i];
        if (data[i] > max_val) max_val = data[i];
    }

    float range = max_val - min_val;
    if (range < 1e-10f) return 0.0f;

    for (size_t i = 0; i < count; i++) {
        int bin = static_cast<int>(
            ((data[i] - min_val) / range) * (BINS - 1));
        bin = std::clamp(bin, 0, BINS - 1);
        histogram[bin]++;
    }

    // Entropia de Shannon: H = -Σ p(x) * log2(p(x))
    float entropy = 0.0f;
    float n = static_cast<float>(count);
    for (int i = 0; i < BINS; i++) {
        if (histogram[i] > 0) {
            float p = static_cast<float>(histogram[i]) / n;
            entropy -= p * std::log2(p);
        }
    }

    return entropy;
}

// Decide o nível de quantização baseado na entropia (Pareto-optimal)
QuantLevel SelectOptimalLevel(float entropy, float threshold) {
    // Chaves de alta entropia: preservar fidelidade (INT8)
    // Chaves de média entropia: balanço (INT4)
    // Chaves de baixa entropia: compressão máxima (INT2)
    if (entropy > threshold * 2.0f) return QuantLevel::INT8;
    if (entropy > threshold)        return QuantLevel::INT4;
    return QuantLevel::INT2;
}

} // namespace arboris::turboquant::pareto
