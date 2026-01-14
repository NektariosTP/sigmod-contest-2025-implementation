#include <unchained_hashtable.h>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <thread>
#include <algorithm>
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
        uint16_t new_bloom_filter = bloom_filter | tag;
        
        // Update directory entry: keep pointer (upper 48), update bloom (lower 16)
        // Firstly, zero out lower 16 bits and then OR with new_bloom_filter.
        directory[slot] = (directory[slot] & 0xFFFFFFFFFFFF0000ULL) | new_bloom_filter;
    }
}


// Project Part 3: Parallel Build Implementation
// Takes advantage of multi-threading without having to use locks.

// Might add some overhead, but it helps simplify the code.
void wait_for_thread_joins(std::vector<std::thread>& workers) {
    for (auto& worker : workers) {
        worker.join();
    }
    workers.clear();
}

// Project 3: Post process build phase with multi-threading based on DaMoN24 Figure 10.
// Only change/addition from the Figure 10 pseudocode is that all 3 subtasks are multi-threaded.
void UnchainedHashtable::postProcessBuild(const std::vector<std::vector<std::vector<std::pair<int32_t, size_t>>>>& local_buffers, size_t num_threads, size_t num_partitions, const std::vector<size_t>& partition_sizes) {
    
    std::vector<std::thread> workers;
    workers.reserve(num_partitions);
    
    // Pseudocode lines 4-8:
    // Quote from 3.3.2 Tuple Counting:
    // ... This is done by counting the number of tuples per directory entry. ...
    // Addition to original pseudocode: Double for loop since a single partition might have been handled by multiple threads.
    for (size_t partition = 0; partition < num_partitions; ++partition) {
        // emplace_back is used instead of push_back since it avoids unnecessary copies.
        // [&, partition] : capture list / & : capture by reference / partition : capture by value
        workers.emplace_back([&, partition]() {
            for (size_t t = 0; t < num_threads; ++t) {
                const auto& buffer = local_buffers[t][partition];
                for (const auto& tuple : buffer) {
                    uint64_t hash = hash32(tuple.first);
                    uint64_t slot = hash >> shift;
                    
                    // Atomic: Ensures that in a case of a collision, each thread gets a unique position.
                    __atomic_fetch_add(&directory[slot], 1ULL << 16, __ATOMIC_RELAXED);
                    
                    uint16_t tag = tags[(static_cast<uint32_t>(hash)) >> (32 - 11)];
                    __atomic_fetch_or(&directory[slot], static_cast<uint64_t>(tag), __ATOMIC_RELAXED);
                }
            }
        });
    }
    
    // Wait for the counting phase above to finish
    wait_for_thread_joins(workers);
    
    // Pseudocode Lines 10-18:
    // Quote from 3.3.2 Tuple Counting:
    // ... The counts in the directory are then post-processed with an exclusive prefix sum to determine the ranges in which tuples will be stored. ...
    // Addition to original pseudocode: Use of workers to parallelize prefix sum computation.
    for (size_t partition = 0; partition < num_partitions; ++partition) {
        workers.emplace_back([&, partition]() {
            // Calculate prevCount for this partition (total tuples before this partition)
            uint64_t cur = 0;
            for (size_t prev_partition = 0; prev_partition < partition; ++prev_partition) {
                cur += partition_sizes[prev_partition];
            }

            uint64_t k = 64 - shift;
            uint64_t start = (partition << k) / num_partitions;
            uint64_t end = ((partition + 1) << k) / num_partitions;
            
            for (size_t i = start; i < end; ++i) {
                uint64_t val = directory[i] >> 16;
                uint16_t bloom = directory[i] & 0xFFFF;
                directory[i] = (cur << 16) | bloom;
                cur += val;
            }
        });
    }
    
    // Wait for prefix sum
    wait_for_thread_joins(workers);
    
    // Lines 19-24:
    // Quote from 3.3.2 Tuple Counting:
    // ... The ranges are then used to copy tuples to their corresponding location in the final storage.
    // Add to original pseudocode: Double for loop since a single partition might have been handled by multiple threads.
    for (size_t partition = 0; partition < num_partitions; ++partition) {
        workers.emplace_back([&, partition]() {
            for (size_t t = 0; t < num_threads; ++t) {
                const auto& buffer = local_buffers[t][partition];
                for (const auto& tuple : buffer) {
                    uint64_t hash = hash32(tuple.first);
                    uint64_t slot = hash >> shift;
                    
                    // Also adds 1 to the bloom filter to point to next contiguous slot.
                    uint64_t entry = __atomic_fetch_add(&directory[slot], 1ULL << 16, __ATOMIC_RELAXED);
                    size_t target = entry >> 16;
                    
                    // Quote from 3.3.3 Copies:
                    // The final step of the build process is to copy the tuples to their final location in the tuple storage. 
                    tuples[target] = tuple;
                }
            }
        });
    }
    
    // Wait for tuple copying
    wait_for_thread_joins(workers);
}

