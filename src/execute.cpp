#include <hardware.h>
#include <plan.h>
#include <table.h>
#include <robin_hood_hash_table.h>
#include <hopscotch_hash_table.h>
#include <cuckoo_hash_table.h>

// Uncomment the desired hash table implementation
// #define USE_STD_UNORDERED_MAP  
// #define USE_ROBIN_HOOD
#define USE_HOPSCOTCH
// #define USE_CUCKOO


// ============================================================================
// Hash Table Selection
// ============================================================================
#if defined(USE_ROBIN_HOOD)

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
#if defined(USE_ROBIN_HOOD) || defined(USE_HOPSCOTCH) || defined(USE_CUCKOO)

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

// ============================================================================
// StringIndex: 64-bit struct to index strings in columnar storage
// ============================================================================
struct StringIndex {
    uint64_t bits;

    // Default constructor (Invalid ID)
    // Sets all bits to 0.
    StringIndex() : bits(0) {}

    // Parameterized constructor
    // Initially sets all bits to 0.
    StringIndex(uint8_t table_id, uint8_t column_id, uint32_t page_id, uint16_t offset, bool is_null = false) : bits(0) {
        // bits are masked (extracted) with &, then shifted to their positions with << and finally set with OR (|).
        // unit64_t(...) is needed to ensure valid bitwise operations.
        // ex. shifting table_id (uint8_t) by 54 bits would result in undefined behavior.

        // bit [63]    : Unused
        // bit [62]    : Null bit (1 = Null, 0 = Valid Value)
        if (is_null) {
            bits |= (uint64_t(1) << 62);
        }

        if (!is_null) {
            // bit [54-61] : Table ID (8 bits)
            // Table ID identifies which input table the string belongs to.
            bits |= (uint64_t(table_id) & 0xFF) << 54;
            // bit [46-53] : Column ID (8 bits)
            // Column ID identifies which column in the table the string belongs to.
            bits |= (uint64_t(column_id) & 0xFF) << 46;
            // bit [16-45] : Page ID (30 bits)
            // Page ID identifies which page in the column the string is stored in.
            bits |= (uint64_t(page_id) & 0x3FFFFFFF) << 16;
            // bit [0-15]  : Offset (16 bits)
            // Offset identifies the position of the string within the page.
            bits |= (uint64_t(offset) & 0xFFFF);
        }
    }

    // Getters
    // Use const to allow calling on const instances and ensure no modification.
    bool is_string_null() const { return (bits >> 62) & 1; }

    uint8_t get_table_id() const { return (bits >> 54) & 0xFF; };
    uint8_t get_column_id() const { return (bits >> 46) & 0xFF; };
    uint32_t get_page_id() const { return (bits >> 16) & 0x3FFFFFFF; };
    uint16_t get_offset() const { return bits & 0xFFFF; };
};

// ============================================================================
// value_t: Union type to hold either int32_t or StringIndex
// ============================================================================
struct value_t {
    union {
        int32_t      int_value;
        StringIndex  str_index;
    };

    // Default constructor
    value_t() { str_index.bits = 0; }

    // Parameterized Constructors
    value_t(int32_t val) {
        // Cast to uint32_t to avoid sign extension issues.
        // Cast to uint64_t to zero upper bits.
        // Finally, assign to bits.
        str_index.bits = static_cast<uint64_t>(static_cast<uint32_t>(val));
    }

    value_t(StringIndex idx) : str_index(idx) {};

    // Accessors
    bool is_null() const { return str_index.is_string_null(); }

    // Users must check is_null() before calling these methods.
    int32_t as_int() const { return int_value; }

    StringIndex as_string_id() const { return str_index; }

    // Operator "==" overload
    bool operator==(const value_t& other) const {
        // Compare the bits using str_index.bits to cover both cases.
        return str_index.bits == other.str_index.bits;
    }
};

// Change ExecuteResult to use value_t instead of Data.
using ExecuteResult = std::vector<std::vector<value_t>>;

