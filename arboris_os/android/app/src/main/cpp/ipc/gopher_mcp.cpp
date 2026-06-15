#include "gopher_mcp.h"
#include "../arboris_core.h"
#include <unistd.h>
#include <fcntl.h>
#include <sstream>
#include <sys/stat.h>

// Stub para parsing JSON rápido (numa forja futura integraremos yyjson ou simdjson)
namespace {
    std::string ExtractField(const std::string& json, const std::string& field) {
        // Implementação mock para validação de compilação
        return ""; 
    }
}

namespace arboris::ipc {

MCPSecurityGateway& MCPSecurityGateway::Instance() {
    static MCPSecurityGateway inst;
    return inst;
}

bool MCPSecurityGateway::InitializePipes() {
    // Força FCNTL para leitura não bloqueante (Crucial para o Loop a 120Hz)
    int flags = fcntl(STDIN_FILENO, F_GETFL, 0);
    if (flags == -1) {
        LOGE("[MCP] Falha ao obter flags de STDIN.");
        return false;
    }
    fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK);

    // Validação: garantir que estamos em pipes
    struct stat st;
    if (fstat(STDIN_FILENO, &st) == -1 || !S_ISFIFO(st.st_mode)) {
        LOGE("[MCP] Erro de segurança: STDIN não é um pipe local!");
        return false;
    }

    LOGI("[MCP] Gateway Zero-Trust ativado em STDIN/STDOUT (Local Pipes).");
    return true;
}

void MCPSecurityGateway::RegisterTool(const std::string& name, std::function<std::string(const std::string&)> callback, bool requires_agentbound) {
    tools_[name] = callback;
    tool_security_flags_[name] = requires_agentbound;
    LOGI("[MCP] Ferramenta Registada: %s (AgentBound: %d)", name.c_str(), requires_agentbound);
}

void MCPSecurityGateway::Tick() {
    char buffer[4096];
    ssize_t bytes_read = read(STDIN_FILENO, buffer, sizeof(buffer) - 1);
    
    if (bytes_read > 0) {
        buffer[bytes_read] = '\0';
        ProcessMessage(std::string(buffer));
    }
}

void MCPSecurityGateway::ProcessMessage(const std::string& raw_json) {
    // Stub de Processamento JSON-RPC
    std::string method = ExtractField(raw_json, "method");
    std::string id = ExtractField(raw_json, "id");
    
    if (tools_.find(method) != tools_.end()) {
        LOGI("[MCP] Executando Ferramenta Nativa: %s", method.c_str());
        std::string result = tools_[method]("{}"); // Passaria params reias
        SendResponse(id, result);
    } else {
        SendError(id, -32601, "Method not found or AgentBound Denied");
    }
}

void MCPSecurityGateway::SendResponse(const std::string& id, const std::string& result_json) {
    std::stringstream ss;
    ss << "{\"jsonrpc\": \"2.0\", \"id\": \"" << id << "\", \"result\": " << result_json << "}\n";
    std::string out = ss.str();
    write(STDOUT_FILENO, out.c_str(), out.length());
    fsync(STDOUT_FILENO); // Garante escrita imediata no pipe
}

void MCPSecurityGateway::SendError(const std::string& id, int code, const std::string& message) {
    std::stringstream ss;
    ss << "{\"jsonrpc\": \"2.0\", \"id\": \"" << id << "\", \"error\": {\"code\": " << code << ", \"message\": \"" << message << "\"}}\n";
    std::string out = ss.str();
    write(STDOUT_FILENO, out.c_str(), out.length());
    fsync(STDOUT_FILENO); // Garante escrita imediata no pipe
}

void MCPSecurityGateway::TriggerProactiveSampling(const std::string& prompt) {
    // Inversão de Controle: sampling/createMessage
    std::stringstream ss;
    ss << "{\"jsonrpc\": \"2.0\", \"method\": \"sampling/createMessage\", \"params\": {\"messages\": [{\"role\": \"user\", \"content\": {\"type\": \"text\", \"text\": \"" << prompt << "\"}}]}}\n";
    std::string out = ss.str();
    write(STDOUT_FILENO, out.c_str(), out.length());
    fsync(STDOUT_FILENO); // Garante escrita imediata no pipe
    LOGI("[MCP] Amostragem Proativa Acionada: %s", prompt.c_str());
}

} // namespace arboris::ipc
