#include "vulkan_context.h"
#include "../arboris_core.h"
#include "../hardware/imu_sensor.h"
#include "../hardware/aurealis_performance_controller.h"
#include "../modules/4dgs/4dgs_shaders.h"
#include "../modules/4dgs/arboris_4dgs_pipeline.h"
#include <camera/NdkCameraManager.h>
#include <cstdlib>
#include <vector>
#include <string>
#include <algorithm>
#include <chrono>

// Definição da variável global de stress térmico exposta na telemetria
std::atomic<float> g_ThermalStressFactor{0.0f};

// Instância estática do controlador de performance térmica ADPF
static AurealisPerformanceController g_PerformanceController;

extern void monitor_thermal_headroom();

namespace arboris::vulkan {
ArborisTouchState g_TouchState;

#define VK_CHECK(res) do { VkResult _r = (res); if(_r != VK_SUCCESS) { LOGE("[VULKAN FATAL] Vulkan Error: %d at %s:%d", _r, __FILE__, __LINE__); abort(); } } while(0)

VulkanContext& VulkanContext::Instance() { static VulkanContext instance; return instance; }

bool VulkanContext::Initialize(ANativeWindow* window, AAssetManager* asset_mgr, const VulkanConfig& config) {
    window_ = window; asset_manager_ = asset_mgr; config_ = config;
    g_PerformanceController.InitializeThermalTelemetry(nullptr, nullptr);
    std::vector<const char*> ext = {
        VK_KHR_SURFACE_EXTENSION_NAME, 
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
        VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME
    };
    
    VkApplicationInfo app_info = {};
    app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName = "Aurealis_Core";
    app_info.applicationVersion = VK_MAKE_VERSION(1,0,0);
    app_info.pEngineName = "Arboris_Engine";
    app_info.engineVersion = VK_MAKE_VERSION(1,0,0);
    app_info.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo inst_ci = {};
    inst_ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    inst_ci.pApplicationInfo = &app_info;
    inst_ci.enabledExtensionCount = static_cast<uint32_t>(ext.size());
    inst_ci.ppEnabledExtensionNames = ext.data();
    VK_CHECK(vkCreateInstance(&inst_ci, nullptr, &instance_));

    uint32_t pc = 0; vkEnumeratePhysicalDevices(instance_, &pc, nullptr); 
    std::vector<VkPhysicalDevice> pd(pc); 
    vkEnumeratePhysicalDevices(instance_, &pc, pd.data()); 
    physical_device_ = pd[0];

    VkPhysicalDeviceBufferDeviceAddressFeatures bda_features = {};
    bda_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES;
    bda_features.bufferDeviceAddress = VK_TRUE;

    VkPhysicalDeviceTimelineSemaphoreFeatures ts = {};
    ts.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
    ts.pNext = &bda_features;
    ts.timelineSemaphore = VK_TRUE;

    // Log e validação robusta de extensões de dispositivo suportadas
    uint32_t ext_count = 0;
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ext_count, nullptr);
    std::vector<VkExtensionProperties> available_exts(ext_count);
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr, &ext_count, available_exts.data());

    LOGI("[VULKAN] Disponibilizando %u extensões de dispositivo:", ext_count);
    for (const auto& ext : available_exts) {
        LOGI("  - %s", ext.extensionName);
    }

    std::vector<const char*> requested_dev_ext = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME, 
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME, 
        VK_ANDROID_EXTERNAL_MEMORY_ANDROID_HARDWARE_BUFFER_EXTENSION_NAME, 
        VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME, 
        VK_KHR_SAMPLER_YCBCR_CONVERSION_EXTENSION_NAME,
        VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME
    };

    std::vector<const char*> dev_ext;
    for (const char* req : requested_dev_ext) {
        bool found = false;
        for (const auto& avail : available_exts) {
            if (std::string(req) == avail.extensionName) {
                found = true;
                break;
            }
        }
        if (found) {
            dev_ext.push_back(req);
        } else {
            LOGE("[VULKAN] Extensão crítica de dispositivo NÃO suportada: %s", req);
            LOGE("[VULKAN FATAL] Extensão obrigatória ausente: %s — abort.", req);
            abort();
        }
    }
    
    float queue_priorities[] = {1.0f};
    VkDeviceQueueCreateInfo qc = {};
    qc.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qc.queueFamilyIndex = 0;
    qc.queueCount = 1;
    qc.pQueuePriorities = queue_priorities;

    VkDeviceCreateInfo dev_ci = {};
    dev_ci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dev_ci.pNext = &ts;
    dev_ci.queueCreateInfoCount = 1;
    dev_ci.pQueueCreateInfos = &qc;
    dev_ci.enabledExtensionCount = static_cast<uint32_t>(dev_ext.size());
    dev_ci.ppEnabledExtensionNames = dev_ext.data();
    VK_CHECK(vkCreateDevice(physical_device_, &dev_ci, nullptr, &device_));
    
    vkGetDeviceQueue(device_, 0, 0, &graphics_queue_);
    
    // Inicializar sequencialmente todos os componentes gráficos da Swapchain
    CreateSurface();
    CreateSwapchain();
    CreateRenderPass();
    CreateFramebuffers();
    CreateCommandPool();
    CreateCommandBuffers();
    SetupResources();
    CreateSyncObjects();

    start_time_ = std::chrono::steady_clock::now();
    pressure_x_ = 0.0f;
    pressure_v_ = 0.0f;
    last_physics_time_ = -1.0f;
    initialized_.store(true);
    LOGI("[VULKAN] Motor Gráfico Ativo a 120Hz.");
    return true;
}

bool VulkanContext::CreateSurface() {
    VkAndroidSurfaceCreateInfoKHR surface_ci = {};
    surface_ci.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    surface_ci.window = window_;
    VK_CHECK(vkCreateAndroidSurfaceKHR(instance_, &surface_ci, nullptr, &surface_));
    return true;
}

void VulkanContext::DestroyCachedTexture(CachedCameraTexture& entry) {
    if (entry.view != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, entry.view, nullptr);
        entry.view = VK_NULL_HANDLE;
    }
    if (entry.sampler != VK_NULL_HANDLE) {
        vkDestroySampler(device_, entry.sampler, nullptr);
        entry.sampler = VK_NULL_HANDLE;
    }
    if (entry.ycbcr_conv != VK_NULL_HANDLE) {
        vkDestroySamplerYcbcrConversion(device_, entry.ycbcr_conv, nullptr);
        entry.ycbcr_conv = VK_NULL_HANDLE;
    }
    if (entry.image != VK_NULL_HANDLE) {
        vkDestroyImage(device_, entry.image, nullptr);
        entry.image = VK_NULL_HANDLE;
    }
    if (entry.memory != VK_NULL_HANDLE) {
        vkFreeMemory(device_, entry.memory, nullptr);
        entry.memory = VK_NULL_HANDLE;
    }
    if (entry.desc_pool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, entry.desc_pool, nullptr);
        entry.desc_pool = VK_NULL_HANDLE;
    }
    if (entry.buffer != nullptr) {
        AHardwareBuffer_release(entry.buffer);
        entry.buffer = nullptr;
    }
}