ExecuteResult execute_impl(const Plan& plan, size_t node_idx);

// ============================================================================
// Hash Join Implementation
// ============================================================================
struct JoinAlgorithm {
    bool                                             build_left;
    ExecuteResult&                                   left;
    ExecuteResult&                                   right;
    ExecuteResult&                                   results;
    size_t                                           left_col, right_col;
    const std::vector<std::tuple<size_t, DataType>>& output_attrs;

    void run() {
        HashTable<int32_t, std::vector<size_t>> hash_table;

        // Build Phase.
        if (build_left) {
            for (size_t i = 0; i < left.size(); ++i) {
                int32_t key = left[i][left_col].as_int();
                HASH_INSERT(hash_table, key, i);
            }
            // Probe Phase.
            for (size_t i = 0; i < right.size(); ++i) {
                int32_t key = right[i][right_col].as_int();

                if (auto* vec = HASH_FIND(hash_table, key)) {
                    // Found matching rows
                    for (auto left_idx : *vec) {
                        auto& left_record = left[left_idx];
                        auto& right_record = right[i];
                        std::vector<value_t> new_record;
                        new_record.reserve(output_attrs.size());
                        
                        // Build output record by selecting columns
                        for (auto [col_idx, _] : output_attrs) {
                            if (col_idx < left_record.size()) {
                                // Column from left table
                                new_record.emplace_back(left_record[col_idx]);
                            } else {
                                // Column from right table
                                new_record.emplace_back(right_record[col_idx - left_record.size()]);
                            }
                        }
                        results.emplace_back(std::move(new_record));
                    }
                }
            }
        } else {
            // Build Phase.
            for (size_t i = 0; i < right.size(); ++i) {
                int32_t key = right[i][right_col].as_int();
                HASH_INSERT(hash_table, key, i);
            }
            // Probe Phase.
            for (size_t i = 0; i < left.size(); ++i) {
                int32_t key = left[i][left_col].as_int();

                if (auto* vec = HASH_FIND(hash_table, key)) {
                    // Found matching rows
                    for (auto right_idx : *vec) {
                        auto& left_record = left[i];
                        auto& right_record = right[right_idx];
                        std::vector<value_t> new_record;
                        new_record.reserve(output_attrs.size());
                        
                        // Build output record by selecting columns
                        for (auto [col_idx, _] : output_attrs) {
                            if (col_idx < left_record.size()) {
                                // Column from left table
                                new_record.emplace_back(left_record[col_idx]);
                            } else {
                                // Column from right table
                                new_record.emplace_back(right_record[col_idx - left_record.size()]);
                            }
                        }
                        results.emplace_back(std::move(new_record));
                    }
                }
            }
        }
    }
};

