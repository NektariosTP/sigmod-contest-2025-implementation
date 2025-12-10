#include <unchained_hashtable.h>
#include <cstdint>
#include <cstdlib>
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
    // Note that we pad this lookup table to 211 = 2048 entries with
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
    if (!couldContain((uint16_t)entry, hash)) return;           // Fig. 6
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

} // namespace Contest