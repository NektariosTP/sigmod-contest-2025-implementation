#include <catch2/catch_test_macros.hpp>
#include <hopscotch_hash_table.h>
#include <string>
#include <vector>

// cmake --build build -- -j $(nproc)
// ./build/unit_tests "[hopscotch]"

// Macro to handle insert with duplicate checking (mimics execute.cpp behavior)
#define HOPSCOTCH_INSERT(ht, key, value) do { \
    if ((ht).find(key) == nullptr) { \
        (ht).insert(key, value); \
    } \
} while(0)


TEST_CASE("HopscotchHashTable - Basic insert and find with integers", "[hopscotch]") {
    HopscotchHashTable<int, int> table(16);
    
    HOPSCOTCH_INSERT(table, 1, 100);
    HOPSCOTCH_INSERT(table, 2, 200);
    HOPSCOTCH_INSERT(table, 3, 300);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);
    REQUIRE(*table.find(2) == 200);
    REQUIRE(*table.find(3) == 300);
}

TEST_CASE("HopscotchHashTable - Find non-existent key", "[hopscotch]") {
    HopscotchHashTable<int, int> table(16);
    
    HOPSCOTCH_INSERT(table, 1, 100);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(table.find(2) == nullptr);
    REQUIRE(table.find(999) == nullptr);
}

TEST_CASE("HopscotchHashTable - Duplicate key insertion (should be ignored)", "[hopscotch]") {
    HopscotchHashTable<int, int> table(16);
    
    HOPSCOTCH_INSERT(table, 1, 100);
    HOPSCOTCH_INSERT(table, 1, 200);  // Duplicate key - insert is ignored by macro
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);  // Original value preserved
}

TEST_CASE("HopscotchHashTable - String keys and values", "[hopscotch]") {
    HopscotchHashTable<std::string, std::string> table(16);
    
    HOPSCOTCH_INSERT(table, "hello", "world");
    HOPSCOTCH_INSERT(table, "foo", "bar");
    HOPSCOTCH_INSERT(table, "test", "value");
    
    REQUIRE(table.find("hello") != nullptr);
    REQUIRE(*table.find("hello") == "world");
    REQUIRE(*table.find("foo") == "bar");
    REQUIRE(*table.find("test") == "value");
    REQUIRE(table.find("notfound") == nullptr);
}

TEST_CASE("HopscotchHashTable - Vector values (simulating join use case)", "[hopscotch]") {
    HopscotchHashTable<int, std::vector<size_t>> table(32);
    
    // Insert with empty vectors
    HOPSCOTCH_INSERT(table, 1, (std::vector<size_t>{}));
    HOPSCOTCH_INSERT(table, 2, (std::vector<size_t>{}));
    
    // Simulate the HASH_INSERT macro behavior, append to existing vector
    auto* vec1 = table.find(1);
    REQUIRE(vec1 != nullptr);
    vec1->push_back(10);
    vec1->push_back(20);
    
    auto* vec2 = table.find(2);
    REQUIRE(vec2 != nullptr);
    vec2->push_back(30);
    
    // Verify
    REQUIRE(table.find(1)->size() == 2);
    REQUIRE((*table.find(1))[0] == 10);
    REQUIRE((*table.find(1))[1] == 20);
    REQUIRE(table.find(2)->size() == 1);
    REQUIRE((*table.find(2))[0] == 30);
}

TEST_CASE("HopscotchHashTable - Different data types (int64_t)", "[hopscotch]") {
    HopscotchHashTable<int64_t, double> table(16);
    
    HOPSCOTCH_INSERT(table, 1000000000000L, 3.14);
    HOPSCOTCH_INSERT(table, 2000000000000L, 2.71);
    
    REQUIRE(table.find(1000000000000L) != nullptr);
    REQUIRE(*table.find(1000000000000L) == 3.14);
    REQUIRE(*table.find(2000000000000L) == 2.71);
}

