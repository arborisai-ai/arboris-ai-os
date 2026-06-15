#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>

namespace arboris::cortex {

enum class MemoryTier {
    L1_CORE_VRAM,    // Contexto Ativo (Sessão atual)
    L2_RECALL_RAM,   // Embeddings Vectores (LanceDB/MilvusLite offloading)
    L3_ARCHIVAL_DISK // Sabedoria Cristalizada (SKILL.md)
};

class LettaOS {
public:
    static LettaOS& Instance();

    // Inicializa a ponte de ficheiros e tenta o "Zero-Shot Transfer"
    bool Initialize(const std::string& internal_storage_path);

    // Escreve ativamente no SKILL.md. Função chamada exclusivamente 
    // pela IA através do protocolo MCP interno (ferramenta `core_memory_append`).
    bool CrystallizeSkill(const std::string& skill_category, const std::string& rule_markdown);

    // O compilador de regras. Quando a IA arranca, ela injeta no system prompt a sua "Alma".
    std::string RetrieveSystemPrompt();

    // Invoca o "MobileFineTuner" se o dispositivo estiver em IsDeviceInDeepIdle()
    void TriggerNightlyAudit();

private:
    std::string skill_file_path_;
    std::mutex file_mutex_;
    std::unordered_map<std::string, std::vector<std::string>> parsed_skills_;

    // Utiliza a biblioteca ultrarrápida md4c para validar o Markdown antes de guardar
    bool ValidateMarkdownSyntax(const std::string& md_text);
    void ParseSkillFile();
};

} // namespace arboris::cortex