bool VulkanContext::ImportCameraBuffer(AHardwareBuffer* ahb) {
    if (!ahb) return false;

    // 1. Procurar no cache
    for (auto& entry : camera_texture_cache_) {
        if (entry.buffer == ahb) {
            camera_image_ = entry.image;
            camera_memory_ = entry.memory;
            camera_view_ = entry.view;
            camera_sampler_ = entry.sampler;
            camera_ycbcr_conv_ = entry.ycbcr_conv;
            camera_desc_pool_ = entry.desc_pool;
            camera_desc_set_ = entry.desc_set;
            return true;
        }
    }

    // 2. Se não encontrou, evictar a entrada mais antiga se o limite foi atingido
    if (camera_texture_cache_.size() >= 8) {
        DestroyCachedTexture(camera_texture_cache_[0]);
        camera_texture_cache_.erase(camera_texture_cache_.begin());
    }

    // 3. Importar novo AHardwareBuffer
    VkAndroidHardwareBufferFormatPropertiesANDROID format_props = {};
    format_props.sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_FORMAT_PROPERTIES_ANDROID;

    VkAndroidHardwareBufferPropertiesANDROID ahb_props = {};
    ahb_props.sType = VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID;
    ahb_props.pNext = &format_props;

    auto vkGetAndroidHardwareBufferProperties =
        reinterpret_cast<PFN_vkGetAndroidHardwareBufferPropertiesANDROID>(
            vkGetDeviceProcAddr(device_, "vkGetAndroidHardwareBufferPropertiesANDROID"));

    if (!vkGetAndroidHardwareBufferProperties) {
        LOGE("[VULKAN] vkGetAndroidHardwareBufferPropertiesANDROID não disponível.");
        return false;
    }

    VK_CHECK(vkGetAndroidHardwareBufferProperties(device_, ahb, &ahb_props));

    AHardwareBuffer_Desc desc;
    AHardwareBuffer_describe(ahb, &desc);

    VkExternalFormatANDROID ext_format = {};
    ext_format.sType = VK_STRUCTURE_TYPE_EXTERNAL_FORMAT_ANDROID;
    ext_format.pNext = nullptr;
    ext_format.externalFormat = format_props.externalFormat;

    VkSamplerYcbcrConversion local_ycbcr_conv = VK_NULL_HANDLE;
    VkSamplerYcbcrConversionCreateInfo conv_ci = {};
    conv_ci.sType = VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_CREATE_INFO;
    if (format_props.format == VK_FORMAT_UNDEFINED) {
        conv_ci.pNext = &ext_format;
    }
    conv_ci.format = format_props.format; 
    conv_ci.ycbcrModel = VK_SAMPLER_YCBCR_MODEL_CONVERSION_RGB_IDENTITY;
    conv_ci.ycbcrRange = VK_SAMPLER_YCBCR_RANGE_ITU_FULL;
    conv_ci.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
    conv_ci.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
    conv_ci.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
    conv_ci.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
    
    VK_CHECK(vkCreateSamplerYcbcrConversion(device_, &conv_ci, nullptr, &local_ycbcr_conv));

    VkExternalMemoryImageCreateInfo ext_img_ci = {};
    ext_img_ci.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    ext_img_ci.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;
    if (format_props.format == VK_FORMAT_UNDEFINED) {
        ext_img_ci.pNext = &ext_format;
    }

    VkImage local_image = VK_NULL_HANDLE;
    VkImageCreateInfo img_ci = {};
    img_ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    img_ci.pNext = &ext_img_ci;
    img_ci.imageType = VK_IMAGE_TYPE_2D;
    img_ci.format = format_props.format;
    img_ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    img_ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    img_ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT;
    img_ci.extent = {desc.width, desc.height, 1};
    img_ci.mipLevels = 1;
    img_ci.arrayLayers = 1;
    img_ci.samples = VK_SAMPLE_COUNT_1_BIT;
    img_ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult res = vkCreateImage(device_, &img_ci, nullptr, &local_image);
    if (res != VK_SUCCESS) {
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }

    VkImportAndroidHardwareBufferInfoANDROID imp = {};
    imp.sType = VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID;
    imp.buffer = ahb;

    VkMemoryDedicatedAllocateInfo dedicated_info = {};
    dedicated_info.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO;
    dedicated_info.pNext = &imp;
    dedicated_info.image = local_image;

    VkMemoryRequirements mr = {}; 
    vkGetImageMemoryRequirements(device_, local_image, &mr);
    
    VkMemoryAllocateInfo alloc_info = {};
    alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc_info.pNext = &dedicated_info;
    alloc_info.allocationSize = ahb_props.allocationSize;
    
    uint32_t type_filter = mr.memoryTypeBits & ahb_props.memoryTypeBits;
    
    VkPhysicalDeviceMemoryProperties mem_props;
    vkGetPhysicalDeviceMemoryProperties(physical_device_, &mem_props);
    uint32_t mem_type_index = 0xFFFFFFFF;
    for (uint32_t i = 0; i < mem_props.memoryTypeCount; ++i) {
        if ((type_filter & (1u << i)) && 
            (mem_props.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            mem_type_index = i;
            break;
        }
    }
    if (mem_type_index == 0xFFFFFFFF) {
        for (uint32_t i = 0; i < mem_props.memoryTypeCount; ++i) {
            if (type_filter & (1u << i)) {
                mem_type_index = i;
                break;
            }
        }
    }
    if (mem_type_index == 0xFFFFFFFF) {
        LOGE("[VULKAN] Tipo de memória compatível para AHardwareBuffer não encontrado.");
        vkDestroyImage(device_, local_image, nullptr);
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }
    alloc_info.memoryTypeIndex = mem_type_index;
    
    VkDeviceMemory local_memory = VK_NULL_HANDLE;
    res = vkAllocateMemory(device_, &alloc_info, nullptr, &local_memory);
    if (res != VK_SUCCESS) {
        vkDestroyImage(device_, local_image, nullptr);
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }

    res = vkBindImageMemory(device_, local_image, local_memory, 0);
    if (res != VK_SUCCESS) {
        vkFreeMemory(device_, local_memory, nullptr);
        vkDestroyImage(device_, local_image, nullptr);
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }

    VkCommandBuffer cmd = BeginOneTimeCommands();
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = local_image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        cmd,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );
    EndOneTimeCommands(cmd);

    VkSamplerYcbcrConversionInfo sampler_conv_info = {};
    sampler_conv_info.sType = VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_INFO;
    sampler_conv_info.conversion = local_ycbcr_conv;

    VkSamplerCreateInfo sampler_ci = {};
    sampler_ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_ci.pNext = &sampler_conv_info;
    sampler_ci.magFilter = VK_FILTER_LINEAR;
    sampler_ci.minFilter = VK_FILTER_LINEAR;
    sampler_ci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampler_ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    
    VkSampler local_sampler = VK_NULL_HANDLE;
    res = vkCreateSampler(device_, &sampler_ci, nullptr, &local_sampler);
    if (res != VK_SUCCESS) {
        vkFreeMemory(device_, local_memory, nullptr);
        vkDestroyImage(device_, local_image, nullptr);
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }

    VkImageViewCreateInfo y_view_ci = {};
    y_view_ci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    y_view_ci.pNext = &sampler_conv_info;
    y_view_ci.image = local_image;
    y_view_ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    y_view_ci.format = format_props.format;
    y_view_ci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    y_view_ci.subresourceRange.baseMipLevel = 0;
    y_view_ci.subresourceRange.levelCount = 1;
    y_view_ci.subresourceRange.baseArrayLayer = 0;
    y_view_ci.subresourceRange.layerCount = 1;
    
    VkImageView local_view = VK_NULL_HANDLE;
    res = vkCreateImageView(device_, &y_view_ci, nullptr, &local_view);
    if (res != VK_SUCCESS) {
        vkDestroySampler(device_, local_sampler, nullptr);
        vkFreeMemory(device_, local_memory, nullptr);
        vkDestroyImage(device_, local_image, nullptr);
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }

    VkDescriptorPool local_desc_pool = VK_NULL_HANDLE;
    VkDescriptorPoolSize pool_size = {};
    pool_size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    pool_size.descriptorCount = 1;

    VkDescriptorPoolCreateInfo pool_ci = {};
    pool_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_ci.poolSizeCount = 1;
    pool_ci.pPoolSizes = &pool_size;
    pool_ci.maxSets = 1;
    res = vkCreateDescriptorPool(device_, &pool_ci, nullptr, &local_desc_pool);
    if (res != VK_SUCCESS) {
        vkDestroyImageView(device_, local_view, nullptr);
        vkDestroySampler(device_, local_sampler, nullptr);
        vkFreeMemory(device_, local_memory, nullptr);
        vkDestroyImage(device_, local_image, nullptr);
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }

    VkDescriptorSetAllocateInfo set_ai = {};
    set_ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_ai.descriptorPool = local_desc_pool;
    set_ai.descriptorSetCount = 1;
    set_ai.pSetLayouts = &camera_desc_layout_;
    
    VkDescriptorSet local_desc_set = VK_NULL_HANDLE;
    res = vkAllocateDescriptorSets(device_, &set_ai, &local_desc_set);
    if (res != VK_SUCCESS) {
        vkDestroyDescriptorPool(device_, local_desc_pool, nullptr);
        vkDestroyImageView(device_, local_view, nullptr);
        vkDestroySampler(device_, local_sampler, nullptr);
        vkFreeMemory(device_, local_memory, nullptr);
        vkDestroyImage(device_, local_image, nullptr);
        vkDestroySamplerYcbcrConversion(device_, local_ycbcr_conv, nullptr);
        return false;
    }

    VkDescriptorImageInfo img_info = {};
    img_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    img_info.imageView = local_view;
    img_info.sampler = local_sampler;

    VkWriteDescriptorSet write = {};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = local_desc_set;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &img_info;

    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);

    // Salvar no cache
    CachedCameraTexture entry;
    entry.buffer = ahb;
    AHardwareBuffer_acquire(ahb); // Reter para o cache
    entry.image = local_image;
    entry.memory = local_memory;
    entry.view = local_view;
    entry.sampler = local_sampler;
    entry.ycbcr_conv = local_ycbcr_conv;
    entry.desc_pool = local_desc_pool;
    entry.desc_set = local_desc_set;

    camera_texture_cache_.push_back(entry);

    camera_image_ = local_image;
    camera_memory_ = local_memory;
    camera_view_ = local_view;
    camera_sampler_ = local_sampler;
    camera_ycbcr_conv_ = local_ycbcr_conv;
    camera_desc_pool_ = local_desc_pool;
    camera_desc_set_ = local_desc_set;

    LOGI("[VULKAN] Novo AHardwareBuffer importado e cacheado: %p (%ux%u fmt=%u)",
         ahb, desc.width, desc.height, desc.format);

    return true;
}

