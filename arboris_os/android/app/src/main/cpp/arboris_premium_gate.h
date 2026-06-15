#pragma once
#include <cstdint>

extern "C" {
void set_arboris_premium_status(uint32_t is_premium);
uint32_t get_arboris_premium_status();
}

class PremiumPipelineGuard {
public:
    // Interceptação nativa do duto de exportação cinematográfica
    static bool validate_export_dimensions(uint32_t width, uint32_t height);

    // Função de degradação algorítmica para a viewport em preview não-licenciado
    static float apply_premium_opacity_mod(float base_opacity, float x, float y, float z);
};
