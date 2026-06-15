// =============================================================================
// ARBORIS AI OS — IMPLEMENTAÇÃO DO NÚCLEO SOBERANO
// Singleton do Kernel, ciclo de vida do Daemon e validação Zero-Trust.
// =============================================================================
#include "arboris_core.h"
#include "modules/rppg/rppg.h"
#include "modules/gopher_mcp/gopher_mcp.h"
#include "modules/turboquant/turboquant.h"
#include "modules/smallkv/smallkv.h"
#include "cortex/ArborisLettaMemory.h"
#include "vulkan/vulkan_context.h"
#include "hardware/imu_sensor.h"
#include "modules/audio/spatial_audio.h"

#include <chrono>
#include <thread>


namespace arboris::core { // Fixed namespace from what was in original file (it was missing it or using different one)
// wait, looking at original file:
// namespace arboris::core is NOT there. It was just global. 
// Let me check arboris_core.h
}

// ---------------------------------------------------------------------------
// Singleton Thread-Safe (Meyers' Singleton — Garantido pelo C++11+)
// ---------------------------------------------------------------------------
ArborisKernel& ArborisKernel::Instance() {
    static ArborisKernel instance;
    return instance;
}

// ---------------------------------------------------------------------------
// Geração de Handle Opaco — Monotonicamente Crescente
// ---------------------------------------------------------------------------
ArborisHandle ArborisKernel::GenerateHandle() {
    return handle_counter_.fetch_add(1, std::memory_order_relaxed) + 1;
}

