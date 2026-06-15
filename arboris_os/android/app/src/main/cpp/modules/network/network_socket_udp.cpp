// =============================================================================
// ARBORIS AI OS — MALHA UDP MULTICAST ZERO-COPY (REDE GAIA)
// =============================================================================
#include "network_socket_udp.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <chrono>
#include <android/log.h>

#define TAG_UDP "GaiaNetworkUDP"
#define LOG_UDP(...) __android_log_print(ANDROID_LOG_INFO, TAG_UDP, __VA_ARGS__)
#define LOG_ERR(...) __android_log_print(ANDROID_LOG_ERROR, TAG_UDP, __VA_ARGS__)

#define MULTICAST_IP "239.255.42.99"
#define MULTICAST_PORT 42069

namespace arboris::network {

GaiaUdpMulticast::GaiaUdpMulticast() : socket_fd_(-1), peer_count_(0), is_running_(false), local_peer_id_(0) {
    std::memset(peers_, 0, sizeof(peers_));
}

GaiaUdpMulticast::~GaiaUdpMulticast() {
    Shutdown();
}

GaiaUdpMulticast& GaiaUdpMulticast::Instance() {
    static GaiaUdpMulticast instance;
    return instance;
}

bool GaiaUdpMulticast::Initialize(int64_t local_peer_id) {
    if (is_running_) return true;
    
    local_peer_id_ = local_peer_id;

    // 1. Criar o socket UDP IPv4
    socket_fd_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd_ < 0) {
        LOG_ERR("Falha ao criar socket UDP Multicast");
        return false;
    }

    // 2. Configurar REUSEADDR para permitir multiplos listeners locais (se necesssario em testes)
    int reuse = 1;
    if (setsockopt(socket_fd_, SOL_SOCKET, SO_REUSEADDR, (char *)&reuse, sizeof(reuse)) < 0) {
        LOG_ERR("Falha ao configurar SO_REUSEADDR");
    }

    // 3. Fazer bind na porta
    struct sockaddr_in local_addr;
    std::memset(&local_addr, 0, sizeof(local_addr));
    local_addr.sin_family = AF_INET;
    local_addr.sin_port = htons(MULTICAST_PORT);
    local_addr.sin_addr.s_addr = INADDR_ANY;

    if (bind(socket_fd_, (struct sockaddr*)&local_addr, sizeof(local_addr)) < 0) {
        LOG_ERR("Falha no bind da porta UDP %d", MULTICAST_PORT);
        close(socket_fd_);
        socket_fd_ = -1;
        return false;
    }

    // 4. Juntar-se ao grupo Multicast
    struct ip_mreq mreq;
    mreq.imr_multiaddr.s_addr = inet_addr(MULTICAST_IP);
    mreq.imr_interface.s_addr = INADDR_ANY; // Usa interface padrao
    
    if (setsockopt(socket_fd_, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) {
        LOG_ERR("Falha ao se juntar ao grupo multicast %s", MULTICAST_IP);
    } else {
        LOG_UDP("Ingressou no grupo Multicast Gaia: %s:%d", MULTICAST_IP, MULTICAST_PORT);
    }

    // 5. Desativar loopback multicast opcionalmente, mas vamos deixar ligado para debugar num só aparelho
    char loopch = 1;
    setsockopt(socket_fd_, IPPROTO_IP, IP_MULTICAST_LOOP, &loopch, sizeof(loopch));

    // 6. Colocar o socket em modo non-blocking
    int flags = fcntl(socket_fd_, F_GETFL, 0);
    fcntl(socket_fd_, F_SETFL, flags | O_NONBLOCK);

    is_running_ = true;
    io_thread_ = std::thread(&GaiaUdpMulticast::IoLoop, this);
    
    return true;
}

void GaiaUdpMulticast::Shutdown() {
    is_running_ = false;
    if (io_thread_.joinable()) {
        io_thread_.join();
    }
    
    if (socket_fd_ >= 0) {
        struct ip_mreq mreq;
        mreq.imr_multiaddr.s_addr = inet_addr(MULTICAST_IP);
        mreq.imr_interface.s_addr = INADDR_ANY;
        setsockopt(socket_fd_, IPPROTO_IP, IP_DROP_MEMBERSHIP, &mreq, sizeof(mreq));
        
        close(socket_fd_);
        socket_fd_ = -1;
    }
}

void GaiaUdpMulticast::UpdateLocalPeer(const GaiaPeer& peer) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    
    bool found = false;
    for (uint32_t i = 0; i < peer_count_; i++) {
        if (peers_[i].id == peer.id) {
            peers_[i] = peer;
            found = true;
            break;
        }
    }
    
