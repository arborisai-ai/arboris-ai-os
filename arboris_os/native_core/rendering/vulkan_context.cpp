// =============================================================================
// ARBORIS AI OS — IMPLEMENTAÇÃO DO RENDERING NATIVO VULKAN (FORJA TEMPORAL)
// =============================================================================
#include "vulkan_context.h"
#include <android/log.h>
#include <stdexcept>

void VulkanContext::InitializeTimelineSynchronization() {
    // 1. Configurar a extensão de Linha de Tempo de 64-bits
    VkSemaphoreTypeCreateInfo semaphoreTypeCreateInfo{};
    semaphoreTypeCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    semaphoreTypeCreateInfo.pNext = nullptr;
    semaphoreTypeCreateInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    semaphoreTypeCreateInfo.initialValue = 0; // Ponto zero da gênese temporal

    VkSemaphoreCreateInfo semaphoreCreateInfo{};
    semaphoreCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreCreateInfo.pNext = &semaphoreTypeCreateInfo; // Vinculação da extensão
    semaphoreCreateInfo.flags = 0;

    // 2. Forjar o semáforo de linha de tempo no dispositivo lógico
    if (vkCreateSemaphore(device_, &semaphoreCreateInfo, nullptr, &timeline_semaphore_) != VK_SUCCESS) {
        __android_log_print(ANDROID_LOG_FATAL, "ArborisCore", "Falha crítica: Dispositivo rejeitou o Timeline Semaphore.");
        throw std::runtime_error("Falha ao criar o Timeline Semaphore de 64-bits.");
    }
    
    __android_log_print(ANDROID_LOG_INFO, "ArborisCore", "[VULKAN] Sincronização Absoluta instanciada com sucesso.");
}

void VulkanContext::ExecuteFrameSubmission(VkCommandBuffer commandBuffer) {
    // 3. CPU Wait seletivo: Bloqueia apenas se a GPU atrasar mais do que os quadros em voo permitidos
    if (current_frame_index_ >= max_frames_in_flight_) {
        uint64_t target_wait_value = current_frame_index_ - max_frames_in_flight_ + 1;
        
        VkSemaphoreWaitInfo semaphoreWaitInfo{};
        semaphoreWaitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
        semaphoreWaitInfo.pNext = nullptr;
        semaphoreWaitInfo.flags = 0;
        semaphoreWaitInfo.semaphoreCount = 1;
        semaphoreWaitInfo.pSemaphores = &timeline_semaphore_;
        semaphoreWaitInfo.pValues = &target_wait_value; // Valor imutável de verificação

        // Aguarda no Metal/Vulkan
        // Nota: vkWaitSemaphores é a função nativa Vulkan 1.2
        // Para compatibilidade, pode ser carregada dinamicamente caso o loader não exponha estaticamente.
        vkWaitSemaphores(device_, &semaphoreWaitInfo, UINT64_MAX);
    }

    // 4. Configurar os valores lógicos crescentes para a Queue
    uint64_t wait_value = current_frame_index_;
    uint64_t signal_value = current_frame_index_ + 1;

    VkTimelineSemaphoreSubmitInfo timelineSubmitInfo{};
    timelineSubmitInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
    timelineSubmitInfo.pNext = nullptr;
    timelineSubmitInfo.waitSemaphoreValueCount = 1;
    timelineSubmitInfo.pWaitSemaphoreValues = &wait_value;
    timelineSubmitInfo.signalSemaphoreValueCount = 1;
    timelineSubmitInfo.pSignalSemaphoreValues = &signal_value;

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineSubmitInfo; // Chaining da sincronia de tempo
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    // 5. Envio atômico à fila gráfica sem Fences
    vkQueueSubmit(graphics_queue_, 1, &submitInfo, VK_NULL_HANDLE);

    // Avança o marcador temporal atômico
    current_frame_index_++;
}
