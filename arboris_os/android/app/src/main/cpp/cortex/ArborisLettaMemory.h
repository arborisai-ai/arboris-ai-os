// =============================================================================
// ARBORIS AI OS — ArborisLettaMemory
// Sistema Operacional de Memória Hierárquica (L1, L2, L3) + Auditoria Tri-Agente
// =============================================================================
#pragma once

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include "../modules/md4c/md4c.h"

namespace arboris::cortex {

enum class MemoryTier {
    L1_CORE_VRAM,    // Contexto de execução imediata (GPU)
    L2_RECALL_RAM,   // Memória de curto prazo (RAM)
    L3_ARCHIVAL_DISK // Memória eterna (SKILL.md no UFS 4.0)
};

struct MemoryBlock {
    std::string id;
    std::string content;
    MemoryTier tier;
    uint64_t timestamp;
    float relevance;
};

class ArborisLettaMemory {
public:
    static ArborisLettaMemory& Instance();

    // Sequência de Despertar (Boot)
    void Boot();

    // Operações base do Letta OS
    void WriteMemory(const std::string& content, MemoryTier target_tier);
    std::vector<MemoryBlock> RetrieveContext(const std::string& query, size_t max_tokens);
    void EvictToLowerTier();

    // Cristalização RKC → SKILL.md usando md4c para validação
    bool CrystallizeSkill(const std::string& skill_name, const std::string& markdown_content);

private:
    ArborisLettaMemory() = default;
    void AssimilateSkill(const arboris::md4c::SkillDocument& doc);

    // Auditoria Tri-Agente obrigatória para Archival Memory
    bool RunTriAgentAudit(const std::string& content);

    // SLM 1: Semântica (Valida significado)
    bool AuditSemantic(const std::string& content);
    
    // SLM 2: Analítica (Checa consistência matemática/lógica)
    bool AuditAnalytical(const std::string& content);
    
    // SLM 3: Transparência (Assegura alinhamento Zero-Trust e ausência de viés)
    bool AuditTransparency(const std::string& content);

    // Integração com parser MD4C para validar estrutura do SKILL.md antes do dump
    bool ValidateMarkdownSyntax(const std::string& markdown);

    std::vector<MemoryBlock> l1_core_;
    std::vector<MemoryBlock> l2_recall_;
    std::mutex memory_mutex_;
};

} // namespace arboris::cortex

