#pragma once

#include <cstdint>
#include <vector>

namespace Contest {

class UnchainedHashtable {
private:
    // Directory entries:
    // upper 48 bits : pointer
    // lower 16 bits : bloom filter
    std::vector<uint64_t> directory;
    
    // Contiguous tuple storage
    // tuple : (key, value)
    std::vector<std::pair<int32_t, size_t>> tuples;
    
    // Used to reduce a hash to a directory slot
    uint64_t shift;
    void produceMatches(int32_t key, uint64_t slot, uint64_t entry, std::vector<size_t>& matches);
    
public:
    // Default constructor (initializes Bloom filter tags)
    UnchainedHashtable();
    
    // Build the hashtable from input data (original implementation)
    void build(const std::vector<std::pair<int32_t, size_t>>& input_tuples);
    
    std::vector<size_t> lookup(int32_t key, uint64_t hash);
};

// Free functions
uint64_t hash32(uint32_t key, uint32_t seed = 0);
uint64_t hash64(uint64_t key, uint32_t seed1 = 0, uint32_t seed2 = 0);
bool couldContain(uint16_t entry, uint64_t hash);
void initialize_tags();

} // namespace Contest