#include <hardware.h>
#include <plan.h>
#include <table.h>
#include <column_store.h>
#include <robin_hood_hash_table.h>
#include <hopscotch_hash_table.h>
#include <cuckoo_hash_table.h>
#include <unchained_hashtable.h>

// Uncomment the desired hash table implementation
// #define USE_STD_UNORDERED_MAP  
// #define USE_ROBIN_HOOD
// #define USE_HOPSCOTCH
// #define USE_CUCKOO
#define USE_UNCHAINED

// Project Part 3: Parallel Build Configuration
#if defined(USE_UNCHAINED)

// Enable parallel build for unchained hashtable
#define USE_PARALLEL_BUILD

// Project 3:
// Configuration constants
// Note: Use PARALLEL_BUILD_NUM_THREADS=1 for single-threaded partitioning
const size_t PARALLEL_BUILD_NUM_THREADS = 4;  // Number of threads for parallel build
// Note: PARALLEL_BUILD_NUM_PARTITIONS must ALWAYS be a power of 2 !!
const size_t PARALLEL_BUILD_NUM_PARTITIONS = 8;  // Number of partitions (2*threads)
const size_t PARALLEL_BUILD_THRESHOLD = 10000;  // Minimum tuples to use parallel build

#endif

// ============================================================================
// Hash Table Selection
// ============================================================================
#if defined(USE_UNCHAINED)

// Unchained Hashtable has unique interface.
// No template alias used here.

#elif defined(USE_ROBIN_HOOD)

template<typename K, typename V>
using HashTable = RobinHoodHashTable<K, V>;

#elif defined(USE_HOPSCOTCH)

template<typename K, typename V>
using HashTable = HopscotchHashTable<K, V>;

#elif defined(USE_CUCKOO)

template<typename K, typename V>
using HashTable = CuckooHashTable<K, V>;

#else

template<typename K, typename V>
using HashTable = std::unordered_map<K, V>;

#endif

// ============================================================================
// Insert/Find Macros
// ============================================================================
#if defined(USE_UNCHAINED)

// Unchained Hashtable has unique interface.
// Handled separately in the JoinAlgorithm::run() method

#elif defined(USE_ROBIN_HOOD) || defined(USE_HOPSCOTCH) || defined(USE_CUCKOO)

// Custom hash tables use pointer-based interface
#define HASH_INSERT(ht, key, value) do { \
    if (auto* vec = (ht).find(key); vec == nullptr) { \
        (ht).insert(key, std::vector<size_t>{value}); \
    } else { \
        vec->push_back(value); \
    } \
} while(0)

#define HASH_FIND(ht, key) (ht).find(key)

#else

// Standard Library Hash Table
#define HASH_INSERT(ht, key, value) do { \
    if (auto itr = (ht).find(key); itr == (ht).end()) { \
        (ht).emplace(key, std::vector<size_t>{value}); \
    } else { \
        itr->second.push_back(value); \
    } \
} while(0)

#define HASH_FIND(ht, key) \
    ([&]() -> std::vector<size_t>* { \
        auto itr = (ht).find(key); \
        return (itr != (ht).end()) ? &(itr->second) : nullptr; \
    })()

#endif

namespace Contest {

ColumnStore execute_impl(const Plan& plan, size_t node_idx);

// ============================================================================
// Hash Join Implementation
// Combines two tables (ExecuteResult) based on matching values in a specified column.
// Builds a hash table (ExecuteResult) from one table and finds matches (probes) from the other table.
// No longer uses visit()
// ============================================================================

// ============================================================================
// AI Example:
// 
// Input:
//
// Left table (employees):
// Row 0: [dept_id=1, name="Alice"]
// Row 1: [dept_id=2, name="Bob"]
// Row 2: [dept_id=1, name="Carol"]
// Right table (departments):
// Row 0: [dept_id=1, dept_name="Sales"]
// Row 1: [dept_id=3, dept_name="IT"]
//
// Join: left.dept_id = right.dept_id
// Output columns: [0, 1, 3] (dept_id, name, dept_name)
//
// Hash table after building left:
// 1 -> [0, 2]
// 2 -> [1]
//
// Probe row 0 (dept_id=1):
//   - Find in hash table: [0, 2]
//   - Match with left row 0: [1, "Alice", "Sales"] -> results
//   - Match with left row 2: [1, "Carol", "Sales"] -> results
//
// Probe row 1 (dept_id=3):
//   - Find in hash table: nullptr (no match)
//   - Skip
//
// results = [
//   [value_t(1), value_t("Alice"), value_t("Sales")],
//   [value_t(1), value_t("Carol"), value_t("Sales")]
// ]
// ============================================================================
struct JoinAlgorithm {
    bool                                             build_left;
    ColumnStore&                                     left;
    ColumnStore&                                     right;
    ColumnStore&                                     results;
    size_t                                           left_col, right_col;
    const std::vector<std::tuple<size_t, DataType>>& output_attrs;
    size_t                                           num_left_cols;

