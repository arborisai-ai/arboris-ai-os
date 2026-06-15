// =============================================================================
// ARBORIS AI OS — MALHA UDP MULTICAST ZERO-COPY (REDE GAIA)
// =============================================================================
#ifndef ARBORIS_NETWORK_SOCKET_UDP_H
#define ARBORIS_NETWORK_SOCKET_UDP_H

#include <stdint.h>
#include <thread>
#include <atomic>
#include <mutex>
#include "uwb_ds_twr.h"
#include "gaia_network_flatbuffers.h"

namespace arboris::network {

class GaiaUdpMulticast {
public:
    static GaiaUdpMulticast& Instance();

    // Inicializa o socket UDP, associa ao grupo Multicast e lança a thread IO
    bool Initialize(int64_t local_peer_id);

    // Encerra a thread IO e fecha o socket
    void Shutdown();

    // Adiciona nosso estado local no buffer interno para ser transmitido na próxima janela
    void UpdateLocalPeer(const GaiaPeer& peer);

    // Recupera o último snapshot seguro da rede (Thread-safe)
    void GetNetworkSnapshot(GaiaPeer* out_peers, uint32_t& out_count);

private:
    GaiaUdpMulticast();
    ~GaiaUdpMulticast();

    void IoLoop();

    int socket_fd_;
    int64_t local_peer_id_;
    std::atomic<bool> is_running_;
    std::thread io_thread_;

    // Array atômico contendo todos os vizinhos UWB e eu mesmo
    GaiaPeer peers_[32];
    uint32_t peer_count_;
    std::mutex state_mutex_; // Protege o acesso concurrente ao array e contador

    // Buffer de recepção e transmissão
    uint8_t buffer_[1024];
};

} // namespace arboris::network

#endif // ARBORIS_NETWORK_SOCKET_UDP_H
