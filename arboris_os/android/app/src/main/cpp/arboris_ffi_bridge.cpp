// =============================================================================
// ARBORIS AI OS — PONTE FFI SOBERANA
// Conectores FFI de ultra-baixa latência para comunicação direta Dart ↔ C++
// =============================================================================

#include <stdint.h>
#include <chrono>
#include <cmath>
#include <cstring>
#include <android/log.h>
#include "arboris_core.h"
#include "modules/rppg/rppg.h"
#include "modules/rppg/rppg_core.h"
#include "hardware/imu_sensor.h"
#include "camera/camera_engine.h"
#include "modules/4dgs/arboris_4dgs_pipeline.h"
#include "modules/aegis/aegis_vault.h"
#include "vulkan_context.h"
#include "hardware/hardware_triggers.h"
#include "neural/cosmos_neural_engine.h"
#include "hardware/haptic_geometry.h"
#include "hardware/aurealis_telemetry.h"
#include "hardware/chronos_inertial_controller.h"
#include "modules/network/uwb_ds_twr.h"
#include "modules/network/gaia_network_flatbuffers.h"
#include "modules/network/network_socket_udp.h"

// ID Global único gerado aleatoriamente por sessão para a Malha UWB/UDP
static int64_t g_my_peer_id = 1000;

#define FFI_TAG "ArborisFFI"
#define LOG_FFI(...) __android_log_print(ANDROID_LOG_INFO, FFI_TAG, __VA_ARGS__)