// ---------------------------------------------------------------------------
// Validação Zero-Trust: Rejeita handles inválidos ou expirados
// ---------------------------------------------------------------------------
bool ArborisKernel::ValidateHandle(ArborisHandle handle) const {
    if (handle <= 0 || handle == ARBORIS_INVALID_HANDLE) {
        LOGE("[ZERO-TRUST] Handle inválido rejeitado: %lld",
             static_cast<long long>(handle));
        return false;
    }
    ArborisHandle current = active_handle_.load(std::memory_order_acquire);
    if (handle != current) {
        LOGE("[ZERO-TRUST] Handle %lld não corresponde ao ativo %lld",
             static_cast<long long>(handle), static_cast<long long>(current));
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// INICIALIZAÇÃO — Sequência de Despertar
// ---------------------------------------------------------------------------
ArborisHandle ArborisKernel::Initialize() {
    DaemonState expected = DaemonState::DORMANT;
    if (!state_.compare_exchange_strong(expected, DaemonState::AWAKENING,
                                        std::memory_order_acq_rel)) {
        LOGW("[KERNEL] Initialize chamado em estado não-DORMANT: %u",
             static_cast<uint32_t>(expected));
        return active_handle_.load(std::memory_order_acquire);
    }

    LOGI("═══════════════════════════════════════════════");
    LOGI("  ARBORIS AI OS — SEQUÊNCIA DE DESPERTAR");
    LOGI("═══════════════════════════════════════════════");

    // 1. Inicializar subsistema de biometria rPPG
    LOGI("[INIT 1/5] Inicializando rppg (biometria rPPG)...");
    arboris::rppg::Initialize();

    // 2. Inicializar protocolo MCP (Confiança Zero)
    LOGI("[INIT 2/5] Inicializando gopher-mcp (protocolo MCP)...");
    arboris::mcp::Initialize();

    // 2.5 Injetar Memória Eterna
    LOGI("[INIT 2.5/5] Despertando Memória Eterna (Letta)...");
    arboris::cortex::ArborisLettaMemory::Instance().Boot();

    // 3. Inicializar compressão KV Cache
    LOGI("[INIT 3/5] Inicializando TurboQuant (compressão KV)...");
    arboris::turboquant::Initialize();

    // 4. Inicializar cache de recall
    LOGI("[INIT 4/5] Inicializando SmallKV (cache de recall)...");
    arboris::smallkv::Initialize();

    // 5. Inicializar parser de memória eterna
    LOGI("[INIT 5/5] Inicializando md4c (memória eterna SKILL.md)...");
    arboris::md4c::Initialize();

    // 6. Inicializar telemetria de movimento nativa (Bússola GAIA 3D)
    LOGI("[INIT 6/6] Inicializando ImuSensor (telemetria 3D)...");
    arboris::hardware::ImuSensor::Instance().Initialize();

    // 7. Inicializar o Motor de Áudio Espacial Nativo (AAudio)
    LOGI("[INIT 7/7] Inicializando SpatialAudioEngine (áudio espacial 3D)...");
    arboris::audio::SpatialAudioEngine::Instance().Initialize();

    // Gerar handle opaco para a sessão
    ArborisHandle handle = GenerateHandle();
    active_handle_.store(handle, std::memory_order_release);

    state_.store(DaemonState::SOVEREIGN, std::memory_order_release);
    LOGI("═══════════════════════════════════════════════");
    LOGI("  ARBORIS AI OS — SOBERANIA ATINGIDA [H:%lld]",
         static_cast<long long>(handle));
    LOGI("═══════════════════════════════════════════════");

    return handle;
}

// ---------------------------------------------------------------------------
// TICK — Ciclo Principal do Daemon (chamado pelo ForegroundService)
// ---------------------------------------------------------------------------
void ArborisKernel::Tick(ArborisHandle handle, float delta_time_ms) {
    if (!ValidateHandle(handle)) return;

    DaemonState current = state_.load(std::memory_order_acquire);
    if (current != DaemonState::SOVEREIGN) {
        LOGW("[TICK] Kernel não está SOVEREIGN. Estado atual: %u",
             static_cast<uint32_t>(current));
        return;
    }

    // Pipeline proativo: sensores → anomalia → MCP → ação
    arboris::rppg::ProcessFrame(delta_time_ms);
    arboris::mcp::Poll(delta_time_ms);
    arboris::turboquant::CompactIfNeeded();
}

// ---------------------------------------------------------------------------
// SHUTDOWN — Cristalização e Hibernação
// ---------------------------------------------------------------------------
void ArborisKernel::Shutdown(ArborisHandle handle) {
    if (!ValidateHandle(handle)) return;

    LOGI("[KERNEL] Iniciando cristalização de memórias...");
    state_.store(DaemonState::CRYSTALLIZING, std::memory_order_release);

    // Cristalizar memórias de recall em SKILL.md antes de morrer
    arboris::audio::SpatialAudioEngine::Instance().Shutdown();
    arboris::hardware::ImuSensor::Instance().Shutdown();
    arboris::md4c::CrystallizeRecallMemories();
    arboris::smallkv::Flush();
    arboris::turboquant::Shutdown();
    arboris::mcp::Shutdown();
    arboris::rppg::Shutdown();

    DetachCameraSurface();

    active_handle_.store(ARBORIS_INVALID_HANDLE, std::memory_order_release);
    state_.store(DaemonState::DORMANT, std::memory_order_release);

    LOGI("[KERNEL] Arboris OS hibernou com sucesso.");
}

// ---------------------------------------------------------------------------
// PIPELINE DE VISÃO — Anexação Zero-Copy de Câmera
// ---------------------------------------------------------------------------
bool ArborisKernel::AttachCameraSurface(AHardwareBuffer* buffer) {
    if (!buffer) {
        LOGE("[VISION] AHardwareBuffer nulo recebido. Rejeitando.");
        return false;
    }

    // Desanexar buffer anterior se existir
    DetachCameraSurface();

    // Adquirir referência ao buffer (incrementa ref count)
    AHardwareBuffer_acquire(buffer);
    camera_buffer_ = buffer;

    // Extrair descrição do buffer para validação
    AHardwareBuffer_Desc desc;
    AHardwareBuffer_describe(buffer, &desc);

    static uint32_t attach_log_count = 0;
    if (attach_log_count++ % 150 == 0) {
        LOGD("[VISION] Câmera anexada (amostra): %ux%u fmt=%u usage=0x%llx",
             desc.width, desc.height, desc.format,
             static_cast<unsigned long long>(desc.usage));
    }

    // Passar buffer para rppg para extração biométrica
    arboris::rppg::AttachHardwareBuffer(buffer);

    // Enfileirar para o pipeline Vulkan (Zero-Copy)
    arboris::vulkan::VulkanContext::Instance().EnqueueCameraBuffer(buffer);

    return true;
}

void ArborisKernel::DetachCameraSurface() {
    if (camera_buffer_) {
        arboris::rppg::DetachHardwareBuffer();
        AHardwareBuffer_release(camera_buffer_);
        camera_buffer_ = nullptr;
        static uint32_t detach_log_count = 0;
        if (detach_log_count++ % 150 == 0) {
            LOGD("[VISION] Câmera desanexada (amostra).");
        }
    }
}