    if (!found && peer_count_ < 32) {
        peers_[peer_count_] = peer;
        peer_count_++;
    }
}

void GaiaUdpMulticast::GetNetworkSnapshot(GaiaPeer* out_peers, uint32_t& out_count) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    out_count = peer_count_;
    if (out_count > 0 && out_peers) {
        std::memcpy(out_peers, peers_, out_count * sizeof(GaiaPeer));
    }
}

void GaiaUdpMulticast::IoLoop() {
    struct sockaddr_in target_addr;
    std::memset(&target_addr, 0, sizeof(target_addr));
    target_addr.sin_family = AF_INET;
    target_addr.sin_port = htons(MULTICAST_PORT);
    target_addr.sin_addr.s_addr = inet_addr(MULTICAST_IP);
    
    // Cadencia de disparo e check de 8ms (~120Hz)
    const int tick_ms = 8;
    
    // Buffer temporario para desserializacao local
    GaiaPeer temp_peers[32];
    
    while (is_running_) {
        // 1. Receber todos os pacotes encadeados do buffer do kernel OS
        while (true) {
            struct sockaddr_in from_addr;
            socklen_t from_len = sizeof(from_addr);
            
            ssize_t received = recvfrom(socket_fd_, buffer_, sizeof(buffer_), 0, 
                                      (struct sockaddr*)&from_addr, &from_len);
                                      
            if (received > 0) {
                // Parse zero-copy usando nossa classe de FlatBuffers bare-metal
                uint32_t incoming_count = 0;
                if (GaiaNetworkFlatBuffers::Instance().Deserialize(buffer_, (uint32_t)received, temp_peers, incoming_count)) {
                    std::lock_guard<std::mutex> lock(state_mutex_);
                    // Merge do estado: Atualiza os dados recebidos remotamente na tabela local
                    for (uint32_t i = 0; i < incoming_count; i++) {
                        // Ignora meu proprio broadcast recebido via loopback (ou processa se quiser)
                        if (temp_peers[i].id == local_peer_id_) continue; 
                        
                        bool found = false;
                        for (uint32_t j = 0; j < peer_count_; j++) {
                            if (peers_[j].id == temp_peers[i].id) {
                                peers_[j] = temp_peers[i];
                                found = true;
                                break;
                            }
                        }
                        if (!found && peer_count_ < 32) {
                            peers_[peer_count_] = temp_peers[i];
                            peer_count_++;
                        }
                    }
                }
            } else {
                // EAGAIN / EWOULDBLOCK = no more data to read in non-blocking mode
                break; 
            }
        }
        
        // 2. Transmitir meu estado a cada N ticks (por ex, a cada ~48ms para nao inundar se muitos nós, mas aqui mandamos em 120Hz)
        uint32_t bytes_to_send = 0;
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            if (peer_count_ > 0) {
                bytes_to_send = GaiaNetworkFlatBuffers::Instance().Serialize(
                    peers_, peer_count_, buffer_, sizeof(buffer_)
                );
            }
        }
        
        if (bytes_to_send > 0) {
            sendto(socket_fd_, buffer_, bytes_to_send, 0, (struct sockaddr*)&target_addr, sizeof(target_addr));
        }

        // Descansa ate o proximo ciclo inercial
        std::this_thread::sleep_for(std::chrono::milliseconds(tick_ms));
    }
}

} // namespace arboris::network