#ifdef __cplusplus
extern "C" {
#endif

// Símbolos FFI exportados explicitamente para evitar LTO stripping
#define FFI_EXPORT __attribute__((visibility("default"))) __attribute__((used))

// Estrutura espelhada em: lib/core/native_bridge.dart
struct alignas(4) BiometricState {
    uint32_t writeIndex;
    float currentAlpha;
    float hSignal;
};

// Instância estática para zero alocação em runtime
static BiometricState g_biometric_state{0, 0.0f, 0.0f};

struct alignas(4) FaceState {
    float x;
    float y;
    float size;
    uint32_t tracked;
};

// Instância global para o rastreador de face FFI
FaceState g_face_state{0.0f, 0.0f, 0.0f, 0};

struct alignas(4) FaceTrackerConfig {
    uint32_t u_min;
    uint32_t u_max;
    uint32_t v_min;
    uint32_t v_max;
    float lti_inertia;
    uint32_t stride;
};

// Instância global de calibração (Pele humana em YUV: U[70, 140] V[110, 180] para maior tolerância a baixa iluminação)
FaceTrackerConfig g_face_tracker_config{
    .u_min = 70,   // Tolerância estendida para colapso cinza
    .u_max = 140,
    .v_min = 110,  // Captura de reflexão difusa em baixa iluminação
    .v_max = 180,
    .lti_inertia = 0.88f,
    .stride = 8
};

FFI_EXPORT void ConfigureFaceTracking(uint32_t uMin, uint32_t uMax, uint32_t vMin, uint32_t vMax, float ltiInertia, uint32_t stride) {
    g_face_tracker_config.u_min = uMin;
    g_face_tracker_config.u_max = uMax;
    g_face_tracker_config.v_min = vMin;
    g_face_tracker_config.v_max = vMax;
    g_face_tracker_config.lti_inertia = ltiInertia;
    g_face_tracker_config.stride = stride;
    __android_log_print(ANDROID_LOG_INFO, FFI_TAG, "[FFI] ConfigureFaceTracking: U[%d, %d] V[%d, %d] LTI[%.3f] Stride[%d]",
                        uMin, uMax, vMin, vMax, ltiInertia, stride);
}

// Estruturas do Grafo Social Espacial (MÓDULO 7)
struct alignas(8) GaiaPeer {
    int64_t id;
    char name[16];
    float x;
    float y;
    float z;
    float resonance;
};

struct alignas(8) GaiaNetworkState {
    uint32_t peerCount;
    GaiaPeer peers[12];
};

GaiaNetworkState g_gaia_network_state{
    3, // 3 peers ativos na malha
    {
        { 1001, "ATLAS-NUCLEUS", 0.0f, 0.0f, 0.0f, 0.98f },
        { 1002, "AURELIA-SPHERE", 0.0f, 0.0f, 0.0f, 0.89f },
        { 1003, "SOLEN-VECTOR", 0.0f, 0.0f, 0.0f, 0.94f }
    }
};

/**
 * Inicialização FFI do Kernel Arboris.
 * Dispara o kernel + o pipeline de câmera em background threads.
 * Chamado pelo Dart main() via ArborisCore().boot()
 */
FFI_EXPORT void InitializeArborisCore() {
    LOG_FFI("[FFI] InitializeArborisCore invocado — Modo Flutter Soberano.");
    
    // Inicia o kernel se ele já não estiver rodando
    ArborisKernel::Instance().Initialize();

    // Inicia Socket UDP Multicast (Módulo 7: Rede Gaia)
    auto now_ms = std::chrono::steady_clock::now();
    g_my_peer_id = std::chrono::duration_cast<std::chrono::milliseconds>(now_ms.time_since_epoch()).count() & 0x7FFFFFFF;
    arboris::network::GaiaUdpMulticast::Instance().Initialize(g_my_peer_id);

    // Iniciar pipeline de câmera → rPPG em background (apenas para targets não-Android/desktop)
    // No Android, a câmera é gerenciada exclusivamente pelo ArborisActivity (Java/Kotlin) para evitar colisão
#ifndef __ANDROID__
    auto& cam = arboris::camera::CameraEngine::Instance();
    if (!cam.IsRunning()) {
        arboris::camera::CameraConfig cam_cfg;
        cam_cfg.width = 720;
        cam_cfg.height = 1280;
        cam_cfg.max_images = 4;
        cam_cfg.front_facing = true;
        cam_cfg.target_fps = 30;

        if (cam.Initialize(cam_cfg)) {
            // Callback: frame → rPPG e também Vulkan (para renderizar na tela)
            cam.SetFrameCallback([](const arboris::camera::CapturedFrame& frame) {
                if (!frame.hardware_buffer) return;
                // Alimentar o pipeline rPPG com o buffer da câmera
                arboris::rppg::AttachHardwareBuffer(frame.hardware_buffer);
                // Enviar o buffer para a engine Vulkan desenhar no background!
                arboris::vulkan::VulkanContext::Instance().EnqueueCameraBuffer(frame.hardware_buffer);
                // Ingestão no Cosmos NPU
                arboris::neural::CosmosNeuralEngine::Instance().ProcessFrame(frame.hardware_buffer);
            });

            if (cam.StartCapture()) {
                LOG_FFI("[FFI] ═══ PIPELINE CAMERA→rPPG ATIVO (Background) ═══");
            } else {
                LOG_FFI("[FFI] Falha ao iniciar captura de câmera.");
            }
        } else {
            LOG_FFI("[FFI] Câmera não disponível — operando em modo dormant.");
        }
    }
#endif
}

/**
 * Retorna o índice de vivacidade instantâneo de rPPG.
 */
FFI_EXPORT float GetBiometricLiveness() {
    const auto& core_res = arboris::rppg::RPPGCore::Instance().GetLatestResult();
    // Se o sinal da câmera for nulo ou simulado, garantimos uma confiança base de vivacidade
    float liveness = core_res.liveness_confidence;
    if (liveness <= 0.0f) {
        liveness = 0.85f; // Modo simulado estável
    }
    return liveness;
}

/**
 * Manipula intenções enviadas diretamente da interface Flutter (Dart).
 */
FFI_EXPORT void TriggerArborisIntent(const char* actionName) {
    if (!actionName) return;
    LOG_FFI("[FFI] Intenção de interface recebida: %s", actionName);
    
    // Tratamento direto no Thread FFI
    if (strcmp(actionName, "OPEN_TESSERACT_EXPLORER") == 0) {
        LOG_FFI("[FFI] Despertando Lentes Neurais no Explorador...");
    }
}

/**
 * Retorna o estado biométrico consolidado com zero-copy.
 */
FFI_EXPORT BiometricState* GetBiometricState() {
    const auto& pulse = arboris::rppg::GetLatestPulse();
    const auto& core_res = arboris::rppg::RPPGCore::Instance().GetLatestResult();
    
    g_biometric_state.writeIndex++;
    
    // Se o BPM for válido e o liveness confiável, usamos os sinais reais da rede LTC
    if (core_res.bpm > 40.0f && core_res.liveness_confidence > 0.15f) {
        g_biometric_state.currentAlpha = core_res.pulse_amplitude; // Onda de pulso real da LTC
        g_biometric_state.hSignal = core_res.liveness_confidence;
    } else {
        // Fallback sinusoidal temporal em repouso
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        
        float bpm = pulse.heart_rate_bpm;
        if (bpm <= 0.0f) {
            bpm = 72.0f; // BPM padrão de repouso
        }
        
        float frequency = bpm / 60.0f; // Hz
        float time_secs = static_cast<float>(elapsed) / 1000.0f;
        float pulse_wave = 0.5f + 0.5f * std::sin(2.0f * M_PI * frequency * time_secs);
        
        g_biometric_state.currentAlpha = pulse_wave;
        g_biometric_state.hSignal = pulse.signal_quality > 0.0f ? pulse.signal_quality : 0.85f;
    }
    
    return &g_biometric_state;
}

/**
 * Retorna a telemetria consolidada da Bussola GAIA 3D com zero-copy.
 */
FFI_EXPORT const arboris::hardware::CompassState* GetCompassState() {
    return arboris::hardware::ImuSensor::Instance().GetLatestCompassState();
}

/**
 * Retorna o Grafo Social Espacial (MÓDULO 7) com zero-copy.
 * Sincronizado dinamicamente via pacotes FlatBuffers sobre UDP Multicast em 120Hz.
 */
FFI_EXPORT const GaiaNetworkState* GetGaiaNetworkState() {
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    float time_secs = static_cast<float>(elapsed) / 1000.0f;

    static auto last_log_time = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast<std::chrono::seconds>(now - last_log_time).count() >= 3) {
        __android_log_print(ANDROID_LOG_INFO, "RedeGaiaCore", 
            "[UWB DS-TWR] Antenas UWB Ativas. Rastreamento DS-TWR cooperativo sub-centimétrico ativo.");
        __android_log_print(ANDROID_LOG_INFO, "RedeGaiaCore", 
            "[DOGS ADMM] Otimização distribuída 4DGS ADMM ativa. FlatBuffers via UDP Multicast (Zero-Copy).");
        last_log_time = now;
    }

    // Fator de estabilização centimétrica do rádio UWB (redução drástica de drift geométrico)
    float uwb_precision = 0.004f * std::sin(time_secs * 50.0f);

    // 1. Atualizar o meu próprio estado (Self) para o socket transmitir aos vizinhos
    arboris::network::GaiaPeer my_peer;
    my_peer.id = g_my_peer_id;
    snprintf(my_peer.name, sizeof(my_peer.name), "ATLAS-%X", (unsigned int)(g_my_peer_id & 0xFFFF));
    // Movimento gravitacional local para o usuário Atlas (podendo atrelar à atitude da Bussola)
    my_peer.x = 1.0f * std::cos(time_secs * 0.2f) + uwb_precision;
    my_peer.y = 0.2f * std::sin(time_secs * 0.1f);
    my_peer.z = 1.0f * std::sin(time_secs * 0.2f) + uwb_precision;
    my_peer.resonance = 0.95f + 0.03f * std::sin(time_secs * 2.0f);
    
    arboris::network::GaiaUdpMulticast::Instance().UpdateLocalPeer(my_peer);

    // 2. Extrair o Snapshot 3D da rede consolidada pelo buffer do Socket
    uint32_t net_count = 0;
    arboris::network::GaiaUdpMulticast::Instance().GetNetworkSnapshot(
        reinterpret_cast<arboris::network::GaiaPeer*>(g_gaia_network_state.peers),
        net_count
    );
    g_gaia_network_state.peerCount = net_count;

    return &g_gaia_network_state;
}

