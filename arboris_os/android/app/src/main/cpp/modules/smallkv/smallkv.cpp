// =============================================================================
// SmallKV — Implementação do Cache de Contexto
// =============================================================================
#include "smallkv.h"
#include "hnsw_index.h"
#include "../../../cpp/arboris_core.h"

#include <unordered_map>
#include <mutex>
#include <chrono>
#include <algorithm>
#include "sqlite3.h"
#include <sys/stat.h>
#include <cstring>
#include <dlfcn.h>
#include <thread>

namespace arboris::smallkv {

static struct {
    std::unordered_map<uint64_t, KVEntry> entries;
    HNSWIndex hnsw;
    std::mutex mutex;
    uint64_t next_id = 1;
    bool initialized = false;
} g_state;

// Using static/direct linking for SQLite3 on Android NDK to bypass dynamic linker namespace restrictions.

static uint64_t NowNs() {
    auto now = std::chrono::steady_clock::now();
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            now.time_since_epoch()).count());
}

void Initialize() {
    std::lock_guard<std::mutex> lock(g_state.mutex);
    g_state.entries.clear();
    g_state.hnsw.Reset(128);
    g_state.next_id = 1;

    const char* db_path = "/data/data/ai.arboris.os/files/smallkv.db";
    struct stat info;
    if (stat("/data/data/ai.arboris.os/files", &info) != 0) {
        db_path = "smallkv.db";
    }

    sqlite3* db = nullptr;
    int rc = sqlite3_open(db_path, &db);
    if (rc != SQLITE_OK) {
        LOGE("[SmallKV] Falha ao abrir banco de dados SQLite: %s", sqlite3_errmsg(db));
        if (db) sqlite3_close(db);
        g_state.initialized = true;
        return;
    }

    const char* create_table_sql = 
        "CREATE TABLE IF NOT EXISTS smallkv_cache ("
        "id INTEGER PRIMARY KEY, "
        "key TEXT, "
        "embedding BLOB, "
        "value BLOB, "
        "access_count INTEGER, "
        "created_at_ns INTEGER, "
        "last_accessed_ns INTEGER, "
        "relevance_score REAL);";

    char* err_msg = nullptr;
    rc = sqlite3_exec(db, create_table_sql, nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK) {
        LOGE("[SmallKV] Falha ao criar tabela SQLite: %s", err_msg);
        sqlite3_free(err_msg);
        sqlite3_close(db);
        g_state.initialized = true;
        return;
    }

    sqlite3_stmt* stmt = nullptr;
    const char* select_sql = "SELECT id, key, embedding, value, access_count, created_at_ns, last_accessed_ns, relevance_score FROM smallkv_cache;";
    rc = sqlite3_prepare_v2(db, select_sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        LOGE("[SmallKV] Falha ao preparar select statement: %s", sqlite3_errmsg(db));
        sqlite3_close(db);
        g_state.initialized = true;
        return;
    }

    uint64_t max_id = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        uint64_t id = static_cast<uint64_t>(sqlite3_column_int64(stmt, 0));
        const char* key_str = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        std::string key = key_str ? key_str : "";

        const void* emb_blob = sqlite3_column_blob(stmt, 2);
        int emb_size = sqlite3_column_bytes(stmt, 2);
        std::vector<float> embedding;
        if (emb_size > 0 && emb_blob) {
            embedding.resize(emb_size / sizeof(float));
            std::memcpy(embedding.data(), emb_blob, emb_size);
        }

        const void* val_blob = sqlite3_column_blob(stmt, 3);
        int val_size = sqlite3_column_bytes(stmt, 3);
        std::vector<uint8_t> value;
        if (val_size > 0 && val_blob) {
            value.resize(val_size);
            std::memcpy(value.data(), val_blob, val_size);
        }

        uint64_t access_count = static_cast<uint64_t>(sqlite3_column_int64(stmt, 4));
        uint64_t created_at_ns = static_cast<uint64_t>(sqlite3_column_int64(stmt, 5));
        uint64_t last_accessed_ns = static_cast<uint64_t>(sqlite3_column_int64(stmt, 6));
        float relevance_score = static_cast<float>(sqlite3_column_double(stmt, 7));

        KVEntry entry;
        entry.id = id;
        entry.key = key;
        entry.embedding = embedding;
        entry.value = value;
        entry.access_count = access_count;
        entry.created_at_ns = created_at_ns;
        entry.last_accessed_ns = last_accessed_ns;
        entry.relevance_score = relevance_score;

        g_state.entries[id] = std::move(entry);
        g_state.hnsw.Insert(id, embedding);

        if (id > max_id) {
            max_id = id;
        }
    }

    sqlite3_finalize(stmt);
    sqlite3_close(db);

    g_state.next_id = max_id + 1;
    g_state.initialized = true;
    LOGI("[SmallKV] Cache de contexto inicializado do SQLite. Carregados %zu registros.", g_state.entries.size());
}

