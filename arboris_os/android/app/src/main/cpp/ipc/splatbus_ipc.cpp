// =============================================================================
// ARBORIS AI OS — SplatBus IPC Implementação
// VK_KHR_external_memory + SCM_RIGHTS + Timeline Semaphores
// =============================================================================
#include "splatbus_ipc.h"
#include "../arboris_core.h"

#include <vulkan/vulkan_android.h>
#include <android/hardware_buffer.h>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>

namespace arboris::ipc {

SplatBus& SplatBus::Instance() {
    static SplatBus instance;
    return instance;
}

// ---------------------------------------------------------------------------
// INICIALIZAÇÃO
// ---------------------------------------------------------------------------
bool SplatBus::Initialize(VkDevice device, VkPhysicalDevice physical_device,
                           VkInstance instance) {
    device_ = device;
    physical_device_ = physical_device;
    instance_ = instance;

    initialized_.store(true, std::memory_order_release);
    LOGI("[SPLATBUS] IPC inicializado com Vulkan context.");
    return true;
}

void SplatBus::Shutdown() {
    initialized_.store(false, std::memory_order_release);
    if (socket_fd_ >= 0) {
        close(socket_fd_);
        socket_fd_ = -1;
    }
    device_ = VK_NULL_HANDLE;
    physical_device_ = VK_NULL_HANDLE;
    instance_ = VK_NULL_HANDLE;
    LOGI("[SPLATBUS] IPC encerrado.");
}

// ---------------------------------------------------------------------------
// EXPORTAR MEMÓRIA VULKAN → File Descriptor (VK_KHR_external_memory_fd)
// ---------------------------------------------------------------------------
ExportedMemoryHandle SplatBus::ExportVulkanMemory(VkDeviceMemory memory,
                                                    VkDeviceSize size) {
    ExportedMemoryHandle handle = {-1, size, 0, 0};

    VkMemoryGetFdInfoKHR get_fd_info = {};
    get_fd_info.sType = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
    get_fd_info.memory = memory;
    get_fd_info.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;

    // Carregar função de extensão
    auto vkGetMemoryFdKHR = reinterpret_cast<PFN_vkGetMemoryFdKHR>(
        vkGetDeviceProcAddr(device_, "vkGetMemoryFdKHR"));

    if (!vkGetMemoryFdKHR) {
        LOGE("[SPLATBUS] vkGetMemoryFdKHR não disponível.");
        return handle;
    }

    int fd = -1;
    VkResult result = vkGetMemoryFdKHR(device_, &get_fd_info, &fd);
    if (result != VK_SUCCESS || fd < 0) {
        LOGE("[SPLATBUS] Falha ao exportar memória: VkResult=%d", result);
        return handle;
    }

    handle.fd = fd;
    LOGI("[SPLATBUS] Memória exportada: fd=%d size=%llu",
         fd, static_cast<unsigned long long>(size));
    return handle;
}

// ---------------------------------------------------------------------------
// IMPORTAR MEMÓRIA VULKAN ← File Descriptor
// ---------------------------------------------------------------------------
VkDeviceMemory SplatBus::ImportVulkanMemory(int fd, VkDeviceSize size) {
    VkImportMemoryFdInfoKHR import_info = {};
    import_info.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR;
    import_info.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
    import_info.fd = fd;

    VkMemoryAllocateInfo alloc_info = {};
    alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc_info.pNext = &import_info;
    alloc_info.allocationSize = size;
    alloc_info.memoryTypeIndex = FindMemoryType(
        0xFFFFFFFF,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkResult result = vkAllocateMemory(device_, &alloc_info, nullptr, &memory);
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha ao importar memória de fd=%d: VkResult=%d",
             fd, result);
        return VK_NULL_HANDLE;
    }

    LOGI("[SPLATBUS] Memória importada de fd=%d size=%llu",
         fd, static_cast<unsigned long long>(size));
    return memory;
}