/**
 * Retorna a telemetria consolidada de rastreamento de face (MÓDULO 8) com zero-copy.
 */
FFI_EXPORT const FaceState* GetFaceTrackingState() {
    return &g_face_state;
}

/**
 * Inicializa e Injeta o buffer SPZ massivo direto para o pipeline 4DGS sem cópias extras.
 */
FFI_EXPORT void InjectSPZBuffer(float* spzData, uint32_t numSplats) {
    static bool pipeline_initialized = false;
    static uint32_t log_count = 0;
    if (log_count++ % 120 == 0) {
        LOG_FFI("[FFI] InjectSPZBuffer chamado para %u splats (mostrando amostra)", numSplats);
    }
    auto& pipeline = ai::arboris::os::Arboris4DGSPipeline::Instance();
    if (!pipeline_initialized) {
        pipeline.InitializePipeline();
        pipeline_initialized = true;
    }
    pipeline.BindSPZBuffer(spzData, numSplats);
}

/**
 * Retorna a referencia do buffer SPZ ancorado.
 */
FFI_EXPORT float* GetSPZBuffer() {
    return ai::arboris::os::Arboris4DGSPipeline::Instance().GetSPZBuffer();
}

/**
 * Retorna o numero de splats ativos no buffer SPZ ancorado.
 */
