// =============================================================================
// rppg — Algoritmo CHROM (Chrominance-Based rPPG)
// Decomposição de crominância para extração robusta de sinal pulsátil.
// Referência: De Haan & Jeanne, IEEE TBME 2013.
// =============================================================================
#pragma once

#include <vector>
#include <cmath>

namespace arboris::rppg {

class ChromAlgorithm {
public:
    void Reset() {
        r_buffer_.clear();
        g_buffer_.clear();
        b_buffer_.clear();
        signal_ = 0.0f;
        r_buffer_.reserve(WINDOW_SIZE);
        g_buffer_.reserve(WINDOW_SIZE);
        b_buffer_.reserve(WINDOW_SIZE);
    }

    void Feed(float mean_r, float mean_g, float mean_b, float /* delta_ms */) {
        r_buffer_.push_back(mean_r);
        g_buffer_.push_back(mean_g);
        b_buffer_.push_back(mean_b);

        if (r_buffer_.size() > WINDOW_SIZE) {
            r_buffer_.erase(r_buffer_.begin());
            g_buffer_.erase(g_buffer_.begin());
            b_buffer_.erase(b_buffer_.begin());
        }

        if (r_buffer_.size() < MIN_WINDOW) return;

        // Normalizar canais pelo temporal mean
        float r_mean = Mean(r_buffer_);
        float g_mean = Mean(g_buffer_);
        float b_mean = Mean(b_buffer_);

        if (r_mean < 1e-6f || g_mean < 1e-6f || b_mean < 1e-6f) return;

        // CHROM: Xs = 3R/mean(R) - 2G/mean(G)
        //        Ys = 1.5R/mean(R) + G/mean(G) - 1.5B/mean(B)
        size_t n = r_buffer_.size();
        float xs = 3.0f * (r_buffer_[n-1] / r_mean)
                 - 2.0f * (g_buffer_[n-1] / g_mean);

        float ys = 1.5f * (r_buffer_[n-1] / r_mean)
                 + (g_buffer_[n-1] / g_mean)
                 - 1.5f * (b_buffer_[n-1] / b_mean);

        // Sinal CHROM = Xs - (σ(Xs)/σ(Ys)) * Ys
        float std_xs = StdDev(r_buffer_, g_buffer_, true);
        float std_ys = StdDev(r_buffer_, b_buffer_, false);

        float alpha = (std_ys > 1e-8f) ? (std_xs / std_ys) : 1.0f;
        signal_ = xs - alpha * ys;
    }

    float GetSignal() const { return signal_; }

    float EstimateSpo2() const {
        // Estimativa simplificada baseada na razão R/IR
        // Em câmeras RGB, usamos a razão AC/DC dos canais R e B
        if (r_buffer_.size() < MIN_WINDOW || b_buffer_.size() < MIN_WINDOW) {
            return 0.0f;
        }

        float r_ac = StdDevSimple(r_buffer_);
        float r_dc = Mean(r_buffer_);
        float b_ac = StdDevSimple(b_buffer_);
        float b_dc = Mean(b_buffer_);

        if (r_dc < 1e-6f || b_dc < 1e-6f || b_ac < 1e-6f) return 0.0f;

        float ratio = (r_ac / r_dc) / (b_ac / b_dc);

        // Calibração empírica: SpO2 ≈ 110 - 25 * ratio
        float spo2 = 110.0f - 25.0f * ratio;
        return std::max(0.0f, std::min(1.0f, spo2 / 100.0f));
    }

private:
    static constexpr size_t WINDOW_SIZE = 256;
    static constexpr size_t MIN_WINDOW = 32;

    std::vector<float> r_buffer_;
    std::vector<float> g_buffer_;
    std::vector<float> b_buffer_;
    float signal_ = 0.0f;

    static float Mean(const std::vector<float>& v) {
        float sum = 0;
        for (float x : v) sum += x;
        return sum / static_cast<float>(v.size());
    }

    static float StdDevSimple(const std::vector<float>& v) {
        float m = Mean(v);
        float var = 0;
        for (float x : v) { float d = x - m; var += d * d; }
        return std::sqrt(var / static_cast<float>(v.size()));
    }

    static float StdDev(const std::vector<float>& c1,
                        const std::vector<float>& c2,
                        bool is_xs) {
        // Calcula desvio padrão do sinal CHROM parcial
        size_t n = std::min(c1.size(), c2.size());
        std::vector<float> sig(n);
        float m1 = Mean(c1);
        float m2 = Mean(c2);
        if (m1 < 1e-8f || m2 < 1e-8f) return 0.0f;

        for (size_t i = 0; i < n; i++) {
            if (is_xs) {
                sig[i] = 3.0f * (c1[i] / m1) - 2.0f * (c2[i] / m2);
            } else {
                sig[i] = 1.5f * (c1[i] / m1) + (c2[i] / m2);
            }
        }
        return StdDevSimple(sig);
    }
};

} // namespace arboris::rppg
