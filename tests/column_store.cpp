#include <catch2/catch_test_macros.hpp>
#include <column_store.h>

using namespace Contest;

// cmake --build build -- -j $(nproc) unit_tests
// ./build/unit_tests "[column_store]"

TEST_CASE("column_t basic operations", "[column_store]") {
    column_t col;
    
    SECTION("starts empty") {
        REQUIRE(col.empty());
        REQUIRE(col.size() == 0);
        REQUIRE(col.pages.size() == 0);
    }
    
    SECTION("push_back single value") {
        col.push_back(value_t(42));
        REQUIRE(!col.empty());
        REQUIRE(col.size() == 1);
        REQUIRE(col.pages.size() == 1);
        REQUIRE(col.get(0).as_int() == 42);
    }
    
    SECTION("push_back multiple values") {
        for (int i = 0; i < 100; i++) {
            col.push_back(value_t(i));
        }
        REQUIRE(col.size() == 100);
        REQUIRE(col.pages.size() == 1); 
        
        for (int i = 0; i < 100; i++) {
            REQUIRE(col.get(i).as_int() == i);
        }
    }
    
    SECTION("modify via get()") {
        col.push_back(value_t(10));
        col.push_back(value_t(20));
        col.get(0) = value_t(999);
        REQUIRE(col.get(0).as_int() == 999);
        REQUIRE(col.get(1).as_int() == 20);
    }
}

TEST_CASE("column_t page allocation", "[column_store]") {
    column_t col;
    
    SECTION("fills exactly one page") {
        // PAGE_CAPACITY is 1024
        for (size_t i = 0; i < PAGE_CAPACITY; i++) {
            col.push_back(value_t(static_cast<int32_t>(i)));
        }
        REQUIRE(col.size() == PAGE_CAPACITY);
        REQUIRE(col.pages.size() == 1);
        REQUIRE(col.pages[0]->is_full());
    }
    
    SECTION("allocates second page after first is full") {
        for (size_t i = 0; i < PAGE_CAPACITY + 1; i++) {
            col.push_back(value_t(static_cast<int32_t>(i)));
        }
        REQUIRE(col.size() == PAGE_CAPACITY + 1);
        REQUIRE(col.pages.size() == 2);
        REQUIRE(col.pages[0]->is_full());
        REQUIRE(!col.pages[1]->is_full());
        REQUIRE(col.pages[1]->count == 1);
    }
    
    SECTION("access across pages") {
        // add 2.5 pages worth of data
        size_t total = PAGE_CAPACITY * 2 + PAGE_CAPACITY / 2;
        for (size_t i = 0; i < total; i++) {
            col.push_back(value_t(static_cast<int32_t>(i)));
        }
        REQUIRE(col.size() == total);
        REQUIRE(col.pages.size() == 3);
        
        // check first element of each page
        REQUIRE(col.get(0).as_int() == 0);
        REQUIRE(col.get(PAGE_CAPACITY).as_int() == static_cast<int32_t>(PAGE_CAPACITY));
        REQUIRE(col.get(PAGE_CAPACITY * 2).as_int() == static_cast<int32_t>(PAGE_CAPACITY * 2));
        
        // check last element of first page
        REQUIRE(col.get(PAGE_CAPACITY - 1).as_int() == static_cast<int32_t>(PAGE_CAPACITY - 1));
    }
}

TEST_CASE("ColumnStore multiple columns", "[column_store]") {
    ColumnStore store;
    store.resize(3);  // 3 columns
    
    // add some rows
    for (int row = 0; row < 10; row++) {
        store[0].push_back(value_t(row));        // col 0: row number
        store[1].push_back(value_t(row * 10));   // col 1: row * 10
        store[2].push_back(value_t(row * 100));  // col 2: row * 100
    }
    
    REQUIRE(store.size() == 3);
    REQUIRE(store[0].size() == 10);
    REQUIRE(store[1].size() == 10);
    REQUIRE(store[2].size() == 10);
    
    REQUIRE(store[0].get(5).as_int() == 5);
    REQUIRE(store[1].get(5).as_int() == 50);
    REQUIRE(store[2].get(5).as_int() == 500);
}

TEST_CASE("PageBuffer basics", "[column_store]") {
    PageBuffer buf;
    
    REQUIRE(buf.count == 0);
    REQUIRE(!buf.is_full());
    
    buf.push_back(value_t(123));
    REQUIRE(buf.count == 1);
    REQUIRE(buf.data[0].as_int() == 123);
}
