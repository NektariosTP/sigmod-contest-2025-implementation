#include <catch2/catch_test_macros.hpp>
#include <robin_hood_hash_table.h>
#include <string>
#include <vector>

// cmake --build build -- -j $(nproc)
// ./build/unit_tests "[robin_hood]"

// Macro to handle insert with duplicate checking (mimics execute.cpp behavior)
#define ROBIN_HOOD_INSERT(ht, key, value) do { \
    if ((ht).find(key) == nullptr) { \
        (ht).insert(key, value); \
    } \
} while(0)


TEST_CASE("RobinHoodHashTable - Basic insert and find with integers", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    ROBIN_HOOD_INSERT(table, 1, 100);
    ROBIN_HOOD_INSERT(table, 2, 200);
    ROBIN_HOOD_INSERT(table, 3, 300);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);
    REQUIRE(*table.find(2) == 200);
    REQUIRE(*table.find(3) == 300);
}

TEST_CASE("RobinHoodHashTable - Find non-existent key", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    ROBIN_HOOD_INSERT(table, 1, 100);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(table.find(2) == nullptr);
    REQUIRE(table.find(999) == nullptr);
}

TEST_CASE("RobinHoodHashTable - Duplicate key insertion (should be ignored)", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    ROBIN_HOOD_INSERT(table, 1, 100);
    ROBIN_HOOD_INSERT(table, 1, 200);  // Duplicate key - insert is ignored by macro
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);  // Original value preserved
}

TEST_CASE("RobinHoodHashTable - String keys and values", "[robin_hood]") {
    RobinHoodHashTable<std::string, std::string> table(16);
    
    ROBIN_HOOD_INSERT(table, "hello", "world");
    ROBIN_HOOD_INSERT(table, "foo", "bar");
    ROBIN_HOOD_INSERT(table, "test", "value");
    
    REQUIRE(table.find("hello") != nullptr);
    REQUIRE(*table.find("hello") == "world");
    REQUIRE(*table.find("foo") == "bar");
    REQUIRE(*table.find("test") == "value");
    REQUIRE(table.find("notfound") == nullptr);
}

TEST_CASE("RobinHoodHashTable - Vector values (simulating join use case)", "[robin_hood]") {
    RobinHoodHashTable<int, std::vector<size_t>> table(32);
    
    // Insert with empty vectors
    ROBIN_HOOD_INSERT(table, 1, (std::vector<size_t>{}));
    ROBIN_HOOD_INSERT(table, 2, (std::vector<size_t>{}));
    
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

TEST_CASE("RobinHoodHashTable - Different data types (int64_t)", "[robin_hood]") {
    RobinHoodHashTable<int64_t, double> table(16);
    
    ROBIN_HOOD_INSERT(table, 1000000000000L, 3.14);
    ROBIN_HOOD_INSERT(table, 2000000000000L, 2.71);
    
    REQUIRE(table.find(1000000000000L) != nullptr);
    REQUIRE(*table.find(1000000000000L) == 3.14);
    REQUIRE(*table.find(2000000000000L) == 2.71);
}

TEST_CASE("RobinHoodHashTable - Edge case keys", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    // Test zero, negative, and extreme values
    ROBIN_HOOD_INSERT(table, 0, 42);
    ROBIN_HOOD_INSERT(table, -1, 100);
    ROBIN_HOOD_INSERT(table, -999, 300);
    
    REQUIRE(table.find(0) != nullptr);
    REQUIRE(*table.find(0) == 42);
    REQUIRE(table.find(-1) != nullptr);
    REQUIRE(*table.find(-1) == 100);
    REQUIRE(table.find(-999) != nullptr);
    REQUIRE(*table.find(-999) == 300);
}

TEST_CASE("RobinHoodHashTable - Empty table operations", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    REQUIRE(table.find(1) == nullptr);
    REQUIRE(table.find(0) == nullptr);
}

TEST_CASE("RobinHoodHashTable - Stress test with many rehashes", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(4);  // Very small initial size
    
    // Insert 1000 elements, forcing multiple rehashes
    for (int i = 0; i < 1000; ++i) {
        ROBIN_HOOD_INSERT(table, i, i * 3);
    }
    
    // Verify all elements
    for (int i = 0; i < 1000; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 3);
    }
}