VkCommandBuffer VulkanContext::BeginOneTimeCommands() {
    VkCommandBufferAllocateInfo cb_ai = {};
    cb_ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cb_ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cb_ai.commandPool = command_pool_;
    cb_ai.commandBufferCount = 1;

    VkCommandBuffer cmd;
    VK_CHECK(vkAllocateCommandBuffers(device_, &cb_ai, &cmd));

    VkCommandBufferBeginInfo begin_info = {};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VK_CHECK(vkBeginCommandBuffer(cmd, &begin_info));
    return cmd;
}

void VulkanContext::EndOneTimeCommands(VkCommandBuffer cmd) {
    VK_CHECK(vkEndCommandBuffer(cmd));

    VkSubmitInfo submit = {};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;

    VK_CHECK(vkQueueSubmit(graphics_queue_, 1, &submit, VK_NULL_HANDLE));
    VK_CHECK(vkQueueWaitIdle(graphics_queue_)); // Sincronização atômica exclusiva

    vkFreeCommandBuffers(device_, command_pool_, 1, &cmd);
}

bool VulkanContext::CreateSwapchain() {
    VkSurfaceCapabilitiesKHR caps;
    VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device_, surface_, &caps));

    uint32_t format_count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_, &format_count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(format_count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_, &format_count, formats.data());

    VkSurfaceFormatKHR surface_format = formats[0];
    for (const auto& f : formats) {
        if (f.format == VK_FORMAT_R8G8B8A8_SRGB && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            surface_format = f;
            break;
        }
    }
    swapchain_format_ = surface_format.format;

    if (caps.currentExtent.width != 0xFFFFFFFF) {
        swapchain_extent_ = caps.currentExtent;
    } else {
        int w = ANativeWindow_getWidth(window_);
        int h = ANativeWindow_getHeight(window_);
        swapchain_extent_.width = std::clamp(static_cast<uint32_t>(w), caps.minImageExtent.width, caps.maxImageExtent.width);
        swapchain_extent_.height = std::clamp(static_cast<uint32_t>(h), caps.minImageExtent.height, caps.maxImageExtent.height);
    }

    uint32_t image_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && image_count > caps.maxImageCount) {
        image_count = caps.maxImageCount;
    }

    VkSwapchainCreateInfoKHR sw_ci = {};
    sw_ci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sw_ci.surface = surface_;
    sw_ci.minImageCount = image_count;
    sw_ci.imageFormat = swapchain_format_;
    sw_ci.imageColorSpace = surface_format.colorSpace;
    sw_ci.imageExtent = swapchain_extent_;
    sw_ci.imageArrayLayers = 1;
    sw_ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sw_ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sw_ci.preTransform = caps.currentTransform;

    VkCompositeAlphaFlagBitsKHR compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) {
        compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR) {
        compositeAlpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR) {
        compositeAlpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
    } else if (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR) {
        compositeAlpha = VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR;
    }
    sw_ci.compositeAlpha = compositeAlpha;

    sw_ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    sw_ci.clipped = VK_TRUE;
    sw_ci.oldSwapchain = VK_NULL_HANDLE;

    VK_CHECK(vkCreateSwapchainKHR(device_, &sw_ci, nullptr, &swapchain_));

    uint32_t sw_image_count = 0;
    vkGetSwapchainImagesKHR(device_, swapchain_, &sw_image_count, nullptr);
    swapchain_images_.resize(sw_image_count);
    vkGetSwapchainImagesKHR(device_, swapchain_, &sw_image_count, swapchain_images_.data());

    swapchain_views_.resize(sw_image_count);
    for (size_t i = 0; i < sw_image_count; ++i) {
        VkImageViewCreateInfo iv_ci = {};
        iv_ci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        iv_ci.image = swapchain_images_[i];
        iv_ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv_ci.format = swapchain_format_;
        iv_ci.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        iv_ci.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        iv_ci.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        iv_ci.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        iv_ci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        iv_ci.subresourceRange.baseMipLevel = 0;
        iv_ci.subresourceRange.levelCount = 1;
        iv_ci.subresourceRange.baseArrayLayer = 0;
        iv_ci.subresourceRange.layerCount = 1;
        VK_CHECK(vkCreateImageView(device_, &iv_ci, nullptr, &swapchain_views_[i]));
    }
    return true;
}

bool VulkanContext::CreateRenderPass() {
    VkAttachmentDescription color_desc = {};
    color_desc.format = swapchain_format_;
    color_desc.samples = VK_SAMPLE_COUNT_1_BIT;
    color_desc.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color_desc.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_desc.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color_desc.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color_desc.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color_desc.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference color_ref = {};
    color_ref.attachment = 0;
    color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass = {};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;

    VkSubpassDependency dependency = {};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo rp_ci = {};
    rp_ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp_ci.attachmentCount = 1;
    rp_ci.pAttachments = &color_desc;
    rp_ci.subpassCount = 1;
    rp_ci.pSubpasses = &subpass;
    rp_ci.dependencyCount = 1;
    rp_ci.pDependencies = &dependency;

    VK_CHECK(vkCreateRenderPass(device_, &rp_ci, nullptr, &render_pass_));
    return true;
}

bool VulkanContext::CreateFramebuffers() {
    framebuffers_.resize(swapchain_views_.size());
    for (size_t i = 0; i < swapchain_views_.size(); ++i) {
        VkFramebufferCreateInfo fb_ci = {};
        fb_ci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb_ci.renderPass = render_pass_;
        fb_ci.attachmentCount = 1;
        fb_ci.pAttachments = &swapchain_views_[i];
        fb_ci.width = swapchain_extent_.width;
        fb_ci.height = swapchain_extent_.height;
        fb_ci.layers = 1;

        VK_CHECK(vkCreateFramebuffer(device_, &fb_ci, nullptr, &framebuffers_[i]));
    }
    return true;
}

bool VulkanContext::CreateCommandPool() {
    VkCommandPoolCreateInfo cp_ci = {};
    cp_ci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cp_ci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cp_ci.queueFamilyIndex = 0;

    VK_CHECK(vkCreateCommandPool(device_, &cp_ci, nullptr, &command_pool_));
    return true;
}

bool VulkanContext::CreateCommandBuffers() {
    command_buffers_.resize(config_.max_frames_in_flight, VK_NULL_HANDLE);

    VkCommandBufferAllocateInfo cb_ai = {};
    cb_ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cb_ai.commandPool = command_pool_;
    cb_ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cb_ai.commandBufferCount = static_cast<uint32_t>(command_buffers_.size());

    VK_CHECK(vkAllocateCommandBuffers(device_, &cb_ai, command_buffers_.data()));
    return true;
}

bool VulkanContext::CreateSyncObjects() {
    in_flight_fences_.resize(config_.max_frames_in_flight);

    VkFenceCreateInfo fn_ci = {};
    fn_ci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fn_ci.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (size_t i = 0; i < config_.max_frames_in_flight; ++i) {
        VK_CHECK(vkCreateFence(device_, &fn_ci, nullptr, &in_flight_fences_[i]));
    }

    VkSemaphoreCreateInfo sm_ci = {};
    sm_ci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VK_CHECK(vkCreateSemaphore(device_, &sm_ci, nullptr, &presentation_semaphore_));
    VK_CHECK(vkCreateSemaphore(device_, &sm_ci, nullptr, &render_finished_semaphore_));

    // Forjar o Timeline Semaphore de 64-bits (Sincronização Absoluta Vulkan 1.2)
    VkSemaphoreTypeCreateInfo timelineCreateInfo{};
    timelineCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineCreateInfo.pNext = nullptr;
    timelineCreateInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineCreateInfo.initialValue = 0; // Estado inicial do universo

    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semaphoreInfo.pNext = &timelineCreateInfo;
    semaphoreInfo.flags = 0;

    VK_CHECK(vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &timeline_semaphore_));
    current_frame_index_ = 0;

    // Resolver vkWaitSemaphores dinamicamente para compatibilidade com Android API 29
    vkWaitSemaphoresFunc_ = (PFN_vkWaitSemaphores)vkGetDeviceProcAddr(device_, "vkWaitSemaphores");
    if (!vkWaitSemaphoresFunc_) {
        vkWaitSemaphoresFunc_ = (PFN_vkWaitSemaphores)vkGetDeviceProcAddr(device_, "vkWaitSemaphoresKHR");
    }
    if (!vkWaitSemaphoresFunc_) {
        LOGE("[VULKAN FATAL] Não foi possível resolver o símbolo vkWaitSemaphores ou vkWaitSemaphoresKHR.");
        return false;
    }

    LOGI("[VULKAN] Timeline Semaphore de 64-bits (Sincronização Absoluta) forjado com sucesso.");

    return true;
}

