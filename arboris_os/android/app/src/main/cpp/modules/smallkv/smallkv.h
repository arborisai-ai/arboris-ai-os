// =============================================================================
// SmallKV — Cache de Contexto Compacto com Índice HNSW
// Armazenamento de recall memory com busca vetorial sub-milissegundo.
// =============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace arboris::smallkv {

// ---------------------------------------------------------------------------
// Entrada no Cache
// ---------------------------------------------------------------------------
struct KVEntry {
    uint64_t id;
    std::string key;
    std::vector<float> embedding;    // Vetor de embedding para busca HNSW
    std::vector<uint8_t> value;      // Valor comprimido (via TurboQuant)
    uint64_t access_count;           // Para cristalização (RKC)
    uint64_t created_at_ns;
    uint64_t last_accessed_ns;
    float relevance_score;           // Score semântico acumulado
};

struct SearchResult {
    uint64_t id;
    float distance;
    const KVEntry* entry;
};

// ---------------------------------------------------------------------------
// API Pública
// ---------------------------------------------------------------------------
void Initialize();
void Shutdown();
void Flush();   // Persiste cache para SQLite

// CRUD
uint64_t Put(const std::string& key,
             const std::vector<float>& embedding,
             const void* value_data, size_t value_size);

const KVEntry* Get(uint64_t id);
bool Delete(uint64_t id);

// Busca vetorial (HNSW)
std::vector<SearchResult> Search(const std::vector<float>& query_embedding,
                                  size_t top_k);

// Cristalização: retorna entradas maduras para gravar em SKILL.md
std::vector<const KVEntry*> GetMatureEntries(uint64_t min_access_count,
                                              float min_relevance);

// Estatísticas
size_t EntryCount();
size_t MemoryUsageBytes();

} // namespace arboris::smallkv