// ============================================================================
// Execute Hash Join
// ============================================================================
ExecuteResult execute_hash_join(const Plan&          plan,
    const JoinNode&                                  join,
    const std::vector<std::tuple<size_t, DataType>>& output_attrs) {
    auto                           left_idx    = join.left;
    auto                           right_idx   = join.right;
    auto&                          left_node   = plan.nodes[left_idx];
    auto&                          right_node  = plan.nodes[right_idx];
    auto                           left        = execute_impl(plan, left_idx);
    auto                           right       = execute_impl(plan, right_idx);
    ExecuteResult results;

    JoinAlgorithm join_algorithm{.build_left = join.build_left,
        .left                                = left,
        .right                               = right,
        .results                             = results,
        .left_col                            = join.left_attr,
        .right_col                           = join.right_attr,
        .output_attrs                        = output_attrs};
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

// ============================================================================
// Execute Scan Implementation
// ============================================================================
ExecuteResult execute_scan(const Plan& plan, const ScanNode& scan, const std::vector<std::tuple<size_t, DataType>>& output_attrs) {
    auto table_id = scan.base_table_id;
    auto& input = plan.inputs[table_id];
    
    // Pre-allocate the result matrix.
    ExecuteResult results(input.num_rows, std::vector<value_t>(output_attrs.size()));
    
    // Process each requested output column
    for (size_t col_out_idx = 0; col_out_idx < output_attrs.size(); ++col_out_idx) {
        // col_idx: the index in the original table.
        // type: DataType (INT32 or VARCHAR).
        const auto& [col_idx, type] = output_attrs[col_out_idx];
        
        // Get the actual column from the input table.
        const auto& column = input.columns[col_idx];
        
        // Global row index across pages.
        size_t row_idx = 0;
        
        // Iterate through all pages in this column.
        // Remember: columnar storage splits data into 8KB pages.
        for (size_t page_idx = 0; page_idx < column.pages.size(); ++page_idx) {
            auto* page_data = column.pages[page_idx]->data;
            
            // Handle INT32 columns
            if (type == DataType::INT32) {
                // INT32 Page Format:
                // Bytes 0-1:   num_rows (uint16_t) - how many rows (records) in this page
                // Bytes 2-3:   padding
                // Bytes 4+:    actual int32_t values (only non-NULL ones)
                // Last bytes:  bitmap indicating which rows are NULL
                
                // Read num_rows from page header (first 2 bytes)
                auto num_rows = *reinterpret_cast<uint16_t*>(page_data);
                
                // Get pointer to the int32 data (starts at byte 4)
                auto* data_begin = reinterpret_cast<int32_t*>(page_data + 4);
                
                // Get pointer to the NULL bitmap (at end of page)
                auto* bitmap = reinterpret_cast<uint8_t*>(page_data + PAGE_SIZE - (num_rows + 7) / 8);
                
                // Iterate through rows in this page
                uint16_t data_idx = 0;

                for (uint16_t i = 0; i < num_rows; ++i) {
                    // Check if this row is NOT NULL using bitmap
                    if (get_bitmap(bitmap, i)) {
                        // Non-NULL: Read the value and create value_t
                        results[row_idx++][col_out_idx] = value_t(data_begin[data_idx++]);
                    } else {
                        // NULL: Need to handle NULL int32 values
                        StringIndex null_marker(0, 0, 0, 0, true);
                        results[row_idx++][col_out_idx] = value_t(null_marker);
                    }
                }
            }
            // Handle VARCHAR columns
            else if (type == DataType::VARCHAR) {
                // Read num_rows from page header (first 2 bytes).
                auto num_rows = *reinterpret_cast<uint16_t*>(page_data);
                
                if (num_rows == 0xffff) {
                    // Type 1: Long string start (0xffff)
                    // Bytes 0-1:   0xffff marker
                    // Bytes 2-3:   num_chars in THIS page
                    // Bytes 4+:    string data
                    // May be followed by continuation pages (0xfffe)

                    StringIndex row_id(table_id, col_idx, page_idx, 0, false);
                    results[row_idx++][col_out_idx] = value_t(row_id);
                }
                else if (num_rows == 0xfffe) {
                    // Type 2: Long string continuation (0xfffe)
                    // Bytes 0-1:   0xfffe marker
                    // Bytes 2-3:   num_chars in this page
                    // Bytes 4+:    more string data

                    // Skip since it's already referenced by the 0xffff page.
                    continue;
                }
                else {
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
                            results[row_idx++][col_out_idx] = value_t(row_id);
                            data_idx++;
                        } else {
                            // NULL string: Mark as NULL in StringIndex
                            StringIndex row_id(table_id, col_idx, page_idx, i, true);
                            results[row_idx++][col_out_idx] = value_t(row_id);
                        }
                    }
                }
            }
        }
    }
    
    // Return the filled result matrix.
    return results;
}