void VulkanContext::SetupResources() {
    auto vert_spv = LoadShaderSPV("shaders/ether_pass.vert.spv");
    auto frag_spv = LoadShaderSPV("shaders/ether_pass.frag.spv");

    if (vert_spv.empty() || frag_spv.empty()) {
        LOGE("[VULKAN] Erro crítico: Shader Ether Pass não carregado.");
        return;
    }

    VkShaderModuleCreateInfo vert_ci = {};
    vert_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    vert_ci.codeSize = vert_spv.size() * sizeof(uint32_t);
    vert_ci.pCode = vert_spv.data();
    VkShaderModule vert_mod;
    VK_CHECK(vkCreateShaderModule(device_, &vert_ci, nullptr, &vert_mod));

    VkShaderModuleCreateInfo frag_ci = {};
    frag_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    frag_ci.codeSize = frag_spv.size() * sizeof(uint32_t);
    frag_ci.pCode = frag_spv.data();
    VkShaderModule frag_mod;
    VK_CHECK(vkCreateShaderModule(device_, &frag_ci, nullptr, &frag_mod));

    VkDescriptorSetLayoutBinding binding = {};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo desc_layout_ci = {};
    desc_layout_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    desc_layout_ci.bindingCount = 1;
    desc_layout_ci.pBindings = &binding;
    VK_CHECK(vkCreateDescriptorSetLayout(device_, &desc_layout_ci, nullptr, &camera_desc_layout_));

    VkPushConstantRange pc_range = {};
    pc_range.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    pc_range.offset = 0;
    pc_range.size = sizeof(float) * 12;

    VkPipelineLayoutCreateInfo layout_ci = {};
    layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout_ci.setLayoutCount = 1;
    layout_ci.pSetLayouts = &camera_desc_layout_;
    layout_ci.pushConstantRangeCount = 1;
    layout_ci.pPushConstantRanges = &pc_range;
    VK_CHECK(vkCreatePipelineLayout(device_, &layout_ci, nullptr, &ether_layout_));

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert_mod;
    stages[0].pName = "main";

    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag_mod;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vi = {};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo ia = {};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport viewport = {0.0f, 0.0f, (float)swapchain_extent_.width, (float)swapchain_extent_.height, 0.0f, 1.0f};
    VkRect2D scissor = {{0, 0}, swapchain_extent_};
    VkPipelineViewportStateCreateInfo vp = {};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.pViewports = &viewport;
    vp.scissorCount = 1;
    vp.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rs = {};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms = {};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState cb_attach = {};
    cb_attach.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    cb_attach.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &cb_attach;

    VkGraphicsPipelineCreateInfo pipe_ci = {};
    pipe_ci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipe_ci.stageCount = 2;
    pipe_ci.pStages = stages;
    pipe_ci.pVertexInputState = &vi;
    pipe_ci.pInputAssemblyState = &ia;
    pipe_ci.pViewportState = &vp;
    pipe_ci.pRasterizationState = &rs;
    pipe_ci.pMultisampleState = &ms;
    pipe_ci.pColorBlendState = &blend;
    pipe_ci.layout = ether_layout_;
    pipe_ci.renderPass = render_pass_;
    pipe_ci.subpass = 0;

    VK_CHECK(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipe_ci, nullptr, &ether_pipeline_));

    vkDestroyShaderModule(device_, vert_mod, nullptr);
    vkDestroyShaderModule(device_, frag_mod, nullptr);
    LOGI("[VULKAN] Pipeline Gráfica do Éter criada com sucesso.");

    // Inicializar o Compute Pipeline biométrico 4DGS
    CreateBiometricComputePipeline();
    Create4DGSPipelinesAndBuffers();
}

