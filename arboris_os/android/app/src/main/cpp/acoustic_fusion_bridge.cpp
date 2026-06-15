#include <cmath>
#include <cstdint>
#include <algorithm>
#include <android/log.h>

#define ACOUSTIC_TAG "ArborisAI_Acoustic"

// Link externo para os símbolos consolidados no chassi anterior
extern "C" {
    void update_arboris_viscosity(float raw_omega, float raw_rms);
}

class AcousticFusionBridge {
public:
    // Processamento cirúrgico de janelas de áudio sem alocação no heap
    static void process_audio_frame(const int16_t* pcm_samples, uint32_t sample_count) {
        if (!pcm_samples || sample_count == 0) return;

        double square_sum = 0.0;
        int64_t zero_crossings = 0;
        int16_t previous_sample = pcm_samples[0];

        // Varredura linear em passo único de clock - otimizada pelo compilador para vetores NEON
        for (uint32_t i = 0; i < sample_count; ++i) {
            int16_t current_sample = pcm_samples[i];
            double normalized = current_sample / 32768.0;
            square_sum += normalized * normalized;

            // Estimador de frequência em tempo real via taxa de cruzamento por zero
            if ((current_sample >= 0 && previous_sample < 0) ||
                (current_sample < 0 && previous_sample >= 0)) {
                zero_crossings++;
            }
            previous_sample = current_sample;
        }

        // Extração contínua da raiz quadrada média instantânea
        float rms = std::sqrt(static_cast<float>(square_sum / sample_count));

        // Conversão da taxa de cruzamento por zero na frequência estimada aproximada
        // Equação: f = (ZeroCrossings * Taxa_Amostragem) / (2 * Total_Amostras)
        float estimated_omega = static_cast<float>(zero_crossings * 44100) /
                                (2.0f * static_cast<float>(sample_count));

        // Despacha os tensores escalares diretamente para o Push Constant do motor Vulkan
        update_arboris_viscosity(estimated_omega, rms);

        static uint32_t acoustic_log_count = 0;
        if (acoustic_log_count++ % 120 == 0) {
            __android_log_print(ANDROID_LOG_DEBUG, ACOUSTIC_TAG,
                "[ACOUSTIC] omega=%.1f rms=%.4f zero_crossings=%lld samples=%u",
                estimated_omega, rms, static_cast<long long>(zero_crossings), sample_count);
        }
    }
};

extern "C" {

// Ponto de entrada de altíssima frequência exposto para os drivers de áudio do Android NDK
__attribute__((visibility("default"))) __attribute__((used))
void submit_ndk_audio_buffer(const int16_t* buffer, int32_t size) {
    AcousticFusionBridge::process_audio_frame(buffer, static_cast<uint32_t>(size));
}

} // extern "C"
