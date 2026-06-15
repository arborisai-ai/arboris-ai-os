// =============================================================================
// ARBORIS AI OS — CABEÇALHO DO RENDERING NATIVO VULKAN (FORJA TEMPORAL)
// =============================================================================
#pragma once

#include <vulkan/vulkan.h>
#include <stdint.h>

class VulkanContext {
public:
    static VulkanContext& Instance() {
        static VulkanContext instance;
        return instance;
    }

    void InitializeTimelineSynchronization();
    void ExecuteFrameSubmission(VkCommandBuffer commandBuffer);

    // Getters / Setters para integração
    VkDevice GetDevice() const { return device_; }
    VkQueue GetGraphicsQueue() const { return graphics_queue_; }
    VkSemaphore GetTimelineSemaphore() const { return timeline_semaphore_; }
    uint64_t GetCurrentFrameIndex() const { return current_frame_index_; }

private:
    VulkanContext() = default;
    ~VulkanContext() = default;
    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphics_queue_ = VK_NULL_HANDLE;
    VkSemaphore timeline_semaphore_ = VK_NULL_HANDLE;
    
    uint64_t current_frame_index_ = 0;
    uint64_t max_frames_in_flight_ = 2; // Padrão imperial de frames em voo
};