bool VulkanContext::DrawFrame(const rppg::RPPGResult& rppg_result) {
    if (!initialized_.load(std::memory_order_acquire)) return false;

    std::lock_guard<std::mutex> lock(render_mutex_);

    // Sincronização Absoluta Vulkan (Timeline Semaphores de 64-bits)
    // Se o limite de frames em voo for excedido, aguarda no CPU o frame correspondente terminar
    if (current_frame_index_ >= config_.max_frames_in_flight) {
        uint64_t wait_value = current_frame_index_ - config_.max_frames_in_flight + 1;
        VkSemaphoreWaitInfo wait_info = {};
        wait_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
        wait_info.pNext = nullptr;
        wait_info.flags = 0;
        wait_info.semaphoreCount = 1;
        wait_info.pSemaphores = &timeline_semaphore_;
        wait_info.pValues = &wait_value;
        VK_CHECK(vkWaitSemaphoresFunc_(device_, &wait_info, UINT64_MAX));
    }

    AHardwareBuffer* pending = pending_camera_buffer_.exchange(nullptr, std::memory_order_acq_rel);
    if (pending) {
        ImportCameraBuffer(pending);
        AHardwareBuffer_release(pending);
    }

    uint32_t image_index = 0;
    VkResult acquire_res = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, presentation_semaphore_, VK_NULL_HANDLE, &image_index);
    if (acquire_res == VK_ERROR_OUT_OF_DATE_KHR || acquire_res == VK_SUBOPTIMAL_KHR) {
        RecreateSwapchain();
        return true;
    } else if (acquire_res != VK_SUCCESS) {
        LOGE("[VULKAN] Falha ao adquirir imagem do swapchain: %d", acquire_res);
        return false;
    }

    // Amostragem Térmica e Modulação de Splats (ADPF)
    monitor_thermal_headroom();
    float thermal_factor = g_ThermalStressFactor.load(std::memory_order_relaxed);

    uint32_t total_splats = 1024; // Valor regulamentar padrão do Módulo Despertar
    uint32_t active_splats = static_cast<uint32_t>(total_splats * thermal_factor);
    if (active_splats < 1) active_splats = 1;

    VkCommandBuffer cmd = command_buffers_[current_frame_];
    VK_CHECK(vkResetCommandBuffer(cmd, 0));

    VkCommandBufferBeginInfo begin_ci = {};
    begin_ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_ci.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &begin_ci));

    // 1. Despachar a computação biométrica 4DGS fora da render pass se os buffers de Splats estiverem alocados
    if (splat_buffers_[0] != VK_NULL_HANDLE) {
        // Montagem integral do push constant — todos os campos do shader
        // devem ser preenchidos, do contrário campos não-inicializados viram
        // UB dentro do kernel (1.3.a: Σ precisa de α correto).
        // `time_seconds` é derivado de start_time_ no escopo do VulkanContext.
        float t_now = std::chrono::duration<float>(
            std::chrono::steady_clock::now() - start_time_).count();
        uint32_t frame_idx = static_cast<uint32_t>(current_frame_index_);

        BiometricPushConstants bioData = {
            bio_amplitude_.load(std::memory_order_acquire),       // rppg_amplitude (LTC-estabilizado)
            bio_liveness_.load(std::memory_order_acquire),        // liveness_confidence
            bio_bpm_.load(std::memory_order_acquire),             // heart_rate_bpm
            t_now,                                                // time_seconds
            bio_spo2_.load(std::memory_order_acquire),            // spo2
            /* signal_quality  = */ 0.85f,                        // placeholder; pode evoluir com métrica real
            /* delta_threshold = */ 0.05f,                        // alinhado com o gate "Neo Tracking"
            /* covariance_alpha_scale = */ 0.15f,                  // ganho conservador da deformação Σ
            active_splats,                                        // total_gaussians
            frame_idx                                             // frame_index
        };
        DispatchBiometricMutation(cmd, bioData, active_splats);

        // Barreira de Pipeline para sincronizar a escrita do Compute Shader com a leitura da Pipeline Gráfica
        VkMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
            0, 1, &barrier, 0, nullptr, 0, nullptr
        );
    }
    
    // OLED Pitch Black absoluto (evita fundo cinza na inicialização)
    // Executar o Radix/Bitonic Sort do 4DGS na GPU se houver splats ativos
    if (dgs_splat_buffer_ != VK_NULL_HANDLE) {
        uint32_t active_count = ai::arboris::os::Arboris4DGSPipeline::Instance().GetSPZCount();
        if (active_count > 0) {
            float pitch_val = 0.0f;
            float roll_val = 0.0f;
            const auto* compass = arboris::hardware::ImuSensor::Instance().GetLatestCompassState();
            if (compass) {
                pitch_val = compass->pitch;
                roll_val = compass->roll;
            }

            float cosP = cos(pitch_val);
            float sinP = sin(pitch_val);
            float cosR = cos(roll_val);
            float sinR = sin(roll_val);

            float rot_matrix[16] = {
                cosR,  sinP*sinR, -cosP*sinR, 0.0f,
                0.0f,  cosP,       sinP,      0.0f,
                sinR, -sinP*cosR,  cosP*cosR, 0.0f,
                0.0f,  0.0f,      -2.0f,      1.0f
            };
            
            float aspect = (float)swapchain_extent_.width / (float)swapchain_extent_.height;
            float fov = 1.0f / tan(30.0f * 3.14159265f / 180.0f);
            float proj[16] = {
                fov / aspect, 0.0f, 0.0f, 0.0f,
                0.0f,        fov,  0.0f, 0.0f,
                0.0f,        0.0f, -1.01f, -1.0f,
                0.0f,        0.0f, -0.2f,  0.0f
            };

            float view_proj[16];
            for (int r_idx = 0; r_idx < 4; ++r_idx) {
                for (int c_idx = 0; c_idx < 4; ++c_idx) {
                    float sum = 0.0f;
                    for (int k = 0; k < 4; ++k) {
                        sum += proj[r_idx + k*4] * rot_matrix[k + c_idx*4];
                    }
                    view_proj[r_idx + c_idx*4] = sum;
                }
            }

            Dispatch4DGSSortAndProjection(cmd, view_proj, active_count);
        }
    }

    VkClearValue clear_color = {{{0.0f, 0.0f, 0.0f, 1.0f}}};
    VkRenderPassBeginInfo rp_bi = {};
    rp_bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp_bi.renderPass = render_pass_;
    rp_bi.framebuffer = framebuffers_[image_index];
    rp_bi.renderArea.offset = {0, 0};
    rp_bi.renderArea.extent = swapchain_extent_;
    rp_bi.clearValueCount = 1;
    rp_bi.pClearValues = &clear_color;

    vkCmdBeginRenderPass(cmd, &rp_bi, VK_SUBPASS_CONTENTS_INLINE);

    if (camera_image_ != VK_NULL_HANDLE && camera_desc_set_ != VK_NULL_HANDLE) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ether_pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ether_layout_, 0, 1, &camera_desc_set_, 0, nullptr);

        auto now = std::chrono::steady_clock::now();
        float elapsed_time = std::chrono::duration<float>(now - start_time_).count();

        // Integrador LTI Físico: Amortecimento Crítico (\zeta = 1.0)
        float target_pressure = g_TouchState.touch_pressure.load(std::memory_order_relaxed);
        if (last_physics_time_ < 0.0f) {
            last_physics_time_ = elapsed_time;
            pressure_x_ = target_pressure;
            pressure_v_ = 0.0f;
        }
        float dt = elapsed_time - last_physics_time_;
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.001f) dt = 0.001f;

        // Frequência natural do oscilador: omega_n = 15.0 rad/s para transições ultra-fluidas e rápidas a 120Hz
        const float omega_n = 15.0f; 
        float error = pressure_x_ - target_pressure;
        float accel = -2.0f * omega_n * pressure_v_ - omega_n * omega_n * error;
        pressure_v_ += accel * dt;
        pressure_x_ += pressure_v_ * dt;
        last_physics_time_ = elapsed_time;

        float pitch_val = 0.0f;
        float roll_val = 0.0f;
        const auto* compass = arboris::hardware::ImuSensor::Instance().GetLatestCompassState();
        if (compass) {
            pitch_val = compass->pitch;
            roll_val = compass->roll;
        }

        struct PushConstants {
            float pitch;          // 0
            float roll;           // 1
            float time;           // 2
            float amplitude;      // 3
            float liveness;       // 4
            float bpm;            // 5
            float spo2;           // 6
            float render_mode;    // 7
            float touch_x;        // 8
            float touch_y;        // 9
            float touch_pressure; // 10
            float thermal_stress_factor; // 11
        };

        PushConstants push_constants = {
            pitch_val,
            roll_val,
            elapsed_time,
            bio_amplitude_.load(std::memory_order_acquire),
            bio_liveness_.load(std::memory_order_acquire),
            bio_bpm_.load(std::memory_order_acquire),
            bio_spo2_.load(std::memory_order_acquire),
            render_mode_.load(std::memory_order_acquire),
            g_TouchState.touch_x.load(std::memory_order_relaxed),
            g_TouchState.touch_y.load(std::memory_order_relaxed),
            pressure_x_,
            thermal_factor
        };

        vkCmdPushConstants(cmd, ether_layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push_constants), &push_constants);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        // Renderizar os Gaussian Splats se estiverem ativos
        Render4DGSSplats(cmd);
    }

    vkCmdEndRenderPass(cmd);
    VK_CHECK(vkEndCommandBuffer(cmd));

    VkPipelineStageFlags wait_stages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
    
    // Configura a submissão com o Timeline Semaphore de 64-bits
    uint64_t wait_value = 0; // presentation_semaphore_ é binário, valor 0 é ignorado
    uint64_t signal_values[2] = {
        0, // render_finished_semaphore_ é binário, valor 0 é ignorado
        current_frame_index_ + 1 // timeline_semaphore_ é timeline, sinaliza o próximo índice
    };

    VkSemaphore signal_semaphores[2] = {
        render_finished_semaphore_,
        timeline_semaphore_
    };

    VkTimelineSemaphoreSubmitInfo timeline_info = {};
    timeline_info.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
    timeline_info.pNext = nullptr;
    timeline_info.waitSemaphoreValueCount = 1;
    timeline_info.pWaitSemaphoreValues = &wait_value;
    timeline_info.signalSemaphoreValueCount = 2;
    timeline_info.pSignalSemaphoreValues = signal_values;

    VkSubmitInfo submit_info = {};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.pNext = &timeline_info;
    submit_info.waitSemaphoreCount = 1;
    submit_info.pWaitSemaphores = &presentation_semaphore_;
    submit_info.pWaitDstStageMask = wait_stages;
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &cmd;
    submit_info.signalSemaphoreCount = 2;
    submit_info.pSignalSemaphores = signal_semaphores;

    // Fences eliminados: submissão limpa no Vulkan Queue sem fences de host
    VK_CHECK(vkQueueSubmit(graphics_queue_, 1, &submit_info, VK_NULL_HANDLE));

    VkPresentInfoKHR present_info = {};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &render_finished_semaphore_;
    present_info.swapchainCount = 1;
    present_info.pSwapchains = &swapchain_;
    present_info.pImageIndices = &image_index;

    VkResult present_res = vkQueuePresentKHR(graphics_queue_, &present_info);
    if (present_res == VK_ERROR_OUT_OF_DATE_KHR || present_res == VK_SUBOPTIMAL_KHR) {
        RecreateSwapchain();
    } else if (present_res != VK_SUCCESS) {
        LOGE("[VULKAN] Falha ao apresentar frame ao swapchain: %d", present_res);
        return false;
    }

    current_frame_ = (current_frame_ + 1) % config_.max_frames_in_flight;
    current_frame_index_++; // Incremento monótono estrito de 64-bits
    return true;
}

void VulkanContext::Destroy() { 
    if (!initialized_.load()) return;
    initialized_.store(false);

    vkDeviceWaitIdle(device_);

    CleanupSwapchain();

    if (ether_pipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, ether_pipeline_, nullptr);
        ether_pipeline_ = VK_NULL_HANDLE;
    }
    if (ether_layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, ether_layout_, nullptr);
        ether_layout_ = VK_NULL_HANDLE;
    }
    if (biometricComputePipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, biometricComputePipeline_, nullptr);
        biometricComputePipeline_ = VK_NULL_HANDLE;
    }
    if (computePipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, computePipelineLayout_, nullptr);
        computePipelineLayout_ = VK_NULL_HANDLE;
    }
    if (compute_desc_layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, compute_desc_layout_, nullptr);
        compute_desc_layout_ = VK_NULL_HANDLE;
    }
    if (camera_desc_layout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, camera_desc_layout_, nullptr);
        camera_desc_layout_ = VK_NULL_HANDLE;
    }
    // camera_desc_pool_ is managed by ReleaseCameraTexture() which clears the cache.
    if (dgs_splat_buffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, dgs_splat_buffer_, nullptr);
        dgs_splat_buffer_ = VK_NULL_HANDLE;
    }
    if (dgs_splat_memory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, dgs_splat_memory_, nullptr);
        dgs_splat_memory_ = VK_NULL_HANDLE;
    }
    if (dgs_sort_buffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, dgs_sort_buffer_, nullptr);
        dgs_sort_buffer_ = VK_NULL_HANDLE;
    }
    if (dgs_sort_memory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, dgs_sort_memory_, nullptr);
        dgs_sort_memory_ = VK_NULL_HANDLE;
    }
    if (dgs_projection_pipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, dgs_projection_pipeline_, nullptr);
        dgs_projection_pipeline_ = VK_NULL_HANDLE;
    }
    if (dgs_projection_layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, dgs_projection_layout_, nullptr);
        dgs_projection_layout_ = VK_NULL_HANDLE;
    }
    if (dgs_sort_pipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, dgs_sort_pipeline_, nullptr);
        dgs_sort_pipeline_ = VK_NULL_HANDLE;
    }
    if (dgs_sort_layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, dgs_sort_layout_, nullptr);
        dgs_sort_layout_ = VK_NULL_HANDLE;
    }
    if (dgs_raster_pipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, dgs_raster_pipeline_, nullptr);
        dgs_raster_pipeline_ = VK_NULL_HANDLE;
    }
    if (dgs_raster_layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, dgs_raster_layout_, nullptr);
        dgs_raster_layout_ = VK_NULL_HANDLE;
    }

    ReleaseCameraTexture();

    for (auto fence : in_flight_fences_) {
        if (fence != VK_NULL_HANDLE) vkDestroyFence(device_, fence, nullptr);
    }
    in_flight_fences_.clear();

    if (presentation_semaphore_) {
        vkDestroySemaphore(device_, presentation_semaphore_, nullptr);
        presentation_semaphore_ = VK_NULL_HANDLE;
    }
    if (render_finished_semaphore_) {
        vkDestroySemaphore(device_, render_finished_semaphore_, nullptr);
        render_finished_semaphore_ = VK_NULL_HANDLE;
    }
    if (timeline_semaphore_) {
        vkDestroySemaphore(device_, timeline_semaphore_, nullptr);
        timeline_semaphore_ = VK_NULL_HANDLE;
    }
    if (command_pool_) {
        vkDestroyCommandPool(device_, command_pool_, nullptr);
        command_pool_ = VK_NULL_HANDLE;
    }
    if (render_pass_) {
        vkDestroyRenderPass(device_, render_pass_, nullptr);
        render_pass_ = VK_NULL_HANDLE;
    }
    if (surface_) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
    }
    if (device_) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    if (instance_) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
    LOGI("[VULKAN] Contexto Vulkan destruído com sucesso.");
}

