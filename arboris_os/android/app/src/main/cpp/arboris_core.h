// =============================================================================
// ARBORIS AI OS — CABEÇALHO DO NÚCLEO SOBERANO
// Definições centrais, tipos opacos e macros de exportação JNI.
// =============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <atomic>
#include <android/log.h>
#include <android/hardware_buffer.h>

// ---------------------------------------------------------------------------
// Macros de Log Soberanas
// ---------------------------------------------------------------------------
#define ARBORIS_TAG "ArborisCore"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  ARBORIS_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN,  ARBORIS_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, ARBORIS_TAG, __VA_ARGS__)
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, ARBORIS_TAG, __VA_ARGS__)

// ---------------------------------------------------------------------------
// Macro de Exportação JNI — Visibilidade Forçada
// ---------------------------------------------------------------------------
#define JNI_EXPORT __attribute__((visibility("default"))) __attribute__((used))

// ---------------------------------------------------------------------------
// Handle Opaco do Kernel — Nenhum ponteiro bruto exposto ao JNI
// ---------------------------------------------------------------------------
using ArborisHandle = int64_t;
constexpr ArborisHandle ARBORIS_INVALID_HANDLE = -1;

// ---------------------------------------------------------------------------
// Configuração do Frame Pipeline
// ---------------------------------------------------------------------------
struct ArborisFrameConfig {
    uint32_t width;
    uint32_t height;
    uint32_t format;         // AHARDWAREBUFFER_FORMAT_*
    uint64_t usage;          // AHARDWAREBUFFER_USAGE_*
    uint32_t target_fps;     // 120 para o pipeline soberano
};

// ---------------------------------------------------------------------------
// Estado Atômico do Daemon (Lock-Free)
// ---------------------------------------------------------------------------
enum class DaemonState : uint32_t {
    DORMANT     = 0,   // Pré-inicialização
    AWAKENING   = 1,   // Sequência de Despertar ativa
    SOVEREIGN   = 2,   // Operação plena — Kernel ativo
    CRYSTALLIZING = 3, // Gravando memórias em SKILL.md
    FATAL       = 255  // Falha irrecuperável
};

// ---------------------------------------------------------------------------
// Estrutura Central do Kernel Arboris
// ---------------------------------------------------------------------------
class ArborisKernel {
public:
    static ArborisKernel& Instance();

    // Ciclo de vida do Daemon
    ArborisHandle Initialize();
    void          Tick(ArborisHandle handle, float delta_time_ms);
    void          Shutdown(ArborisHandle handle);

    // Pipeline de Visão Zero-Copy
    bool AttachCameraSurface(AHardwareBuffer* buffer);
    void DetachCameraSurface();

    // Estado
    DaemonState GetState() const { return state_.load(std::memory_order_acquire); }

private:
    ArborisKernel() = default;
    ~ArborisKernel() = default;
    ArborisKernel(const ArborisKernel&) = delete;
    ArborisKernel& operator=(const ArborisKernel&) = delete;

    std::atomic<DaemonState> state_{DaemonState::DORMANT};
    std::atomic<ArborisHandle> active_handle_{ARBORIS_INVALID_HANDLE};
    AHardwareBuffer* camera_buffer_{nullptr};

    // Contador de handles para isolamento Zero-Trust
    std::atomic<int64_t> handle_counter_{0};

    ArborisHandle GenerateHandle();
    bool          ValidateHandle(ArborisHandle handle) const;
};
