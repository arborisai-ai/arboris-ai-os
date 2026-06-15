// =============================================================================
// gopher-mcp — Protocolo MCP em C++ (Model Context Protocol)
// Orquestração de ferramentas e inversão de controle via sampling/createMessage.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <functional>
#include <vector>

namespace arboris::mcp {

// ---------------------------------------------------------------------------
// Tipos do Protocolo MCP
// ---------------------------------------------------------------------------
enum class TransportType : uint8_t {
    STDIO   = 0,   // Para ferramentas locais (exec + stdin/stdout)
    UNIX    = 1,   // Para comunicação interprocessual (soquete UNIX)
};

struct ToolDefinition {
    std::string name;
    std::string description;
    std::string input_schema_json;
};

struct ToolResult {
    bool success;
    std::string content;
    std::string error;
};

// Callback para inversão de controle: sensor → SLM
using AnomalyCallback = std::function<void(const std::string& context,
                                            const std::string& prompt)>;

// ---------------------------------------------------------------------------
// API Pública
// ---------------------------------------------------------------------------
void Initialize();
void Shutdown();
void Poll(float delta_ms);

// Registro de ferramentas (expostas ao protocolo MCP)
void RegisterTool(const ToolDefinition& tool,
                  std::function<ToolResult(const std::string& args_json)> handler);

// Inversão de Controle: sampling/createMessage
void SetAnomalyCallback(AnomalyCallback callback);
void TriggerAnomaly(const std::string& sensor_id,
                    const std::string& context,
                    float severity);

// Transporte
bool ConnectTransport(TransportType type, const std::string& endpoint);

} // namespace arboris::mcp