// ---------------------------------------------------------------------------
// IMPORTAR AHARDWAREBUFFER → VkImage (Zero-Copy Camera Pipeline)
// VK_ANDROID_external_memory_android_hardware_buffer
// ---------------------------------------------------------------------------
VkImage SplatBus::ImportHardwareBufferAsImage(AHardwareBuffer* ahb,
                                               VkDeviceMemory* out_memory) {
    if (!ahb || !out_memory) {
        LOGE("[SPLATBUS] AHardwareBuffer ou output memory nulo.");
        return VK_NULL_HANDLE;
    }

    // 1. Obter propriedades do AHardwareBuffer para Vulkan
    VkAndroidHardwareBufferFormatPropertiesANDROID format_props = {};
    format_props.sType =
        VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_FORMAT_PROPERTIES_ANDROID;

    VkAndroidHardwareBufferPropertiesANDROID ahb_props = {};
    ahb_props.sType =
        VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID;
    ahb_props.pNext = &format_props;

    auto vkGetAndroidHardwareBufferPropertiesANDROID =
        reinterpret_cast<PFN_vkGetAndroidHardwareBufferPropertiesANDROID>(
            vkGetDeviceProcAddr(device_,
                "vkGetAndroidHardwareBufferPropertiesANDROID"));

    if (!vkGetAndroidHardwareBufferPropertiesANDROID) {
        LOGE("[SPLATBUS] Extensão AHB não disponível no device.");
        return VK_NULL_HANDLE;
    }

    VkResult result = vkGetAndroidHardwareBufferPropertiesANDROID(
        device_, ahb, &ahb_props);
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha ao obter propriedades AHB: %d", result);
        return VK_NULL_HANDLE;
    }

    // 2. Obter descrição do buffer
    AHardwareBuffer_Desc desc;
    AHardwareBuffer_describe(ahb, &desc);

    // 3. Criar VkImage com importação externa
    VkExternalMemoryImageCreateInfo external_info = {};
    external_info.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    external_info.handleTypes =
        VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;

    VkImageCreateInfo image_info = {};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.pNext = &external_info;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.format = format_props.format;
    image_info.extent = {desc.width, desc.height, 1};
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkImage image = VK_NULL_HANDLE;
    result = vkCreateImage(device_, &image_info, nullptr, &image);
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha ao criar VkImage para AHB: %d", result);
        return VK_NULL_HANDLE;
    }

    // 4. Alocar memória importando o AHardwareBuffer diretamente
    VkImportAndroidHardwareBufferInfoANDROID import_ahb = {};
    import_ahb.sType =
        VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID;
    import_ahb.buffer = ahb;

    VkMemoryDedicatedAllocateInfo dedicated_info = {};
    dedicated_info.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dedicated_info.pNext = &import_ahb;
    dedicated_info.image = image;

    VkMemoryAllocateInfo alloc_info = {};
    alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc_info.pNext = &dedicated_info;
    alloc_info.allocationSize = ahb_props.allocationSize;
    alloc_info.memoryTypeIndex = FindMemoryType(
        ahb_props.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    result = vkAllocateMemory(device_, &alloc_info, nullptr, out_memory);
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha ao alocar memória para AHB: %d", result);
        vkDestroyImage(device_, image, nullptr);
        return VK_NULL_HANDLE;
    }

    // 5. Vincular memória à imagem
    result = vkBindImageMemory(device_, image, *out_memory, 0);
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha ao vincular memória AHB: %d", result);
        vkDestroyImage(device_, image, nullptr);
        vkFreeMemory(device_, *out_memory, nullptr);
        *out_memory = VK_NULL_HANDLE;
        return VK_NULL_HANDLE;
    }

    LOGI("[SPLATBUS] AHardwareBuffer importado como VkImage: %ux%u fmt=%u",
         desc.width, desc.height, format_props.format);
    return image;
}

