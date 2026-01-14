#pragma once

#include <cstdint>
#include <vector>

namespace Contest {

// Project 3: Parallel Build

// Helper function for getting valid partition ID after hash32()
// num_partitions IS ALWAYS a power of 2.
inline size_t get_partition_id(uint64_t hash, size_t num_partitions) {
    // builtin_ctz Counts the number of Trailing Zeros (CTZ)
    // Returns log2(num_partitions) or 2^x = num_partitions
    // Tells us how many bits we need in order for every partition to have a unique ID. ex. num_partitions=8 -> 3 bits (000 to 111)
    size_t num_bits = __builtin_ctz(num_partitions);
    // Our hash is 64 bits and we keep the lower num_bits bits that symbolize a valid partition ID
    return hash >> (64 - num_bits);
}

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
    
    // Project 3: Parallel build with multi-threading
    void build_parallel(const std::vector<std::pair<int32_t, size_t>>& input_tuples, size_t num_threads, size_t num_partitions);
    
    // Project 3: Post process build phase with multi-threading
    void postProcessBuild(const std::vector<std::vector<std::vector<std::pair<int32_t, size_t>>>>& local_buffers, size_t num_threads, size_t num_partitions, const std::vector<size_t>& partition_sizes);

    std::vector<size_t> lookup(int32_t key, uint64_t hash);
};

// Free functions
uint64_t hash32(uint32_t key, uint32_t seed = 0);
uint64_t hash64(uint64_t key, uint32_t seed1 = 0, uint32_t seed2 = 0);
bool couldContain(uint16_t entry, uint64_t hash);
void initialize_tags();

} // namespace Contest