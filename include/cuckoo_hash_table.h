#pragma once

#include <vector>
#include <functional>
#include <utility>

template <typename K, typename V>
class CuckooHashTable {
    private:
        struct CuckooEntry {
            K key;
            V value;
            bool occupied = false;
        };
        std::vector<CuckooEntry> table1;
        std::vector<CuckooEntry> table2;

        // Different hash functions for each table to decrease chance of collisions.
        size_t hash1(const K& key) const {
            return std::hash<K>{}(key) % table1.size();
        }

        // golden ratio based hash
        size_t hash2(const K& key) const {
            // XOR with a seed constant
            size_t h = std::hash<K>{}(key);
            return (h ^ 0x9e3779b9) % table2.size();
        }

        void rehash() {
            // Save all current entries
            std::vector<std::pair<K, V>> entries;
            for (const auto& entry : table1) {
                if (entry.occupied) {
                    entries.emplace_back(entry.key, entry.value);
                }
            }
            for (const auto& entry : table2) {
                if (entry.occupied) {
                    entries.emplace_back(entry.key, entry.value);
                }
            }

            // Create new larger tables
            size_t new_size = table1.size() * 2;
            table1.clear();
            table2.clear();
            table1.resize(new_size);
            table2.resize(new_size);

            // Reinsert all saved entries
            for (const auto& [key, value] : entries) {
                insert(key, value);
            }
        }
        
    public:
        CuckooHashTable(size_t size = 1024) : table1(size), table2(size) {}

        void insert(const K& key, const V& value) {
            K curr_key = key;
            V curr_value = value;
            size_t table_idx = 1;

            const size_t MAX_KICKS = 100; // Number of kicks before rehashing

            // Loop requires empty slot to be found in order to terminate.
            for (size_t i = 0; i < MAX_KICKS; ++i) {
                if (table_idx == 1) {
                    size_t idx = hash1(curr_key);
                    if (!table1[idx].occupied) {
                        table1[idx] = {curr_key, curr_value, true};
                        return;
                    } else {
                        // We always swap
                        std::swap(curr_key, table1[idx].key);
                        std::swap(curr_value, table1[idx].value);
                        table_idx = 2;
                    }
                } else {
                    size_t idx = hash2(curr_key);
                    if (!table2[idx].occupied) {
                        table2[idx] = {curr_key, curr_value, true};
                        return;
                    } else {
                        // We always swap
                        std::swap(curr_key, table2[idx].key);
                        std::swap(curr_value, table2[idx].value);
                        table_idx = 1;
                    }
                }
            }
            // If program reaches this point, rehash is needed
            rehash();
            insert(curr_key, curr_value);
        }

        V* find(const K& key) {
            size_t idx1 = hash1(key);
            if (table1[idx1].occupied && table1[idx1].key == key) {
                return &table1[idx1].value;
            }
            size_t idx2 = hash2(key);
            if (table2[idx2].occupied && table2[idx2].key == key) {
                return &table2[idx2].value;
            }
            return nullptr;
        }
};
