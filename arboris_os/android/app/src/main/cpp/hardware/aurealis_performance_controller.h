#pragma once
#include <android/thermal.h>
#include <vulkan/vulkan.h>
#include <vector>
#include <algorithm>
#include <cmath>
#include <dlfcn.h>
#include <jni.h>

// Definir os tipos de assinatura das funções do NDK Thermal API (API 30+)
typedef AThermalManager* (*PFN_AThermal_acquireManager)(void);
typedef AThermalStatus (*PFN_AThermal_getCurrentThermalStatus)(AThermalManager*);
typedef void (*PFN_AThermal_releaseManager)(AThermalManager*);

// Estruturas de controle do Éter Vivo
struct GaussianPrimitive {
    float position[3];
    float rotation[4];
    float scale[3];
    float opacity;
    float contribution_score; // Calculado no passe anterior de rasterização
};

class AurealisPerformanceController {
private:
    AThermalManager* thermal_manager = nullptr;
    float base_pruning_threshold = 0.05f; // Opacidade mínima regulamentar
    uint32_t active_primitive_count = 0;
    
    PFN_AThermal_acquireManager fn_acquireManager = nullptr;
    PFN_AThermal_getCurrentThermalStatus fn_getCurrentThermalStatus = nullptr;
    PFN_AThermal_releaseManager fn_releaseManager = nullptr;
    bool resolved = false;

public:
    AurealisPerformanceController() = default;

    void InitializeThermalTelemetry(JNIEnv* env, jobject context) {
        // Resolução dinâmica para suportar minSdk 29 e evitar linker errors em tempo de carga
        void* libandroid = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
        if (libandroid) {
            fn_acquireManager = (PFN_AThermal_acquireManager)dlsym(libandroid, "AThermal_acquireManager");
            fn_getCurrentThermalStatus = (PFN_AThermal_getCurrentThermalStatus)dlsym(libandroid, "AThermal_getCurrentThermalStatus");
            fn_releaseManager = (PFN_AThermal_releaseManager)dlsym(libandroid, "AThermal_releaseManager");
            
            if (fn_acquireManager && fn_getCurrentThermalStatus && fn_releaseManager) {
                thermal_manager = fn_acquireManager();
                resolved = true;
            }
            dlclose(libandroid);
        }
    }

    float EvaluateThermalThrottling() {
        if (!resolved || !thermal_manager) return 1.0f;

        // Captura direta sem overhead do status térmico do silício
        AThermalStatus status = fn_getCurrentThermalStatus(thermal_manager);
        
        switch (status) {
            case ATHERMAL_STATUS_NONE:       return 1.0f;  // Condição Nominal: Força Máxima
            case ATHERMAL_STATUS_LIGHT:      return 0.85f; // Dissipação Iniciada
            case ATHERMAL_STATUS_MODERATE:   return 0.70f; // Alinhamento Preventivo
            case ATHERMAL_STATUS_SEVERE:     return 0.50f; // Poda Agressiva Ativada
            case ATHERMAL_STATUS_CRITICAL:   return 0.30f; // Modo de Sobrevivência
            case ATHERMAL_STATUS_EMERGENCY:  return 0.10f; // Colapso Imediato / Modo Inercial
            case ATHERMAL_STATUS_SHUTDOWN:   return 0.00f; // Fusão Térmica Iminente
            default:                         return 1.0f;
        }
    }

    void ExecuteAdaptivePruning(std::vector<GaussianPrimitive>& splat_cloud, float thermal_factor) {
        // Equação de Modulação do Threshold com base no orçamento térmico residual
        // Formulação: tau = base_threshold / thermal_factor
        float adaptive_threshold = base_pruning_threshold / (thermal_factor + 1e-5f);
        
        // Bloqueio Zero-Allocation: Reordenamento in-place via particionamento linear de memória
        auto it = std::stable_partition(splat_cloud.begin(), splat_cloud.end(), 
            [adaptive_threshold](const GaussianPrimitive& primitive) {
                // Critério Mobile-GS: Poda por score de contribuição cumulativa no frame refratado
                return (primitive.opacity > adaptive_threshold) && 
                       (primitive.contribution_score > (adaptive_threshold * 0.5f));
            });

        // Contabiliza o novo limite físico de splats ativos na VRAM
        active_primitive_count = std::distance(splat_cloud.begin(), it);
    }

    uint32_t GetActivePrimitiveCount() const { return active_primitive_count; }

    void PushRenderConstants(VkCommandBuffer cmd_buffer, VkPipelineLayout layout) {
        // Injeção atômica dos parâmetros atualizados no Compute Shader via Push Constants
        uint32_t push_data[1] = { active_primitive_count };
        vkCmdPushConstants(
            cmd_buffer, 
            layout, 
            VK_SHADER_STAGE_COMPUTE_BIT, 
            0, 
            sizeof(push_data), 
            push_data
        );
    }

    ~AurealisPerformanceController() {
        if (resolved && thermal_manager && fn_releaseManager) {
            fn_releaseManager(thermal_manager);
        }
    }
};