// ---------------------------------------------------------------------------
// TIMELINE SEMAPHORES — Sincronização temporal NPU↔GPU
// VK_KHR_timeline_semaphore
// ---------------------------------------------------------------------------
TimelineSync SplatBus::CreateTimelineSemaphore(uint64_t initial_value) {
    TimelineSync sync = {};
    sync.signal_value = initial_value;
    sync.wait_value = initial_value;

    VkSemaphoreTypeCreateInfo type_info = {};
    type_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    type_info.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    type_info.initialValue = initial_value;

    VkSemaphoreCreateInfo sem_info = {};
    sem_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    sem_info.pNext = &type_info;

    VkResult result = vkCreateSemaphore(device_, &sem_info, nullptr,
                                         &sync.semaphore);
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha ao criar Timeline Semaphore: %d", result);
        sync.semaphore = VK_NULL_HANDLE;
        return sync;
    }

    LOGI("[SPLATBUS] Timeline Semaphore criado (initial=%llu)",
         static_cast<unsigned long long>(initial_value));
    return sync;
}

bool SplatBus::SignalTimeline(const TimelineSync& sync, uint64_t value) {
    VkSemaphoreSignalInfo signal_info = {};
    signal_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signal_info.semaphore = sync.semaphore;
    signal_info.value = value;

    auto vkSignalSemaphoreKHR = reinterpret_cast<PFN_vkSignalSemaphoreKHR>(
        vkGetDeviceProcAddr(device_, "vkSignalSemaphoreKHR"));
    if (!vkSignalSemaphoreKHR) {
        LOGE("[SPLATBUS] vkSignalSemaphoreKHR não disponível.");
        return false;
    }

    VkResult result = vkSignalSemaphoreKHR(device_, &signal_info);
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha ao sinalizar Timeline: %d", result);
        return false;
    }
    return true;
}

bool SplatBus::WaitTimeline(const TimelineSync& sync, uint64_t value,
                             uint64_t timeout_ns) {
    VkSemaphoreWaitInfo wait_info = {};
    wait_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    wait_info.semaphoreCount = 1;
    wait_info.pSemaphores = &sync.semaphore;
    wait_info.pValues = &value;

    auto vkWaitSemaphoresKHR = reinterpret_cast<PFN_vkWaitSemaphoresKHR>(
        vkGetDeviceProcAddr(device_, "vkWaitSemaphoresKHR"));
    if (!vkWaitSemaphoresKHR) {
        LOGE("[SPLATBUS] vkWaitSemaphoresKHR não disponível.");
        return false;
    }

    VkResult result = vkWaitSemaphoresKHR(device_, &wait_info, timeout_ns);
    if (result == VK_TIMEOUT) {
        LOGW("[SPLATBUS] Timeline wait timeout (value=%llu)",
             static_cast<unsigned long long>(value));
        return false;
    }
    if (result != VK_SUCCESS) {
        LOGE("[SPLATBUS] Falha no Timeline wait: %d", result);
        return false;
    }
    return true;
}

uint64_t SplatBus::QueryTimelineValue(const TimelineSync& sync) {
    uint64_t value = 0;
    auto vkGetSemaphoreCounterValueKHR = reinterpret_cast<PFN_vkGetSemaphoreCounterValueKHR>(
        vkGetDeviceProcAddr(device_, "vkGetSemaphoreCounterValueKHR"));
    if (vkGetSemaphoreCounterValueKHR) {
        vkGetSemaphoreCounterValueKHR(device_, sync.semaphore, &value);
    } else {
        LOGE("[SPLATBUS] vkGetSemaphoreCounterValueKHR não disponível.");
    }
    return value;
}

void SplatBus::DestroyTimelineSemaphore(TimelineSync& sync) {
    if (sync.semaphore != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_, sync.semaphore, nullptr);
        sync.semaphore = VK_NULL_HANDLE;
    }
}

