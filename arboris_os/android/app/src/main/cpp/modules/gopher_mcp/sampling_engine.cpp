// gopher-mcp — Sampling Engine (Translation Unit)
#include "gopher_mcp.h"

namespace arboris::mcp::sampling {

// Motor de amostragem para inversão de controle.
// Avalia condições de sensor e decide quando invocar sampling/createMessage.
static float accumulated_anomaly_score = 0.0f;

void ResetScore() {
    accumulated_anomaly_score = 0.0f;
}

void AccumulateScore(float delta) {
    accumulated_anomaly_score += delta;
    // Limitar acúmulo máximo
    if (accumulated_anomaly_score > 10.0f) {
        accumulated_anomaly_score = 10.0f;
    }
}

float GetScore() {
    return accumulated_anomaly_score;
}

void DecayScore(float delta_ms) {
    // Decaimento exponencial: score diminui 10% por segundo
    float decay = 1.0f - (0.1f * delta_ms / 1000.0f);
    if (decay < 0.0f) decay = 0.0f;
    accumulated_anomaly_score *= decay;
}

} // namespace arboris::mcp::sampling