// ============================================================================
// Helper: Fetch actual string from StringIndex
// ============================================================================
std::string fetch_string(const Plan& plan, const StringIndex& str_id) {
    const auto& table = plan.inputs[str_id.get_table_id()];
    const auto& column = table.columns[str_id.get_column_id()];
    auto* page_data = column.pages[str_id.get_page_id()]->data;
    auto num_rows = *reinterpret_cast<uint16_t*>(page_data);
    
    // Handle long strings (0xffff + 0xfffe)
    if (num_rows == 0xffff) {
        std::string result;
        size_t current_page_idx = str_id.get_page_id();
        
        // Read first page (0xffff)
        auto* first_page = column.pages[current_page_idx]->data;
        auto num_chars = *reinterpret_cast<uint16_t*>(first_page + 2);
        auto* data_begin = reinterpret_cast<char*>(first_page + 4);
        result.append(data_begin, num_chars);
        current_page_idx++;
        
        // Read continuation pages (0xfffe)
        while (current_page_idx < column.pages.size()) {
            auto* cont_page = column.pages[current_page_idx]->data;
            auto marker = *reinterpret_cast<uint16_t*>(cont_page);
            if (marker != 0xfffe) break;
            
            num_chars = *reinterpret_cast<uint16_t*>(cont_page + 2);
            data_begin = reinterpret_cast<char*>(cont_page + 4);
            result.append(data_begin, num_chars);
            current_page_idx++;
        }
        return result;
    }
    
    // Handle regular strings
    uint16_t position = str_id.get_offset();
    auto num_non_null = *reinterpret_cast<uint16_t*>(page_data + 2);
    auto* offsets = reinterpret_cast<uint16_t*>(page_data + 4);
    auto* data_begin = reinterpret_cast<char*>(page_data + 4 + num_non_null * 2);
    
    // Count non-null values before this position
    auto* bitmap = reinterpret_cast<uint8_t*>(page_data + PAGE_SIZE - (num_rows + 7) / 8);
    uint16_t data_idx = 0;
    for (uint16_t i = 0; i < position; ++i) {
        if (get_bitmap(bitmap, i)) data_idx++;
    }
    
    // Extract string
    uint16_t start = (data_idx == 0) ? 0 : offsets[data_idx - 1];
    uint16_t end = offsets[data_idx];
    return std::string(data_begin + start, data_begin + end);
}