void UnchainedHashtable::build_parallel(const std::vector<std::pair<int32_t, size_t>>& input_tuples, size_t num_threads, size_t num_partitions) {
    // Initialize tags if not already done
    initialize_tags();
    
    // Fallback to previously implemented build function for single thread
    // No benefit from partitioning with single thread
    if (num_threads == 1) {
        build(input_tuples);
        return;
    }
    
    // Parallel Partitioning

    // !!! Eutixi nomizo to Slab Allocator prepei na parei ti thesi tou parakato section. !!!
    // Slab Allocator should be implemented here as well.
    // For now, we will use std::vector for the local buffers.
    
    size_t input_size = input_tuples.size();
    // chunk_size is calculated like this so the division does not round down. In some cases, threads might get slightly more tuples but it doesn't matter.
    size_t chunk_size = (input_size + num_threads - 1) / num_threads;
    
    // Each thread takes care of its own local buffer to process its chunk.
    // Structure: local_buffers[thread_id][partition_id]
    std::vector<std::vector<std::vector<std::pair<int32_t, size_t>>>> local_buffers(num_threads);
    
    // Initialize the local buffers for each thread
    // Quote from 3.3.1 Tuple Collection:
    // ... The total amount of tuples is not known beforehand, and estimates thereof may not be accurate. ...
    // ... Tuple collection must deal with this uncertainty ...
    // In this implementation, the total amount of tuples is known, however we know nothing regarding their distribution.
    for (size_t t = 0; t < num_threads; ++t) {
        local_buffers[t].resize(num_partitions);
        
        size_t estimate_per_buffer = chunk_size / num_partitions + 1;
        for (auto& buffer : local_buffers[t]) {
            // Allows 20% extra space to reduce reallocations.
            buffer.reserve(estimate_per_buffer * 1.2);
        }
    }

    // Partitioning Phase 
    
    // Create thread pool for partitioning
    std::vector<std::thread> workers;
    workers.reserve(num_threads);
    
    // Each thread processes its chunk
    for (size_t t = 0; t < num_threads; ++t) {
        workers.emplace_back([&, t]() {
            size_t start_idx = t * chunk_size;
            size_t end_idx = std::min(start_idx + chunk_size, input_size);
            
            // Process this thread's chunk
            for (size_t i = start_idx; i < end_idx; ++i) {
                const auto& tuple = input_tuples[i];
                uint64_t hash = hash32(tuple.first);
                size_t partition_id = get_partition_id(hash, num_partitions);
                
                // Place in local partition buffer
                local_buffers[t][partition_id].push_back(tuple);
            }
        });
    }
    
    // Wait for all threads to complete partitioning
    wait_for_thread_joins(workers);
    
    // Prepare global structure for the build phase
    // Calculate partition info and total sizes
    std::vector<size_t> partition_sizes(num_partitions, 0);
    
    // Calculates the number of tuples in each partition
    for (size_t p = 0; p < num_partitions; ++p) {
        for (size_t t = 0; t < num_threads; ++t) {
            partition_sizes[p] += local_buffers[t][p].size();
        }
    }
    
    // Parallel Post Process Build (following DaMoN24 Figure 10)
    
    // Quote from Figure 7 Caption:
    // The hash table is assumed to have size 𝑚 = 2^⌈log_2(1.125𝑛)⌉ where 𝑛 is the number of tuples, which leads to a fill rate of 𝑛/𝑚 ≈ 65%. 
    size_t n = input_tuples.size();
    // Calculates needed bits for directory.
    // ex. n=1000 -> 1.125*1000=1125 -> log2(1125)=10.14 -> ceil(10.14)=11 bits
    size_t directory_number_slots = static_cast<size_t>(std::ceil(std::log2(1.125 * n)));
    // Calculate actual directory size
    // ex. 11 bits -> 2^11 = 2048 slots
    size_t directory_size = 1ULL << directory_number_slots;
    // Calculate shift amount to quickly determine slot from hash.
    shift = 64 - directory_number_slots;
    
    // Initialize directory and tuples storage
    directory.assign(directory_size, 0);
    tuples.assign(n, {});
    
    // Parallel postProcessBuild() per partition (Figure 10)
    postProcessBuild(local_buffers, num_threads, num_partitions, partition_sizes);
    
    // Free local buffers (no longer needed after Phase 3)
    local_buffers.clear();
}

} // namespace Contest