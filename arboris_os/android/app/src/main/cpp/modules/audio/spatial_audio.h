// =============================================================================
// ARBORIS AI OS — MOTOR DE SÍNTESE E ÁUDIO ESPACIAL
// Inicializa o AAudio Stream de baixíssima latência e sintetiza som estéreo 3D.
// =============================================================================
#pragma once

#include <aaudio/AAudio.h>
#include <atomic>
#include <cmath>

namespace arboris::audio {

class SpatialAudioEngine {
public:
    static SpatialAudioEngine& Instance();

    bool Initialize();
    void Shutdown();

    void SetActive(bool active) { active_.store(active, std::memory_order_release); }
    bool IsActive() const { return active_.load(std::memory_order_acquire); }

    // Callback de renderização de áudio para o AAudio
    static aaudio_data_callback_result_t AudioCallback(
        AAudioStream* stream,
        void* userData,
        void* audioData,
        int32_t numFrames
    );

private:
    SpatialAudioEngine() = default;
    ~SpatialAudioEngine() = default;
    SpatialAudioEngine(const SpatialAudioEngine&) = delete;
    SpatialAudioEngine& operator=(const SpatialAudioEngine&) = delete;

    void ProcessAudio(float* outputBuffer, int32_t numFrames);

    std::atomic<bool> active_{false};
    AAudioStream* stream_{nullptr};

    // Rastreamento de fase para as 3 fontes senoidais orbitantes (Atlas, Aurelia, Solen)
    double phase_[3]{0.0, 0.0, 0.0};
    
    // Frequência amostral (Hz)
    int32_t sample_rate_{48000};
};

} // namespace arboris::audio
