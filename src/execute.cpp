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
// StringRowID: 64-bit structure to index strings in columnar storage
// ============================================================================
struct StringRowID {
    // BIT LAYOUT:
    // [63]    : Marker bit (1 = String, 0 = Int/Empty)
    // [62]    : Null bit   (1 = Null, 0 = Valid Value)
    // [54-61] : Table ID   (8 bits)
    // [46-53] : Column ID  (8 bits)
    // [16-45] : Page ID    (30 bits)
    // [0-15]  : Offset     (16 bits)
    uint64_t bits;

    // Default constructor (Invalid ID)
    StringRowID() : bits(0) {}

    // Parameterized constructor
    StringRowID(uint8_t table_id, uint8_t column_id, uint32_t page_id, uint16_t offset, bool is_null = false) : bits(0) {
        bits |= (uint64_t(1) << 63); // Marker bit

        if (is_null) {
            bits |= (uint64_t(1) << 62); // Null bit
        }

        if (!is_null) {
            bits |= (uint64_t(table_id) & 0xFF) << 54;
            bits |= (uint64_t(column_id) & 0xFF) << 46;
            bits |= (uint64_t(page_id) & 0x3FFFFFFF) << 16;
            bits |= (uint64_t(offset) & 0xFFFF);
        }
    }

    // Getters
    bool isString() const { return (bits >> 63) & 1; }
    bool isNull()   const { return (bits >> 62) & 1; }

    uint8_t get_table_id()  const { return (bits >> 54) & 0xFF; };
    uint8_t get_column_id() const { return (bits >> 46) & 0xFF; };
    uint32_t get_page_id()  const { return (bits >> 16) & 0x3FFFFFFF; };
    uint16_t get_offset()   const { return bits & 0xFFFF; };
};

// ============================================================================
// value_t: Union type to hold either int32_t or StringRowID
// ============================================================================
struct value_t {
    union {
        int32_t      int_value;
        StringRowID  str_index;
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

    value_t(StringRowID idx) : str_index(idx) {};

    // Accessors
    bool is_string() const { return str_index.isString(); }
    bool is_null() const   { return str_index.isNull(); }

    // Users must check is_string() before calling the following methods.
    int32_t as_int() const {
        return int_value;
    }

    StringRowID as_string_id() const {
        return str_index;
    }

    // Operator "==" overload
    bool operator==(const value_t& other) const {
        // Compare the bits using str_index.bits to cover both cases.
        return str_index.bits == other.str_index.bits;
    }
};

using ExecuteResult = std::vector<std::vector<Data>>;

ExecuteResult execute_impl(const Plan& plan, size_t node_idx);

struct JoinAlgorithm {
    bool                                             build_left;
    ExecuteResult&                                   left;
    ExecuteResult&                                   right;
    ExecuteResult&                                   results;
    size_t                                           left_col, right_col;
    const std::vector<std::tuple<size_t, DataType>>& output_attrs;

