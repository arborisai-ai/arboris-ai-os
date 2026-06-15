#pragma once
#include <string>
#include <vector>
#include <functional>
#include <unordered_map>

namespace arboris::ipc {

struct MCPRequest {
    std::string jsonrpc = "2.0";
    std::string id;
    std::string method;
    std::string params_json; // JSON puro contendo argumentos
};

class MCPSecurityGateway {
public:
    static MCPSecurityGateway& Instance();

    // Configura os pipes STDIO em modo O_NONBLOCK
    bool InitializePipes();

    // Lê do STDIN_FILENO (Não-bloqueante) e processa.
    void Tick(); 

    // Regista uma "Ferramenta" (Capability) do telemóvel para o LLM.
    // O callback devolve uma string JSON (Resultado ou Erro).
    void RegisterTool(const std::string& name, std::function<std::string(const std::string&)> callback, bool requires_agentbound = true);

    // Escreve no STDOUT_FILENO (Para o LLM).
    void SendResponse(const std::string& id, const std::string& result_json);
    void SendError(const std::string& id, int code, const std::string& message);

    // INVERSÃO DE CONTROLE: Pede ao LLM para processar algo ativamente
    void TriggerProactiveSampling(const std::string& prompt);

private:
    std::unordered_map<std::string, std::function<std::string(const std::string&)>> tools_;
    std::unordered_map<std::string, bool> tool_security_flags_;

    void ProcessMessage(const std::string& raw_json);
};

} // namespace arboris::ipc
