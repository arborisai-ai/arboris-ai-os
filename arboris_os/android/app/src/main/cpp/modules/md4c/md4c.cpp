// =============================================================================
// md4c — Implementação do Parser e Cristalizador
// =============================================================================
#include "md4c.h"
#include "../../../cpp/arboris_core.h"
#include "../smallkv/smallkv.h"

#include <fstream>
#include <sstream>
#include <filesystem>
#include <chrono>
#include <regex>

namespace arboris::md4c {

static struct {
    std::string storage_dir;
    bool initialized = false;
} g_state;

void Initialize() {
    // Diretório padrão para SKILL.md no armazenamento interno do app
    g_state.storage_dir = "/data/data/ai.arboris.os/files/skills/";
    g_state.initialized = true;
    LOGI("[md4c] Parser Markdown e cristalizador inicializados.");
    LOGI("[md4c] Diretório de skills: %s", g_state.storage_dir.c_str());
}

void Shutdown() {
    g_state.initialized = false;
    LOGI("[md4c] Parser encerrado.");
}

// ---------------------------------------------------------------------------
// Parser Markdown Simplificado (sem dependência externa)
// ---------------------------------------------------------------------------
static NodeType DetectNodeType(const std::string& line, uint8_t& heading_level) {
    heading_level = 0;

    // Detectar headings
    if (line.size() > 0 && line[0] == '#') {
        size_t level = 0;
        while (level < line.size() && line[level] == '#') level++;
        if (level > 0 && level <= 6 && level < line.size() && line[level] == ' ') {
            heading_level = static_cast<uint8_t>(level);
            return NodeType::HEADING;
        }
    }

    // Detectar separador horizontal
    if (line == "---" || line == "***" || line == "___") {
        return NodeType::HORIZONTAL_RULE;
    }

    // Detectar item de lista
    if (line.size() > 2 && (line[0] == '-' || line[0] == '*') && line[1] == ' ') {
        return NodeType::LIST_ITEM;
    }

    return NodeType::PARAGRAPH;
}

SkillDocument ParseMarkdown(const std::string& content) {
    SkillDocument doc;
    doc.raw_content = content;

    std::istringstream stream(content);
    std::string line;
    bool in_frontmatter = false;
    bool frontmatter_done = false;
    bool in_code_block = false;
    std::string code_lang;
    std::string code_content;

    while (std::getline(stream, line)) {
        // Remover \r se presente
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        // YAML frontmatter
        if (line == "---" && !frontmatter_done) {
            if (!in_frontmatter) {
                in_frontmatter = true;
                continue;
            } else {
                in_frontmatter = false;
                frontmatter_done = true;
                continue;
            }
        }

        if (in_frontmatter) {
            // Extrair name e description do frontmatter
            if (line.substr(0, 5) == "name:") {
                doc.name = line.substr(6);
                // Trim espaços
                while (!doc.name.empty() && doc.name[0] == ' ') {
                    doc.name.erase(0, 1);
                }
            }
            if (line.substr(0, 12) == "description:") {
                doc.description = line.substr(13);
                while (!doc.description.empty() && doc.description[0] == ' ') {
                    doc.description.erase(0, 1);
                }
            }
            continue;
        }

        // Code blocks
        if (line.substr(0, 3) == "```") {
            if (!in_code_block) {
                in_code_block = true;
                code_lang = line.substr(3);
                code_content.clear();
            } else {
                in_code_block = false;
                MarkdownNode node;
                node.type = NodeType::CODE_BLOCK;
                node.language = code_lang;
                node.content = code_content;
                doc.sections.push_back(std::move(node));
            }
            continue;
        }

        if (in_code_block) {
            if (!code_content.empty()) code_content += "\n";
            code_content += line;
            continue;
        }

        // Linhas normais
        if (line.empty()) continue;

        uint8_t heading_level = 0;
        NodeType type = DetectNodeType(line, heading_level);

        MarkdownNode node;
        node.type = type;
        node.heading_level = heading_level;

        if (type == NodeType::HEADING) {
            node.content = line.substr(heading_level + 1); // Pular "# "
        } else if (type == NodeType::LIST_ITEM) {
            node.content = line.substr(2); // Pular "- "
        } else {
            node.content = line;
        }

        doc.sections.push_back(std::move(node));
    }

    return doc;
}

SkillDocument ParseSkillFile(const std::string& file_path) {
    std::ifstream file(file_path);
    if (!file.is_open()) {
        LOGE("[md4c] Falha ao abrir: %s", file_path.c_str());
        return {};
    }

    std::ostringstream buffer;
    buffer << file.rdbuf();
    return ParseMarkdown(buffer.str());
}

// ---------------------------------------------------------------------------
// Cristalização Recursiva de Conhecimento (RKC)
// ---------------------------------------------------------------------------
std::string GenerateSkillMarkdown(const CrystallizationEntry& entry) {
    std::ostringstream md;

    // Frontmatter YAML
    md << "---\n";
    md << "name: " << entry.key << "\n";
    md << "description: " << entry.summary << "\n";
    md << "relevance: " << entry.relevance_score << "\n";
    md << "access_count: " << entry.access_count << "\n";
    md << "---\n\n";

    // Conteúdo principal
    md << "# " << entry.key << "\n\n";
    md << entry.summary << "\n\n";

    // Referências
    if (!entry.references.empty()) {
        md << "## Referências\n\n";
        for (const auto& ref : entry.references) {
            md << "- " << ref << "\n";
        }
        md << "\n";
    }

    return md.str();
}

bool CrystallizeEntry(const CrystallizationEntry& entry,
                       const std::string& output_dir) {
    std::string markdown = GenerateSkillMarkdown(entry);

    // Sanitizar nome do arquivo
    std::string filename = entry.key;
    for (char& c : filename) {
        if (c == ' ' || c == '/' || c == '\\') c = '_';
    }
    filename += ".SKILL.md";

    std::string full_path = output_dir + "/" + filename;

    std::ofstream file(full_path);
    if (!file.is_open()) {
        LOGE("[md4c] Falha ao cristalizar em: %s", full_path.c_str());
        return false;
    }

    file << markdown;
    file.close();

    LOGI("[md4c] Memória cristalizada: %s (relevância: %.2f, acessos: %llu)",
         entry.key.c_str(), entry.relevance_score,
         static_cast<unsigned long long>(entry.access_count));

    return true;
}

void CrystallizeRecallMemories() {
    if (!g_state.initialized) return;

    LOGI("[md4c] Iniciando Cristalização Recursiva de Conhecimento (RKC)...");

    // Buscar entradas maduras no SmallKV
    auto mature = arboris::smallkv::GetMatureEntries(
        10,    // Mínimo de 10 acessos
        2.0f   // Relevância mínima de 2.0
    );

    uint32_t crystallized = 0;
    for (const auto* kv_entry : mature) {
        CrystallizationEntry ce;
        ce.key = kv_entry->key;
        ce.summary = std::string(kv_entry->value.begin(), kv_entry->value.end());
        ce.relevance_score = kv_entry->relevance_score;
        ce.access_count = kv_entry->access_count;

        if (CrystallizeEntry(ce, g_state.storage_dir)) {
            crystallized++;
        }
    }

    LOGI("[md4c] RKC concluída: %u memórias cristalizadas de %zu candidatas.",
         crystallized, mature.size());
}

} // namespace arboris::md4c