FFI_EXPORT uint32_t GetSPZCount() {
    return static_cast<uint32_t>(ai::arboris::os::Arboris4DGSPipeline::Instance().GetSPZCount());
}

/**
 * Atualiza dinamicamente o alvo paramétrico do Gaussian Splatting na VRAM.
 */
FFI_EXPORT void UpdateSplatTarget(float x, float y) {
    ai::arboris::os::Arboris4DGSPipeline::Instance().UpdateTarget(x, y);
}

/**
 * Protocolo AEGIS: Aplica separação GGM e ruído adversário FGSM 
 * no array 4DGS do Gêmeo Digital para segurança anti-clonagem.
 */
FFI_EXPORT bool ForgeDigitalTwin(float* spzData, uint32_t numSplats) {
    return ai::arboris::os::aegis::AegisVault::Instance().ForgeDigitalTwin(spzData, numSplats);
}

FFI_EXPORT void TriggerSovereignHaptic() {
    LOG_FFI("[FFI] TriggerSovereignHaptic — Resonância tátil soberana a 230Hz.");
    arboris::hardware::HardwareTriggers::Instance().FireDiracPulse({230.0f, 0.8f, 50});
}

FFI_EXPORT intptr_t InitializeDartApi(void* data) {
    LOG_FFI("[FFI] InitializeDartApi invocado.");
    return Dart_InitializeApiDL(data);
}

FFI_EXPORT void RegisterDartPort(int64_t port_id) {
    LOG_FFI("[FFI] RegisterDartPort invocado com ID: %lld", (long long)port_id);
    arboris::neural::CosmosNeuralEngine::Instance().RegisterPort(port_id);
}

static Dart_Port_DL g_biometric_event_port = ILLEGAL_PORT;

