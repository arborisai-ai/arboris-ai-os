#ifndef AUREALIS_ARBORIS_MCP_SECURITY_GATEWAY_H
#define AUREALIS_ARBORIS_MCP_SECURITY_GATEWAY_H

#include <string>
#include <memory>

namespace aurealis::cortex {
    class LangSplatV2Bridge;
}

namespace aurealis::security {

class ArborisMCPSecurityGateway {
private:
    std::unique_ptr<aurealis::cortex::LangSplatV2Bridge> langsplat_bridge_;

public:
    ArborisMCPSecurityGateway();
    ~ArborisMCPSecurityGateway();

    std::string RouteRPCRequest(const std::string& raw_json_payload);

private:
    bool AppendToEternalMemoryBlock(const std::string& data);
    float ExecuteTurboQuantNeonSqueeze(uint64_t address, uint32_t size);
};

} // namespace aurealis::security

#endif // AUREALIS_ARBORIS_MCP_SECURITY_GATEWAY_H
