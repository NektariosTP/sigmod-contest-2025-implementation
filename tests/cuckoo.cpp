#include <catch2/catch_test_macros.hpp>
#include <cuckoo_hash_table.h>
#include <string>
#include <vector>

// cmake --build build -- -j $(nproc) unit_tests
// ./build/unit_tests "[cuckoo]"


TEST_CASE("CuckooHashTable - Basic insert and find with integers", "[cuckoo]") {
    CuckooHashTable<int, int> table(16);
    
    table.insert(1, 100);
    table.insert(2, 200);
    table.insert(3, 300);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);
    REQUIRE(*table.find(2) == 200);
    REQUIRE(*table.find(3) == 300);
}

TEST_CASE("CuckooHashTable - Find non-existent key", "[cuckoo]") {
    CuckooHashTable<int, int> table(16);
    
    table.insert(1, 100);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(table.find(2) == nullptr);
    REQUIRE(table.find(999) == nullptr);
}

TEST_CASE("CuckooHashTable - Duplicate key insertion (should be ignored)", "[cuckoo]") {
    CuckooHashTable<int, int> table(16);
    
    table.insert(1, 100);
    table.insert(1, 200);  // Duplicate key - insert is ignored
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);  // Original value preserved
}

TEST_CASE("CuckooHashTable - String keys and values", "[cuckoo]") {
    CuckooHashTable<std::string, std::string> table(16);
    
    table.insert("hello", "world");
    table.insert("foo", "bar");
    table.insert("test", "value");
    
    REQUIRE(table.find("hello") != nullptr);
    REQUIRE(*table.find("hello") == "world");
    REQUIRE(*table.find("foo") == "bar");
    REQUIRE(*table.find("test") == "value");
    REQUIRE(table.find("notfound") == nullptr);
}

TEST_CASE("CuckooHashTable - Vector values (simulating join use case)", "[cuckoo]") {
    CuckooHashTable<int, std::vector<size_t>> table(32);
    
    // Insert with empty vectors
    table.insert(1, std::vector<size_t>{});
    table.insert(2, std::vector<size_t>{});
    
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

TEST_CASE("CuckooHashTable - Different data types (int64_t)", "[cuckoo]") {
    CuckooHashTable<int64_t, double> table(16);
    
    table.insert(1000000000000L, 3.14);
    table.insert(2000000000000L, 2.71);
    
    REQUIRE(table.find(1000000000000L) != nullptr);
    REQUIRE(*table.find(1000000000000L) == 3.14);
    REQUIRE(*table.find(2000000000000L) == 2.71);
}

TEST_CASE("CuckooHashTable - Edge case keys", "[cuckoo]") {
    CuckooHashTable<int, int> table(16);
    
    // Test zero, negative, and extreme values
    table.insert(0, 42);
    table.insert(-1, 100);
    table.insert(-999, 300);
    
    REQUIRE(table.find(0) != nullptr);
    REQUIRE(*table.find(0) == 42);
    REQUIRE(table.find(-1) != nullptr);
    REQUIRE(*table.find(-1) == 100);
    REQUIRE(table.find(-999) != nullptr);
    REQUIRE(*table.find(-999) == 300);
}

TEST_CASE("CuckooHashTable - Empty table operations", "[cuckoo]") {
    CuckooHashTable<int, int> table(16);
    
    REQUIRE(table.find(1) == nullptr);
    REQUIRE(table.find(0) == nullptr);
}

TEST_CASE("CuckooHashTable - Stress test with many rehashes", "[cuckoo]") {
    CuckooHashTable<int, int> table(4);  // Very small initial size
    
    // Insert 1000 elements, forcing multiple rehashes
    for (int i = 0; i < 1000; ++i) {
        table.insert(i, i * 3);
    }
    
    // Verify all elements
    for (int i = 0; i < 1000; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 3);
    }
}

TEST_CASE("CuckooHashTable - Mixed types with vector of indices", "[cuckoo]") {
    CuckooHashTable<std::string, std::vector<size_t>> table(64);
    
    // Simulate join scenario with multiple rows having same key
    table.insert("key1", std::vector<size_t>{0});
    auto* vec = table.find("key1");
    vec->push_back(5);
    vec->push_back(10);
    
    table.insert("key2", std::vector<size_t>{1, 2, 3});
    
    REQUIRE(table.find("key1")->size() == 3);
    REQUIRE(table.find("key2")->size() == 3);
    REQUIRE((*table.find("key1"))[0] == 0);
    REQUIRE((*table.find("key1"))[1] == 5);
    REQUIRE((*table.find("key1"))[2] == 10);
}

// ==================== CUCKOO-SPECIFIC TESTS ====================

TEST_CASE("CuckooHashTable - Kick-chain behavior", "[cuckoo]") {
    CuckooHashTable<int, int> table(8);
    
    // Insert elements that are likely to cause eviction chains
    // Using small table size increases collision probability
    std::vector<int> keys = {0, 8, 16, 24, 32, 40, 48, 56, 64, 72};
    
    for (size_t i = 0; i < keys.size(); ++i) {
        table.insert(keys[i], keys[i] * 10);
    }
    
    // All should still be accessible after evictions and kicks
    for (size_t i = 0; i < keys.size(); ++i) {
        auto* val = table.find(keys[i]);
        REQUIRE(val != nullptr);
        REQUIRE(*val == keys[i] * 10);
    }
}

TEST_CASE("CuckooHashTable - Force rehash with excessive kicks", "[cuckoo]") {
    CuckooHashTable<int, int> table(4);  // Very small to force kicks
    
    // Insert enough elements to potentially exceed MAX_KICKS and trigger rehash
    for (int i = 0; i < 100; ++i) {
        table.insert(i, i * 2);
    }
    
    // After rehashing, all elements should be findable
    for (int i = 0; i < 100; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 2);
    }
}

TEST_CASE("CuckooHashTable - Pathological collision pattern", "[cuckoo]") {
    CuckooHashTable<int, int> table(8);
    
    // Create keys that are likely to collide by being multiples of table size
    // This creates worst-case scenario for cuckoo hashing
    std::vector<int> colliding_keys;
    for (int i = 0; i < 20; ++i) {
        colliding_keys.push_back(i * 8);  // Multiples of initial table size
    }
    
    // Insert all colliding keys - should trigger eviction chains and rehashing
    for (int key : colliding_keys) {
        table.insert(key, key * 5);
    }
    
    // Despite heavy collisions, cuckoo should handle them via evictions and rehashing
    for (int key : colliding_keys) {
        auto* val = table.find(key);
        REQUIRE(val != nullptr);
        REQUIRE(*val == key * 5);
    }
}
