#ifndef AUREALIS_LANGSPLAT_BRIDGE_H
#define AUREALIS_LANGSPLAT_BRIDGE_H

#include <vector>
#include <string>
#include <memory>
#include <shared_mutex>

namespace aurealis::cortex {

struct SplatSemanticToken {
    uint32_t group_id;
    uint32_t dictionary_index;
    float coefficient;
};

class LangSplatV2Bridge {
private:
    mutable std::shared_mutex bridge_mutex_;
    std::vector<float> global_dictionary_vram_addr_;
    uint32_t active_tokens_count_ = 0;

public:
    LangSplatV2Bridge() = default;
    ~LangSplatV2Bridge() = default;

    // Garante a alocação estática inicial (Zero-Allocation em loop)
    void InitializeGlobalDictionary(const std::vector<float>& src_dictionary);
    
    // Processa consultas em vocabulário aberto a 384 FPS nominais
    std::vector<uint32_t> QuerySemanticSphere(const std::string& query_token, float threshold);
    
    // Exporta offsets de deformação contínua para o Dispatch do Compute Shader
    void BindSplatDeformationWeights(uint64_t vulkan_buffer_device_address);
};

} // namespace aurealis::cortex

#endif // AUREALIS_LANGSPLAT_BRIDGE_H
