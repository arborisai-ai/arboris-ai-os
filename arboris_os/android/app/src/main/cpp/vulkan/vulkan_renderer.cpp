// =============================================================================
// ARBORIS AI OS — Vulkan Renderer: Orquestrador do frame loop
// Integra Camera→rPPG→Mutator→4DGS→Present
// =============================================================================
#include "vulkan_context.h"
#include "../arboris_core.h"
#include "../camera/camera_engine.h"
#include "../modules/rppg/rppg_core.h" // Usar o novo rppg_core.h
#include "../ipc/splatbus_ipc.h"
#include "../hardware/hardware_triggers.h"

#include <atomic>
#include <cmath>
#include <chrono>

namespace arboris::vulkan {

// Forward declarations
rppg::RPPGResult GetLatestRppgResult();

// Forward declarations do pipeline
struct RppgPushConstants;
void DispatchRppgMutator(VkCommandBuffer cmd, const RppgPushConstants& pc);

// ---------------------------------------------------------------------------
// Estado global do Renderer
// ---------------------------------------------------------------------------
static struct {
    uint32_t frame_count = 0;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point last_frame_time;
    bool started = false;
    bool camera_started = false;
    rppg::RPPGResult latest_rppg_result; // Adicionado para armazenar o resultado rPPG
} g_renderer;

// ---------------------------------------------------------------------------
// Iniciar câmera e conectar ao pipeline biométrico
// ---------------------------------------------------------------------------
void StartCameraPipeline() {
    if (g_renderer.camera_started) return;
    LOGI("[RENDERER] Inicializando pipeline de câmera Kotlin (CFI Bypass). Câmera nativa NDK DESATIVADA.");
    g_renderer.camera_started = true;
}

// ---------------------------------------------------------------------------
// Parar câmera
// ---------------------------------------------------------------------------
void StopCameraPipeline() {
    if (!g_renderer.camera_started) return;
    g_renderer.camera_started = false;
    LOGI("[RENDERER] Pipeline de câmera Kotlin encerrado.");
}

// ---------------------------------------------------------------------------
// Render Frame: Pipeline completo Camera→rPPG→Mutator→Present
// ---------------------------------------------------------------------------
void RenderFrame() {
    auto& ctx = VulkanContext::Instance();
    if (!ctx.IsInitialized()) return;

    if (!g_renderer.started) {
        g_renderer.start_time = std::chrono::steady_clock::now();
        g_renderer.last_frame_time = g_renderer.start_time;
        g_renderer.started = true;

        // Iniciar pipeline de câmera no primeiro frame
        StartCameraPipeline();
    }

    // Processar eventos de sensor (contingência inercial)
    hardware::HardwareTriggers::Instance().ProcessSensorEvents();

    // DrawFrame (agora lê biometria dos atomics internos, que são atualizados pelo RPPGCore)
    ctx.DrawFrame(GetLatestRppgResult());

    g_renderer.frame_count++;
}

// ---------------------------------------------------------------------------
// Acesso direto ao resultado rPPG mais recente (para push constants)
// ---------------------------------------------------------------------------
rppg::RPPGResult GetLatestRppgResult() {
    return rppg::RPPGCore::Instance().GetLatestResult();
}

} // namespace arboris::vulkan
