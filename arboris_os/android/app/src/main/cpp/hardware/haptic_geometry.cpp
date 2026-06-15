#include "haptic_geometry.h"
#include "hardware_triggers.h"
#include <algorithm>
#include <cmath>

namespace arboris::hardware {

// Modula o Choque de Dirac baseado na distância das geometrias SDF
void apply_dirac_shock_wave(ConstructMaterial material, float sdf_distance) {
    static float last_frequency = 0.0f;
    float target_frequency = 230.0f; // Baseline Aurealis
    
    if (material == ConstructMaterial::MercuryLiquid) {
        // Simulação de resistência magnética fluida (180Hz - 240Hz)
        float proximity_factor = std::clamp(1.0f / (sdf_distance + 0.001f), 0.0f, 10.0f);
        target_frequency = 180.0f + (proximity_factor * 6.0f);
    } else if (material == ConstructMaterial::SolidEter) {
        // SolidEter (ID: 1) - Cristalização Vítrea Sólida (232 Vpp a 230 Hz)
        HardwareTriggers::Instance().FireDiracPulse({230.0f, 1.0f, 50});
        last_frequency = 230.0f;
        return;
    }

    // Doutrina Antiautomação: Throttling de JNI nativo para evitar estouro de bionic/libc
    if (std::abs(target_frequency - last_frequency) > 2.0f) {
        // Dispara o pulso de Dirac físico modulado
        HardwareTriggers::Instance().FireDiracPulse({target_frequency, 0.8f, 30});
        last_frequency = target_frequency;
    }
}

} // namespace arboris::hardware
