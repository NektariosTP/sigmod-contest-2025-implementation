#include <unchained_hashtable.h>
#include <cstdint>
#include <cstdlib>
#include <cmath>
// For _mm_crc32_u32 : Intel Intrinsic function translated to assembly instruction.
// Normally calculates checksum for error detection. Here, repurposed for hashing because of it's great mixing properties.
#include <x86intrin.h>

namespace Contest {

// Flag to ensure tags are initialized only once
static bool tags_initialized = false;

// Taken directly from paper.

// Figure 6: Precalculated 4 bit Bloom filter tags.
// Declared as static (file scope) for encapsulation.
// 1 << 11 == 000000000001 << 11 == 100000000000 = 2^11 = 2048
static uint16_t tags[1 << 11];

// Initialize the tags array with 4-bit patterns
// Call this once at program startup
void initialize_tags() {
    if (tags_initialized) return;  // Already initialized
    
    size_t idx = 0;
    
    // First, generate all 16-bit patterns with exactly 4 bits set.
    // There are C(16,4) = 1820 such patterns
    for (uint16_t pattern = 0; pattern < 0xFFFF && idx < 1820; ++pattern) {
        // GCC builtin to count number of set bits.
        if (__builtin_popcount(pattern) == 4) {
            tags[idx++] = pattern;
        }
    }
    
    // Pad the remaining slots (1820 to 2048) with UNIFORMLY RANDOM 4-bit patterns
    // Quote:
    // Note that we pad this lookup table to 1 << 11 = 2^11 = 2048 entries with
    // uniformly random sampled tags to be able to calculate an index with
    // a single shift instruction. 
    srand(0x12345678);
    while (idx < (1 << 11)) {
        uint16_t random_idx = rand() % 1820;
        tags[idx++] = tags[random_idx];
    }
    
    tags_initialized = true;
}

// Uses the default constructor (initializes Bloom filter tags)
UnchainedHashtable::UnchainedHashtable() {
    initialize_tags();
}

// Figure 6: Filtering logic to check if hash value is likely present in the hash slot.
bool couldContain(uint16_t entry, uint64_t hash) {
    uint16_t slot = (static_cast<uint32_t>(hash)) >> (32 - 11); // shr
    uint16_t tag = tags[slot];                                  // mov
    return !(tag & ~entry);                                     // andn
}

// Figure 8: Hash functions using CRC32 instruction.
uint64_t hash32(uint32_t key, uint32_t seed) {
    uint64_t k = 0x8648DBDB;                                    // Mixing constant
    uint32_t crc = _mm_crc32_u32(seed, key);                    // crc32 intrinsic
    return crc * ((k << 32) + 1);                               // imul
}

uint64_t hash64(uint64_t key, uint32_t seed1, uint32_t seed2) {
    uint64_t k = 0x2545F4914F6CDD1D;                            // Mixing constant
    uint32_t crc1 = _mm_crc32_u32(seed1, key & 0xFFFFFFFF);     // crc32 lower 32 bits
    uint32_t crc2 = _mm_crc32_u32(seed2, key >> 32);            // crc32 upper 32 bits
    uint64_t upper = static_cast<uint64_t>(crc2) << 32;         // shl
    uint64_t combined = crc1 | upper;                           // or
    return combined * k;                                        // imul
}

// Figure 4: Lookup procedure.
// Both need to be member functions to access private members.
// Slight changes to implement " produce ( cur ); "".
std::vector<size_t> UnchainedHashtable::lookup(int32_t key, uint64_t hash) {
    std::vector<size_t> matches;
    uint64_t slot = hash >> shift;                              // shr
    uint64_t entry = directory[slot];                           // mov
    if (!couldContain((uint16_t)entry, hash)) return matches;   // Fig. 6
    produceMatches(key, slot, entry, matches);
    return matches;
}

void UnchainedHashtable::produceMatches(int32_t key, uint64_t slot, uint64_t entry, std::vector<size_t>& matches) {
    size_t start = (slot == 0) ? 0 : (directory[slot - 1] >> 16);
    size_t end = entry >> 16;
    for (size_t cur = start; cur < end; ++cur) {
        if (tuples[cur].first == key) {
            matches.push_back(tuples[cur].second);
        }
    }
}

void UnchainedHashtable::build(const std::vector<std::pair<int32_t, size_t>>& input_tuples) {
    // Initialize tags if not already done.
    initialize_tags();
    
    // Calculate directory size and shift
    // Quote:
    // The hash table is assumed to have size 𝑚 = 2^⌈log₂(1.125n)⌉ where
    // n is the number of tuples, which leads to a fill rate of n/m ≈ 65%.
    size_t n = input_tuples.size();
    size_t directory_number_slots = (n == 0) ? 1 : static_cast<size_t>(std::ceil(std::log2(1.125 * n)));
    // Ensure at least 1 slot
    if (directory_number_slots < 1) directory_number_slots = 1;
    size_t directory_size = 1ULL << directory_number_slots;

    // Bits to shift to get slot index from hash.
    shift = 64 - directory_number_slots;
    
    // Set size and initialize directory with 0's.
    directory.assign(directory_size, 0);
    
    // Create vector to count tuples per directory entry.
    // Quote:
    // This is done by counting the number of tuples per directory entry...
    std::vector<size_t> tuples_per_entry_count(directory_size, 0);
    
    // Count tuples per directory slot
    for (const auto& tuple : input_tuples) {
        // Compute index into directory.
        uint64_t hash = hash32(tuple.first);
        uint64_t slot = hash >> shift;
        // Increment count for this slot
        tuples_per_entry_count[slot]++;
    }
    
    // Build prefix sum in directory.
    // This gives us the end position for each entry's tuples.
    // Quote:
    // ...The counts in the directory are then post-processed with an exclusive prefix sum to determine the ranges in which tuples will be stored....
    size_t sum = 0;
    for (size_t i = 0; i < directory_size; ++i) {
        sum += tuples_per_entry_count[i];
        // Store pointer in upper 48 bits (shifted left by 16).
        directory[i] = static_cast<uint64_t>(sum) << 16;
    }
    
    // Initialize empty tuple storage.
    tuples.assign(input_tuples.size(), {});
    
    // Place tuples in sorted order and build bloom filters.
    // Quote:
    // ...The ranges are then used to copy tuples to their corresponding location in the final storage.
    std::vector<size_t> offset(directory_size, 0);
    for (const auto& tuple : input_tuples) {
        // Compute index into directory.
        uint64_t hash = hash32(tuple.first);
        uint64_t slot = hash >> shift;
        
        // Calculate write position for this tuple
        // Pointer is in upper 48 bits of directory[slot] (shifted left by 16).
        size_t start = (slot == 0) ? 0 : (directory[slot - 1] >> 16);
        size_t position = start + offset[slot];
        offset[slot]++;
        
        // Write tuple
        tuples[position] = tuple;
        
        // Update bloom filter in directory entry (lower 16 bits).
        // & with 0xFFFF to extract current bloom filter.
        uint16_t bloom_filter = directory[slot] & 0xFFFF;
        
        // Extract tag from hash for bloom filter.
        // Use upper 11 bits of hash for tag lookup.
        // Using hash since _mm_crc32_u32 provides great bit mixing.
        uint16_t tag_index = (static_cast<uint32_t>(hash)) >> (32 - 11);
        // 4-bit tag.
        uint16_t tag = tags[tag_index];
        
        // OR the tag into the bloom filter
        // Helps with lookup by ensuring the all of tag_query's set bits must also be set in the entry's bloom filter for a match.
        // Allows the existence of couldContain() function which can skip entire slots that cannot contain the key.
        uint16_t new_bloom_filter = bloom_filter | tag;
        
        // Update directory entry: keep pointer (upper 48), update bloom (lower 16)
        // Firstly, zero out lower 16 bits and then OR with new_bloom_filter.
        directory[slot] = (directory[slot] & 0xFFFFFFFFFFFF0000ULL) | new_bloom_filter;
    }
}

} // namespace Contest