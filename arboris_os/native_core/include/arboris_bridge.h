#ifndef ARBORIS_BRIDGE_H
#define ARBORIS_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Símbolos FFI exportados explicitamente para evitar LTO stripping
#define FFI_EXPORT __attribute__((visibility("default"))) __attribute__((used))

struct alignas(4) BiometricState {
    uint32_t write_index;
    float current_alpha;
    float h_signal;
};

FFI_EXPORT void InitializeArborisCore();
FFI_EXPORT void UpdatePhysics(float deltaTime);
FFI_EXPORT float GetBiometricSyncStatus();
FFI_EXPORT void* Get4DRenderBuffer();

#ifdef __cplusplus
}
#endif

#endif // ARBORIS_BRIDGE_H