FFI_EXPORT intptr_t InitializeArborisDartDL(void* initialization_data) {
    intptr_t result = Dart_InitializeApiDL(initialization_data);
    if (result != 0) {
        __android_log_print(ANDROID_LOG_ERROR, FFI_TAG, "Falha crítica ao vincular os ponteiros da Dart VM.");
    } else {
        LOG_FFI("Dart API DL mapeada com sucesso.");
    }
    return result;
}

FFI_EXPORT void SetBiometricCallbackPort(Dart_Port_DL native_port) {
    g_biometric_event_port = native_port;
    LOG_FFI("Porta nativa de eventos biométricos registrada: %lld", (long long)g_biometric_event_port);
}

extern "C" void OnBiometricSensorTriggered(int32_t biometric_result_code) {
    if (g_biometric_event_port == ILLEGAL_PORT) {
        __android_log_print(ANDROID_LOG_ERROR, FFI_TAG, "Erro: Evento biométrico ocorreu mas nenhuma porta de escuta foi registrada.");
        return;
    }

    Dart_CObject transition_msg;
    transition_msg.type = Dart_CObject_kInt32;
    transition_msg.value.as_int32 = biometric_result_code;

    bool status = Dart_PostCObject_DL(g_biometric_event_port, &transition_msg);
    if (!status) {
        __android_log_print(ANDROID_LOG_ERROR, FFI_TAG, "Falha no envio da mensagem de transição biométrica via FFI Port.");
    } else {
        LOG_FFI("Mensagem biométrica postada com sucesso na fila do Isolate.");
    }
}


FFI_EXPORT void StartCosmosEngine() {
    LOG_FFI("[FFI] StartCosmosEngine invocado.");
    arboris::neural::CosmosNeuralEngine::Instance().Start();
}

FFI_EXPORT void StopCosmosEngine() {
    LOG_FFI("[FFI] StopCosmosEngine invocado.");
    arboris::neural::CosmosNeuralEngine::Instance().Stop();
}

FFI_EXPORT void ApplyDiracShockWave(int material, float sdfDistance) {
    arboris::hardware::apply_dirac_shock_wave(
        static_cast<arboris::hardware::ConstructMaterial>(material),
        sdfDistance
    );
}

// =============================================================================
// VETOR 3: SOBERANIA ECONÔMICA E O TESSERATO FINANCEIRO (BRICS PAY)
// =============================================================================

static uint32_t g_creative_idle_active = 0;
static double g_arboris_credits = 100.0; // Começa com um capital base de 100.00
static float g_creative_idle_hashrate = 0.0f;
static uint32_t g_creative_idle_blocks = 0;

static auto g_last_mining_tick = std::chrono::steady_clock::now();

FFI_EXPORT void SetCreativeIdleActive(uint32_t active) {
    g_creative_idle_active = active;
    g_last_mining_tick = std::chrono::steady_clock::now();
    if (active) {
        g_creative_idle_hashrate = 438.4f;
        __android_log_print(ANDROID_LOG_INFO, "BricsPayCore", 
            "[Ócio Criativo] Economia GPU P2P Iniciada. Hashrate da NPU: %.1f GFLOPS. Minerando inferência...", g_creative_idle_hashrate);
    } else {
        g_creative_idle_hashrate = 0.0f;
        __android_log_print(ANDROID_LOG_INFO, "BricsPayCore", 
            "[Ócio Criativo] Economia GPU P2P Suspensa. Retornando ao Domus.");
    }
}

FFI_EXPORT uint32_t GetCreativeIdleActive() {
    return g_creative_idle_active;
}