// ---------------------------------------------------------------------------
// SOQUETES UNIX — SCM_RIGHTS para transferência de FDs
// ---------------------------------------------------------------------------
bool SplatBus::RegisterSocketFd(int socket_fd) {
    if (socket_fd < 0) {
        LOGE("[SPLATBUS] Registro de socket inválido: %d", socket_fd);
        return false;
    }
    socket_fd_ = socket_fd;
    LOGI("[SPLATBUS] Socket fd registrado: %d", socket_fd_);
    return true;
}

int SplatBus::GetSocketFd() const {
    return socket_fd_;
}

bool SplatBus::SendTimelineValueOverSocket(int socket_fd, int target_fd, uint64_t signal_value) {
    struct msghdr msg = {};
    struct iovec iov;
    iov.iov_base = &signal_value;
    iov.iov_len = sizeof(signal_value);
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    union {
        struct cmsghdr cm;
        char control[CMSG_SPACE(sizeof(int))];
    } ctrl;

    if (target_fd >= 0) {
        msg.msg_control = ctrl.control;
        msg.msg_controllen = sizeof(ctrl.control);

        struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
        cmsg->cmsg_level = SOL_SOCKET;
        cmsg->cmsg_type = SCM_RIGHTS;
        cmsg->cmsg_len = CMSG_LEN(sizeof(int));
        *reinterpret_cast<int*>(CMSG_DATA(cmsg)) = target_fd;
    }

    ssize_t sent = sendmsg(socket_fd, &msg, 0);
    if (sent < 0) {
        LOGE("[SPLATBUS] sendmsg SCM_RIGHTS falhou: %s", strerror(errno));
        return false;
    }
    return true;
}

int SplatBus::ReceiveTimelineValueFromSocket(int socket_fd, uint64_t& out_signal_value) {
    struct msghdr msg = {};
    struct iovec iov;
    uint64_t signal_value = 0;
    iov.iov_base = &signal_value;
    iov.iov_len = sizeof(signal_value);
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    union {
        struct cmsghdr cm;
        char control[CMSG_SPACE(sizeof(int))];
    } ctrl;

    msg.msg_control = ctrl.control;
    msg.msg_controllen = sizeof(ctrl.control);

    ssize_t received = recvmsg(socket_fd, &msg, 0);
    if (received < 0) {
        LOGE("[SPLATBUS] recvmsg SCM_RIGHTS falhou: %s", strerror(errno));
        return -1;
    }

    out_signal_value = signal_value;

    struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg);
    if (!cmsg || cmsg->cmsg_level != SOL_SOCKET ||
        cmsg->cmsg_type != SCM_RIGHTS) {
        return -1;
    }

    return *reinterpret_cast<int*>(CMSG_DATA(cmsg));
}

// ---------------------------------------------------------------------------
// UTILITÁRIOS
// ---------------------------------------------------------------------------
uint32_t SplatBus::FindMemoryType(uint32_t type_filter,
                                    VkMemoryPropertyFlags props) {
    VkPhysicalDeviceMemoryProperties mem_props;
    vkGetPhysicalDeviceMemoryProperties(physical_device_, &mem_props);

    for (uint32_t i = 0; i < mem_props.memoryTypeCount; i++) {
        if ((type_filter & (1u << i)) &&
            (mem_props.memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }

    LOGE("[SPLATBUS] Tipo de memória compatível não encontrado.");
    return 0;
}

void SplatBus::EmitTimelineValueToSplatBus(uint64_t signal_value) {
    // Trafega o valor de payload do Timeline Semaphore sem fences do SO
    SendTimelineValueOverSocket(socket_fd_, -1, signal_value);
}

} // namespace arboris::ipc

extern "C" {
    void emit_timeline_value_to_splatbus(uint64_t signal_value) {
        arboris::ipc::SplatBus::Instance().EmitTimelineValueToSplatBus(signal_value);
    }
}
