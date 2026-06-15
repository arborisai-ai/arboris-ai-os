// =============================================================================
// rppg — Processador de Sinal Biométrico
// Filtragem bandpass e detecção de picos para extração de HR/HRV.
// =============================================================================
#pragma once

#include <vector>
#include <cstdint>
#include <cmath>

namespace arboris::rppg {

class SignalProcessor {
public:
    void Reset() {
        buffer_.clear();
        buffer_.reserve(BUFFER_SIZE);
        peak_intervals_.clear();
        last_peak_time_ = 0.0f;
        accumulated_time_ = 0.0f;
        heart_rate_ = 0.0f;
        hrv_ = 0.0f;
        quality_ = 0.0f;
        new_pulse_ = false;
    }

    void Feed(float sample, float delta_ms) {
        accumulated_time_ += delta_ms;

        // Filtro Butterworth bandpass [0.7Hz - 4.0Hz] (~42-240 BPM)
        float filtered = BandpassFilter(sample);
        buffer_.push_back(filtered);

        if (buffer_.size() > BUFFER_SIZE) {
            buffer_.erase(buffer_.begin());
        }

        // Detecção de pico por cruzamento de zero com histerese
        if (buffer_.size() >= 3) {
            size_t n = buffer_.size();
            float prev = buffer_[n - 3];
            float curr = buffer_[n - 2];
            float next = buffer_[n - 1];

            if (curr > prev && curr > next && curr > threshold_) {
                float interval = accumulated_time_ - last_peak_time_;
                if (interval > MIN_PEAK_INTERVAL_MS) {
                    peak_intervals_.push_back(interval);
                    if (peak_intervals_.size() > MAX_PEAKS) {
                        peak_intervals_.erase(peak_intervals_.begin());
                    }
                    last_peak_time_ = accumulated_time_;
                    new_pulse_ = true;

                    ComputeHeartRate();
                    ComputeHRV();
                    ComputeQuality();
                }
            }
        }
    }

    bool  HasNewPulse() { bool v = new_pulse_; new_pulse_ = false; return v; }
    float GetHeartRate() const { return heart_rate_; }
    float GetHRV()       const { return hrv_; }
    float GetQuality()   const { return quality_; }

private:
    static constexpr size_t BUFFER_SIZE = 512;
    static constexpr size_t MAX_PEAKS = 32;
    static constexpr float MIN_PEAK_INTERVAL_MS = 250.0f;  // Max 240 BPM
    static constexpr float threshold_ = 0.01f;

    std::vector<float> buffer_;
    std::vector<float> peak_intervals_;
    float last_peak_time_ = 0.0f;
    float accumulated_time_ = 0.0f;
    float heart_rate_ = 0.0f;
    float hrv_ = 0.0f;
    float quality_ = 0.0f;
    bool new_pulse_ = false;

    // Butterworth 2nd-order bandpass [0.7Hz - 4.0Hz] @ 30fps
    float x1_ = 0, x2_ = 0, y1_ = 0, y2_ = 0;
    float BandpassFilter(float x) {
        // Coeficientes pré-calculados para Fs=30Hz, Fl=0.7Hz, Fh=4.0Hz
        constexpr float b0 =  0.2001f;
        constexpr float b1 =  0.0f;
        constexpr float b2 = -0.2001f;
        constexpr float a1 = -1.2872f;
        constexpr float a2 =  0.5998f;

        float y = b0 * x + b1 * x1_ + b2 * x2_ - a1 * y1_ - a2 * y2_;
        x2_ = x1_; x1_ = x;
        y2_ = y1_; y1_ = y;
        return y;
    }

    void ComputeHeartRate() {
        if (peak_intervals_.size() < 3) return;
        float sum = 0;
        for (float v : peak_intervals_) sum += v;
        float avg_interval_ms = sum / static_cast<float>(peak_intervals_.size());
        heart_rate_ = 60000.0f / avg_interval_ms;
    }

    void ComputeHRV() {
        if (peak_intervals_.size() < 3) return;
        float mean = 0;
        for (float v : peak_intervals_) mean += v;
        mean /= static_cast<float>(peak_intervals_.size());

        float var = 0;
        for (float v : peak_intervals_) {
            float diff = v - mean;
            var += diff * diff;
        }
        hrv_ = std::sqrt(var / static_cast<float>(peak_intervals_.size()));
    }

    void ComputeQuality() {
        if (peak_intervals_.size() < 5) { quality_ = 0.0f; return; }
        // Qualidade baseada na consistência dos intervalos
        float mean = 0;
        for (float v : peak_intervals_) mean += v;
        mean /= static_cast<float>(peak_intervals_.size());

        float max_dev = 0;
        for (float v : peak_intervals_) {
            float dev = std::abs(v - mean) / mean;
            if (dev > max_dev) max_dev = dev;
        }
        // Qualidade alta = baixa variação relativa
        quality_ = std::max(0.0f, 1.0f - max_dev * 2.0f);
    }
};

} // namespace arboris::rppg