TEST_CASE("HopscotchHashTable - Edge case keys", "[hopscotch]") {
    HopscotchHashTable<int, int> table(16);
    
    // Test zero, negative, and extreme values
    HOPSCOTCH_INSERT(table, 0, 42);
    HOPSCOTCH_INSERT(table, -1, 100);
    HOPSCOTCH_INSERT(table, -999, 300);
    
    REQUIRE(table.find(0) != nullptr);
    REQUIRE(*table.find(0) == 42);
    REQUIRE(table.find(-1) != nullptr);
    REQUIRE(*table.find(-1) == 100);
    REQUIRE(table.find(-999) != nullptr);
    REQUIRE(*table.find(-999) == 300);
}

TEST_CASE("HopscotchHashTable - Empty table operations", "[hopscotch]") {
    HopscotchHashTable<int, int> table(16);
    
    REQUIRE(table.find(1) == nullptr);
    REQUIRE(table.find(0) == nullptr);
}

TEST_CASE("HopscotchHashTable - Stress test with many rehashes", "[hopscotch]") {
    HopscotchHashTable<int, int> table(4);  // Very small initial size
    
    // Insert 1000 elements, forcing multiple rehashes
    for (int i = 0; i < 1000; ++i) {
        HOPSCOTCH_INSERT(table, i, i * 3);
    }
    
    // Verify all elements
    for (int i = 0; i < 1000; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 3);
    }
}

TEST_CASE("HopscotchHashTable - Mixed types with vector of indices", "[hopscotch]") {
    HopscotchHashTable<std::string, std::vector<size_t>> table(64);
    
    // Simulate join scenario with multiple rows having same key
    HOPSCOTCH_INSERT(table, "key1", (std::vector<size_t>{0}));
    auto* vec = table.find("key1");
    vec->push_back(5);
    vec->push_back(10);
    
    HOPSCOTCH_INSERT(table, "key2", (std::vector<size_t>{1, 2, 3}));
    
    REQUIRE(table.find("key1")->size() == 3);
    REQUIRE(table.find("key2")->size() == 3);
    REQUIRE((*table.find("key1"))[0] == 0);
    REQUIRE((*table.find("key1"))[1] == 5);
    REQUIRE((*table.find("key1"))[2] == 10);
}

// ==================== HOPSCOTCH-SPECIFIC TESTS ====================

TEST_CASE("HopscotchHashTable - Neighborhood constraint verification", "[hopscotch]") {
    HopscotchHashTable<int, int> table(64);
    
    // Insert keys that hash to same position to test neighborhood mechanism
    // Keys that are multiples of table size will hash to position 0
    std::vector<int> same_hash_keys;
    for (int i = 0; i < 35; ++i) {  // More than H=32 to force displacement
        same_hash_keys.push_back(i * 64);
    }
    
    for (int key : same_hash_keys) {
        HOPSCOTCH_INSERT(table, key, key);
    }
    
    // Despite having more than H elements with same ideal position,
    // hopscotch should handle this via displacement or rehashing
    for (int key : same_hash_keys) {
        auto* val = table.find(key);
        REQUIRE(val != nullptr);
        REQUIRE(*val == key);
    }
}

TEST_CASE("HopscotchHashTable - High load factor near 0.9", "[hopscotch]") {
    HopscotchHashTable<int, int> table(100);
    
    // Fill to near max_load_factor (0.9)
    // 100 * 0.9 = 90, so insert 85 elements
    for (int i = 0; i < 85; ++i) {
        HOPSCOTCH_INSERT(table, i, i * 3);
    }
    
    // Should still work efficiently at high load
    for (int i = 0; i < 85; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 3);
    }
    
    // Adding more should trigger rehash
    for (int i = 85; i < 100; ++i) {
        HOPSCOTCH_INSERT(table, i, i * 3);
    }
    
    // All should still be findable after rehash
    for (int i = 0; i < 100; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 3);
    }
}
