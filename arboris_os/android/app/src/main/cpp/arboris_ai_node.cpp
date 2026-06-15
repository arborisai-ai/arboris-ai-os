#include <jni.h>
#include <algorithm>
#include <cmath>
#include <atomic>
#include <android/log.h>

#define ARBORIS_AI_TAG "ArborisAI_Node"

// Bloco atômico alinhado para evitar conflitos de cache e data races entre threads
struct alignas(16) AtomicViscosityBlock {
    std::atomic<float> k{0.5f};
    std::atomic<float> ratio{0.0f};
    std::atomic<float> target_omega{0.0f};
    std::atomic<float> rms_amplitude{0.0f};
};

static AtomicViscosityBlock g_VolumeControlBlock;

// Estrutura clássica de compatibilidade de layout e linkagem com o renderizador Vulkan
struct alignas(16) ViscosityBlock {
    float k;
    float ratio;
    float target_omega;
    float rms_amplitude;
};

extern "C" {

// Grava escalares de forma thread-safe usando std::memory_order_release
__attribute__((visibility("default"))) __attribute__((used))
void update_arboris_viscosity(float raw_omega, float raw_rms) {
    const float alpha = 0.65f;
    const float beta = 0.45f;
    const float max_frequency_ceiling = 22000.0f;

    float dynamic_k = alpha * raw_rms + (beta * raw_omega) / max_frequency_ceiling;
    
    g_VolumeControlBlock.k.store(std::clamp(dynamic_k, 0.10f, 1.20f), std::memory_order_release);
    g_VolumeControlBlock.ratio.store(std::clamp(raw_rms * 1.5f, 0.0f, 1.0f), std::memory_order_release);
    g_VolumeControlBlock.target_omega.store(raw_omega, std::memory_order_release);
    g_VolumeControlBlock.rms_amplitude.store(raw_rms, std::memory_order_release);

    static uint32_t viscosity_log_count = 0;
    if (viscosity_log_count++ % 120 == 0) {
        __android_log_print(ANDROID_LOG_DEBUG, ARBORIS_AI_TAG,
            "[VISCOSITY] k=%.4f ratio=%.4f omega=%.1f rms=%.4f",
            g_VolumeControlBlock.k.load(std::memory_order_relaxed),
            g_VolumeControlBlock.ratio.load(std::memory_order_relaxed),
            g_VolumeControlBlock.target_omega.load(std::memory_order_relaxed),
            g_VolumeControlBlock.rms_amplitude.load(std::memory_order_relaxed));
    }
}

// Retorna o ponteiro para compatibilidade de layout direta no metal Vulkan
__attribute__((visibility("default"))) __attribute__((used))
const ViscosityBlock* get_arboris_viscosity_block() {
    return reinterpret_cast<const ViscosityBlock*>(&g_VolumeControlBlock);
}

// Cópia alinhada e síncrona com ordem de consistência Acquire
__attribute__((visibility("default"))) __attribute__((used))
void fetch_aligned_viscosity_data(float* out_k, float* out_ratio, float* out_omega, float* out_rms) {
    *out_k = g_VolumeControlBlock.k.load(std::memory_order_acquire);
    *out_ratio = g_VolumeControlBlock.ratio.load(std::memory_order_acquire);
    *out_omega = g_VolumeControlBlock.target_omega.load(std::memory_order_acquire);
    *out_rms = g_VolumeControlBlock.rms_amplitude.load(std::memory_order_acquire);
}

} // extern "C"
