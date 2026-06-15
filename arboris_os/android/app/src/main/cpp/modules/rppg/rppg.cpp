// =============================================================================
// rppg — Fotopletismografia Remota (rPPG) via Visão Computacional
// Extração de sinais cardíacos a partir de frames de câmera Zero-Copy.
// =============================================================================
#include "rppg.h"
#include "rppg_core.h"

namespace arboris::rppg {


// Ciclo de vida
void Initialize() {
    RPPGCore::Instance().Initialize(60, 45.0f, 180.0f, 30);
}

void Shutdown() {
    RPPGCore::Instance().Shutdown();
}

// Pipeline Zero-Copy: recebe AHardwareBuffer direto da câmera
void AttachHardwareBuffer(AHardwareBuffer* buffer) {
    // This is handled by RPPGCore through the CameraEngine path
}

void DetachHardwareBuffer() {
    // This is handled by RPPGCore through the CameraEngine path
}

// Processamento por frame (chamado pelo Tick do Kernel)
// Note: In the current architecture, high-frequency processing is done 
// via CameraEngine -> RPPGCore::ProcessCameraFrame.
void ProcessFrame(float /* delta_ms */) {
    // No-op: RPPGCore is updated in the CameraEngine callback.
}

// Acesso ao último pulso biométrico extraído
const BiometricPulse& GetLatestPulse() {
    static BiometricPulse last_pulse;
    const auto& res = RPPGCore::Instance().GetLatestResult();
    
    last_pulse.heart_rate_bpm = res.bpm;
    last_pulse.signal_quality = res.signal_quality; // Mapeia a amplitude real do pulso instantâneo
    last_pulse.spo2_estimate = res.spo2_estimate;
    last_pulse.hrv_sdnn_ms = 0.0f; // Not yet implemented in ChromMethod
    last_pulse.timestamp_ns = 0;   // Not yet implemented
    
    return last_pulse;
}

} // namespace arboris::rppg
