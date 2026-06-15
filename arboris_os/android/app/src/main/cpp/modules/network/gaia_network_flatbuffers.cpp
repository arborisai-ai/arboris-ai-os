// =============================================================================
// ARBORIS AI OS — IMPLEMENTAÇÃO DO CODIFICADOR FLATBUFFERS BARE-METAL
// =============================================================================
#include "gaia_network_flatbuffers.h"
#include <cstring>
#include <android/log.h>

#define TAG_FB "GaiaFlatBuffers"
#define LOG_FB(...) __android_log_print(ANDROID_LOG_INFO, TAG_FB, __VA_ARGS__)

namespace arboris::network {

GaiaNetworkFlatBuffers& GaiaNetworkFlatBuffers::Instance() {
    static GaiaNetworkFlatBuffers instance;
    return instance;
}

/**
 * Serializa a rede Gaia em um buffer de pacotes binários FlatBuffers.
 * Constrói a VTable, Tabela e Vetor de Structs alinhados à memória diretamente na RAM.
 * Sem alocação dinâmica (malloc/calloc) em runtime.
 */
uint32_t GaiaNetworkFlatBuffers::Serialize(const GaiaPeer* peers, uint32_t peerCount, uint8_t* outBuf, uint32_t maxBufSize) {
    if (!peers || peerCount == 0 || !outBuf || maxBufSize < 512) return 0;

    // Estrutura física do layout binário do FlatBuffer:
    // Offset 0: Root Table Pointer (4 bytes)
    // Offset 4: VTable da Tabela Principal
    //    - VTable Size (2 bytes): 8
    //    - Table Size (2 bytes): 12
    //    - Field 0 Offset (2 bytes): peerCount (offset 4)
    //    - Field 1 Offset (2 bytes): peersVector (offset 8)
    // Offset 12: Tabela Principal (GaiaNetworkState)
    //    - VTable offset (4 bytes): -8
    //    - peerCount (4 bytes): peerCount
    //    - peersVector offset (4 bytes): offset para o vetor (relativo a esta posição)
    // Offset 24: Vetor de Peers
    //    - Vetor Length (4 bytes): peerCount
    //    - Structs: GaiaPeer array (alinhados a 8 bytes)

    uint32_t offset = 0;

    // 1. Root Offset (aponta para a tabela principal no offset 12)
    uint32_t rootTableOffset = 12;
    std::memcpy(outBuf + offset, &rootTableOffset, 4);
    offset += 4;

    // 2. Escrever a VTable no offset 4
    uint16_t vtableSize = 8;
    uint16_t tableSize = 12;
    uint16_t field0Offset = 4; // peerCount
    uint16_t field1Offset = 8; // peersVector offset

    std::memcpy(outBuf + offset, &vtableSize, 2); offset += 2;
    std::memcpy(outBuf + offset, &tableSize, 2); offset += 2;
    std::memcpy(outBuf + offset, &field0Offset, 2); offset += 2;
    std::memcpy(outBuf + offset, &field1Offset, 2); offset += 2;

    // 3. Escrever a Tabela Principal (GaiaNetworkState) no offset 12
    int32_t vtableRelativeOffset = -8; // Distância até o início da VTable (offset 4)
    std::memcpy(outBuf + offset, &vtableRelativeOffset, 4); offset += 4;
    std::memcpy(outBuf + offset, &peerCount, 4); offset += 4;
    
    // Offset relativo para o vetor de peers (vetor começa no offset 24, relativo ao offset 20)
    uint32_t vectorRelativeOffset = 4; 
    std::memcpy(outBuf + offset, &vectorRelativeOffset, 4); offset += 4;

    // 4. Escrever o Vetor de Structs no offset 24
    std::memcpy(outBuf + offset, &peerCount, 4); offset += 4;

    // Garantir alinhamento de 8 bytes para as structs GaiaPeer
    uint32_t padding = (offset % 8 != 0) ? (8 - (offset % 8)) : 0;
    offset += padding;

    // Copiar as structs GaiaPeer diretamente sem loop de parsing (Zero-Copy)
    size_t dataSize = peerCount * sizeof(GaiaPeer);
    if (offset + dataSize > maxBufSize) {
        LOG_FB("[FlatBuffers] Erro: Buffer de saída de tamanho %u insuficiente para %zu bytes.", maxBufSize, dataSize);
        return 0;
    }

    std::memcpy(outBuf + offset, peers, dataSize);
    offset += dataSize;

    return offset; // Retorna o tamanho total do FlatBuffer serializado
}

/**
 * Desserializa os dados binários FlatBuffers de volta para a estrutura GaiaPeer
 */
bool GaiaNetworkFlatBuffers::Deserialize(const uint8_t* inBuf, uint32_t bufSize, GaiaPeer* outPeers, uint32_t& outPeerCount) {
    if (!inBuf || bufSize < 24 || !outPeers) return false;

    // 1. Ler o root offset
    uint32_t rootTableOffset;
    std::memcpy(&rootTableOffset, inBuf, 4);

    if (rootTableOffset + 12 > bufSize) return false;

    // 2. Ler o número de peers da tabela principal (offset do campo peerCount)
    uint32_t count;
    std::memcpy(&count, inBuf + rootTableOffset + 4, 4);
    
    // Ler o offset relativo do vetor
    uint32_t vectorRelOffset;
    std::memcpy(&vectorRelOffset, inBuf + rootTableOffset + 8, 4);

    uint32_t vectorAbsOffset = rootTableOffset + 8 + vectorRelOffset;
    
    // Ler o tamanho do vetor
    uint32_t vectorLength;
    std::memcpy(&vectorLength, inBuf + vectorAbsOffset, 4);

    if (vectorLength != count || count > 12) return false;

    uint32_t structsOffset = vectorAbsOffset + 4;
    // Alinhamento de 8 bytes
    uint32_t padding = (structsOffset % 8 != 0) ? (8 - (structsOffset % 8)) : 0;
    structsOffset += padding;

    if (structsOffset + count * sizeof(GaiaPeer) > bufSize) return false;

    std::memcpy(outPeers, inBuf + structsOffset, count * sizeof(GaiaPeer));
    outPeerCount = count;

    return true;
}

} // namespace arboris::network
