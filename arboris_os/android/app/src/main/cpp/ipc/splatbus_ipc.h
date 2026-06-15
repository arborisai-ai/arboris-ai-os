// =============================================================================
// ARBORIS AI OS — SplatBus IPC
// Comunicação interprocessual Zero-Copy via VK_KHR_external_memory,
// Soquetes UNIX (SCM_RIGHTS) e Timeline Semaphores.
// =============================================================================
#pragma once

#include <cstdint>
#include <atomic>
#include <vector>

#include <vulkan/vulkan.h>
#include <android/hardware_buffer.h>

namespace arboris::ipc {

// ---------------------------------------------------------------------------
// Handle exportado via SplatBus
// ---------------------------------------------------------------------------
struct ExportedMemoryHandle {
    int fd;                     // File descriptor exportado (VK_KHR_external_memory_fd)
    VkDeviceSize size;          // Tamanho da alocação
    VkDeviceSize offset;        // Offset dentro da alocação
    uint64_t timeline_value;    // Valor do Timeline Semaphore neste ponto
};

// ---------------------------------------------------------------------------
// Timeline Semaphore — Sincronização temporal GPU↔GPU
// ---------------------------------------------------------------------------
struct TimelineSync {
    VkSemaphore semaphore;
    uint64_t    signal_value;   // Próximo valor a ser sinalizado
    uint64_t    wait_value;     // Valor que está sendo aguardado
};

// ---------------------------------------------------------------------------
// SplatBus — Canal IPC Soberano
// ---------------------------------------------------------------------------
class SplatBus {
public:
    static SplatBus& Instance();

    // Inicialização com contexto Vulkan
    bool Initialize(VkDevice device, VkPhysicalDevice physical_device,
                     VkInstance instance);
    void Shutdown();

    // Exportar memória Vulkan como FD (VK_KHR_external_memory_fd)
    ExportedMemoryHandle ExportVulkanMemory(VkDeviceMemory memory,
                                             VkDeviceSize size);

    // Importar memória Vulkan de FD
    VkDeviceMemory ImportVulkanMemory(int fd, VkDeviceSize size);

    // Importar AHardwareBuffer como VkImage (Zero-Copy Camera)
    VkImage ImportHardwareBufferAsImage(AHardwareBuffer* ahb,
                                        VkDeviceMemory* out_memory);

    // Timeline Semaphores — Sincronização NPU↔GPU
    TimelineSync CreateTimelineSemaphore(uint64_t initial_value = 0);
    bool SignalTimeline(const TimelineSync& sync, uint64_t value);
    bool WaitTimeline(const TimelineSync& sync, uint64_t value,
                       uint64_t timeout_ns = 5000000000ULL); // 5s
    uint64_t QueryTimelineValue(const TimelineSync& sync);
    void DestroyTimelineSemaphore(TimelineSync& sync);

    // Unix Socket — SCM_RIGHTS para transferência de FDs acoplado ao Timeline Semaphore (signal_value)
    bool SendTimelineValueOverSocket(int socket_fd, int target_fd, uint64_t signal_value);
    int  ReceiveTimelineValueFromSocket(int socket_fd, uint64_t& out_signal_value);
    bool RegisterSocketFd(int socket_fd);
    int  GetSocketFd() const;

    // Transmissão atômica do Timeline Semaphore
    void EmitTimelineValueToSplatBus(uint64_t signal_value);

private:
    SplatBus() = default;

    VkDevice         device_          = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkInstance        instance_        = VK_NULL_HANDLE;
    int              socket_fd_       = -1;

    std::atomic<bool> initialized_{false};

    // Verificação de extensões
    bool HasExtension(const char* name);
    uint32_t FindMemoryType(uint32_t type_filter, VkMemoryPropertyFlags props);
};

} // namespace arboris::ipc
