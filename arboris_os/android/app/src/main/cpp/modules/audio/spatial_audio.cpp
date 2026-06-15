// =============================================================================
// ARBORIS AI OS — MOTOR DE SÍNTESE E ÁUDIO ESPACIAL
// Síntese de som estéreo 3D em tempo real baseada nos peers da Rede Gaia.
// =============================================================================
#include "spatial_audio.h"
#include <android/log.h>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define AUDIO_TAG "ArborisAudio"
#define LOG_AUDIO(...) __android_log_print(ANDROID_LOG_INFO, AUDIO_TAG, __VA_ARGS__)
#define LOG_AUDIO_ERROR(...) __android_log_print(ANDROID_LOG_ERROR, AUDIO_TAG, __VA_ARGS__)

namespace arboris::audio {

// Estruturas correspondentes ao FFI de arboris_ffi_bridge.cpp
struct alignas(8) GaiaPeer {
    int64_t id;
    char name[16];
    float x;
    float y;
    float z;
    float resonance;
};

struct alignas(8) GaiaNetworkState {
    uint32_t peerCount;
    GaiaPeer peers[12];
};

// Declaração externa do buffer binário global da Rede Gaia
extern "C" GaiaNetworkState g_gaia_network_state;

SpatialAudioEngine& SpatialAudioEngine::Instance() {
    static SpatialAudioEngine instance;
    return instance;
}

bool SpatialAudioEngine::Initialize() {
    LOG_AUDIO("[AUDIO] Inicializando SpatialAudioEngine via AAudio NDK...");

    if (stream_ != nullptr) {
        LOG_AUDIO("[AUDIO] AAudio stream já ativo. Reiniciando...");
        Shutdown();
    }

    AAudioStreamBuilder* builder = nullptr;
    aaudio_result_t result = AAudio_createStreamBuilder(&builder);
    if (result != AAUDIO_OK || builder == nullptr) {
        LOG_AUDIO_ERROR("[AUDIO] Falha ao criar AAudio stream builder: %d", result);
        return false;
    }

    // Configuração do fluxo de saída de baixíssima latência
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(builder, 2); // Estéreo
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(builder, AudioCallback, this);

    result = AAudioStreamBuilder_openStream(builder, &stream_);
    AAudioStreamBuilder_delete(builder);

    if (result != AAUDIO_OK || stream_ == nullptr) {
        LOG_AUDIO_ERROR("[AUDIO] Falha ao abrir AAudio stream: %d", result);
        return false;
    }

    // Recupera a taxa de amostragem configurada pelo hardware
    sample_rate_ = AAudioStream_getSampleRate(stream_);
    LOG_AUDIO("[AUDIO] AAudio Stream aberto com sucesso. Frequência amostral real: %d Hz", sample_rate_);

    // Inicia a execução do thread de áudio de segundo plano
    result = AAudioStream_requestStart(stream_);
    if (result != AAUDIO_OK) {
        LOG_AUDIO_ERROR("[AUDIO] Falha ao iniciar AAudio stream playback: %d", result);
        AAudioStream_close(stream_);
        stream_ = nullptr;
        return false;
    }

    active_.store(true, std::memory_order_release);
    LOG_AUDIO("[AUDIO] ═══ SÍNTESE ESPACIAL ATIVA (AAudio) ═══");
    return true;
}

void SpatialAudioEngine::Shutdown() {
    LOG_AUDIO("[AUDIO] Desligando SpatialAudioEngine...");
    active_.store(false, std::memory_order_release);

    if (stream_ != nullptr) {
        AAudioStream_requestStop(stream_);
        AAudioStream_close(stream_);
        stream_ = nullptr;
        LOG_AUDIO("[AUDIO] AAudio Stream liberado.");
    }
}

aaudio_data_callback_result_t SpatialAudioEngine::AudioCallback(
    AAudioStream* stream,
    void* userData,
    void* audioData,
    int32_t numFrames
) {
    auto* engine = static_cast<SpatialAudioEngine*>(userData);
    engine->ProcessAudio(static_cast<float*>(audioData), numFrames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void SpatialAudioEngine::ProcessAudio(float* outputBuffer, int32_t numFrames) {
    // Inicializa o buffer estéreo com silêncio absoluto para evitar ruidos de buffer lixo
    for (int32_t i = 0; i < numFrames * 2; ++i) {
        outputBuffer[i] = 0.0f;
    }

    if (!active_.load(std::memory_order_acquire)) {
        return;
    }

    // Acessa o estado compartilhado dos peers em rede de forma lock-free
    const uint32_t count = g_gaia_network_state.peerCount;
    if (count == 0) return;

    // Frequências fundamentais de drone (Tônica, Quinta, Oitava)
    const double base_freqs[3] = { 110.0, 165.0, 220.0 };

    // Síntese aditiva estéreo espacial para cada peer ativo
    for (uint32_t p = 0; p < count && p < 3; ++p) {
        const auto& peer = g_gaia_network_state.peers[p];

        // 1. Distância tridimensional absoluta
        double dx = peer.x;
        double dy = peer.y;
        double dz = peer.z;
        double dist = std::sqrt(dx * dx + dy * dy + dz * dz);

        // 2. Atenuação por distância radial (Lei do inverso do quadrado)
        double intensity = 1.0 / (1.0 + dist * dist);
        
        // Modulação biológica pela ressonância
        double resonance = peer.resonance;
        double amp = 0.08 * intensity * resonance; // Volume seguro atenuado

        // 3. Panning Estéreo (Efeito de Direção Esquerda/Direita)
        double pan = 0.0;
        if (dist > 0.01) {
            pan = dx / dist; // Pan normalizado de -1.0 a 1.0
        }
        if (pan < -1.0) pan = -1.0;
        if (pan > 1.0) pan = 1.0;

        double left_gain = (1.0 - pan) / 2.0;
        double right_gain = (1.0 + pan) / 2.0;

        // 4. Modulação de frequência pela ressonância
        double freq = base_freqs[p] + (base_freqs[p] * 0.4 * resonance);

        // Incremento de fase com base no sample rate configurado
        double phase_increment = (2.0 * M_PI * freq) / static_cast<double>(sample_rate_);

        // 5. Escrita aditiva estéreo no buffer de áudio circular
        for (int32_t frame = 0; frame < numFrames; ++frame) {
            float sample = static_cast<float>(std::sin(phase_[p]));
            
            // Incrementar e envolver a fase para fluxo infinito sem distorção mecânica
            phase_[p] += phase_increment;
            if (phase_[p] >= 2.0 * M_PI) {
                phase_[p] -= 2.0 * M_PI;
            }

            // Injetar a amostra estéreo misturada
            outputBuffer[frame * 2]     += sample * static_cast<float>(amp * left_gain);  // L
            outputBuffer[frame * 2 + 1] += sample * static_cast<float>(amp * right_gain); // R
        }
    }
}

} // namespace arboris::audio
