#pragma once

#include <vector>
#include <functional>
#include <utility>

template <typename K, typename V>
class HopscotchHashTable {
    private:
        struct HopscotchEntry {
            K key;
            V value;
            // hop-information bitmap - 32 bit integer for H = 32
            unsigned int hop_info = 0;
        };

        std::vector<HopscotchEntry> table;
        static const int H = 32;
        
        void rehash() {
            // todo
        }

    public:
        // Constructor
        HopscotchHashTable(size_t initial_size = 1024) {
            table.resize(initial_size);
        }

        void insert(const K& key, V value) {
            // Calculate hash value i.
            // if the hop-information bitmap shows that H entries belonging to i already exist, the table if full.
            // Starting from position i linearly scan for empty bucket j. If no empty bucket exists, the table if full.
            // While j - i mod n >= H:
            //  Scan the H - 1 buckets before j for a bucket y, whose hash value k is at most a distance of H - 1 from j or j - k mod n < H. Easier with hop-information bitmap.
            //  If no such y exists, rehash.
            //  Move y to j, thus forming an empty spot closer to i
            //  j should now be given the value of the empty spot from y.
            //  Repeat.
            // Save x to spot from final j.
        }

        V* find(const K& key) {
            // Only search within key's neighbourhood
            // Use hop-information bitmap for efficiency
            // If not found return nullptr
        }
};