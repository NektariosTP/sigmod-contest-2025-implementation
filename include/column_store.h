#pragma once

#include <plan.h>      
#include <structs.h> 
#include <memory>
#include <vector>

namespace Contest {

// ============================================================================
// PageBuffer: Fixed size page holding value_t elements
// ============================================================================
// Instead of one huge vector that keeps reallocating, we use fixed-size pages,
// each page holds 1024 values (8KB), which matches the system page size,
// this way we never need to copy data when growing.

constexpr size_t PAGE_CAPACITY = PAGE_SIZE / sizeof(value_t);  // 1024 elements

struct PageBuffer {
    value_t data[PAGE_CAPACITY];  // the actual storage
    size_t count;                 // how many slots are used
    
    PageBuffer() : count(0) {}
    
    bool is_full() const { return count >= PAGE_CAPACITY; }
    
    // Add value and return its index within this page
    size_t push_back(value_t val) {
        data[count] = val;
        return count++;
    }
};

// ============================================================================
// column_t: column storage
// ============================================================================
struct column_t {
    // use unique_ptr instead of raw pointers for easier memory management
    // unique_ptr:
    // - owns the object it points to (only one unique_ptr can own an object), ensuring exclusive ownership. no two unique_ptr instances can manage the same object. 
    // - automatically deletes the object when the unique_ptr is destroyed
    // - cannot be copied (enforces single ownership), but can be moved
    // so we don't need to write a destructor or move constructor/assignment because the compiler generates correct ones automatically
    std::vector<std::unique_ptr<PageBuffer>> pages;
    
    // keep track of total elements
    size_t total_rows;
    
    column_t() : total_rows(0) {}
    
    size_t size() const { return total_rows; }
    bool empty() const { return total_rows == 0; }
    
    // Add value to column, allocating new page if needed
    void push_back(value_t val) {
        if (pages.empty() || pages.back()->is_full()) {
            // make_unique creates a new PageBuffer and wraps it in a unique_ptr (equivalent to new for normal pointers)
            pages.push_back(std::make_unique<PageBuffer>());
        }
        pages.back()->push_back(val);
        total_rows++;
    }
    
    // Get element at index i (mutable access)
    value_t& get(size_t i) {
        size_t page_num = i / PAGE_CAPACITY;    // which page
        size_t slot = i % PAGE_CAPACITY;        // position in that page
        return pages[page_num]->data[slot];
    }
    
    // Get element at index i (read-only access from const column_t)
    const value_t& get(size_t i) const {
        size_t page_num = i / PAGE_CAPACITY;    // which page
        size_t slot = i % PAGE_CAPACITY;        // position in that page
        return pages[page_num]->data[slot];
    }
};

// we use column-store vector<column_t> instead of row-store vector<vector<value_t>>
// Row-store:
// rows[0] = [1, "Alice", 100]
// rows[1] = [2, "Bob",   200]
// rows[2] = [1, "Carol", 150]
// vs
// Column-store (Far more efficient since only columns[0] is needed for join):
// columns[0] = [1, 2, 1]
// columns[1] = ["Alice","Bob","Carol"]
// columns[2] = [100, 200, 150]

using ColumnStore = std::vector<column_t>;

} // namespace Contest
