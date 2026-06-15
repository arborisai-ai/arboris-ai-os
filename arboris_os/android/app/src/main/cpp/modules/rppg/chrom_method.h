// =============================================================================
// ARBORIS AI OS — Módulo YARPPG
// Algoritmo CHROM para extração de rPPG e filtragem biológica LTC
// =============================================================================
#pragma once

#include <cstdint>
#include <vector>
#include <numeric>
#include <algorithm>
#include <cmath>

namespace arboris::rppg {

struct ChromResult {
    float bpm = 0.0f;
    float liveness_confidence = 0.0f; // 0.0 a 1.0, 1.0 = alta confiança de vivacidade
    float pulse_amplitude = 0.0f;     // Amplitude instantânea do pulso
};

// Célula de Constante de Tempo Líquida (LTC) discretizada por Euler
class LtcFilterCell {
public:
    void Initialize(float initial_value, float tau_0 = 1.6f, float w_tau = 3.8f, float w_x = 0.96f, float b_x = 0.0f) {
        x_ = initial_value;
        tau_0_ = tau_0;
        w_tau_ = w_tau;
        w_x_ = w_x;
        b_x_ = b_x;
        initialized_ = true;
    }

    float Update(float input, float dt_sec) {
        if (!initialized_) {
            x_ = input;
            initialized_ = true;
            return x_;
        }

        // Função sigmoide da entrada: sig(I)
        float sig = 1.0f / (1.0f + std::exp(-input * 6.0f)); // Modulador de ganho dinâmico

        // Constante de tempo líquida dinâmica: tau(I) = tau_0 / (1 + w_tau * sig)
        float tau = tau_0_ / (1.0f + w_tau_ * sig);
        if (tau < 0.015f) tau = 0.015f; // Limite de estabilidade numérica de Nyquist

        // Função do estado alvo: f(I) = w_x * I + b_x
        float target_state = w_x_ * input + b_x_;

        // Integração de Euler: dx/dt = (-x + f(I)) / tau
        x_ = x_ + (dt_sec / tau) * (-x_ + target_state);

        return x_;
    }

private:
    float x_ = 0.0f;
    float tau_0_ = 1.6f;
    float w_tau_ = 3.8f;
    float w_x_ = 0.96f;
    float b_x_ = 0.0f;
    bool initialized_ = false;
};

class ChromMethod {
public:
    ChromMethod(int window_size = 90, float min_bpm = 45.0f, float max_bpm = 180.0f, int fps = 30);

    // Processa um buffer YUV e retorna o BPM e a confiança de vivacidade.
    ChromResult ProcessFrame(const uint8_t* y_plane,
                             const uint8_t* u_plane,
                             const uint8_t* v_plane,
                             int y_stride, int uv_stride,
                             int width, int height);

    // Processa médias de canais de cores pré-calculadas diretamente.
    ChromResult ProcessAverages(float r, float g, float b);

private:
    int window_size_;       // Número de frames a serem usados para a análise
    float min_bpm_;
    float max_bpm_;
    int fps_;

    std::vector<float> r_buffer_;
    std::vector<float> g_buffer_;
    std::vector<float> b_buffer_;

    // Célula recorrente LTC para filtragem de pulso biológico
    LtcFilterCell ltc_filter_;

    // Sinais temporários para as projeções de crominância do GGM
    std::vector<float> x_signal_buffer_;
    std::vector<float> y_signal_buffer_;
    
    // Extrai o componente verde da imagem YUV.
    float ExtractGreenChannelMean(const uint8_t* y_plane,
                                  const uint8_t* u_plane,
                                  const uint8_t* v_plane,
                                  int y_stride, int uv_stride,
                                  int width, int height);

    // Calcula o BPM usando detecção de picos com histerese
    float CalculateBPM(const std::vector<float>& signal);

    // Calcula a confiança de vivacidade baseada na regularidade e amplitude
    float CalculateLiveness(const std::vector<float>& signal);
    
    // Utilitário para desvio padrão (usado na fusão GGM)
    float CalculateStandardDeviation(const std::vector<float>& signal, float mean);
};

} // namespace arboris::rppg