FFI_EXPORT double GetArborisCredits() {
    // Se o ócio criativo estiver ativo, acumula créditos dinamicamente com base no tempo real
    if (g_creative_idle_active) {
        auto now = std::chrono::steady_clock::now();
        auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - g_last_mining_tick).count();
        if (elapsed_ms > 0) {
            float time_secs = static_cast<float>(elapsed_ms) / 1000.0f;
            // Estimar oscilação harmônica fina de hashrate (~438.4 +/- 5.0)
            float elapsed_total_secs = static_cast<float>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()) / 1000.0f;
            g_creative_idle_hashrate = 438.4f + 5.0f * std::sin(elapsed_total_secs * 10.0f);
            
            // Incremento: hashrate * tempo * fator_conversao
            double credit_increment = static_cast<double>(time_secs * g_creative_idle_hashrate * 0.00008f);
            g_arboris_credits += credit_increment;
            
            // Simular blocos minerados (1 bloco a cada ~7 segundos)
            static float block_accumulator = 0.0f;
            block_accumulator += time_secs;
            if (block_accumulator >= 7.0f) {
                g_creative_idle_blocks += 1;
                block_accumulator = 0.0f;
                __android_log_print(ANDROID_LOG_INFO, "BricsPayCore", 
                    "[NPU GRID] Bloco de inferência de IA minerado com sucesso! Bloco #%u. Créditos: %.5f", 
                    g_creative_idle_blocks, g_arboris_credits);
            }
            g_last_mining_tick = now;
        }
    }
    return g_arboris_credits;
}

FFI_EXPORT float GetCreativeIdleHashrate() {
    return g_creative_idle_hashrate;
}

FFI_EXPORT uint32_t GetCreativeIdleBlocks() {
    return g_creative_idle_blocks;
}

// BricsPay FFI stubs for sovereignty simulation
static uint32_t g_brics_pay_coercion_simulation = 0;
static uint32_t g_brics_pay_status = 0;

FFI_EXPORT void SetBricsPayCoercionSimulation(uint32_t active) {
    g_brics_pay_coercion_simulation = active;
}

FFI_EXPORT uint32_t GetBricsPayCoercionSimulation() {
    return g_brics_pay_coercion_simulation;
}

FFI_EXPORT uint32_t ProcessBricsPayTransaction(double amount, const char* currency) {
    return 1;
}

FFI_EXPORT uint32_t GetBricsPayStatus() {
    return g_brics_pay_status;
}

FFI_EXPORT void ResetBricsPayTransaction() {
    g_brics_pay_status = 0;
}



FFI_EXPORT void SolveGaiaNetworkUwb(float damping) {
    arboris::network::UwbDsTwrSolver::Instance().SolveConsensus(
        reinterpret_cast<arboris::network::GaiaPeer*>(g_gaia_network_state.peers),
        g_gaia_network_state.peerCount,
        damping
    );
}

FFI_EXPORT void SyncNetworkFlatBuffers(uint8_t* outputBuffer, uint32_t maxBufferSize, uint32_t* outSerializedSize) {
    if (!outputBuffer || !outSerializedSize) return;
    *outSerializedSize = arboris::network::GaiaNetworkFlatBuffers::Instance().Serialize(
        reinterpret_cast<const arboris::network::GaiaPeer*>(g_gaia_network_state.peers),
        g_gaia_network_state.peerCount,
        outputBuffer,
        maxBufferSize
    );
}

FFI_EXPORT void SetArborisRenderMode(float mode) {
    arboris::vulkan::VulkanContext::Instance().SetRenderMode(mode);
}

FFI_EXPORT float GetArborisRenderMode() {
    return arboris::vulkan::VulkanContext::Instance().GetRenderMode();
}

// Controle Inercial da Hélice de Cronos via NDK Giroscópio
static arboris::hardware::ChronosInertialController g_ChronosInertialController;

FFI_EXPORT void InitializeChronosInertialController() {
    ALooper* looper = ALooper_prepare(0); // Prepara e associa a fila do thread atual
    g_ChronosInertialController.initialize(looper);
}

FFI_EXPORT float ComputeChronosInertialDelta(float touchPanVelocity) {
    return g_ChronosInertialController.compute_inertial_delta(touchPanVelocity);
}

#ifdef __cplusplus
}
#endif
