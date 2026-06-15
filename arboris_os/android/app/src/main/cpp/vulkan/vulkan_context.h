#pragma once
#include "../modules/rppg/rppg_core.h"
#include <android/asset_manager.h>
#include <android/hardware_buffer.h>
#include <android/native_window.h>
#include <camera/NdkCameraDevice.h>
#include <camera/NdkCameraManager.h>
#include <atomic>
#include <chrono>
#include <mutex>
#include <vector>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_android.h>

namespace arboris::vulkan {
rppg::RPPGResult GetLatestRppgResult();
struct ArborisTouchState {
    std::atomic<float> touch_x{0.0f};
    std::atomic<float> touch_y{0.0f};
    std::atomic<float> touch_pressure{0.0f};
};
extern ArborisTouchState g_TouchState;
struct VulkanConfig {
  uint32_t max_frames_in_flight = 2;
  uint32_t target_fps = 120;
  bool enable_validation = false;
  bool enable_compute = true;
};

// Estrutura de memória alinhada para os Push Constants do Compute Shader (Latência Zero)
//
// Layout espelha EXATAMENTE `PushConstants` em `rppg_mutator.comp`.
// Manter sincronizado: alterações no shader exigem mirror aqui.
//
// sizeof = 7*float + 2*uint32 = 28 + 8 = 36 bytes (abaixo do limite de 128B do Vulkan spec).
struct alignas(4) BiometricPushConstants {
    float rppg_amplitude;          // offset  0  — Amplitude LTC-estabilizada [-1, 1]
    float liveness_confidence;     // offset  4  — Confiança de vivacidade [0, 1]
    float heart_rate_bpm;          // offset  8  — BPM para modulação temporal
    float time_seconds;            // offset 12  — Tempo global para animação procedural
    float spo2;                    // offset 16  — SpO2 normalizado [0, 1]
    float signal_quality;          // offset 20  — Qualidade do sinal rPPG [0, 1]
    float delta_threshold;         // offset 24  — Limiar para Neo Tracking
    float covariance_alpha_scale;  // offset 28  — Ganho da deformação Σ (default 0.15f)
    uint32_t total_gaussians;      // offset 32  — Número total de partículas
    uint32_t frame_index;          // offset 36  — Índice do frame
};

class VulkanContext {
public:
  static VulkanContext &Instance();
  bool Initialize(ANativeWindow *window, AAssetManager *asset_mgr, const VulkanConfig &config = {});
  void Resize(int32_t width, int32_t height);
  bool DrawFrame(const rppg::RPPGResult &rppg_result);
  void Destroy();
  void SetBiometrics(float amplitude, float liveness, float bpm, float spo2);
  void SetRenderMode(float mode);
  float GetRenderMode() const;
  bool ImportCameraBuffer(AHardwareBuffer *ahb);
  void EnqueueCameraBuffer(AHardwareBuffer *ahb);
  void ReleaseCameraTexture();
  VkDevice GetDevice() const { return device_; }
  VkCommandPool GetCommandPool() const { return command_pool_; }
  bool IsInitialized() const { return initialized_.load(); }
  bool RecreateSwapchain();
  std::vector<uint32_t> LoadShaderSPV(const char *asset_path);
  void Upload4DGSSplats(const float* data, size_t count);
private:
  VulkanContext() = default;
  VkInstance instance_ = VK_NULL_HANDLE;
  VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  VkQueue graphics_queue_ = VK_NULL_HANDLE;
  VkQueue compute_queue_ = VK_NULL_HANDLE;
  uint32_t graphics_family_ = 0;
  uint32_t compute_family_ = 0;
  VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
  VkFormat swapchain_format_ = VK_FORMAT_R8G8B8A8_SRGB;
  VkExtent2D swapchain_extent_ = {0, 0};
  std::vector<VkImage> swapchain_images_;
  std::vector<VkImageView> swapchain_views_;
  VkRenderPass render_pass_ = VK_NULL_HANDLE;
  std::vector<VkFramebuffer> framebuffers_;
  VkPipeline ether_pipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout ether_layout_ = VK_NULL_HANDLE;
  VkPipeline compute_pipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout compute_pipeline_layout_ = VK_NULL_HANDLE;
  VkPipeline biometricComputePipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout computePipelineLayout_ = VK_NULL_HANDLE;
  VkBuffer splat_buffers_[4] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
  VkDeviceMemory splat_memory_[4] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
  
  // 4DGS Spatial Ingestion Engine
  VkBuffer dgs_splat_buffer_ = VK_NULL_HANDLE;
  VkDeviceMemory dgs_splat_memory_ = VK_NULL_HANDLE;
  VkDeviceAddress dgs_splat_addr_ = 0;

  VkBuffer dgs_sort_buffer_ = VK_NULL_HANDLE;
  VkDeviceMemory dgs_sort_memory_ = VK_NULL_HANDLE;
  VkDeviceAddress dgs_sort_addr_ = 0;

  VkPipeline dgs_projection_pipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout dgs_projection_layout_ = VK_NULL_HANDLE;
  VkPipeline dgs_sort_pipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout dgs_sort_layout_ = VK_NULL_HANDLE;
  VkPipeline dgs_raster_pipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout dgs_raster_layout_ = VK_NULL_HANDLE;

