#pragma once

#include <vector>
#include <functional>
#include <utility>

// Isolates the N-th bit of X
#define BITVALUE(X, N) (((X) >> (N)) & 0x1)

template <typename K, typename V>
class HopscotchHashTable {
    private:
        struct HopscotchEntry {
            K key;
            V value;
            // hop-information bitmap - 32 bit integer for H = 32
            unsigned int hop_info = 0;
            bool occupied = false;  // Track if bucket is in use
        };

        std::vector<HopscotchEntry> table;
        static const int H = 32;
        size_t entry_count = 0;
        double max_load_factor = 0.9;
        
        void rehash() {
            // Double table size.
            size_t old_size = table.size();
            std::vector<HopscotchEntry> old_table = std::move(table);
            table.assign(2 * old_size, HopscotchEntry());
            entry_count = 0;

            // Reinsert all occupied entries
            for (auto& entry : old_table) {
                if (entry.occupied) {
                    insert(entry.key, std::move(entry.value));
                }
            }
        }

    public:
        // Constructor
        HopscotchHashTable(size_t initial_size = 1024) {
            table.resize(initial_size);
        }

        void insert(const K& key, V value) {
            // Check if key already exists (need for unit tests because we do not use macro)
            if (find(key) != nullptr) {
                return;
            }
            
            // Check if we need to rehash
            if (entry_count + 1 > max_load_factor * table.size()) {
                rehash();
            }
            
            // Calculate hash value i.
            size_t i = std::hash<K>{}(key) % table.size();
            
            // Check if the hop-information bitmap shows that H entries belonging to i already exist
            // If all H bits are set, the neighborhood is full
            if (__builtin_popcount(table[i].hop_info) >= H) {
                rehash();
                return insert(key, value);
            }
            
            // Starting from position i, scan for empty bucket j
            size_t j = i;
            while (j < table.size() && table[j].occupied) {
                j++;
            }
            
            // If no empty bucket exists, the table is full
            if (j >= table.size()) {
                rehash();
                return insert(key, value);
            }
            
            // While j - i mod n >= H (j is too far from i)
            while ((j - i) % table.size() >= H) {
                // Scan the H - 1 buckets before j for a bucket y that we can move to j
                // We need to find a bucket Y such that:
                // - Y is occupied
                // - The hash value k of the element at Y can reach j (j - k < H)
                bool found = false;
                size_t y = 0;
                
                // Check positions from j-(H-1) to j-1
                for (size_t dist = 1; dist < H; dist++) {
                    size_t candidate = (j - dist + table.size()) % table.size();
                    
                    if (table[candidate].occupied) {
                        // Get the original hash position of this element
                        size_t k = std::hash<K>{}(table[candidate].key) % table.size();
                        
                        // Check if moving this element to j would still be within its neighborhood
                        size_t dist_from_hash = (j - k + table.size()) % table.size();
                        if (dist_from_hash < H) {
                            y = candidate;
                            found = true;
                            break;
                        }
                    }
                }
                
                // If no such y exists, rehash
                if (!found) {
                    rehash();
                    return insert(key, value);
                }
                
                // Get the hash position of the element at y before we move it
                size_t y_hash = std::hash<K>{}(table[y].key) % table.size();
                
                // Move entry from y to j (but don't copy hop_info)
                table[j].key = table[y].key;
                table[j].value = std::move(table[y].value);
                table[j].occupied = true;

                // Update hop_info bitmap at the hash location
                table[y_hash].hop_info &= ~(1U << ((y - y_hash + table.size()) % table.size())); // Clear old bit
                table[y_hash].hop_info |= (1U << ((j - y_hash + table.size()) % table.size()));  // Set new bit
                
                // Clear the old bucket (but preserve its hop_info since it might be a home bucket)
                table[y].occupied = false;
                
                // j should now point to the newly emptied spot
                j = y;
            }
            
            // Save key-value pair to bucket j
            table[j].key = key;
            table[j].value = std::move(value);
            table[j].occupied = true;
            
            // Update the hop_info bitmap at position i (the home bucket for this key)
            table[i].hop_info |= (1U << (j - i));
            entry_count++;
        }

        V* find(const K& key) {
            // Find which bucket "key" should ideally be in.
            size_t index = std::hash<K>{}(key) % table.size();

            // Scan through the neighbourhood using H.
            for (int i = 0; i < H; i++) {
                
                // Only check bits that have been set in the starting bucket's bitmap
                if (BITVALUE(table[index].hop_info, i)) {

                    // Check the potential match
                    if (table[(index + i) % table.size()].key == key) {
                        return &table[(index + i) % table.size()].value;
                    }
                }
            }

            // If not found return nullptr.
            return nullptr;
        }
};