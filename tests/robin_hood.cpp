#include <catch2/catch_test_macros.hpp>
#include <robin_hood_hash_table.h>
#include <string>
#include <vector>

// cmake --build build -- -j $(nproc)
// ./build/unit_tests "[robin_hood]"


TEST_CASE("RobinHoodHashTable - Basic insert and find with integers", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    table.insert(1, 100);
    table.insert(2, 200);
    table.insert(3, 300);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);
    REQUIRE(*table.find(2) == 200);
    REQUIRE(*table.find(3) == 300);
}

TEST_CASE("RobinHoodHashTable - Find non-existent key", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    table.insert(1, 100);
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(table.find(2) == nullptr);
    REQUIRE(table.find(999) == nullptr);
}

TEST_CASE("RobinHoodHashTable - Duplicate key insertion (should not override)", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    table.insert(1, 100);
    table.insert(1, 200);  // Should not insert
    
    REQUIRE(table.find(1) != nullptr);
    REQUIRE(*table.find(1) == 100);  // Original value preserved
}

TEST_CASE("RobinHoodHashTable - String keys and values", "[robin_hood]") {
    RobinHoodHashTable<std::string, std::string> table(16);
    
    table.insert("hello", "world");
    table.insert("foo", "bar");
    table.insert("test", "value");
    
    REQUIRE(table.find("hello") != nullptr);
    REQUIRE(*table.find("hello") == "world");
    REQUIRE(*table.find("foo") == "bar");
    REQUIRE(*table.find("test") == "value");
    REQUIRE(table.find("notfound") == nullptr);
}

TEST_CASE("RobinHoodHashTable - Large number of insertions (triggers rehash)", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(8);  // Small initial size
    
    // Insert many elements to trigger rehashing
    for (int i = 0; i < 100; ++i) {
        table.insert(i, i * 10);
    }
    
    // Verify all elements are still accessible
    for (int i = 0; i < 100; ++i) {
        REQUIRE(table.find(i) != nullptr);
        REQUIRE(*table.find(i) == i * 10);
    }
}

TEST_CASE("RobinHoodHashTable - Vector values (simulating join use case)", "[robin_hood]") {
    RobinHoodHashTable<int, std::vector<size_t>> table(32);
    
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

TEST_CASE("RobinHoodHashTable - Collision handling and probing", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    // Insert multiple elements that might collide
    for (int i = 0; i < 50; ++i) {
        table.insert(i, i * 2);
    }
    
    // Verify all can be found
    for (int i = 0; i < 50; ++i) {
        auto* val = table.find(i);
        REQUIRE(val != nullptr);
        REQUIRE(*val == i * 2);
    }
}

TEST_CASE("RobinHoodHashTable - Different data types (int64_t)", "[robin_hood]") {
    RobinHoodHashTable<int64_t, double> table(16);
    
    table.insert(1000000000000L, 3.14);
    table.insert(2000000000000L, 2.71);
    
    REQUIRE(table.find(1000000000000L) != nullptr);
    REQUIRE(*table.find(1000000000000L) == 3.14);
    REQUIRE(*table.find(2000000000000L) == 2.71);
}

TEST_CASE("RobinHoodHashTable - Empty table operations", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    REQUIRE(table.find(1) == nullptr);
    REQUIRE(table.find(0) == nullptr);
}

TEST_CASE("RobinHoodHashTable - Sequential insertions and lookups", "[robin_hood]") {
    RobinHoodHashTable<int, std::string> table(32);
    
    for (int i = 0; i < 20; ++i) {
        table.insert(i, "value_" + std::to_string(i));
    }
    
    for (int i = 0; i < 20; ++i) {
        auto* val = table.find(i);
        REQUIRE(val != nullptr);
        REQUIRE(*val == "value_" + std::to_string(i));
    }
}

TEST_CASE("RobinHoodHashTable - Stress test with many rehashes", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(4);  // Very small initial size
    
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

TEST_CASE("RobinHoodHashTable - Mixed types with vector of indices", "[robin_hood]") {
    RobinHoodHashTable<std::string, std::vector<size_t>> table(64);
    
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

TEST_CASE("RobinHoodHashTable - Negative keys", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    table.insert(-1, 100);
    table.insert(-100, 200);
    table.insert(-999, 300);
    
    REQUIRE(table.find(-1) != nullptr);
    REQUIRE(*table.find(-1) == 100);
    REQUIRE(*table.find(-100) == 200);
    REQUIRE(*table.find(-999) == 300);
}

TEST_CASE("RobinHoodHashTable - Zero key", "[robin_hood]") {
    RobinHoodHashTable<int, int> table(16);
    
    table.insert(0, 42);
    
    REQUIRE(table.find(0) != nullptr);
    REQUIRE(*table.find(0) == 42);
}