void VulkanContext::Resize(int32_t w, int32_t h) {
    if (initialized_.load(std::memory_order_acquire)) {
        RecreateSwapchain();
    }
}

void VulkanContext::EnqueueCameraBuffer(AHardwareBuffer* ahb) {
    if (!ahb) return;
    AHardwareBuffer_acquire(ahb);
    AHardwareBuffer* old = pending_camera_buffer_.exchange(ahb, std::memory_order_acq_rel);
    if (old) {
        AHardwareBuffer_release(old);
    }
    camera_needs_transition_ = true;
}

void VulkanContext::ReleaseCameraTexture() {
    for (auto& entry : camera_texture_cache_) {
        DestroyCachedTexture(entry);
    }
    camera_texture_cache_.clear();

    camera_image_ = VK_NULL_HANDLE;
    camera_memory_ = VK_NULL_HANDLE;
    camera_view_ = VK_NULL_HANDLE;
    camera_sampler_ = VK_NULL_HANDLE;
    camera_ycbcr_conv_ = VK_NULL_HANDLE;
    camera_desc_pool_ = VK_NULL_HANDLE;
    camera_desc_set_ = VK_NULL_HANDLE;

    if (camera_uv_view_) {
        vkDestroyImageView(device_, camera_uv_view_, nullptr);
        camera_uv_view_ = VK_NULL_HANDLE;
    }
}

void VulkanContext::SetBiometrics(float a, float l, float b, float s) {
    bio_amplitude_.store(a, std::memory_order_release);
    bio_liveness_.store(l, std::memory_order_release);
    bio_bpm_.store(b, std::memory_order_release);
    bio_spo2_.store(s, std::memory_order_release);
}

void VulkanContext::SetRenderMode(float mode) {
    render_mode_.store(mode, std::memory_order_release);
}

float VulkanContext::GetRenderMode() const {
    return render_mode_.load(std::memory_order_acquire);
}

void VulkanContext::CleanupSwapchain() {
    for (auto fb : framebuffers_) {
        if (fb != VK_NULL_HANDLE) vkDestroyFramebuffer(device_, fb, nullptr);
    }
    framebuffers_.clear();

    for (auto view : swapchain_views_) {
        if (view != VK_NULL_HANDLE) vkDestroyImageView(device_, view, nullptr);
    }
    swapchain_views_.clear();

    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
}

bool VulkanContext::RecreateSwapchain() {
    if (!device_ || !surface_) return false;
    vkDeviceWaitIdle(device_);

    CleanupSwapchain();

    CreateSwapchain();
    CreateFramebuffers();
    return true;
}

std::vector<uint32_t> VulkanContext::LoadShaderSPV(const char* p) {
    if (!asset_manager_) {
        LOGE("[VULKAN] Asset Manager nulo ao carregar shader.");
        return {};
    }
    AAsset* asset = AAssetManager_open(asset_manager_, p, AASSET_MODE_BUFFER);
    if (!asset) {
        LOGE("[VULKAN] Falha ao abrir asset de shader: %s", p);
        return {};
    }
    size_t size = AAsset_getLength(asset);
    std::vector<uint32_t> buffer(size / sizeof(uint32_t));
    AAsset_read(asset, buffer.data(), size);
    AAsset_close(asset);
    return buffer;
}

void VulkanContext::OnDeviceDisconnected(void* ctx, ACameraDevice* device) {}
void VulkanContext::OnDeviceError(void* ctx, ACameraDevice* device, int error) {}
void VulkanContext::UploadSinLUT(VkBuffer staging, VkBuffer target, size_t size) {}

void VulkanContext::CreateBiometricComputePipeline() {
    // 1. Carregar o binário SPIR-V do nosso shader de mutação 4DGS
    auto comp_spv = LoadShaderSPV("shaders/rppg_mutator.comp.spv");
    if (comp_spv.empty()) {
        LOGE("[VULKAN] Erro crítico: Compute Shader rppg_mutator.comp.spv não carregado.");
        return;
    }

    VkShaderModuleCreateInfo comp_ci = {};
    comp_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    comp_ci.codeSize = comp_spv.size() * sizeof(uint32_t);
    comp_ci.pCode = comp_spv.data();
    VkShaderModule compShaderModule = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(device_, &comp_ci, nullptr, &compShaderModule));

    VkPipelineShaderStageCreateInfo compShaderStageInfo{};
    compShaderStageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    compShaderStageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    compShaderStageInfo.module = compShaderModule;
    compShaderStageInfo.pName = "main";

    // Criar o Descriptor Set Layout para a computação biométrica (rppg_mutator.comp)
    VkDescriptorSetLayoutBinding bindings[4] = {};
    
    // Binding 0: AddressBlock (Uniform Buffer)
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[0].pImmutableSamplers = nullptr;

    // Binding 1: camera_frame_y (Combined Image Sampler)
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[1].pImmutableSamplers = nullptr;

    // Binding 2: camera_frame_uv (Combined Image Sampler)
    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[2].pImmutableSamplers = nullptr;

    // Binding 3: sin_lut (Combined Image Sampler)
    bindings[3].binding = 3;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[3].pImmutableSamplers = nullptr;

    VkDescriptorSetLayoutCreateInfo desc_layout_ci = {};
    desc_layout_ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    desc_layout_ci.bindingCount = 4;
    desc_layout_ci.pBindings = bindings;

    VK_CHECK(vkCreateDescriptorSetLayout(device_, &desc_layout_ci, nullptr, &compute_desc_layout_));

    // Forjar o Layout de Pipeline de computação com Push Constants
    VkPushConstantRange pc_range = {};
    pc_range.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pc_range.offset = 0;
    pc_range.size = sizeof(BiometricPushConstants);

    VkPipelineLayoutCreateInfo layout_ci = {};
    layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout_ci.setLayoutCount = 1;
    layout_ci.pSetLayouts = &compute_desc_layout_;
    layout_ci.pushConstantRangeCount = 1;
    layout_ci.pPushConstantRanges = &pc_range;

    if (vkCreatePipelineLayout(device_, &layout_ci, nullptr, &computePipelineLayout_) != VK_SUCCESS) {
        LOGE("[VULKAN] Falha ao criar layout do pipeline de computação biométrica.");
        vkDestroyShaderModule(device_, compShaderModule, nullptr);
        return;
    }

    VkComputePipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage = compShaderStageInfo;
    pipelineInfo.layout = computePipelineLayout_;

    // 2. Forjar o Pipeline de Computação no Metal
    if (vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &biometricComputePipeline_) != VK_SUCCESS) {
        LOGE("[ARBORIS FATAL] O silício rejeitou a forja do Compute Pipeline Biométrico!");
        vkDestroyShaderModule(device_, compShaderModule, nullptr);
        return;
    }

    vkDestroyShaderModule(device_, compShaderModule, nullptr);
    LOGI("[ARBORIS] Pipeline de Mutação 4DGS (rPPG) ancorado com sucesso.");
}

void VulkanContext::DispatchBiometricMutation(VkCommandBuffer commandBuffer, const BiometricPushConstants& bioData, uint32_t totalSplats) {
    if (biometricComputePipeline_ == VK_NULL_HANDLE || computePipelineLayout_ == VK_NULL_HANDLE) {
        return;
    }

    // 3. Vincular o pipeline de computação antes do passe gráfico (Ether Pass)
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, biometricComputePipeline_);

    // 4. Injeção letal de dados vitais via Push Constants (sem SSBO, latência zero)
    vkCmdPushConstants(
        commandBuffer, 
        computePipelineLayout_, 
        VK_SHADER_STAGE_COMPUTE_BIT, 
        0, 
        sizeof(BiometricPushConstants), 
        &bioData
    );

    // 5. Disparo do Compute Shader (1 thread por Gaussiana, blocos de 256)
    uint32_t groupCountX = (totalSplats + 255) / 256;
    vkCmdDispatch(commandBuffer, groupCountX, 1, 1);
}

struct AurealisPushConstants {
    float rppg_amplitude;
    float liveness_confidence;
    uint32_t num_gaussians;
};

