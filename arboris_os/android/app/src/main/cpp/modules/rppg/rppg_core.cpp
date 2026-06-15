// =============================================================================
// ARBORIS AI OS — Módulo YARPPG Core Implementação
// =============================================================================
#include "rppg_core.h"
#include "ltc_network.h"
#include <android/log.h>

#define LOGI(fmt, ...) ((void)__android_log_print(ANDROID_LOG_INFO, "RPPGCore", fmt, ##__VA_ARGS__))
#define LOGW(fmt, ...) ((void)__android_log_print(ANDROID_LOG_WARN, "RPPGCore", fmt, ##__VA_ARGS__))
#define LOGE(fmt, ...) ((void)__android_log_print(ANDROID_LOG_ERROR, "RPPGCore", fmt, ##__VA_ARGS__))

extern "C" {
struct alignas(4) FaceState {
    float x;
    float y;
    float size;
    uint32_t tracked;
};
extern FaceState g_face_state;

struct alignas(4) FaceTrackerConfig {
    uint32_t u_min;
    uint32_t u_max;
    uint32_t v_min;
    uint32_t v_max;
    float lti_inertia;
    uint32_t stride;
};
extern FaceTrackerConfig g_face_tracker_config;
}

namespace arboris::rppg {

RPPGCore& RPPGCore::Instance() {
    static RPPGCore instance;
    return instance;
}

bool RPPGCore::Initialize(int window_size, float min_bpm, float max_bpm, int fps) {
    if (is_initialized_) {
        LOGW("RPPGCore: Já inicializado. Ignorando dupla inicialização.");
        return true;
    }
    chrom_method_ = ChromMethod(window_size, min_bpm, max_bpm, fps);
    
    // Inicialização da malha Liquid Time Constant (LTC)
    ai::arboris::os::rppg::LTCNetwork::Instance().Initialize(0.5f, 10.0f);
    
    is_initialized_ = true;
    LOGI("RPPGCore: Inicializado com sucesso.");
    return true;
}

void RPPGCore::Shutdown() {
    if (!is_initialized_) return;
    is_initialized_ = false;
    LOGI("RPPGCore: Encerrado.");
}

bool RPPGCore::ProcessCameraFrame(const uint8_t* y_plane,
                                  const uint8_t* u_plane,
                                  const uint8_t* v_plane,
                                  int y_stride, int uv_stride,
                                  int u_pixel_stride, int v_pixel_stride,
                                  int width, int height) {
    if (!is_initialized_) {
        LOGE("RPPGCore: Tentativa de processar frame sem inicialização.");
        return false;
    }

    // --- Rastreamento de Face (Head-Tracking) Centroid ---
    double skin_sum_x = 0.0;
    double skin_sum_y = 0.0;
    uint32_t skin_pixels_count = 0;
    uint32_t total_scanned = 0;

    // Usar stride configurável dinamicamente (CPU control)
    int stride = g_face_tracker_config.stride > 0 ? g_face_tracker_config.stride : 8;
    for (int y = 0; y < height; y += stride) {
        for (int x = 0; x < width; x += stride) {
            uint8_t y_val = y_plane[y * y_stride + x];
            
            // Subamostragem 4:2:0 do NDK
            int uv_x = x / 2;
            int uv_y = y / 2;
            uint8_t u_val = u_plane[uv_y * uv_stride + uv_x * u_pixel_stride];
            uint8_t v_val = v_plane[uv_y * uv_stride + uv_x * v_pixel_stride];

            total_scanned++;

            // Filtro robusto de tons de pele humana em YUV calibrável dinamicamente
            if (u_val >= g_face_tracker_config.u_min && u_val <= g_face_tracker_config.u_max &&
                v_val >= g_face_tracker_config.v_min && v_val <= g_face_tracker_config.v_max) {
                skin_sum_x += x;
                skin_sum_y += y;
                skin_pixels_count++;
            }
        }
    }

    float target_x = 0.0f;
    float target_y = 0.0f;

    if (skin_pixels_count > 10) { // Limiar mínimo de pixels para evitar falsos positivos
        // Calcular o centroide geométrico da face
        double cx = skin_sum_x / skin_pixels_count;
        double cy = skin_sum_y / skin_pixels_count;

        // Normalizar as coordenadas em relação ao centro da tela (-1.0f a 1.0f)
        // Normalizar e Remapear eixos em O(1) para compensar a orientação física de 270 graus
        // e o espelhamento da câmera frontal nativa no hardware Android.
        float x_norm = static_cast<float>(cx) / width;
        float y_norm = static_cast<float>(cy) / height;

        // Rotação de 270 graus com espelhamento horizontal frontal
        // Mapeia o Y do sensor para o X de tela normalizado [-1, 1]
        // Mapeia o X do sensor para o Y de tela normalizado [-1, 1]
        float target_x = (y_norm - 0.5f) * 2.0f;
        float target_y = (x_norm - 0.5f) * 2.0f;
        float target_size = static_cast<float>(skin_pixels_count) / static_cast<float>(total_scanned);

        // Filtro LTI inercial de amortecimento cinético dinâmico
        float lti_inertia = g_face_tracker_config.lti_inertia;
        if (lti_inertia < 0.0f) lti_inertia = 0.0f;
        if (lti_inertia > 0.99f) lti_inertia = 0.99f;
        float lti_gain = 1.0f - lti_inertia;

        g_face_state.x = g_face_state.x * lti_inertia + target_x * lti_gain;
        g_face_state.y = g_face_state.y * lti_inertia + target_y * lti_gain;
        g_face_state.size = g_face_state.size * lti_inertia + target_size * lti_gain;
        g_face_state.tracked = 1;
    } else {
        // Decair suavemente para o centro se a face for perdida
        g_face_state.x = g_face_state.x * 0.90f;
        g_face_state.y = g_face_state.y * 0.90f;
        g_face_state.size = g_face_state.size * 0.90f;
        g_face_state.tracked = 0;
    }

    // Executar o algoritmo CHROM
    ChromResult chrom_res = chrom_method_.ProcessFrame(y_plane,
                                                      u_plane,
                                                      v_plane,
                                                      y_stride, uv_stride,
                                                      width, height);

    // Calcular delta de movimento para inferência do LTC
    float dx = target_x - g_face_state.x;
    float dy = target_y - g_face_state.y;
    float movement_delta = std::sqrt(dx*dx + dy*dy) * 100.0f; // Escalar
    
    // Processar a amplitude pelo nó LTC
    float stabilized_amplitude = ai::arboris::os::rppg::LTCNetwork::Instance().InferPulseAmplitude(
        chrom_res.pulse_amplitude, 
        1000.0f / 30.0f, // Supondo ~30 fps para o delta_time 
        movement_delta
    );

    RPPGResult rppg_res;
    rppg_res.bpm = chrom_res.bpm;
    rppg_res.liveness_confidence = chrom_res.liveness_confidence;
    rppg_res.signal_quality = chrom_res.pulse_amplitude; // Pulso real instantâneo
    rppg_res.pulse_amplitude = stabilized_amplitude;     // Pulso lido e estabilizado pela membrana LTC
    rppg_res.spo2_estimate = 0.0f; // Placeholder
    latest_result_ = rppg_res; // Cache para acesso direto via GetLatestResult()

    // Notificar o callback (se registrado)
    if (result_callback_) {
        result_callback_(rppg_res);
        return true; // Frame processado e callback notificado
    }
    
    LOGW("RPPGCore: Nenhum callback de resultado registrado. Resultado gerado, mas não entregue.");
    return false; // Nenhum callback para entregar o resultado
}

void RPPGCore::SetResultCallback(RPPGCallback callback) {
    result_callback_ = callback;
    LOGI("RPPGCore: Callback de resultado rPPG registrado.");
}

bool RPPGCore::ProcessFrameAverages(float r, float g, float b, float faceX, float faceY, float faceSize, bool faceDetected) {
    if (!is_initialized_) {
        LOGE("RPPGCore: Tentativa de processar médias de cores sem inicialização.");
        return false;
    }

    float target_x = 0.0f;
    float target_y = 0.0f;

    // 1. Rastreamento de Face (LTI Inertia)
    if (faceDetected) {
        // Rotação de 270 graus com espelhamento horizontal frontal
        target_x = (faceY - 0.5f) * 2.0f;
        target_y = (faceX - 0.5f) * 2.0f;
        float target_size = faceSize;

        // Inércia LTI de segunda ordem rebaixada para 0.75f por decreto do Arquiteto
        float lti_inertia = 0.75f;
        float lti_gain = 1.0f - lti_inertia;

        g_face_state.x = g_face_state.x * lti_inertia + target_x * lti_gain;
        g_face_state.y = g_face_state.y * lti_inertia + target_y * lti_gain;
        g_face_state.size = g_face_state.size * lti_inertia + target_size * lti_gain;
        g_face_state.tracked = 1;
    } else {
        // Decair suavemente para o centro se a face for perdida
        g_face_state.x = g_face_state.x * 0.90f;
        g_face_state.y = g_face_state.y * 0.90f;
        g_face_state.size = g_face_state.size * 0.90f;
        g_face_state.tracked = 0;

        // Doutrina Zero-Copy: Preservação estrita do histórico de crominância
        RPPGResult rppg_res;
        rppg_res.bpm = 0.0f;
        rppg_res.liveness_confidence = 0.0f;
        rppg_res.signal_quality = 0.0f;
        rppg_res.pulse_amplitude = -999.0f; // Sinalizador inercial para o HUD
        rppg_res.spo2_estimate = 0.0f;
        latest_result_ = rppg_res;

        if (result_callback_) {
            result_callback_(rppg_res);
            return true;
        }
        return false;
    }

    // 2. Executar o algoritmo CHROM unificado
    ChromResult chrom_res = chrom_method_.ProcessAverages(r, g, b);

    // 3. Amortecimento de Tempo Líquido (LTC)
    float dx = target_x - g_face_state.x;
    float dy = target_y - g_face_state.y;
    float movement_delta = std::sqrt(dx*dx + dy*dy) * 100.0f;
    
    float stabilized_amplitude = ai::arboris::os::rppg::LTCNetwork::Instance().InferPulseAmplitude(
        chrom_res.pulse_amplitude, 
        1000.0f / 30.0f, 
        movement_delta
    );

    RPPGResult rppg_res;
    rppg_res.bpm = chrom_res.bpm;
    rppg_res.liveness_confidence = chrom_res.liveness_confidence;
    rppg_res.signal_quality = chrom_res.pulse_amplitude;

    // Veredito SOBERANO: Se vivacidade colapsar abaixo de 0.85f, destrói o Alpha
    if (chrom_res.liveness_confidence < 0.85f) {
        rppg_res.pulse_amplitude = -999.0f;
    } else {
        rppg_res.pulse_amplitude = stabilized_amplitude;
    }
    rppg_res.spo2_estimate = 0.98f;
    latest_result_ = rppg_res;

    // Notificar o callback (SetResultCallback atualiza VulkanContext e g_renderer)
    if (result_callback_) {
        result_callback_(rppg_res);
        return true;
    }
    return false;
}

} // namespace arboris::rppg
