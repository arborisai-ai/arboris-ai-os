// =============================================================================
// ARBORIS AI OS — Módulo YARPPG Core
// Interface principal para extração de rPPG e biometria de vivacidade.
// =============================================================================
#pragma once

#include "chrom_method.h"
#include <cstdint>
#include <functional>

namespace arboris::rppg {

struct RPPGResult {
    float bpm = 0.0f;
    float liveness_confidence = 0.0f;
    float spo2_estimate = 0.0f;
    float signal_quality = 0.0f;
    float pulse_amplitude = 0.0f;  // Amplitude instantânea do pulso
};

// Callback para resultados do rPPG
using RPPGCallback = std::function<void(const RPPGResult& result)>;

class RPPGCore {
public:
    static RPPGCore& Instance();

    // Inicializa o core rPPG com configurações.
    bool Initialize(int window_size, float min_bpm, float max_bpm, int fps);
    void Shutdown();

    // Processa um frame de câmera (YUV_420_888).
    // Retorna true se o processamento foi bem-sucedido e um resultado foi gerado.
    bool ProcessCameraFrame(const uint8_t* y_plane,
                            const uint8_t* u_plane,
                            const uint8_t* v_plane,
                            int y_stride, int uv_stride,
                            int u_pixel_stride, int v_pixel_stride,
                            int width, int height);

    // Processa médias de canais de cores pré-calculadas diretamente e executa rastreamento.
    bool ProcessFrameAverages(float r, float g, float b, float faceX, float faceY, float faceSize, bool faceDetected);

    // Registra um callback para receber os resultados do rPPG.
    void SetResultCallback(RPPGCallback callback);

    // Acesso direto ao último resultado (para push constants Vulkan)
    RPPGResult GetLatestResult() const { return latest_result_; }

private:
    RPPGCore() = default;
    ~RPPGCore() = default;
    RPPGCore(const RPPGCore&) = delete;
    RPPGCore& operator=(const RPPGCore&) = delete;

    ChromMethod chrom_method_;
    RPPGCallback result_callback_;
    bool is_initialized_ = false;
    RPPGResult latest_result_;
};

} // namespace arboris::rppg