// Orquestração atômica interna do loop de renderização do Omni-Shift
void DispatchOmniShiftMutation(VkCommandBuffer cmd_buffer, 
                               VkPipelineLayout pipeline_layout, 
                               float current_amplitude, 
                               float liveness_confidence, 
                               uint32_t total_gaussians) {
    
    // 1. Estruturação do Payload termodinâmico para a GPU
    AurealisPushConstants push_payload{};
    push_payload.rppg_amplitude = current_amplitude;
    push_payload.liveness_confidence = liveness_confidence;
    push_payload.num_gaussians = total_gaussians;

    // 2. Acoplamento SPIR-V via Push Constants (Sem buffers SSBO lentos)
    vkCmdPushConstants(
        cmd_buffer,
        pipeline_layout,
        VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
        0,
        sizeof(AurealisPushConstants),
        &push_payload
    );

    // 3. Execução paralela em blocos de 256 threads
    uint32_t group_count = (total_gaussians + 255) / 256;
    vkCmdDispatch(cmd_buffer, group_count, 1, 1);

    // 4. Barreira de Sincronia de Metal (Garante que a renderização aguarde a mutação)
    VkMemoryBarrier compute_to_graphics_barrier{};
    compute_to_graphics_barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    compute_to_graphics_barrier.pNext = nullptr;
    compute_to_graphics_barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    compute_to_graphics_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        cmd_buffer,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0,
        1, &compute_to_graphics_barrier,
        0, nullptr,
        0, nullptr
    );
}

void VulkanContext::Create4DGSPipelinesAndBuffers() {
    if (device_ == VK_NULL_HANDLE) return;

    LOGI("[VULKAN 4DGS] Criando buffers de Ingestão e Ordenação 4DGS...");

    PFN_vkGetBufferDeviceAddress vkGetBufferDeviceAddressFunc = (PFN_vkGetBufferDeviceAddress)vkGetDeviceProcAddr(device_, "vkGetBufferDeviceAddress");
    if (!vkGetBufferDeviceAddressFunc) {
        vkGetBufferDeviceAddressFunc = (PFN_vkGetBufferDeviceAddress)vkGetDeviceProcAddr(device_, "vkGetBufferDeviceAddressKHR");
    }
    if (!vkGetBufferDeviceAddressFunc) {
        LOGE("[VULKAN FATAL] Não foi possível resolver o símbolo vkGetBufferDeviceAddress ou vkGetBufferDeviceAddressKHR.");
        abort();
    }
    
    // Splat4D_Aligned: 64 bytes por splat. Capacidade máxima: 131.072 splats.
    VkDeviceSize splat_buffer_size = 131072 * 64; 
    CreateBuffer(splat_buffer_size, 
                 VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
                 dgs_splat_buffer_, 
                 dgs_splat_memory_);

    VkBufferDeviceAddressInfo addr_info = {};
    addr_info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    addr_info.buffer = dgs_splat_buffer_;
    dgs_splat_addr_ = vkGetBufferDeviceAddressFunc(device_, &addr_info);

    // SortedIndexBuffer (SortKeysBuffer): uvec2 keys[] (8 bytes por splat). Capacidade: 131072.
    VkDeviceSize sort_buffer_size = 131072 * 8;
    CreateBuffer(sort_buffer_size, 
                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, 
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
                 dgs_sort_buffer_, 
                 dgs_sort_memory_);

    addr_info.buffer = dgs_sort_buffer_;
    dgs_sort_addr_ = vkGetBufferDeviceAddressFunc(device_, &addr_info);

    LOGI("[VULKAN 4DGS] Buffers alocados. dgs_splat_addr_ = 0x%llx, dgs_sort_addr_ = 0x%llx", 
         (unsigned long long)dgs_splat_addr_, (unsigned long long)dgs_sort_addr_);

    // A. Pipeline de Projeção Compute
    VkShaderModuleCreateInfo proj_ci = {};
    proj_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    proj_ci.codeSize = gaussian_splat_comp_spv_len * sizeof(uint32_t);
    proj_ci.pCode = gaussian_splat_comp_spv;
    VkShaderModule proj_mod;
    VK_CHECK(vkCreateShaderModule(device_, &proj_ci, nullptr, &proj_mod));

    VkPushConstantRange proj_pc = {};
    proj_pc.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    proj_pc.offset = 0;
    proj_pc.size = 96;

    VkPipelineLayoutCreateInfo proj_layout_ci = {};
    proj_layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    proj_layout_ci.pushConstantRangeCount = 1;
    proj_layout_ci.pPushConstantRanges = &proj_pc;
    VK_CHECK(vkCreatePipelineLayout(device_, &proj_layout_ci, nullptr, &dgs_projection_layout_));

    VkComputePipelineCreateInfo proj_pipe_ci = {};
    proj_pipe_ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    proj_pipe_ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    proj_pipe_ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    proj_pipe_ci.stage.module = proj_mod;
    proj_pipe_ci.stage.pName = "main";
    proj_pipe_ci.layout = dgs_projection_layout_;
    VK_CHECK(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &proj_pipe_ci, nullptr, &dgs_projection_pipeline_));

    vkDestroyShaderModule(device_, proj_mod, nullptr);

    // B. Pipeline de Ordenação Bitônica Compute
    VkShaderModuleCreateInfo sort_ci = {};
    sort_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    sort_ci.codeSize = bitonic_sort_comp_spv_len * sizeof(uint32_t);
    sort_ci.pCode = bitonic_sort_comp_spv;
    VkShaderModule sort_mod;
    VK_CHECK(vkCreateShaderModule(device_, &sort_ci, nullptr, &sort_mod));

    VkPushConstantRange sort_pc = {};
    sort_pc.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    sort_pc.offset = 0;
    sort_pc.size = 32;

    VkPipelineLayoutCreateInfo sort_layout_ci = {};
    sort_layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    sort_layout_ci.pushConstantRangeCount = 1;
    sort_layout_ci.pPushConstantRanges = &sort_pc;
    VK_CHECK(vkCreatePipelineLayout(device_, &sort_layout_ci, nullptr, &dgs_sort_layout_));

    VkComputePipelineCreateInfo sort_pipe_ci = {};
    sort_pipe_ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    sort_pipe_ci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    sort_pipe_ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    sort_pipe_ci.stage.module = sort_mod;
    sort_pipe_ci.stage.pName = "main";
    sort_pipe_ci.layout = dgs_sort_layout_;
    VK_CHECK(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &sort_pipe_ci, nullptr, &dgs_sort_pipeline_));

    vkDestroyShaderModule(device_, sort_mod, nullptr);

    // C. Pipeline de Rasterização Graphics Bindless
    VkShaderModuleCreateInfo vert_ci = {};
    vert_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    vert_ci.codeSize = splat_raster_vert_spv_len * sizeof(uint32_t);
    vert_ci.pCode = splat_raster_vert_spv;
    VkShaderModule vert_mod;
    VK_CHECK(vkCreateShaderModule(device_, &vert_ci, nullptr, &vert_mod));

    auto frag_spv = LoadShaderSPV("shaders/ether_pass.frag.spv");
    VkShaderModule frag_mod = VK_NULL_HANDLE;
    if (!frag_spv.empty()) {
        VkShaderModuleCreateInfo frag_ci = {};
        frag_ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        frag_ci.codeSize = frag_spv.size() * sizeof(uint32_t);
        frag_ci.pCode = frag_spv.data();
        VK_CHECK(vkCreateShaderModule(device_, &frag_ci, nullptr, &frag_mod));
    } else {
        LOGE("[VULKAN 4DGS] Falha ao carregar shader fragmentado para rasterizador.");
    }

    VkPushConstantRange raster_pc = {};
    raster_pc.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    raster_pc.offset = 0;
    raster_pc.size = 96;

    VkPipelineLayoutCreateInfo raster_layout_ci = {};
    raster_layout_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    raster_layout_ci.pushConstantRangeCount = 1;
    raster_layout_ci.pPushConstantRanges = &raster_pc;
    VK_CHECK(vkCreatePipelineLayout(device_, &raster_layout_ci, nullptr, &dgs_raster_layout_));

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert_mod;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag_mod;
    stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vi = {};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo ia = {};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkViewport viewport = {0.0f, 0.0f, (float)swapchain_extent_.width, (float)swapchain_extent_.height, 0.0f, 1.0f};
    VkRect2D scissor = {{0, 0}, swapchain_extent_};
    VkPipelineViewportStateCreateInfo vp = {};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.pViewports = &viewport;
    vp.scissorCount = 1;
    vp.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rs = {};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms = {};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState cb_attach = {};
    cb_attach.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    cb_attach.blendEnable = VK_TRUE;
    cb_attach.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    cb_attach.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cb_attach.colorBlendOp = VK_BLEND_OP_ADD;
    cb_attach.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cb_attach.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cb_attach.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo blend = {};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &cb_attach;

    VkGraphicsPipelineCreateInfo pipe_ci = {};
    pipe_ci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipe_ci.stageCount = (frag_mod != VK_NULL_HANDLE) ? 2 : 1;
    pipe_ci.pStages = stages;
    pipe_ci.pVertexInputState = &vi;
    pipe_ci.pInputAssemblyState = &ia;
    pipe_ci.pViewportState = &vp;
    pipe_ci.pRasterizationState = &rs;
    pipe_ci.pMultisampleState = &ms;
    pipe_ci.pColorBlendState = &blend;
    pipe_ci.layout = dgs_raster_layout_;
    pipe_ci.renderPass = render_pass_;
    pipe_ci.subpass = 0;

    VK_CHECK(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipe_ci, nullptr, &dgs_raster_pipeline_));

    vkDestroyShaderModule(device_, vert_mod, nullptr);
    if (frag_mod != VK_NULL_HANDLE) {
        vkDestroyShaderModule(device_, frag_mod, nullptr);
    }

    LOGI("[VULKAN 4DGS] Pipelines do Ingestor e Rasterizador 4DGS forjadas com sucesso.");
}

