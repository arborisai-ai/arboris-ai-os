#include <jni.h>
#include <vulkan/vulkan.h>
#include <android/log.h>
#include <vector>

#include "arboris_4dgs_pipeline.h"
#include "../../vulkan/vulkan_context.h"

#define LOG_TAG "Arboris4DGS"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace ai {
namespace arboris {
namespace os {

// Layout do vértice 4DGS alinhado para 64 bytes (16 floats)
// Correspondente exato ao layout std430 do gaussian_splat.comp
struct Splat4D_Aligned {
    float pos_opacity[4]; // xyz = position, w = opacity
    float rotation[4];    // xyzw quaternion
    float scale_pad[4];   // xyz = scale
    float vel_depth[4];   // xyz = velocity, w = sort_depth
};

Arboris4DGSPipeline& Arboris4DGSPipeline::Instance() {
    static Arboris4DGSPipeline instance;
    return instance;
}

Arboris4DGSPipeline::Arboris4DGSPipeline() : isInitialized(false) {}

bool Arboris4DGSPipeline::InitializePipeline() {
    if (isInitialized) return true;

    // Inicialização estrita da descrição do Vértice (Stride de 64 bytes para align)
    VkVertexInputBindingDescription bindingDescription{};
    bindingDescription.binding = 0;
    bindingDescription.stride = sizeof(Splat4D_Aligned); // 64 bytes garantidos
    bindingDescription.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    std::vector<VkVertexInputAttributeDescription> attributeDescriptions(4);

    // Attribute 0: pos_opacity (Location 0)
    attributeDescriptions[0].binding = 0;
    attributeDescriptions[0].location = 0;
    attributeDescriptions[0].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[0].offset = offsetof(Splat4D_Aligned, pos_opacity);

    // Attribute 1: rotation (Location 1)
    attributeDescriptions[1].binding = 0;
    attributeDescriptions[1].location = 1;
    attributeDescriptions[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[1].offset = offsetof(Splat4D_Aligned, rotation);

    // Attribute 2: scale_pad (Location 2)
    attributeDescriptions[2].binding = 0;
    attributeDescriptions[2].location = 2;
    attributeDescriptions[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[2].offset = offsetof(Splat4D_Aligned, scale_pad);

    // Attribute 3: vel_depth (Location 3)
    attributeDescriptions[3].binding = 0;
    attributeDescriptions[3].location = 3;
    attributeDescriptions[3].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributeDescriptions[3].offset = offsetof(Splat4D_Aligned, vel_depth);

    LOGI("[VULKAN ZERO-COPY] VkVertexInputAttributeDescription configurada com sucesso. Stride: %zu bytes", bindingDescription.stride);
    
    isInitialized = true;
    return true;
}

void Arboris4DGSPipeline::BindSPZBuffer(float* spzDataPtr, size_t numSplats) {
    static bool last_was_valid = false;
    if (!spzDataPtr || numSplats == 0) {
        if (last_was_valid) {
            LOGI("[VULKAN ZERO-COPY] Buffer SPZ resetado para nulo (face ausente ou bypass).");
            last_was_valid = false;
        }
        spzDataPtr_ = nullptr;
        numSplats_ = 0;
        return;
    }

    last_was_valid = true;
    spzDataPtr_ = spzDataPtr;
    numSplats_ = numSplats;

    static uint32_t bind_log_count = 0;
    if (bind_log_count++ % 120 == 0) {
        LOGI("[VULKAN ZERO-COPY] Buffer SPZ ancorado. Num Splats: %zu. Iniciando upload para a VRAM... (mostrando amostra)", numSplats);
    }
    ::arboris::vulkan::VulkanContext::Instance().Upload4DGSSplats(spzDataPtr, numSplats * 16);
}

void Arboris4DGSPipeline::UpdateTarget(float x, float y) {
    if (!isInitialized) return;
}

} // namespace os
} // namespace arboris
} // namespace ai
