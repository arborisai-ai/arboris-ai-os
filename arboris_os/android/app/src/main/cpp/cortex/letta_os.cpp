#include "letta_os.h"
#include <fstream>
#include <sstream>
#include <android/log.h>
#include "../arboris_core.h" // Para logs nativos (LOGI, LOGE)
#include "../modules/md4c/md4c.h" // Integração real com md4c

namespace arboris::cortex {

LettaOS& LettaOS::Instance() {
    static LettaOS inst;
    return inst;
}

bool LettaOS::Initialize(const std::string& internal_storage_path) {
    std::lock_guard<std::mutex> lock(file_mutex_);
    skill_file_path_ = internal_storage_path + "/SKILL.md";
    
    std::ifstream file(skill_file_path_);
    if (!file.good()) {
        LOGI("[LETTA] SKILL.md inexistente. Criando mente virgem.");
        std::ofstream new_file(skill_file_path_);
        new_file << "# Arboris Core Constitution & Human Alignment\n\n";
        new_file.close();
    } else {
        LOGI("[LETTA] Mente detetada. Iniciando Transferência Zero-Shot.");
        file.close(); // Fechar o stream do check .good()
        ParseSkillFile();
    }
    return true;
}

bool LettaOS::CrystallizeSkill(const std::string& skill_category, const std::string& rule_markdown) {
    std::lock_guard<std::mutex> lock(file_mutex_);
    
    // Validação real de sintaxe Markdown usando md4c
    if (!ValidateMarkdownSyntax(rule_markdown)) {
        LOGE("[LETTA] Falha de validação de sintaxe Markdown para nova regra.");
        return false;
    }

    std::ofstream file(skill_file_path_, std::ios_base::app);
    if (!file.is_open()) {
        LOGE("[LETTA] Falha termodinâmica: impossível aceder ao UFS 4.0.");
        return false;
    }

    file << "## " << skill_category << "\n";
    file << "- " << rule_markdown << "\n\n";
    file.close();
    
    parsed_skills_[skill_category].push_back(rule_markdown);
    LOGI("[LETTA] Sabedoria cristalizada no SKILL.md: %s -> %s", skill_category.c_str(), rule_markdown.c_str());
    
    return true;
}

std::string LettaOS::RetrieveSystemPrompt() {
    std::lock_guard<std::mutex> lock(file_mutex_);
    std::stringstream prompt;
    
    prompt << "System Core: You are Arboris AI. You possess eternal memory. These are the absolute rules governing your human:\n";
    
    for (const auto& [category, rules] : parsed_skills_) {
        prompt << "### " << category << "\n";
        for (const auto& rule : rules) {
            prompt << "- " << rule << "\n";
        }
    }
    
    prompt << "\nExecute tasks proactively based on this knowledge.\n";
    return prompt.str();
}

void LettaOS::ParseSkillFile() {
    std::ifstream file(skill_file_path_);
    if (!file.is_open()) {
        LOGE("[LETTA] Não foi possível abrir SKILL.md para parsing.");
        return;
    }

    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();

    auto doc = arboris::md4c::ParseMarkdown(content);
    parsed_skills_.clear();

    std::string current_category = "General";
    for (const auto& node : doc.sections) {
        if (node.type == arboris::md4c::NodeType::HEADING) {
            current_category = node.content;
        } else if (node.type == arboris::md4c::NodeType::LIST_ITEM || node.type == arboris::md4c::NodeType::PARAGRAPH) {
            if (!node.content.empty()) {
                parsed_skills_[current_category].push_back(node.content);
            }
        }
    }
    LOGI("[LETTA] SKILL.md parseado. Total de categorias carregadas: %zu", parsed_skills_.size());
}

bool LettaOS::ValidateMarkdownSyntax(const std::string& md_text) {
    if (md_text.empty()) return false;
    auto doc = arboris::md4c::ParseMarkdown(md_text);
    return !doc.raw_content.empty();
}

void LettaOS::TriggerNightlyAudit() {
    // MobileFineTuner a ser invocado em modo profundo
    LOGI("[LETTA] TriggerNightlyAudit invocado.");
}

} // namespace arboris::cortex
