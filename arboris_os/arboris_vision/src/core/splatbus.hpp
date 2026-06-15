#pragma once
#define ARBORIS_EXPORT __attribute__((visibility("default")))

extern "C" {
    ARBORIS_EXPORT void transmit_zero_copy_pointer(VkDeviceMemory raw_gpu_memory) noexcept;
}