    template <class T>
    auto run() {
        namespace views = ranges::views;
        HashTable<T, std::vector<size_t>> hash_table;
        if (build_left) {
            for (auto&& [idx, record]: left | views::enumerate) {
                std::visit(
                    [&hash_table, idx = idx](const auto& key) {
                        using Tk = std::decay_t<decltype(key)>;
                        if constexpr (std::is_same_v<Tk, T>) {
                            HASH_INSERT(hash_table, key, idx);
                        } else if constexpr (not std::is_same_v<Tk, std::monostate>) {
                            throw std::runtime_error("wrong type of field");
                        }
                    },
                    record[left_col]);
            }
            for (auto& right_record: right) {
                std::visit(
                    [&](const auto& key) {
                        using Tk = std::decay_t<decltype(key)>;
                        if constexpr (std::is_same_v<Tk, T>) {
                            if (auto* vec = HASH_FIND(hash_table, key); vec != nullptr) {
                                for (auto left_idx: *vec) {
                                    auto&             left_record = left[left_idx];
                                    std::vector<Data> new_record;
                                    new_record.reserve(output_attrs.size());
                                    for (auto [col_idx, _]: output_attrs) {
                                        if (col_idx < left_record.size()) {
                                            new_record.emplace_back(left_record[col_idx]);
                                        } else {
                                            new_record.emplace_back(
                                                right_record[col_idx - left_record.size()]);
                                        }
                                    }
                                    results.emplace_back(std::move(new_record));
                                }
                            }
                        } else if constexpr (not std::is_same_v<Tk, std::monostate>) {
                            throw std::runtime_error("wrong type of field");
                        }
                    },
                    right_record[right_col]);
            }
        } else {
            for (auto&& [idx, record]: right | views::enumerate) {
                std::visit(
                    [&hash_table, idx = idx](const auto& key) {
                        using Tk = std::decay_t<decltype(key)>;
                        if constexpr (std::is_same_v<Tk, T>) {
                            HASH_INSERT(hash_table, key, idx);
                        } else if constexpr (not std::is_same_v<Tk, std::monostate>) {
                            throw std::runtime_error("wrong type of field");
                        }
                    },
                    record[right_col]);
            }
            for (auto& left_record: left) {
                std::visit(
                    [&](const auto& key) {
                        using Tk = std::decay_t<decltype(key)>;
                        if constexpr (std::is_same_v<Tk, T>) {
                            if (auto* vec = HASH_FIND(hash_table, key); vec != nullptr) {
                                for (auto right_idx: *vec) {
                                    auto&             right_record = right[right_idx];
                                    std::vector<Data> new_record;
                                    new_record.reserve(output_attrs.size());
                                    for (auto [col_idx, _]: output_attrs) {
                                        if (col_idx < left_record.size()) {
                                            new_record.emplace_back(left_record[col_idx]);
                                        } else {
                                            new_record.emplace_back(
                                                right_record[col_idx - left_record.size()]);
                                        }
                                    }
                                    results.emplace_back(std::move(new_record));
                                }
                            }
                        } else if constexpr (not std::is_same_v<Tk, std::monostate>) {
                            throw std::runtime_error("wrong type of field");
                        }
                    },
                    left_record[left_col]);
            }
        }
    }
};

ExecuteResult execute_hash_join(const Plan&          plan,
    const JoinNode&                                  join,
    const std::vector<std::tuple<size_t, DataType>>& output_attrs) {
    auto                           left_idx    = join.left;
    auto                           right_idx   = join.right;
    auto&                          left_node   = plan.nodes[left_idx];
    auto&                          right_node  = plan.nodes[right_idx];
    auto&                          left_types  = left_node.output_attrs;
    auto&                          right_types = right_node.output_attrs;
    auto                           left        = execute_impl(plan, left_idx);
    auto                           right       = execute_impl(plan, right_idx);
    std::vector<std::vector<Data>> results;

    JoinAlgorithm join_algorithm{.build_left = join.build_left,
        .left                                = left,
        .right                               = right,
        .results                             = results,
        .left_col                            = join.left_attr,
        .right_col                           = join.right_attr,
        .output_attrs                        = output_attrs};
    if (join.build_left) {
        switch (std::get<1>(left_types[join.left_attr])) {
        case DataType::INT32:   join_algorithm.run<int32_t>(); break;
        case DataType::INT64:   join_algorithm.run<int64_t>(); break;
        case DataType::FP64:    join_algorithm.run<double>(); break;
        case DataType::VARCHAR: join_algorithm.run<std::string>(); break;
        }
    } else {
        switch (std::get<1>(right_types[join.right_attr])) {
        case DataType::INT32:   join_algorithm.run<int32_t>(); break;
        case DataType::INT64:   join_algorithm.run<int64_t>(); break;
        case DataType::FP64:    join_algorithm.run<double>(); break;
        case DataType::VARCHAR: join_algorithm.run<std::string>(); break;
        }
    }

    return results;
}

ExecuteResult execute_scan(const Plan&               plan,
    const ScanNode&                                  scan,
    const std::vector<std::tuple<size_t, DataType>>& output_attrs) {
    auto                           table_id = scan.base_table_id;
    auto&                          input    = plan.inputs[table_id];
    return Table::copy_scan(input, output_attrs);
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
    Table table{std::move(ret), std::move(ret_types)};
    return table.to_columnar();
}

void* build_context() {
    return nullptr;
}

void destroy_context([[maybe_unused]] void* context) {}

} // namespace Contest