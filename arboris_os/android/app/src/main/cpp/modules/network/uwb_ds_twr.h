// =============================================================================
// ARBORIS AI OS — CABEÇALHO DO MÓDULO UWB DS-TWR & DOGS ADMM
// =============================================================================
#ifndef ARBORIS_UWB_DS_TWR_H
#define ARBORIS_UWB_DS_TWR_H

#include <stdint.h>

namespace arboris::network {

// Estrutura de carimbo de tempo UWB para o protocolo Double-Sided Two-Way Ranging
struct UwbTimestamp {
    uint64_t round1; // Tempo de ida/volta do dispositivo iniciador
    uint64_t reply1; // Tempo de resposta do dispositivo respondedor
    uint64_t round2; // Tempo de ida/volta do dispositivo respondedor
    uint64_t reply2; // Tempo de resposta do dispositivo iniciador
};

// Estrutura do peer espacial
struct alignas(8) GaiaPeer {
    int64_t id;
    char name[16];
    float x;
    float y;
    float z;
    float resonance;
};

class UwbDsTwrSolver {
public:
    static UwbDsTwrSolver& Instance();

    // Calcula a distância centimétrica real blindada contra desvios de relógio
    float CalculateDistance(const UwbTimestamp& ts);

    // Resolvedor distribuído DOGS ADMM para posicionamento 3D consensual
    void SolveConsensus(GaiaPeer* peers, uint32_t count, float rho_damping);

    // Motor de Antigravidade Fruchterman-Reingold 3D force-directed
    void SolveFruchtermanReingold3D(GaiaPeer* peers, uint32_t count, float k_ideal, float temp_cooling);

private:
    UwbDsTwrSolver() = default;
    ~UwbDsTwrSolver() = default;
};

} // namespace arboris::network

#endif // ARBORIS_UWB_DS_TWR_H
