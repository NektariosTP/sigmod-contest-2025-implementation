#include <catch2/catch_test_macros.hpp>
#include <unchained_hashtable.h>
#include <vector>
#include <unordered_set>

using namespace Contest;

// cmake --build build -- -j $(nproc) unit_tests
// ./build/unit_tests "[unchained_hashtable]"

TEST_CASE("UnchainedHashtable - Basic build and lookup", "[unchained_hashtable]") {
    UnchainedHashtable table;
    
    std::vector<std::pair<int32_t, size_t>> input = {
        {1, 100},
        {2, 200},
        {3, 300}
    };
    
    table.build(input);
    
    auto result1 = table.lookup(1, hash32(1));
    auto result2 = table.lookup(2, hash32(2));
    auto result3 = table.lookup(3, hash32(3));
    
    REQUIRE(result1.size() == 1);
    REQUIRE(result1[0] == 100);
    REQUIRE(result2.size() == 1);
    REQUIRE(result2[0] == 200);
    REQUIRE(result3.size() == 1);
    REQUIRE(result3[0] == 300);
    
    // Non-existent key
    auto result_missing = table.lookup(999, hash32(999));
    REQUIRE(result_missing.empty());
}

TEST_CASE("UnchainedHashtable - Duplicate keys (multiple values for same key)", "[unchained_hashtable]") {
    UnchainedHashtable table;
    
    // Multiple tuples with the same key should all be retrievable
    std::vector<std::pair<int32_t, size_t>> input = {
        {1, 100},
        {1, 101},
        {1, 102},
        {2, 200}
    };
    
    table.build(input);
    
    auto result1 = table.lookup(1, hash32(1));
    REQUIRE(result1.size() == 3);
    
    // Check all values are present (order may vary)
    std::unordered_set<size_t> expected = {100, 101, 102};
    std::unordered_set<size_t> actual(result1.begin(), result1.end());
    REQUIRE(expected == actual);
    
    auto result2 = table.lookup(2, hash32(2));
    REQUIRE(result2.size() == 1);
    REQUIRE(result2[0] == 200);
}

TEST_CASE("UnchainedHashtable - Empty input", "[unchained_hashtable]") {
    UnchainedHashtable table;
    
    std::vector<std::pair<int32_t, size_t>> input = {};
    
    table.build(input);
    
    auto result = table.lookup(1, hash32(1));
    REQUIRE(result.empty());
}

TEST_CASE("UnchainedHashtable - Large number of tuples", "[unchained_hashtable]") {
    UnchainedHashtable table;
    
    std::vector<std::pair<int32_t, size_t>> input;
    const size_t num_elements = 10000;
    
    for (size_t i = 0; i < num_elements; i++) {
        input.push_back({static_cast<int32_t>(i), i * 10});
    }
    
    table.build(input);
    
    // Verify a sample of lookups
    for (size_t i = 0; i < num_elements; i += 100) {
        auto result = table.lookup(static_cast<int32_t>(i), hash32(static_cast<int32_t>(i)));
        REQUIRE(result.size() == 1);
        REQUIRE(result[0] == i * 10);
    }
    
    // Non-existent key
    auto result = table.lookup(static_cast<int32_t>(num_elements + 1), hash32(static_cast<int32_t>(num_elements + 1)));
    REQUIRE(result.empty());
}

TEST_CASE("UnchainedHashtable - Edge case keys (INT32 min/max)", "[unchained_hashtable]") {
    UnchainedHashtable table;
    
    std::vector<std::pair<int32_t, size_t>> input = {
        {INT32_MIN, 1},
        {INT32_MAX, 2},
        {0, 3}
    };
    
    table.build(input);
    
    auto result_min = table.lookup(INT32_MIN, hash32(INT32_MIN));
    REQUIRE(result_min.size() == 1);
    REQUIRE(result_min[0] == 1);
    
    auto result_max = table.lookup(INT32_MAX, hash32(INT32_MAX));
    REQUIRE(result_max.size() == 1);
    REQUIRE(result_max[0] == 2);
    
    auto result_zero = table.lookup(0, hash32(0));
    REQUIRE(result_zero.size() == 1);
    REQUIRE(result_zero[0] == 3);
}

TEST_CASE("hash32 - Deterministic output", "[unchained_hashtable]") {
    // Same input should produce same hash
    uint64_t hash1 = hash32(42);
    uint64_t hash2 = hash32(42);
    REQUIRE(hash1 == hash2);
    
    // Different inputs should produce different hashes (with high probability)
    uint64_t hash3 = hash32(43);
    REQUIRE(hash1 != hash3);
}

TEST_CASE("UnchainedHashtable - Many duplicates (join-like scenario)", "[unchained_hashtable]") {
    UnchainedHashtable table;
    
    // Simulate a join scenario where one key has many matching rows
    std::vector<std::pair<int32_t, size_t>> input;
    
    // Key 1 has 100 matches
    for (size_t i = 0; i < 100; i++) {
        input.push_back({1, i});
    }
    
    // Key 2 has 50 matches
    for (size_t i = 100; i < 150; i++) {
        input.push_back({2, i});
    }
    
    // Key 3 has 1 match
    input.push_back({3, 200});
    
    table.build(input);
    
    auto result1 = table.lookup(1, hash32(1));
    REQUIRE(result1.size() == 100);
    
    auto result2 = table.lookup(2, hash32(2));
    REQUIRE(result2.size() == 50);
    
    auto result3 = table.lookup(3, hash32(3));
    REQUIRE(result3.size() == 1);
    REQUIRE(result3[0] == 200);
}

TEST_CASE("UnchainedHashtable - Rebuild table", "[unchained_hashtable]") {
    UnchainedHashtable table;
    
    // Build with first set of data
    std::vector<std::pair<int32_t, size_t>> input1 = {
        {1, 100},
        {2, 200}
    };
    table.build(input1);
    
    auto result1 = table.lookup(1, hash32(1));
    REQUIRE(result1.size() == 1);
    REQUIRE(result1[0] == 100);
    
    // Rebuild with different data
    std::vector<std::pair<int32_t, size_t>> input2 = {
        {3, 300},
        {4, 400},
        {5, 500}
    };
    table.build(input2);
    
    // Old keys should not be found
    auto result_old = table.lookup(1, hash32(1));
    REQUIRE(result_old.empty());
    
    // New keys should be found
    auto result3 = table.lookup(3, hash32(3));
    REQUIRE(result3.size() == 1);
    REQUIRE(result3[0] == 300);
}