    void run() {
        // Get row counts from column store (use first column's size)
        size_t left_rows = left.empty() ? 0 : left[0].size();
        size_t right_rows = right.empty() ? 0 : right[0].size();
        
        // Rule: Joins are asymmetric
        // exploit this asymmetry by building a hash table on the smaller side
        // and probing it using the larger side.
        bool should_build_left = (left_rows <= right_rows);

#if defined(USE_UNCHAINED)
        // UNCHAINED HASHTABLE
        UnchainedHashtable unchained_hashtable;
        
        // Build Phase
        if (should_build_left) {
            // Collect tuples from left table
            std::vector<std::pair<int32_t, size_t>> build_tuples;
            build_tuples.reserve(left_rows);
            
            // Taken directly from other hash table implementations.
            for (size_t idx = 0; idx < left_rows; ++idx) {
                if (left[left_col].get(idx).is_null()) continue;
                int32_t key = left[left_col].get(idx).as_int();

                // Instead of HASH_INSERT, directly build vector of (key, row_index) pairs.
                build_tuples.emplace_back(key, idx);
            }
            
            // Build the hashtable
// Project 3: Use parallel build if enabled
#if defined(USE_PARALLEL_BUILD)
            // Use parallel build for large datasets when able to
            if (build_tuples.size() >= PARALLEL_BUILD_THRESHOLD) {
                unchained_hashtable.build_parallel(build_tuples, PARALLEL_BUILD_NUM_THREADS, PARALLEL_BUILD_NUM_PARTITIONS);
            } else {
                unchained_hashtable.build(build_tuples);
            }
#else
            unchained_hashtable.build(build_tuples);
#endif
            
            // Probe Phase
            // Taken directly from other hash table implementations.
            // Project 3: Use zero-copy mode using pointer direct_data_ptr if available.
            bool use_zero_copy_right = false;
            int32_t key_right;
            if (right[right_col].zero_copy) {
                use_zero_copy_right = true;
            }
            for (size_t idx = 0; idx < right_rows; ++idx) {
                if (use_zero_copy_right) {
                    key_right = right[right_col].direct_data_ptr[idx];
                } else {
                    if (right[right_col].get(idx).is_null()) continue;
                    key_right = right[right_col].get(idx).as_int();
                }

                // Instead of HASH_FIND, compute hash and use unchained_hashtable.lookup().
                uint64_t hash = hash32(key_right);
                
                // Lookup matching rows
                auto matches = unchained_hashtable.lookup(key_right, hash);
                
                for (auto left_idx : matches) {
                    // Build output record
                    for (size_t out_col = 0; out_col < output_attrs.size(); ++out_col) {
                        auto [col_idx, _] = output_attrs[out_col];
                        if (col_idx < num_left_cols) {
                            results[out_col].push_back(left[col_idx].get(left_idx));
                        } else {
                            results[out_col].push_back(right[col_idx - num_left_cols].get(idx));
                        }
                    }
                }
            }
        } else {
            // Build Phase.
            std::vector<std::pair<int32_t, size_t>> build_tuples;
            build_tuples.reserve(right_rows);
            
            // Taken directly from other hash table implementations.
            for (size_t idx = 0; idx < right_rows; ++idx) {
                if (right[right_col].get(idx).is_null()) continue;
                int32_t key = right[right_col].get(idx).as_int();

                // Instead of HASH_INSERT, directly build vector of (key, row_index) pairs.
                build_tuples.emplace_back(key, idx);
            }
            
            // Build the hashtable
// Project 3: Use parallel build if enabled
#if defined(USE_PARALLEL_BUILD)
            // Use parallel build for large datasets when able to
            if (build_tuples.size() >= PARALLEL_BUILD_THRESHOLD) {
                unchained_hashtable.build_parallel(build_tuples, PARALLEL_BUILD_NUM_THREADS, PARALLEL_BUILD_NUM_PARTITIONS);
            } else {
                unchained_hashtable.build(build_tuples);
            }
#else
            unchained_hashtable.build(build_tuples);
#endif
            
            // Probe Phase.
            // Taken directly from other hash table implementations.
            // Project 3: Use zero-copy mode using pointer direct_data_ptr if available.
            bool use_zero_copy_left = false;
            int32_t key_left;
            if (left[left_col].zero_copy) {
                use_zero_copy_left = true;
            }
            for (size_t idx = 0; idx < left_rows; ++idx) {
                if (use_zero_copy_left) {
                    key_left = left[left_col].direct_data_ptr[idx];
                } else {
                    if (left[left_col].get(idx).is_null()) continue;
                    key_left = left[left_col].get(idx).as_int();
                }

                // Instead of HASH_FIND, compute hash and use unchained_hashtable.lookup().
                uint64_t hash = hash32(key_left);
                
                // Lookup matching rows
                auto matches = unchained_hashtable.lookup(key_left, hash);
                
                for (auto right_idx : matches) {
                    // Build output record
                    for (size_t out_col = 0; out_col < output_attrs.size(); ++out_col) {
                        auto [col_idx, _] = output_attrs[out_col];
                        if (col_idx < num_left_cols) {
                            results[out_col].push_back(left[col_idx].get(idx));
                        } else {
                            results[out_col].push_back(right[col_idx - num_left_cols].get(right_idx));
                        }
                    }
                }
            }
        }
#else
        // OTHER HASH TABLES
        // int32_t represents the join key value (id) and vector<size_t> represents row indices with that key.
        HashTable<int32_t, std::vector<size_t>> hash_table;

        // Build Phase.
        if (build_left) {
            // Iterate through all rows in the left table.
            for (size_t idx = 0; idx < left_rows; ++idx) {
                // Skip NULL keys (NULLs don't match anything, including other NULLs)
                if (left[left_col].get(idx).is_null()) continue;
                // Assume join keys are always INT32. - Taken from PDF.
                int32_t key = left[left_col].get(idx).as_int();
                // Insert using macro (key -> row index).
                HASH_INSERT(hash_table, key, idx);
            }
            // Probe Phase.
            // Iterate through all rows in the right table.
            for (size_t idx = 0; idx < right_rows; ++idx) {
                // Skip NULL keys (NULLs don't match anything, including other NULLs)
                if (right[right_col].get(idx).is_null()) continue;
                // Get probe key from the right table.
                int32_t key = right[right_col].get(idx).as_int();

                // Look up matching rows in the hash table using macro.
                if (auto* vec = HASH_FIND(hash_table, key)) {
                    // For each matching left row index.
                    for (auto left_idx : *vec) {
                        // Build output record by appending to each column (column-store pattern)
                        for (size_t out_col = 0; out_col < output_attrs.size(); ++out_col) {
                            auto [col_idx, _] = output_attrs[out_col];
                            // [ 0, num_left_cols ) -> left table
                            if (col_idx < num_left_cols) {
                                // Column from left table
                                results[out_col].push_back(left[col_idx].get(left_idx));
                            }
                            // [ num_left_cols, ... ) -> right table
                            else {
                                // Column from right table
                                // Subtract num_left_cols to erase the offset caused by the left table columns.
                                results[out_col].push_back(right[col_idx - num_left_cols].get(idx));
                            }
                        }
                    }
                }
            }
        } else {
        // No comments needed, same as above but swapped sides.
            // Build Phase.
            for (size_t i = 0; i < right_rows; ++i) {
                // Skip NULL keys
                if (right[right_col].get(i).is_null()) continue;
                int32_t key = right[right_col].get(i).as_int();
                HASH_INSERT(hash_table, key, i);
            }
            // Probe Phase.
            for (size_t i = 0; i < left_rows; ++i) {
                // Skip NULL keys
                if (left[left_col].get(i).is_null()) continue;
                int32_t key = left[left_col].get(i).as_int();

                if (auto* vec = HASH_FIND(hash_table, key)) {
                    for (auto right_idx : *vec) {
                        // Build output record by appending to each column (column-store pattern)
                        for (size_t out_col = 0; out_col < output_attrs.size(); ++out_col) {
                            auto [col_idx, _] = output_attrs[out_col];
                            if (col_idx < num_left_cols) {
                                results[out_col].push_back(left[col_idx].get(i));
                            } else {
                                results[out_col].push_back(right[col_idx - num_left_cols].get(right_idx));
                            }
                        }
                    }
                }
            }
        }
#endif
    }
};

// ============================================================================
// Execute Hash Join
// Sets up and runs the hash join algorithm.
// Deletions were necessary to switch to value_t (unified representation), mostly having to do with data type info.
// ============================================================================
ColumnStore execute_hash_join(const Plan& plan, const JoinNode& join, const std::vector<std::tuple<size_t, DataType>>& output_attrs) {
    // Extract left and right indices.
    auto left_idx   = join.left;
    auto right_idx  = join.right;

    // Execute left and right nodes recursively.
    // Each child node could be a ScanNode or another JoinNode.
    auto left  = execute_impl(plan, left_idx);
    auto right = execute_impl(plan, right_idx);

    // Prepare results container with pre-allocated columns.
    ColumnStore results(output_attrs.size());

    // Initialize the JoinAlgorithm struct and run the join.
    JoinAlgorithm join_algorithm{
        .build_left = join.build_left,
        .left         = left,
        .right        = right,
        .results      = results,
        // left_col and right_col symbolize which columns contain the join keys !!! (SOS)
        .left_col     = join.left_attr,
        .right_col    = join.right_attr,
        .output_attrs = output_attrs,
        .num_left_cols = left.size()};
    join_algorithm.run();

    return results;
}

// From build_table.cpp:
// HELPER FUNCTION: Check if a bit is set in a bitmap
// Each bit represents one row: 1 = non-NULL, 0 = NULL
inline bool get_bitmap(const uint8_t* bitmap, size_t idx) {
    auto byte_idx = idx / 8;      // Which byte contains this bit
    auto bit = idx % 8;           // Which bit within that byte
    return bitmap[byte_idx] & (1u << bit);
}

inline void set_bitmap(uint8_t* bitmap, size_t idx) {
    auto byte_idx = idx / 8;      // Which byte contains this bit
    auto bit = idx % 8;           // Which bit within that byte
    bitmap[byte_idx] |= (1u << bit);
}

// ============================================================================
// Execute Scan Implementation
// Reads data from a ColumnarTable based on the ScanNode and outputs a ColumnStore.
// No longer uses copy_scan() from build_table.cpp, BUT CODE AND BIT LAYOUTS WERE STOLEN FROM IT !!!
// ============================================================================
ColumnStore execute_scan(const Plan& plan, const ScanNode& scan, const std::vector<std::tuple<size_t, DataType>>& output_attrs) {
    auto table_id = scan.base_table_id;
    auto& input = plan.inputs[table_id];
    
    // Pre-allocate the result with one column_t per output attribute.
    ColumnStore results(output_attrs.size());
    
    // Process each requested output column.
    for (size_t output_col_idx = 0; output_col_idx < output_attrs.size(); ++output_col_idx) {
        // col_idx: column ID's in the input table. (Which column to read from)
        // type: DataType::INT32 or DataType::VARCHAR.
        const auto& [col_idx, type] = output_attrs[output_col_idx];
        
        // Get the actual column specified by col_idx.
        const auto& column = input.columns[col_idx];
        
        // Project 3: Zero-Copy Path:
        // Before copying any data, we check whether we can use zero-copy indexing.
        if (results[output_col_idx].use_zero_copy(column, type)) {
            // Zero-copy path: set up direct pointer to page data
            auto* page_data = reinterpret_cast<const uint8_t*>(column.pages[0]->data);
            auto num_rows = *reinterpret_cast<const uint16_t*>(page_data);
            auto* data_begin = reinterpret_cast<const int32_t*>(page_data + 4);
            
            // Configure column for zero-copy mode
            results[output_col_idx].zero_copy = true;
            results[output_col_idx].direct_data_ptr = data_begin;
            results[output_col_idx].total_rows = num_rows;
            
            // Skip this page and move on to the next output column.
            continue;
        }
        
        // Copy path:
        // Columnar storage splits data into 8KB pages.
        for (size_t page_idx = 0; page_idx < column.pages.size(); ++page_idx) {
            // Pointer to the START of the page data.
            auto* page_data = column.pages[page_idx]->data;
            
            // Handle INT32 columns
            if (type == DataType::INT32) {
                // Taken directly from build_table.cpp !!!
                // INT32 Page Format:
                // Bytes 0-1:  num_rows (uint16_t) - how many rows (records) in this page
                // Bytes 2-3:  padding
                // Bytes 4+:   actual int32_t values (only non-NULL ones)
                // Last bytes: bitmap indicating which rows are NULL
                
                // reinterpret_cast: converts the pointer to any other type of pointer.

                // Read how many rows are in this page.
                // page_data = uint8_t* | cast -> uint16_t* | * -> dereference to read | auto -> uint16_t
                auto num_rows = *reinterpret_cast<uint16_t*>(page_data);
                
                // Get pointer to the int32 data (starts at byte 4)
                // page_data + 4 -> pointer points to byte 4 | cast -> int32_t* | auto* -> int32_t*
                auto* data_begin = reinterpret_cast<int32_t*>(page_data + 4);
                
                // Get pointer to the NULL bitmap (at end of page)
                // (num_rows + 7) / 8 bytes needed to store num_rows bits. +7 for rounding up.
                // page_data + PAGE_SIZE (8192) - bitmap_size
                auto* bitmap = reinterpret_cast<uint8_t*>(page_data + PAGE_SIZE - (num_rows + 7) / 8);
                
                // Iterate through rows in this page
                uint16_t data_idx = 0;
                for (uint16_t i = 0; i < num_rows; ++i) {
                    // Check if this row is NOT NULL using bitmap
                    if (get_bitmap(bitmap, i)) {
                        // Non-NULL: Read the value, create value_t and append to column.
                        results[output_col_idx].push_back(value_t(data_begin[data_idx++]));
                    } else {
                        // NULL: Need to handle NULL int32 values
                        StringIndex null_row(0, 0, 0, 0, true);
                        results[output_col_idx].push_back(value_t(null_row));
                    }
                }
            }
            // Handle VARCHAR columns
            else if (type == DataType::VARCHAR) {
                // Read num_rows from page header (first 2 bytes).
                auto num_rows = *reinterpret_cast<uint16_t*>(page_data);
                
                if (num_rows == 0xffff) {
                    // Taken directly from build_table.cpp !!!
                    // Type 2: Long string start (0xffff)
                    // Bytes 0-1:   0xffff marker
                    // Bytes 2-3:   num_chars in THIS page
                    // Bytes 4+:    string data
                    // May be followed by continuation pages (0xfffe)

                    // Create StringIndex pointing to the start of the page.
                    StringIndex row_id(table_id, col_idx, page_idx, 0, false);
                    results[output_col_idx].push_back(value_t(row_id));
                }
                else if (num_rows == 0xfffe) {
                    // Taken directly from build_table.cpp !!!
                    // Type 3: Long string continuation (0xfffe)
                    // Bytes 0-1:   0xfffe marker
                    // Bytes 2-3:   num_chars in this page
                    // Bytes 4+:    more string data

                    // Skip since it's already referenced by the 0xffff page.
                    continue;
                }
                else {
                    // Taken directly from build_table.cpp !!!
                    // Type 1: Regular page (num_rows < 0xfffe)
                    // Bytes 0-1:   num_rows (uint16_t)
                    // Bytes 2-3:   num_non_null (uint16_t)
                    // Bytes 4+:    offsets array [uint16_t * num_non_null]
                    //              Each offset points to end of string in data region
                    // After offsets: actual string data
                    // Last bytes:  bitmap for NULL values
                    
                    // Read num_non_null
                    auto num_non_null = *reinterpret_cast<uint16_t*>(page_data + 2);
                    
                    auto* offsets = reinterpret_cast<uint16_t*>(page_data + 4);
                    auto* data_begin = reinterpret_cast<char*>(page_data + 4 + num_non_null * 2);
                    auto* bitmap = reinterpret_cast<uint8_t*>(page_data + PAGE_SIZE - (num_rows + 7) / 8);
                    
                    // Iterate through rows in this page
                    uint16_t data_idx = 0;
                    for (uint16_t i = 0; i < num_rows; ++i) {
                        // Check bitmap
                        if (get_bitmap(bitmap, i)) {
                            // Non-NULL string: Create StringIndex
                            StringIndex row_id(table_id, col_idx, page_idx, i, false);
                            results[output_col_idx].push_back(value_t(row_id));
                            data_idx++;
                        } else {
                            // NULL string: Mark as NULL in StringIndex
                            StringIndex row_id(table_id, col_idx, page_idx, i, true);
                            results[output_col_idx].push_back(value_t(row_id));
                        }
                    }
                }
            }
        }
    }
    
    // Return the filled column store.
    return results;
}

// ============================================================================
// Helper: Fetch actual string from StringIndex
// ============================================================================
std::string fetch_string(const Plan& plan, const StringIndex& str_id) {
    // Use getters from StringIndex to extract components.
    // Reference the correct table and column
    const auto& table = plan.inputs[str_id.get_table_id()];
    const auto& column = table.columns[str_id.get_column_id()];
    // Pointer to the correct page since pointer arithmetic is needed.
    auto* page_data = column.pages[str_id.get_page_id()]->data;
    // basic int value.
    auto num_rows = *reinterpret_cast<uint16_t*>(page_data);
    
    // Handle long strings (0xffff + 0xfffe)
    if (num_rows == 0xffff) {
        std::string result;
        size_t current_page_idx = str_id.get_page_id();
        
        // Read first page (0xffff)
        auto* first_page = column.pages[current_page_idx]->data;
        auto num_chars = *reinterpret_cast<uint16_t*>(first_page + 2);
        auto* data_begin = reinterpret_cast<char*>(first_page + 4);
        // Append the data from the first page.
        result.append(data_begin, num_chars);
        current_page_idx++;
        
        // Read continuation pages (0xfffe)
        while (current_page_idx < column.pages.size()) {
            auto* cont_page = column.pages[current_page_idx]->data;
            auto num_rows = *reinterpret_cast<uint16_t*>(cont_page);
            // Break if not a continuation page
            if (num_rows != 0xfffe) break;
            
            num_chars = *reinterpret_cast<uint16_t*>(cont_page + 2);
            data_begin = reinterpret_cast<char*>(cont_page + 4);
            // Append the data from the continuation page.
            result.append(data_begin, num_chars);
            current_page_idx++;
        }
        
        // Return the concatenated string from all pages.
        return result;
    }
    
    // Handle regular strings
    // Get position within the page.
    uint16_t position = str_id.get_offset();
    
    // Read page layout.
    auto num_non_null = *reinterpret_cast<uint16_t*>(page_data + 2);
    auto* offsets = reinterpret_cast<uint16_t*>(page_data + 4);
    auto* data_begin = reinterpret_cast<char*>(page_data + 4 + num_non_null * 2);
    auto* bitmap = reinterpret_cast<uint8_t*>(page_data + PAGE_SIZE - (num_rows + 7) / 8);
    // Count non-null values before this position to find correct offset.
    uint16_t data_idx = 0;
    for (uint16_t i = 0; i < position; ++i) {
        if (get_bitmap(bitmap, i)) {
            data_idx++;
        }
    }
    
    // Edge case: Checks that data_idx is valid and wont lead to out-of-bounds access of offsets[].
    if (data_idx >= num_non_null) {
        // Return empty string
        return std::string();
    }
    
    // Extract string
    // 0 if first string, else offset of previous string.
    uint16_t start = (data_idx == 0) ? 0 : offsets[data_idx - 1];
    uint16_t end = offsets[data_idx];
    return std::string(data_begin + start, data_begin + end);
}

// ============================================================================
// Materialize ColumnStore to ColumnarTable
// ============================================================================
ColumnarTable materialized_to_columnar(const ColumnStore& results, const Plan& plan, const std::vector<DataType>& types) {
    // Initialize output ColumnarTable.
    ColumnarTable output;
    output.num_rows = results.empty() ? 0 : results[0].size();
    
    // For each column in the output
    for (size_t col_idx = 0; col_idx < types.size(); ++col_idx) {
        // Create empty Column with the given data type.
        Column column(types[col_idx]);
        
        // Handle INT32 columns.
        if (types[col_idx] == DataType::INT32) {
            // Write INT32 column pages
            
            // Global row index across pages.
            size_t row_idx = 0;
            size_t total_rows = results.empty() ? 0 : results[0].size();
            
            // Loop until all rows are processed.
            while (row_idx < total_rows) {
                // Function new_page is from struct Column in plan.h.
                Page* page = column.new_page();
                // Get pointer to page data.
                auto* page_data = reinterpret_cast<uint8_t*>(page->data);
                
                // Calculate how many rows fit in this page
                // Page layout: [num_rows(2)] [padding(2)] [data...] [bitmap at end]
                // PAGE_SIZE - 4 bytes for header (num_rows + padding)
                // Each row needs 4 bytes ( sizeof(int32_t) ) + 1 bit ( 1.0/8 bytes ).
                size_t max_rows_per_page = (PAGE_SIZE - 4) / (sizeof(int32_t) + 1.0/8);
                // Maximum capacity vs remaining rows to process.
                // or
                // Full page or partial page.
                size_t rows_in_page = std::min(max_rows_per_page, total_rows - row_idx);
                
                // Write header
                *reinterpret_cast<uint16_t*>(page_data) = static_cast<uint16_t>(rows_in_page);
                
                // Prepare data and bitmap
                auto* data_begin = reinterpret_cast<int32_t*>(page_data + 4);
                // This equation has already been explained above.
                auto* bitmap = page_data + PAGE_SIZE - ((rows_in_page + 7) / 8);
                // Initialize the (rows_in_page + 7) / 8 bytes pointed by bitmap to 0.
                std::memset(bitmap, 0, (rows_in_page + 7) / 8);
                
                // Iterate through the determined number of rows for this page.
                uint16_t data_idx = 0;
                for (size_t i = 0; i < rows_in_page; ++i) {
                    // Get the value from results in ColumnStore format.
                    const auto& val = results[col_idx].get(row_idx + i);
                    
                    if (!val.is_null()) {
                        // Write non-NULL value as int.
                        data_begin[data_idx++] = val.as_int();
                        // Set bit in bitmap
                        set_bitmap(bitmap, i);
                    }
                    // Null values are ignored.
                }
                
                // Move to next set of rows.
                row_idx += rows_in_page;
            }
        }
        // Handle VARCHAR columns.
        else if (types[col_idx] == DataType::VARCHAR) {
            // Write VARCHAR column pages

            // Global row index across pages.
            size_t row_idx = 0;
            size_t total_rows = results.empty() ? 0 : results[0].size();
            
            // Loop until all rows are processed.
            while (row_idx < total_rows) {
                // Function new_page is from struct Column in plan.h.
                Page* page = column.new_page();
                // Get pointer to page data.
                auto* page_data = reinterpret_cast<uint8_t*>(page->data);
                
                // Collect strings for this page
                std::vector<std::string> strings;
                std::vector<bool> is_null;
                size_t total_string_bytes = 0;
                size_t rows_in_page = 0;
                
                // Iterate through rows to fill this page.
                // Starting from row_idx because previous pages have already processed earlier rows.
                // INT32 is different because we can calculate max_rows_per_page.
                for (size_t i = row_idx; i < total_rows; ++i) {
                    // Get the value from results in ColumnStore format.
                    const auto& val = results[col_idx].get(i);
                    
                    // Check for NULL string
                    if (val.is_null()) {
                        is_null.push_back(true);
                        strings.push_back("");
                    }
                    // Non-NULL string
                    else {
                        StringIndex str_id = val.as_string_id();
                        // Fetch actual string data using helper function in order to save it into the page.
                        std::string str = fetch_string(plan, str_id);
                        
                        // Handle long strings (0xffff + 0xfffe)
                        // Threshold: strings that can't fit with headers in a regular page.
                        // -5 instead of -4 to be safe.
                        if (str.size() > PAGE_SIZE - 5) {

                            // Finish current page if it has any rows and create new page for long string.
                            if (rows_in_page > 0) {
                                break;
                            }
                            
                            // Write long string across multiple pages in 0xffff/0xfffe format.
                            // Reuse the already-allocated page for the first long string page.
                            size_t offset = 0;
                            size_t remaining = str.size();
                            bool first_page = true;
                            
                            // Write pages until the entire string is written.
                            while (remaining > 0) {
                                // Reuse the pre-allocated page for the first chunk,
                                // allocate new pages for subsequent chunks.
                                Page* long_page;
                                if (first_page) {
                                    long_page = page;  // Reuse the page allocated at loop start
                                } else {
                                    long_page = column.new_page();
                                }
                                auto* long_page_data = reinterpret_cast<uint8_t*>(long_page->data);
                                
                                // Each page can hold PAGE_SIZE - 4 bytes (2 for marker, 2 for num_chars)
                                size_t chunk_size = std::min(remaining, size_t(PAGE_SIZE - 4));
                                
                                // Assign markers to indicate page type.
                                if (first_page) {
                                    // First page: 0xffff marker
                                    *reinterpret_cast<uint16_t*>(long_page_data) = 0xffff;
                                    first_page = false;
                                } else {
                                    // Continuation pages: 0xfffe marker
                                    *reinterpret_cast<uint16_t*>(long_page_data) = 0xfffe;
                                }
                                
                                // Write num_chars and data
                                *reinterpret_cast<uint16_t*>(long_page_data + 2) = static_cast<uint16_t>(chunk_size);
                                std::memcpy(long_page_data + 4, str.data() + offset, chunk_size);
                                
                                offset += chunk_size;
                                remaining -= chunk_size;
                            }
                            
                            // Long string written, move to next row
                            row_idx++;
                            // Exit inner for loop, outer while will continue.
                            break;
                        }
                        
                        // Regular string handling (fits in normal page format)
                        // strings collected so far - num of null strings + 1 (current string)
                        size_t non_null_count = strings.size() - std::count(is_null.begin(), is_null.end(), true) + 1;
                        // Header (4) + offsets (non_null_count * 2) + string data so far + current string size + bitmap
                        size_t needed = 4 + non_null_count * 2 + total_string_bytes + str.size() + ((rows_in_page + 1 + 7) / 8);
                        
                        // Check if adding this string would exceed page size.
                        if (needed > PAGE_SIZE) {
                            // Page full
                            break;
                        }
                        
                        // If page size was not exceeded, add string to this page.
                        is_null.push_back(false);
                        total_string_bytes += str.size();
                        // std::move to avoid copying string data.
                        strings.push_back(std::move(str));
                    }
                    
                    // Successfully added this row's string.
                    rows_in_page++;
                    // Max rows per page.
                    // max(uint16_t) = 65535 = 2^16 - 1.
                    // row_count field in page header is uint16_t.
                    if (rows_in_page >= 65535) break;
                }
                
                // The long string handling above ensures that rows_in_page == 0.
                // Safe to continue to next row.
                if (rows_in_page == 0) {
                    continue;
                }
                
                // reinterpret_cast: pointer -> pointer of another type.
                // static_cast: type -> another type.

                // Write page header in the defined address at page_data.
                *reinterpret_cast<uint16_t*>(page_data) = static_cast<uint16_t>(rows_in_page);
                size_t non_null_count = rows_in_page - std::count(is_null.begin(), is_null.end(), true);
                *reinterpret_cast<uint16_t*>(page_data + 2) = static_cast<uint16_t>(non_null_count);
                
                // Prepare offsets, data region, and bitmap pointers.
                auto* offsets = reinterpret_cast<uint16_t*>(page_data + 4);
                auto* data_begin = reinterpret_cast<char*>(page_data + 4 + non_null_count * 2);
                auto* bitmap = page_data + PAGE_SIZE - ((rows_in_page + 7) / 8);
                std::memset(bitmap, 0, (rows_in_page + 7) / 8);
                
                // Write string data, offsets, and bitmap
                char* current_data = data_begin;
                uint16_t offset_idx = 0;
                
                for (size_t i = 0; i < rows_in_page; ++i) {
                    if (!is_null[i]) {
                        // Copy the strings gathered earlier into the data region.
                        std::memcpy(current_data, strings[i].data(), strings[i].size());
                        current_data += strings[i].size();
                        
                        // Write offset
                        // offsets point to the END of each string.
                        offsets[offset_idx++] = static_cast<uint16_t>(current_data - data_begin);
                        
                        // Set bit in bitmap
                        size_t byte_idx = i / 8;
                        size_t bit = i % 8;
                        bitmap[byte_idx] |= (1u << bit);
                    }
                }
                
                // Move to next set of unprocessed rows.
                row_idx += rows_in_page;
            }
        }
        // Add the filled column to the output table.
        output.columns.push_back(std::move(column));
    }
    
    // Finally, return the constructed ColumnarTable.
    return output;
}

// ============================================================================
// execute_impl Function
// Recursively executes the plan starting from the given node index.
// ============================================================================
ColumnStore execute_impl(const Plan& plan, size_t node_idx) {
    auto& node = plan.nodes[node_idx];
    return std::visit(
        [&](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, JoinNode>) {
                return execute_hash_join(plan, value, node.output_attrs);
            } else {
                return execute_scan(plan, value, node.output_attrs);
            }
        },
        node.data);
}

// ============================================================================
// execute Function
// Removed usage of Table::to_columnar(), which relied on Data instead of value_t.
// Replaced it with custom materialized_to_columnar() function.
// ============================================================================
ColumnarTable execute(const Plan& plan, [[maybe_unused]] void* context) {
    namespace views = ranges::views;
    
    // 1. Execute the query plan starting from root.
    auto ret        = execute_impl(plan, plan.root);

    // 2. Extract output column types.
    auto ret_types  = plan.nodes[plan.root].output_attrs
                   | views::transform([](const auto& v) { return std::get<1>(v); })
                   | ranges::to<std::vector<DataType>>();
    
    // 3. Materialize ExecuteResult back to ColumnarTable.
    return materialized_to_columnar(ret, plan, ret_types);
}

void* build_context() {
    return nullptr;
}

void destroy_context([[maybe_unused]] void* context) {}

} // namespace Contest