// =============================================================================
// md4c — Parser Markdown e Cristalizador de Memória Eterna
// Parseia SKILL.md e cristaliza recall memories maduras em formato Markdown.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace arboris::md4c {

// ---------------------------------------------------------------------------
// Nó do documento Markdown parseado
// ---------------------------------------------------------------------------
enum class NodeType : uint8_t {
    HEADING,
    PARAGRAPH,
    CODE_BLOCK,
    LIST_ITEM,
    YAML_FRONTMATTER,
    HORIZONTAL_RULE,
};

struct MarkdownNode {
    NodeType type;
    uint8_t heading_level;     // 1-6 para HEADING
    std::string content;
    std::string language;      // Para CODE_BLOCK
    std::vector<MarkdownNode> children;
};

// ---------------------------------------------------------------------------
// Documento SKILL.md parseado
// ---------------------------------------------------------------------------
struct SkillDocument {
    std::string name;          // Do frontmatter YAML
    std::string description;   // Do frontmatter YAML
    std::vector<MarkdownNode> sections;
    std::string raw_content;
};

// ---------------------------------------------------------------------------
// Entrada para cristalização
// ---------------------------------------------------------------------------
struct CrystallizationEntry {
    std::string key;
    std::string summary;
    std::vector<std::string> references;
    float relevance_score;
    uint64_t access_count;
};

// ---------------------------------------------------------------------------
// API Pública
// ---------------------------------------------------------------------------
void Initialize();
void Shutdown();

// Parsing de SKILL.md
SkillDocument ParseSkillFile(const std::string& file_path);
SkillDocument ParseMarkdown(const std::string& markdown_content);

// Cristalização Recursiva de Conhecimento (RKC)
void CrystallizeRecallMemories();
bool CrystallizeEntry(const CrystallizationEntry& entry,
                       const std::string& output_dir);

// Gerar conteúdo Markdown a partir de uma entrada cristalizada
std::string GenerateSkillMarkdown(const CrystallizationEntry& entry);

} // namespace arboris::md4c
