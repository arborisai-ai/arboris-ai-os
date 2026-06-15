// =============================================================================
// ARBORIS AI OS — CABEÇALHO DO CODIFICADOR FLATBUFFERS BARE-METAL
// =============================================================================
#ifndef ARBORIS_GAIA_NETWORK_FLATBUFFERS_H
#define ARBORIS_GAIA_NETWORK_FLATBUFFERS_H

#include <stdint.h>
#include <stddef.h>
#include "uwb_ds_twr.h"

namespace arboris::network {

class GaiaNetworkFlatBuffers {
public:
    static GaiaNetworkFlatBuffers& Instance();

    // Serializa o estado da Rede Gaia em um buffer de memória contíguo de alta performance
    // Produz um alinhamento estrito compatível com FlatBuffers sem alocar memória no heap (Zero-Copy)
    uint32_t Serialize(const GaiaPeer* peers, uint32_t peerCount, uint8_t* outputBuffer, uint32_t maxBufferSize);

    // Desserializa pacotes binários do barramento
    bool Deserialize(const uint8_t* inputBuffer, uint32_t bufferSize, GaiaPeer* outPeers, uint32_t& outPeerCount);

private:
    GaiaNetworkFlatBuffers() = default;
    ~GaiaNetworkFlatBuffers() = default;
};

} // namespace arboris::network

#endif // ARBORIS_GAIA_NETWORK_FLATBUFFERS_H