void Shutdown() {
    Flush();
    std::lock_guard<std::mutex> lock(g_state.mutex);
    g_state.entries.clear();
    g_state.initialized = false;
    LOGI("[SmallKV] Cache encerrado.");
}

void Flush() {
    if (!g_state.initialized) return;

    // Copiar as entradas maduras sob lock rápido para evitar condições de corrida (Thread Safety)
    std::vector<KVEntry> entries_to_flush;
    {
        std::lock_guard<std::mutex> lock(g_state.mutex);
        for (const auto& [id, entry] : g_state.entries) {
            // Critério de maturidade: pelo menos 1 acesso
            if (entry.access_count >= 1) {
                entries_to_flush.push_back(entry);
            }
        }
    }

    if (entries_to_flush.empty()) {
        LOGI("[SmallKV] Flush: nenhuma entrada madura (acessada) para persistir.");
        return;
    }

    // Disparar gravação em thread isolada (std::thread) em background para evitar travamentos
    std::thread bg_thread([entries = std::move(entries_to_flush)]() {
        const char* db_path = "/data/data/ai.arboris.os/files/smallkv.db";
        struct stat info;
        if (stat("/data/data/ai.arboris.os/files", &info) != 0) {
            db_path = "smallkv.db";
        }

        sqlite3* db = nullptr;
        int rc = sqlite3_open(db_path, &db);
        if (rc != SQLITE_OK) {
            LOGE("[SmallKV-BG] Flush: falha ao abrir banco de dados SQLite: %s", sqlite3_errmsg(db));
            if (db) sqlite3_close(db);
            return;
        }

        rc = sqlite3_exec(db, "BEGIN TRANSACTION;", nullptr, nullptr, nullptr);
        if (rc != SQLITE_OK) {
            LOGE("[SmallKV-BG] Flush: falha ao iniciar transação: %s", sqlite3_errmsg(db));
            sqlite3_close(db);
            return;
        }

        const char* upsert_sql = 
            "INSERT OR REPLACE INTO smallkv_cache (id, key, embedding, value, access_count, created_at_ns, last_accessed_ns, relevance_score) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?);";

        sqlite3_stmt* stmt = nullptr;
        rc = sqlite3_prepare_v2(db, upsert_sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) {
            LOGE("[SmallKV-BG] Flush: falha ao preparar upsert statement: %s", sqlite3_errmsg(db));
            sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
            sqlite3_close(db);
            return;
        }

        for (const auto& entry : entries) {
            sqlite3_reset(stmt);
            sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(entry.id));
            sqlite3_bind_text(stmt, 2, entry.key.c_str(), -1, SQLITE_TRANSIENT);
            
            if (!entry.embedding.empty()) {
                sqlite3_bind_blob(stmt, 3, entry.embedding.data(), static_cast<int>(entry.embedding.size() * sizeof(float)), SQLITE_TRANSIENT);
            } else {
                sqlite3_bind_null(stmt, 3);
            }

            if (!entry.value.empty()) {
                sqlite3_bind_blob(stmt, 4, entry.value.data(), static_cast<int>(entry.value.size()), SQLITE_TRANSIENT);
            } else {
                sqlite3_bind_null(stmt, 4);
            }

            sqlite3_bind_int64(stmt, 5, static_cast<sqlite3_int64>(entry.access_count));
            sqlite3_bind_int64(stmt, 6, static_cast<sqlite3_int64>(entry.created_at_ns));
            sqlite3_bind_int64(stmt, 7, static_cast<sqlite3_int64>(entry.last_accessed_ns));
            sqlite3_bind_double(stmt, 8, static_cast<double>(entry.relevance_score));

            rc = sqlite3_step(stmt);
            if (rc != SQLITE_DONE) {
                LOGE("[SmallKV-BG] Flush: falha ao executar upsert para ID %llu: %s", static_cast<unsigned long long>(entry.id), sqlite3_errmsg(db));
            }
        }

        sqlite3_finalize(stmt);
        rc = sqlite3_exec(db, "COMMIT;", nullptr, nullptr, nullptr);
        if (rc != SQLITE_OK) {
            LOGE("[SmallKV-BG] Flush: falha ao commitar transação: %s", sqlite3_errmsg(db));
        }

        sqlite3_close(db);
        LOGI("[SmallKV-BG] Flush: %zu entradas maduras persistidas no SQLite com sucesso.", entries.size());
    });

    bg_thread.detach(); // Desacoplar thread para executar de forma assíncrona
}

