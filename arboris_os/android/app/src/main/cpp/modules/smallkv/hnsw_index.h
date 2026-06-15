// =============================================================================
// SmallKV — Índice HNSW (Hierarchical Navigable Small World)
// Busca aproximada de vizinhos mais próximos para recall memory.
// =============================================================================
#pragma once

#include <cstdint>
#include <vector>
#include <unordered_map>
#include <random>
#include <algorithm>
#include <cmath>

namespace arboris::smallkv {

class HNSWIndex {
public:
    void Reset(size_t dimensions) {
        dim_ = dimensions;
        nodes_.clear();
        max_level_ = 0;
        entry_point_ = UINT64_MAX;
    }

    void Insert(uint64_t id, const std::vector<float>& embedding) {
        if (embedding.size() != dim_) return;

        Node node;
        node.id = id;
        node.embedding = embedding;
        node.level = RandomLevel();

        if (node.level > max_level_) {
            max_level_ = node.level;
        }

        // Conectar com vizinhos em cada nível
        for (int l = 0; l <= node.level; l++) {
            node.neighbors_per_level.push_back({});
        }

        if (entry_point_ == UINT64_MAX) {
            entry_point_ = id;
        } else {
            // Buscar vizinhos mais próximos e conectar
            auto nearest = SearchLayer(embedding, entry_point_, M_, 0);
            for (auto& [nid, dist] : nearest) {
                if (nid != id) {
                    node.neighbors_per_level[0].push_back(nid);
                    if (nodes_.count(nid)) {
                        nodes_[nid].neighbors_per_level[0].push_back(id);
                        // Limitar grau máximo
                        if (nodes_[nid].neighbors_per_level[0].size() > M_ * 2) {
                            nodes_[nid].neighbors_per_level[0].pop_back();
                        }
                    }
                }
            }
        }

        nodes_[id] = std::move(node);
    }

    std::vector<std::pair<uint64_t, float>> Search(
        const std::vector<float>& query, size_t top_k) const {

        if (entry_point_ == UINT64_MAX || nodes_.empty()) return {};
        return SearchLayer(query, entry_point_, top_k, 0);
    }

private:
    struct Node {
        uint64_t id;
        std::vector<float> embedding;
        int level;
        std::vector<std::vector<uint64_t>> neighbors_per_level;
    };

    size_t dim_ = 128;
    int max_level_ = 0;
    uint64_t entry_point_ = UINT64_MAX;
    std::unordered_map<uint64_t, Node> nodes_;

    static constexpr size_t M_ = 16;  // Grau máximo por nível

    int RandomLevel() {
        static thread_local std::mt19937 gen(std::random_device{}());
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        int level = 0;
        while (dist(gen) < 0.25f && level < 8) level++;
        return level;
    }

    float Distance(const std::vector<float>& a,
                    const std::vector<float>& b) const {
        float sum = 0;
        size_t n = std::min(a.size(), b.size());
        for (size_t i = 0; i < n; i++) {
            float d = a[i] - b[i];
            sum += d * d;
        }
        return std::sqrt(sum);
    }

    std::vector<std::pair<uint64_t, float>> SearchLayer(
        const std::vector<float>& query,
        uint64_t start,
        size_t ef,
        int /* level */) const {

        std::vector<std::pair<uint64_t, float>> candidates;
        std::unordered_map<uint64_t, bool> visited;

        auto it = nodes_.find(start);
        if (it == nodes_.end()) return candidates;

        float start_dist = Distance(query, it->second.embedding);
        candidates.push_back({start, start_dist});
        visited[start] = true;

        // Greedy search com expansão
        bool changed = true;
        while (changed) {
            changed = false;
            for (size_t i = 0; i < candidates.size() && i < ef; i++) {
                uint64_t cid = candidates[i].first;
                auto nit = nodes_.find(cid);
                if (nit == nodes_.end()) continue;

                if (nit->second.neighbors_per_level.empty()) continue;

                for (uint64_t neighbor : nit->second.neighbors_per_level[0]) {
                    if (visited.count(neighbor)) continue;
                    visited[neighbor] = true;

                    auto nit2 = nodes_.find(neighbor);
                    if (nit2 == nodes_.end()) continue;

                    float d = Distance(query, nit2->second.embedding);
                    candidates.push_back({neighbor, d});
                    changed = true;
                }
            }

            // Ordenar por distância e truncar
            std::sort(candidates.begin(), candidates.end(),
                      [](auto& a, auto& b) { return a.second < b.second; });

            if (candidates.size() > ef * 2) {
                candidates.resize(ef);
            }
        }

        if (candidates.size() > ef) {
            candidates.resize(ef);
        }

        return candidates;
    }
};

} // namespace arboris::smallkv
