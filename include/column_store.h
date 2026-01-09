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
    // - owns the object it points to (only one unique_ptr can own an object)
    // - automatically deletes the object when the unique_ptr is destroyed
    // - cannot be copied (enforces single ownership), but can be moved
    // so we don't need to write a destructor or move constructor/assignment because the compiler generates correct ones automatically
    std::vector<std::unique_ptr<PageBuffer>> pages;

    // Addition for zero-copy indexing:
    // zero_copy being true means that the direct_data_ptr points to the start of INT32 data in the page.
    bool zero_copy;
    const int32_t* direct_data_ptr;

    // keep track of total elements
    size_t total_rows;
    
    column_t() : zero_copy(false), direct_data_ptr(nullptr), total_rows(0) {}
    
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
    
    // Additions for zero-copy indexing:
    // Changed return type to value_t since a temporary value_t is created from direct_data_ptr and will be destroyed after return.
    // Worth it since now: 0 copies during build phase and just 1 copy per get() for access.
    // Check zero_copy flag first.

    // Get element at index i (mutable access)
    value_t get(size_t i) {
        if (zero_copy) {
            return value_t(direct_data_ptr[i]);
        }
        else {
            size_t page_num = i / PAGE_CAPACITY;    // which page
            size_t slot = i % PAGE_CAPACITY;        // position in that page
            return pages[page_num]->data[slot];
        }
    }
    
    // Get element at index i (read-only access from const column_t)
    const value_t get(size_t i) const {
        if (zero_copy) {
            return value_t(direct_data_ptr[i]);
        }
        else {
            size_t page_num = i / PAGE_CAPACITY;    // which page
            size_t slot = i % PAGE_CAPACITY;        // position in that page
            return pages[page_num]->data[slot];
        }
    }

    // Function to determine wheter zero-copy indexing can be used for this column. Used in execute.cpp -> execute_scan().
    bool use_zero_copy(const Column& column, DataType type) {
        // 1. type == DataType::INT32
        if (type != DataType::INT32) return false;
        
        // 2. Single page only (multi-page not supported for zero-copy)
        if (column.pages.size() != 1) return false;
        
        // 3. All rows in page are non-NULL (bitmap all 1s)
        auto* page_bytes = reinterpret_cast<const uint8_t*>(column.pages[0]->data);
        auto num_rows = *reinterpret_cast<const uint16_t*>(page_bytes);
        auto* bitmap = page_bytes + PAGE_SIZE - ((num_rows + 7) / 8);

        for (size_t i = 0; i < num_rows; ++i) {
            if (bitmap[i/8] & (1u << (i % 8))) return false;
        }
        
        return true;
    }
};

// we use column-store vector<column_t> instead of row-store vector<vector<value_t>>
using ColumnStore = std::vector<column_t>;

} // namespace Contest