uint64_t Put(const std::string& key,
             const std::vector<float>& embedding,
             const void* value_data, size_t value_size) {
    std::lock_guard<std::mutex> lock(g_state.mutex);

    uint64_t id = g_state.next_id++;
    KVEntry entry;
    entry.id = id;
    entry.key = key;
    entry.embedding = embedding;
    entry.value.resize(value_size);
    if (value_data && value_size > 0) {
        std::memcpy(entry.value.data(), value_data, value_size);
    }
    entry.access_count = 0;
    entry.created_at_ns = NowNs();
    entry.last_accessed_ns = entry.created_at_ns;
    entry.relevance_score = 0.0f;

    // Indexar no HNSW
    g_state.hnsw.Insert(id, embedding);

    g_state.entries[id] = std::move(entry);
    return id;
}

const KVEntry* Get(uint64_t id) {
    std::lock_guard<std::mutex> lock(g_state.mutex);
    auto it = g_state.entries.find(id);
    if (it == g_state.entries.end()) return nullptr;

    it->second.access_count++;
    it->second.last_accessed_ns = NowNs();
    it->second.relevance_score += 0.1f; // Incremento de relevância por acesso

    return &it->second;
}

bool Delete(uint64_t id) {
    std::lock_guard<std::mutex> lock(g_state.mutex);
    return g_state.entries.erase(id) > 0;
}

std::vector<SearchResult> Search(const std::vector<float>& query_embedding,
                                  size_t top_k) {
    std::lock_guard<std::mutex> lock(g_state.mutex);

    auto neighbors = g_state.hnsw.Search(query_embedding, top_k);

    std::vector<SearchResult> results;
    results.reserve(neighbors.size());

    for (auto& [id, dist] : neighbors) {
        auto it = g_state.entries.find(id);
        if (it != g_state.entries.end()) {
            results.push_back({id, dist, &it->second});
        }
    }

    return results;
}

std::vector<const KVEntry*> GetMatureEntries(uint64_t min_access_count,
                                              float min_relevance) {
    std::lock_guard<std::mutex> lock(g_state.mutex);

    std::vector<const KVEntry*> mature;
    for (auto& [id, entry] : g_state.entries) {
        if (entry.access_count >= min_access_count &&
            entry.relevance_score >= min_relevance) {
            mature.push_back(&entry);
        }
    }

    // Ordenar por relevância descendente
    std::sort(mature.begin(), mature.end(),
              [](const KVEntry* a, const KVEntry* b) {
                  return a->relevance_score > b->relevance_score;
              });

    return mature;
}

size_t EntryCount() {
    std::lock_guard<std::mutex> lock(g_state.mutex);
    return g_state.entries.size();
}

size_t MemoryUsageBytes() {
    std::lock_guard<std::mutex> lock(g_state.mutex);
    size_t total = 0;
    for (auto& [id, entry] : g_state.entries) {
        total += sizeof(KVEntry);
        total += entry.key.capacity();
        total += entry.embedding.capacity() * sizeof(float);
        total += entry.value.capacity();
    }
    return total;
}

} // namespace arboris::smallkv
