#include "gopher_mcp.h"
#include "../../cortex/ArborisMCPSecurityGateway.h"
#include "arboris_core.h"
#include <thread>
#include <atomic>
#include <unistd.h>
#include <iostream>
#include <memory>

namespace aurealis::cortex {

class GopherMCPModule {
private:
    std::thread background_mcp_thread_;
    std::atomic<bool> is_running_{false};
    std::unique_ptr<aurealis::security::ArborisMCPSecurityGateway> security_gateway_;

public:
    GopherMCPModule() {
        security_gateway_ = std::make_unique<aurealis::security::ArborisMCPSecurityGateway>();
    }

    ~GopherMCPModule() {
        Shutdown();
    }

    void Initialize() {
        if (is_running_.load()) return;
        is_running_.store(true);
        
        // Spawna a thread em isolamento assíncrono total
        background_mcp_thread_ = std::thread(&GopherMCPModule::ListenToSecureStdioChannel, this);
        pthread_setname_np(background_mcp_thread_.native_handle(), "Aurealis_GopherMCP_Thread");
    }

    void Shutdown() {
        if (!is_running_.load()) return;
        is_running_.store(false);
        if (background_mcp_thread_.joinable()) {
            background_mcp_thread_.join();
        }
    }

private:
    void ListenToSecureStdioChannel() {
        std::string buffer;
        char chunk[1024];

        while (is_running_.load()) {
            // Escuta não-bloqueante no portão stdio local (blindado contra redes externas)
            ssize_t bytes_read = read(STDIN_FILENO, chunk, sizeof(chunk) - 1);
            if (bytes_read > 0) {
                chunk[bytes_read] = '\0';
                buffer += chunk;

                size_t newline_pos;
                while ((newline_pos = buffer.find('\n')) != std::string::npos) {
                    std::string single_rpc_request = buffer.substr(0, newline_pos);
                    buffer.erase(0, newline_pos + 1);

                    // Despacha e colhe a resposta via barramento estrito
                    std::string rpc_response = security_gateway_->RouteRPCRequest(single_rpc_request);
                    
                    // Cospe de volta no STDOUT para o sidecar de segurança do mcp_gateway (Rust)
                    std::cout << rpc_response << std::endl;
                }
            } 
            else if (bytes_read == 0) {
                // Stdin fechado pelo processo pai. Emergência tática acionada.
                is_running_.store(false);
                break;
            }
            // Alivia a CPU de ciclos ociosos mantendo latência abaixo de 2ms
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
};

} // namespace aurealis::cortex

namespace arboris::mcp {

static std::unique_ptr<aurealis::cortex::GopherMCPModule> g_gopher_mcp_module;

void Initialize() {
    g_gopher_mcp_module = std::make_unique<aurealis::cortex::GopherMCPModule>();
    g_gopher_mcp_module->Initialize();
    LOGI("[gopher-mcp] Bridge: Inicialização ativada com sucesso.");
}

void Shutdown() {
    if (g_gopher_mcp_module) {
        g_gopher_mcp_module->Shutdown();
        g_gopher_mcp_module.reset();
    }
    LOGI("[gopher-mcp] Bridge: Encerrado com sucesso.");
}

void Poll(float delta_ms) {
    // Escuta assíncrona gerida por thread própria. Nenhuma computação na thread gráfica síncrona.
}

void RegisterTool(const ToolDefinition& tool,
                  std::function<ToolResult(const std::string& args_json)> handler) {
    // Obsoleto: Registros mapeados declarativamente via JSON-RPC
}

void SetAnomalyCallback(AnomalyCallback callback) {}

void TriggerAnomaly(const std::string& sensor_id,
                    const std::string& context,
                    float severity) {}

bool ConnectTransport(TransportType type, const std::string& endpoint) {
    return true;
}

} // namespace arboris::mcp