  VkDescriptorSetLayout compute_desc_layout_ = VK_NULL_HANDLE;
  VkDescriptorPool compute_desc_pool_ = VK_NULL_HANDLE;
  VkDescriptorSet compute_desc_set_ = VK_NULL_HANDLE;
  VkImage camera_image_ = VK_NULL_HANDLE;
  VkDeviceMemory camera_memory_ = VK_NULL_HANDLE;
  VkImageView camera_view_ = VK_NULL_HANDLE;
  VkSampler camera_sampler_ = VK_NULL_HANDLE;
  VkSamplerYcbcrConversion camera_ycbcr_conv_ = VK_NULL_HANDLE;
  VkImageView camera_y_view_ = VK_NULL_HANDLE;
  VkImageView camera_uv_view_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout camera_desc_layout_ = VK_NULL_HANDLE;
  VkDescriptorPool camera_desc_pool_ = VK_NULL_HANDLE;
  VkDescriptorSet camera_desc_set_ = VK_NULL_HANDLE;
  VkSampler sin_lut_sampler_ = VK_NULL_HANDLE;
  VkImageView sin_lut_view_ = VK_NULL_HANDLE;
  VkImage sin_lut_image_ = VK_NULL_HANDLE;
  VkDeviceMemory sin_lut_memory_ = VK_NULL_HANDLE;
  VkImage camera_image_old_ = VK_NULL_HANDLE;
  VkDeviceMemory camera_memory_old_ = VK_NULL_HANDLE;
  VkImageView camera_view_old_ = VK_NULL_HANDLE;
  struct CachedCameraTexture {
      AHardwareBuffer* buffer = nullptr;
      VkImage image = VK_NULL_HANDLE;
      VkDeviceMemory memory = VK_NULL_HANDLE;
      VkImageView view = VK_NULL_HANDLE;
      VkSampler sampler = VK_NULL_HANDLE;
      VkSamplerYcbcrConversion ycbcr_conv = VK_NULL_HANDLE;
      VkDescriptorPool desc_pool = VK_NULL_HANDLE;
      VkDescriptorSet desc_set = VK_NULL_HANDLE;
  };
  std::vector<CachedCameraTexture> camera_texture_cache_;
  void DestroyCachedTexture(CachedCameraTexture& entry);

  std::atomic<AHardwareBuffer *> pending_camera_buffer_{nullptr};
  bool camera_needs_transition_ = false;
  std::atomic<float> bio_amplitude_{0.0f}, bio_liveness_{0.0f}, bio_bpm_{72.0f}, bio_spo2_{0.98f};
  std::atomic<float> render_mode_{0.0f}; // 0.0 = Domus Orbe, 1.0 = Explorer Passthrough
  VkCommandPool command_pool_ = VK_NULL_HANDLE;
  std::vector<VkCommandBuffer> command_buffers_;
  VkSemaphore presentation_semaphore_ = VK_NULL_HANDLE;
  VkSemaphore render_finished_semaphore_ = VK_NULL_HANDLE;
  std::vector<VkFence> in_flight_fences_;
  uint32_t current_frame_ = 0;
  VkSemaphore lut_ready_semaphore_ = VK_NULL_HANDLE;
  VkSemaphore timeline_semaphore_ = VK_NULL_HANDLE;
  uint64_t current_frame_index_ = 0;
  PFN_vkWaitSemaphores vkWaitSemaphoresFunc_ = nullptr;
  ANativeWindow *window_ = nullptr;
  AAssetManager *asset_manager_ = nullptr;
  VulkanConfig config_;
  std::atomic<bool> initialized_{false};
  std::chrono::steady_clock::time_point start_time_;
  std::mutex render_mutex_;
  float pressure_x_ = 0.0f;
  float pressure_v_ = 0.0f;
  float last_physics_time_ = -1.0f;
  bool CreateInstance();
  bool CreateSurface();
  bool PickPhysicalDevice();
  bool CreateLogicalDevice();
  bool CreateSwapchain();
  bool CreateRenderPass();
  bool CreateFramebuffers();
  bool CreateCommandPool();
  bool CreateCommandBuffers();
  bool CreateSyncObjects();
  void CleanupSwapchain();
  void SetupResources();
  void CreateBiometricComputePipeline();
  void DispatchBiometricMutation(VkCommandBuffer commandBuffer, const BiometricPushConstants& bioData, uint32_t totalSplats);
  VkCommandBuffer BeginOneTimeCommands();
  void EndOneTimeCommands(VkCommandBuffer cmd);
  void OnDeviceDisconnected(void* ctx, ACameraDevice* device);
  void OnDeviceError(void* ctx, ACameraDevice* device, int error);
  void UploadSinLUT(VkBuffer staging, VkBuffer target, size_t size);

  // 4DGS Ingestion e Rasterização
  void Create4DGSPipelinesAndBuffers();
  void Dispatch4DGSSortAndProjection(VkCommandBuffer cmd, const float* view_proj_matrix, uint32_t active_count);
  void Render4DGSSplats(VkCommandBuffer cmd);
  uint32_t FindMemoryType(uint32_t type_filter, VkMemoryPropertyFlags properties);
  void CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer, VkDeviceMemory& buffer_memory);
};
} // namespace arboris::vulkan
