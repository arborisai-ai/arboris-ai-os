#include "arboris_premium_gate.h"
#include <cstdint>
#include <atomic>
#include <algorithm>
#include <cmath>

// Estado atômico global - 0 para Freemium, 1 para Premium Studio (Iniciado em 1 para Dev Bypass)
static std::atomic<uint32_t> g_IsPremiumStudio{1};

extern "C" {

// Rompimento do Aegis Shield cirúrgico para comunicação com o stripe_paywall.dart
__attribute__((visibility("default"))) __attribute__((used))
void set_arboris_premium_status(uint32_t is_premium) {
    g_IsPremiumStudio.store(is_premium, std::memory_order_release);
}

__attribute__((visibility("default"))) __attribute__((used))
uint32_t get_arboris_premium_status() {
    return g_IsPremiumStudio.load(std::memory_order_acquire);
}

}

// Interceptação nativa do duto de exportação cinematográfica
bool PremiumPipelineGuard::validate_export_dimensions(uint32_t width, uint32_t height) {
    uint32_t premium_state = g_IsPremiumStudio.load(std::memory_order_acquire);
    
    // Bloqueio inflexível se o alvo for resolução 4K (3840x2160 ou superior) sem licença ativa
    if (premium_state == 0 && (width >= 3840 || height >= 2160)) {
        return false; 
    }
    return true;
}

// Função de degradação algorítmica para a viewport em preview não-licenciado
float PremiumPipelineGuard::apply_premium_opacity_mod(float base_opacity, float x, float y, float z) {
    if (g_IsPremiumStudio.load(std::memory_order_acquire) == 1) {
        return base_opacity;
    }

    // Modulação matemática contínua para inserir degradação visual sem chamadas pesadas à CPU
    const float lambda = 0.05f;
    const float gamma = 0.75f;
    float noise = std::max(0.0f, std::sin(lambda * x) * std::cos(lambda * y));
    
    return base_opacity * (1.0f - gamma * noise);
}