TEST_CASE("RobinHoodHashTable - Mixed types with vector of indices", "[robin_hood]") {
    RobinHoodHashTable<std::string, std::vector<size_t>> table(64);
    
    // Simulate join scenario with multiple rows having same key
    ROBIN_HOOD_INSERT(table, "key1", (std::vector<size_t>{0}));
    auto* vec = table.find("key1");
    vec->push_back(5);
    vec->push_back(10);
    
    ROBIN_HOOD_INSERT(table, "key2", (std::vector<size_t>{1, 2, 3}));
    
    REQUIRE(table.find("key1")->size() == 3);
    REQUIRE(table.find("key2")->size() == 3);
    REQUIRE((*table.find("key1"))[0] == 0);
    REQUIRE((*table.find("key1"))[1] == 5);
    REQUIRE((*table.find("key1"))[2] == 10);
}

// ==================== ROBIN HOOD-SPECIFIC TESTS ====================

TEST_CASE("RobinHoodHashTable - PSL minimization with collisions", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(32);
    
    // Insert keys that all hash to same position to maximize PSL impact
    // Multiples of table size will hash to position 0
    std::vector<int> colliding_keys;
    for (int i = 0; i < 20; ++i) {
        colliding_keys.push_back(i * 32);
    }
    
    // Insert all colliding keys - Robin Hood should swap to minimize PSL variance
    for (int key : colliding_keys) {
        ROBIN_HOOD_INSERT(table, key, key * 10);
    }
    
    // Despite all keys having same ideal position, Robin Hood's PSL swapping
    // should keep them findable and reasonably distributed
    for (int key : colliding_keys) {
        auto* val = table.find(key);
        REQUIRE(val != nullptr);
        REQUIRE(*val == key * 10);
    }
}

TEST_CASE("RobinHoodHashTable - Rich-helps-poor swapping", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    // Insert keys that hash to same position to trigger swapping
    // Elements with higher PSL should displace those with lower PSL
    std::vector<int> keys = {0, 16, 32, 48};  // These may collide
    
    for (int key : keys) {
        ROBIN_HOOD_INSERT(table, key, key);
    }
    
    // Despite swapping, all should be findable
    for (int key : keys) {
        auto* val = table.find(key);
        REQUIRE(val != nullptr);
        REQUIRE(*val == key);
    }
}

TEST_CASE("RobinHoodHashTable - PSL early termination in find", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(64);
    
    // Insert some elements
    for (int i = 0; i < 30; ++i) {
        ROBIN_HOOD_INSERT(table, i, i * 2);
    }
    
    // Search for non-existent keys should terminate early via PSL check
    REQUIRE(table.find(1000) == nullptr);
    REQUIRE(table.find(2000) == nullptr);
    REQUIRE(table.find(-500) == nullptr);
    
    // Existing keys should still be found
    for (int i = 0; i < 30; ++i) {
        REQUIRE(table.find(i) != nullptr);
    }
}

TEST_CASE("RobinHoodHashTable - Load factor 0.5 threshold", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(100);
    
    // Fill to just below max_load_factor (0.5)
    // 100 * 0.5 = 50, so insert 48 elements
    for (int i = 0; i < 48; ++i) {
        ROBIN_HOOD_INSERT(table, i, i * 5);
    }
    
    // Should work fine below threshold
    for (int i = 0; i < 48; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 5);
    }
    
    // Adding more should trigger rehash
    for (int i = 48; i < 80; ++i) {
        ROBIN_HOOD_INSERT(table, i, i * 5);
    }
    
    // All should still be findable after rehash
    for (int i = 0; i < 80; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 5);
    }
}