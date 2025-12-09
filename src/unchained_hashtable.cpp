#include <cstdint>
// For _mm_crc32_u32 : Intel Intrinsic function translated to assembly instruction.
// Normally calculates checksum for error detection. Here, repurposed for hashing because of it's great mixing properties.
#include <x86intrin.h>

namespace Contest {

// Taken directly from paper.

// Figure 6: Precalculated 4 bit Bloom filter tags
// Declared as static (file scope) for encapsulation.
// 1 << 11
static uint16_t tags[1 << 11];
bool couldContain(uint16_t entry, uint64_t hash) {
    uint16_t slot = (static_cast<uint32_t>(hash)) >> (32 - 11); // shr
    uint16_t tag = tags[slot];                                  // mov
    return !(tag & ~entry);                                     // andn
}

// Figure 8: Hash functions using CRC32 instruction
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

} // namespace Contest