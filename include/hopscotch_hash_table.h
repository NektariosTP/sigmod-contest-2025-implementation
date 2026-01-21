#pragma once

#include <vector>
#include <functional>
#include <utility>

// Macro: Gets the bit N of X
// X >> N : right shift X by N bits so that the bit we want is now the least significant bit.
// & 0x1 : mask all other bits resulting in only the bit we want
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
        const int H = 32;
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
                    // key does not use move because const (const K& key) doesnt allow us to move and/or modify it. 
                    insert(entry.key, std::move(entry.value));
                }
            }
        }

    public:
        // Constructor
        HopscotchHashTable(size_t initial_size = 10240) {
            table.resize(initial_size);
        }

        void insert(const K& key, V value) {
            // Check if we need to rehash
            if (entry_count + 1 > max_load_factor * table.size()) {
                rehash();
            }
            
            // Calculate hash value i.
            size_t i = std::hash<K>{}(key) % table.size();
            
            // Check if the hop-information bitmap shows that H entries belonging to i already exist, thus requiring a rehash
            // If all H bits are set, the neighborhood is full
            if (__builtin_popcount(table[i].hop_info) >= H) {
                rehash();
                return insert(key, value);
            }
            
            // Starting from position i, linearly search for a empty bucket j.
            size_t j = i;
            while (j < table.size() && table[j].occupied) {
                j++;
            }
            
            // No j being found, means the table is full
            if (j >= table.size()) {
                rehash();
                return insert(key, value);
            }
            
            // While j - i mod n >= H (j is too far from i)
            while ((j - i) % table.size() >= H) {
                // Scan the H - 1 buckets before j for a bucket y,
                // whose hash value k is at most H - 1 distance from j ( (j - k) mod n < H )
                bool found = false;
                size_t y = 0;
                
                // Check positions from j-(H-1) to j-1
                for (size_t dist = 1; dist < H; dist++) {
                    // + table.size() to avoid possible negative values !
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
                
                // Save hash of y for updates
                size_t y_hash = std::hash<K>{}(table[y].key) % table.size();
                
                // Move entry from y to j, thus creating a new empty bucket closer to i
                table[j].key = table[y].key;
                table[j].value = std::move(table[y].value);
                table[j].occupied = true;

                // Clear the bit representing the entry's old position (y) relative to its home (y_hash)
                // (y - y_hash + table.size()) % table.size() gives the distance from y_hash to y. - 1U << to 1 that bit - ~ flips bits - &= marks bit as empty and preserves the rest 
                table[y_hash].hop_info &= ~(1U << ((y - y_hash + table.size()) % table.size()));
                
                // Set the bit representing the entry's new position (j) relative to its home (y_hash)
                // (j - y_hash + table.size()) % table.size() gives the distance from y_hash to j. - 1U << to 1 that bit - |= marks bit as stored at j and preserves the rest
                table[y_hash].hop_info |= (1U << ((j - y_hash + table.size()) % table.size()));
                
                // Clear the old bucket
                table[y].occupied = false;
                
                // j should now point to the newly emptied spot
                j = y;
            }
            
            // Bucket j is finally within H of i !!!
            table[j].key = key;
            table[j].value = std::move(value);
            table[j].occupied = true;
            
            // Update hop info of i to account for the entry j
            table[i].hop_info |= (1U << ((j - i + table.size()) % table.size()));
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

            // Otherwise just return nullptr.
            return nullptr;
        }
};