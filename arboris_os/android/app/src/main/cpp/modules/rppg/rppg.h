// =============================================================================
// rppg — Fotopletismografia Remota (rPPG) via Visão Computacional
// Extração de sinais cardíacos a partir de frames de câmera Zero-Copy.
// =============================================================================
#pragma once

#include <cstdint>
#include <android/hardware_buffer.h>
#include "rppg_core.h"

namespace arboris::rppg {

// Resultado de um ciclo de processamento biométrico
struct BiometricPulse {
    float heart_rate_bpm;      // Frequência cardíaca estimada
    float hrv_sdnn_ms;         // Variabilidade (SDNN)
    float spo2_estimate;       // SpO2 estimado (0.0–1.0)
    float signal_quality;      // Qualidade do sinal (0.0–1.0)
    uint64_t timestamp_ns;     // Timestamp em nanosegundos
};

// Ciclo de vida
void Initialize();
void Shutdown();

// Pipeline Zero-Copy: recebe AHardwareBuffer direto da câmera
void AttachHardwareBuffer(AHardwareBuffer* buffer);
void DetachHardwareBuffer();

// Processamento por frame (chamado pelo Tick do Kernel)
void ProcessFrame(float delta_ms);

// Acesso ao último pulso biométrico extraído
const BiometricPulse& GetLatestPulse();

} // namespace arboris::rppg
