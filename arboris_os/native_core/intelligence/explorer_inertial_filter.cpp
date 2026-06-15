// explorer_inertial_filter.cpp - Filtro LTI para estabilização do Tesserato no Core
#include <cstdint>

struct SpatialBoundingBox {
    float x, y, z;
    float width, height, depth;
};

// Remove o jitter estocástico da NPU (15Hz) interpolando para a GPU (120Hz)
extern "C" __attribute__((visibility("default"))) __attribute__((used))
void compute_lti_smooth_step(const SpatialBoundingBox* target, SpatialBoundingBox* current, float current_fps_delta) {
    // Coeficiente estrito de inércia fluida: 15% de amortecimento crítico por frame
    const float alpha = 0.15f * (current_fps_delta / 0.00833f); 
    
    current->x += alpha * (target->x - current->x);
    current->y += alpha * (target->y - current->y);
    current->z += alpha * (target->z - current->z);
    current->width  += alpha * (target->width  - current->width);
    current->height += alpha * (target->height - current->height);
    current->depth  += alpha * (target->depth  - current->depth);
}