void VulkanContext::Upload4DGSSplats(const float* data, size_t count) {
    if (device_ == VK_NULL_HANDLE || dgs_splat_buffer_ == VK_NULL_HANDLE) return;

    size_t size_in_bytes = count * sizeof(float);
    VkBuffer staging_buffer;
    VkDeviceMemory staging_memory;
    
    CreateBuffer(size_in_bytes, 
                 VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
                 staging_buffer, 
                 staging_memory);

    void* mapped_data;
    VK_CHECK(vkMapMemory(device_, staging_memory, 0, size_in_bytes, 0, &mapped_data));
    memcpy(mapped_data, data, size_in_bytes);
    vkUnmapMemory(device_, staging_memory);

    VkCommandBuffer cmd = BeginOneTimeCommands();
    VkBufferCopy copy_region = {};
    copy_region.srcOffset = 0;
    copy_region.dstOffset = 0;
    copy_region.size = size_in_bytes;
    vkCmdCopyBuffer(cmd, staging_buffer, dgs_splat_buffer_, 1, &copy_region);
    EndOneTimeCommands(cmd);

    vkDestroyBuffer(device_, staging_buffer, nullptr);
    vkFreeMemory(device_, staging_memory, nullptr);

    static uint32_t upload_log_count = 0;
    if (upload_log_count++ % 120 == 0) {
        LOGI("[VULKAN 4DGS] %zu floats transferidos para a VRAM local com sucesso (mostrando amostra).", count);
    }
}

void VulkanContext::Dispatch4DGSSortAndProjection(VkCommandBuffer cmd, const float* view_proj_matrix, uint32_t active_count) {
    if (dgs_projection_pipeline_ == VK_NULL_HANDLE || dgs_sort_pipeline_ == VK_NULL_HANDLE) return;

    uint32_t padded_size = 1;
    while (padded_size < active_count) {
        padded_size *= 2;
    }
    if (padded_size < 1024) padded_size = 1024;

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, dgs_projection_pipeline_);

    struct ProjPushConstants {
        uint64_t splat_buffer_addr;
        uint64_t sort_buffer_addr;
        float view_proj[16];
        uint32_t num_splats;
        uint32_t padded_size;
        uint32_t pad[2];
    } proj_pc;

    proj_pc.splat_buffer_addr = dgs_splat_addr_;
    proj_pc.sort_buffer_addr = dgs_sort_addr_;
    memcpy(proj_pc.view_proj, view_proj_matrix, 64);
    proj_pc.num_splats = active_count;
    proj_pc.padded_size = padded_size;

    vkCmdPushConstants(cmd, dgs_projection_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 96, &proj_pc);

    uint32_t proj_groups = (padded_size + 255) / 256;
    vkCmdDispatch(cmd, proj_groups, 1, 1);

    VkMemoryBarrier sort_barrier = {};
    sort_barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    sort_barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    sort_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &sort_barrier, 0, nullptr, 0, nullptr);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, dgs_sort_pipeline_);

    struct SortPushConstants {
        uint64_t unused_splat_addr;
        uint64_t sort_buffer_addr;
        uint32_t stage;
        uint32_t step;
    } sort_pc;

    sort_pc.unused_splat_addr = 0;
    sort_pc.sort_buffer_addr = dgs_sort_addr_;

    for (uint32_t stage = 2; stage <= padded_size; stage <<= 1) {
        for (uint32_t step = stage >> 1; step > 0; step >>= 1) {
            sort_pc.stage = stage;
            sort_pc.step = step;
            vkCmdPushConstants(cmd, dgs_sort_layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 24, &sort_pc);
            
            vkCmdDispatch(cmd, proj_groups, 1, 1);

            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &sort_barrier, 0, nullptr, 0, nullptr);
        }
    }

    VkMemoryBarrier final_barrier = {};
    final_barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    final_barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    final_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 1, &final_barrier, 0, nullptr, 0, nullptr);
}

void VulkanContext::Render4DGSSplats(VkCommandBuffer cmd) {
    if (dgs_raster_pipeline_ == VK_NULL_HANDLE || dgs_splat_buffer_ == VK_NULL_HANDLE) return;

    uint32_t active_count = ai::arboris::os::Arboris4DGSPipeline::Instance().GetSPZCount();
    if (active_count == 0) return;

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dgs_raster_pipeline_);

    float pitch_val = 0.0f;
    float roll_val = 0.0f;
    const auto* compass = arboris::hardware::ImuSensor::Instance().GetLatestCompassState();
    if (compass) {
        pitch_val = compass->pitch;
        roll_val = compass->roll;
    }

    float cosP = cos(pitch_val);
    float sinP = sin(pitch_val);
    float cosR = cos(roll_val);
    float sinR = sin(roll_val);

    float rot_matrix[16] = {
        cosR,  sinP*sinR, -cosP*sinR, 0.0f,
        0.0f,  cosP,       sinP,      0.0f,
        sinR, -sinP*cosR,  cosP*cosR, 0.0f,
        0.0f,  0.0f,      -2.0f,      1.0f
    };
    
    float aspect = (float)swapchain_extent_.width / (float)swapchain_extent_.height;
    float fov = 1.0f / tan(30.0f * 3.14159265f / 180.0f);
    float proj[16] = {
        fov / aspect, 0.0f, 0.0f, 0.0f,
        0.0f,        fov,  0.0f, 0.0f,
        0.0f,        0.0f, -1.01f, -1.0f,
        0.0f,        0.0f, -0.2f,  0.0f
    };

    float view_proj[16];
    for (int r_idx = 0; r_idx < 4; ++r_idx) {
        for (int c_idx = 0; c_idx < 4; ++c_idx) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += proj[r_idx + k*4] * rot_matrix[k + c_idx*4];
            }
            view_proj[r_idx + c_idx*4] = sum;
        }
    }

    uint32_t padded_size = 1;
    while (padded_size < active_count) {
        padded_size *= 2;
    }
    if (padded_size < 1024) padded_size = 1024;

    struct RasterPushConstants {
        uint64_t splat_buffer_addr;
        uint64_t sort_buffer_addr;
        float view_proj[16];
        uint32_t num_splats;
        uint32_t padded_size;
        uint32_t pad[2];
    } raster_pc;

    raster_pc.splat_buffer_addr = dgs_splat_addr_;
    raster_pc.sort_buffer_addr = dgs_sort_addr_;
    memcpy(raster_pc.view_proj, view_proj, 64);
    raster_pc.num_splats = active_count;
    raster_pc.padded_size = padded_size;

    vkCmdPushConstants(cmd, dgs_raster_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, 96, &raster_pc);

    vkCmdDraw(cmd, active_count * 6, 1, 0, 0); 
}

uint32_t VulkanContext::FindMemoryType(uint32_t type_filter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties mem_properties;
    vkGetPhysicalDeviceMemoryProperties(physical_device_, &mem_properties);

    for (uint32_t i = 0; i < mem_properties.memoryTypeCount; i++) {
        if ((type_filter & (1 << i)) && (mem_properties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    LOGE("[VULKAN] Falha ao encontrar tipo de memória compatível.");
    abort();
}

void VulkanContext::CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& buffer_memory) {
    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = size;
    buffer_info.usage = usage;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VK_CHECK(vkCreateBuffer(device_, &buffer_info, nullptr, &buffer));

    VkMemoryRequirements mem_requirements;
    vkGetBufferMemoryRequirements(device_, buffer, &mem_requirements);

    VkMemoryAllocateInfo alloc_info{};
    alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc_info.allocationSize = mem_requirements.size;
    alloc_info.memoryTypeIndex = FindMemoryType(mem_requirements.memoryTypeBits, properties);

    VkMemoryAllocateFlagsInfo alloc_flags_info{};
    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) {
        alloc_flags_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
        alloc_flags_info.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        alloc_info.pNext = &alloc_flags_info;
    }

    VK_CHECK(vkAllocateMemory(device_, &alloc_info, nullptr, &buffer_memory));
    VK_CHECK(vkBindBufferMemory(device_, buffer, buffer_memory, 0));
}

} // namespace arboris::vulkan