// ============================================================================
// Materialize ExecuteResult to ColumnarTable
// ============================================================================
ColumnarTable materialize_to_columnar(const ExecuteResult& results, const Plan& plan, const std::vector<DataType>& types) {
    ColumnarTable output;
    output.num_rows = results.size();
    
    // For each column in the output
    for (size_t col_idx = 0; col_idx < types.size(); ++col_idx) {
        Column column(types[col_idx]);
        
        if (types[col_idx] == DataType::INT32) {
            // Write INT32 column pages
            size_t row_idx = 0;
            
            while (row_idx < results.size()) {
                Page* page = column.new_page();
                auto* page_data = reinterpret_cast<uint8_t*>(page->data);
                
                // Calculate how many rows fit in this page
                // Page layout: [num_rows(2)] [padding(2)] [data...] [bitmap at end]
                size_t max_rows_per_page = (PAGE_SIZE - 4) / (sizeof(int32_t) + 1.0/8);
                size_t rows_in_page = std::min(max_rows_per_page, results.size() - row_idx);
                
                // Write header
                *reinterpret_cast<uint16_t*>(page_data) = static_cast<uint16_t>(rows_in_page);
                
                // Prepare data and bitmap
                auto* data_begin = reinterpret_cast<int32_t*>(page_data + 4);
                auto* bitmap = page_data + PAGE_SIZE - ((rows_in_page + 7) / 8);
                std::memset(bitmap, 0, (rows_in_page + 7) / 8);
                
                uint16_t data_idx = 0;
                for (size_t i = 0; i < rows_in_page; ++i) {
                    const auto& val = results[row_idx + i][col_idx];
                    
                    if (!val.is_null()) {
                        // Non-NULL value
                        data_begin[data_idx++] = val.as_int();
                        // Set bit in bitmap
                        size_t byte_idx = i / 8;
                        size_t bit = i % 8;
                        bitmap[byte_idx] |= (1u << bit);
                    }
                }
                
                row_idx += rows_in_page;
            }
        }
        else if (types[col_idx] == DataType::VARCHAR) {
            // Write VARCHAR column pages
            size_t row_idx = 0;
            
            while (row_idx < results.size()) {
                Page* page = column.new_page();
                auto* page_data = reinterpret_cast<uint8_t*>(page->data);
                
                // Collect strings for this page
                std::vector<std::string> strings;
                std::vector<bool> is_null;
                size_t total_string_bytes = 0;
                size_t rows_in_page = 0;
                
                // Calculate how many rows fit
                for (size_t i = row_idx; i < results.size(); ++i) {
                    const auto& val = results[i][col_idx];
                    
                    if (val.is_null()) {
                        is_null.push_back(true);
                        strings.push_back("");
                    } else {
                        StringIndex str_id = val.as_string_id();
                        std::string str = fetch_string(plan, str_id);
                        
                        // Check if string fits (need space for: offsets + data + bitmap)
                        size_t non_null_count = strings.size() - std::count(is_null.begin(), is_null.end(), true) + 1;
                        size_t needed = 4 + non_null_count * 2 + total_string_bytes + str.size() + ((rows_in_page + 1 + 7) / 8);
                        
                        if (needed > PAGE_SIZE) {
                            // Page full
                            break;
                        }
                        
                        is_null.push_back(false);
                        total_string_bytes += str.size();
                        strings.push_back(std::move(str));
                    }
                    
                    rows_in_page++;
                    if (rows_in_page >= 65535) break; // Max rows per page
                }
                
                // Write page header
                *reinterpret_cast<uint16_t*>(page_data) = static_cast<uint16_t>(rows_in_page);
                size_t non_null_count = rows_in_page - std::count(is_null.begin(), is_null.end(), true);
                *reinterpret_cast<uint16_t*>(page_data + 2) = static_cast<uint16_t>(non_null_count);
                
                // Write offsets and data
                auto* offsets = reinterpret_cast<uint16_t*>(page_data + 4);
                auto* data_begin = reinterpret_cast<char*>(page_data + 4 + non_null_count * 2);
                auto* bitmap = page_data + PAGE_SIZE - ((rows_in_page + 7) / 8);
                std::memset(bitmap, 0, (rows_in_page + 7) / 8);
                
                char* current_data = data_begin;
                uint16_t offset_idx = 0;
                
                for (size_t i = 0; i < rows_in_page; ++i) {
                    if (!is_null[i]) {
                        // Copy string data
                        std::memcpy(current_data, strings[i].data(), strings[i].size());
                        current_data += strings[i].size();
                        
                        // Write offset (cumulative position)
                        offsets[offset_idx++] = static_cast<uint16_t>(current_data - data_begin);
                        
                        // Set bit in bitmap
                        size_t byte_idx = i / 8;
                        size_t bit = i % 8;
                        bitmap[byte_idx] |= (1u << bit);
                    }
                }
                
                row_idx += rows_in_page;
            }
        }
        
        output.columns.push_back(std::move(column));
    }
    
    return output;
}

ExecuteResult execute_impl(const Plan& plan, size_t node_idx) {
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

ColumnarTable execute(const Plan& plan, [[maybe_unused]] void* context) {
    namespace views = ranges::views;
    auto ret        = execute_impl(plan, plan.root);
    auto ret_types  = plan.nodes[plan.root].output_attrs
                   | views::transform([](const auto& v) { return std::get<1>(v); })
                   | ranges::to<std::vector<DataType>>();
    
    return materialize_to_columnar(ret, plan, ret_types);
}

void* build_context() {
    return nullptr;
}

void destroy_context([[maybe_unused]] void* context) {}

} // namespace Contest