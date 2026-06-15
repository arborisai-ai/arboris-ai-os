#include "splatbus.hpp"
#include <vulkan/vulkan.h>
#include <vector>

namespace Arboris::Vision {
    
    class RenderPipeline {
    private:
        VkDevice device;
        VkQueue compute_queue;
        VkCommandBuffer command_buffer;
        VkSemaphore timeline_semaphore;
        uint64_t current_submission_frame{0};

    public:
        void initialize_pipeline_sync(VkDevice logical_device, uint32_t queue_family_idx) noexcept {
            this->device = logical_device;
            vkGetDeviceQueue(device, queue_family_idx, 0, &compute_queue);

            VkSemaphoreTypeCreateInfo timeline_type_info{};
            timeline_type_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
            timeline_type_info.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
            timeline_type_info.initialValue = 0;

            VkSemaphoreCreateInfo semaphore_create_info{};
            semaphore_create_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
            semaphore_create_info.pNext = &timeline_type_info;

            vkCreateSemaphore(device, &semaphore_create_info, nullptr, &timeline_semaphore);
        }

        void dispatch_transmutation_pipeline(uint32_t elipsoid_count) noexcept {
            current_submission_frame++;

            VkTimelineSemaphoreSubmitInfo timeline_submit_info{};
            timeline_submit_info.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
            timeline_submit_info.signalValueCount = 1;
            timeline_submit_info.pSignalValues = &current_submission_frame;

            VkSubmitInfo submit_info{};
            submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submit_info.pNext = &timeline_submit_info;
            submit_info.commandBufferCount = 1;
            submit_info.pCommandBuffers = &command_buffer;
            submit_info.signalSemaphoreCount = 1;
            submit_info.pSignalSemaphores = &timeline_semaphore;

            // Despacho direto para o silício - Desbloqueio assíncrono absoluto
            vkQueueSubmit(compute_queue, 1, &submit_info, VK_NULL_HANDLE);
        }

        ~RenderPipeline() {
            vkDestroySemaphore(device, timeline_semaphore, nullptr);
        }
    };
}
