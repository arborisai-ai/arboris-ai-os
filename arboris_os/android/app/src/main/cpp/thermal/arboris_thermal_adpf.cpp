#include <android/thermal.h>
#include <android/log.h>
#include <unistd.h>
#include <dlfcn.h>
#include <atomic>

#define LOG_TAG "AurealisADPF"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// Variável global atômica que regula a densidade do Matryoshka Gaussian Splatting (MGS)
extern std::atomic<float> g_ThermalStressFactor;

// Dynamic function pointers to avoid API level issues on Android 10 (API 29)
typedef AThermalManager* (*PFN_AThermal_acquireManager)(void);
typedef float (*PFN_AThermal_getThermalHeadroom)(AThermalManager*, int32_t);
typedef void (*PFN_AThermal_releaseManager)(AThermalManager*);

void monitor_thermal_headroom() {
    static PFN_AThermal_acquireManager fn_acquireManager = nullptr;
    static PFN_AThermal_getThermalHeadroom fn_getThermalHeadroom = nullptr;
    static PFN_AThermal_releaseManager fn_releaseManager = nullptr;
    static bool resolved = false;
    static bool resolve_failed = false;

    if (!resolved && !resolve_failed) {
        void* libandroid = dlopen("libandroid.so", RTLD_NOW | RTLD_LOCAL);
        if (libandroid) {
            fn_acquireManager = (PFN_AThermal_acquireManager)dlsym(libandroid, "AThermal_acquireManager");
            fn_getThermalHeadroom = (PFN_AThermal_getThermalHeadroom)dlsym(libandroid, "AThermal_getThermalHeadroom");
            if (!fn_getThermalHeadroom) {
                // Tentar nome alternativo se necessário (ex: getEstimatedThermalHeadroom no NDK antigo/novo)
                fn_getThermalHeadroom = (PFN_AThermal_getThermalHeadroom)dlsym(libandroid, "AThermal_getEstimatedThermalHeadroom");
            }
            fn_releaseManager = (PFN_AThermal_releaseManager)dlsym(libandroid, "AThermal_releaseManager");
            
            if (fn_acquireManager && fn_getThermalHeadroom && fn_releaseManager) {
                resolved = true;
                LOGI("[ADPF] Funções térmicas dinâmicas resolvidas com sucesso.");
            } else {
                resolve_failed = true;
                LOGE("[ADPF] Falha ao resolver funções térmicas do NDK.");
            }
            dlclose(libandroid);
        } else {
            resolve_failed = true;
            LOGE("[ADPF] Falha ao abrir libandroid.so.");
        }
    }

    if (!resolved) {
        // Fallback: se não puder ler headroom (API < 31), manter em 1.0f (homeostase total)
        g_ThermalStressFactor.store(1.0f, std::memory_order_relaxed);
        return;
    }

    AThermalManager* thermal_manager = fn_acquireManager();
    if (!thermal_manager) {
        // Fallback para Modo Inercial estável caso o subsistema host falhe
        g_ThermalStressFactor.store(1.0f, std::memory_order_relaxed);
        return;
    }

    // Previsão física para os próximos 2 segundos sob taxa de atualização estável (120Hz)
    int32_t forecast_seconds = 2;
    float headroom = fn_getThermalHeadroom(thermal_manager, forecast_seconds);

    // Escalonamento adaptativo preventivo contra o estrangulamento (throttling) do MediaTek
    if (headroom > 1.2f) { 
        // Estresse Severo: Redução agressiva para 45% dos elipsoides ativos
        g_ThermalStressFactor.store(0.45f, std::memory_order_relaxed);
        LOGI("[ADPF] Estado crítico detectado. Fator de estresse comprimido para: %.2f (Headroom: %.2f)", 
             g_ThermalStressFactor.load(), headroom);
    } else if (headroom > 0.85f) {
        // Estágio preventivo: Poda suave para reter estabilidade de frame pacing (8.33ms)
        g_ThermalStressFactor.store(0.75f, std::memory_order_relaxed);
    } else {
        // Homeostase total: Dissipação sob controle e VRAM desimpedida
        g_ThermalStressFactor.store(1.0f, std::memory_order_relaxed);  
    }

    // Liberação compulsória do handle contra vazamento de memória e inanição do kernel
    fn_releaseManager(thermal_manager);
}
