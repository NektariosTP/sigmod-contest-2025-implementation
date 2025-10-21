#include <hardware.h>
#include <plan.h>
#include <table.h>

// Uncomment the desired hash table implementation
//#define USE_STD_UNORDERED_MAP  
// #define USE_ROBIN_HOOD
// #define USE_HOPSCOTCH           
 #define USE_CUCKOO   


// ============================================================================
// Robin Hood
// ============================================================================
#if defined(USE_ROBIN_HOOD)

template <typename K, typename V>
class RobinHoodHashTable {
    // todo
};

template<typename K, typename V>
using HashTable = RobinHoodHashTable<K, V>;

#define HASH_INSERT(ht, key, value) do { \
    if (auto* vec = (ht).find(key); vec == nullptr) { \
        (ht).insert(key, std::vector<size_t>{value}); \
    } else { \
        vec->push_back(value); \
    } \
} while(0)

#define HASH_FIND(ht, key) (ht).find(key)

// ============================================================================
// Hopscotch
// ============================================================================
#elif defined(USE_HOPSCOTCH)

template <typename K, typename V>
class HopscotchHashTable {
    // todo
};

template<typename K, typename V>
using HashTable = HopscotchHashTable<K, V>;

#define HASH_INSERT(ht, key, value) do { \
    if (auto* vec = (ht).find(key); vec == nullptr) { \
        (ht).insert(key, std::vector<size_t>{value}); \
    } else { \
        vec->push_back(value); \
    } \
} while(0)

#define HASH_FIND(ht, key) (ht).find(key)

// ============================================================================
// Cuckoo
// ============================================================================
#elif defined(USE_CUCKOO)

template <typename K, typename V>
class CuckooHashTable {
    private:
        struct CuckooEntry {
            K key;
            V value;
            bool occupied = false;
        };
        std::vector<CuckooEntry> table1;
        std::vector<CuckooEntry> table2;

        size_t hash1(const K& key) const {
            return std::hash<K>{}(key) % table1.size();
        }

        size_t hash2(const K& key) const {
            // Using different seed
            return (std::hash<K>{}(key) * 2654435761u) % table2.size();
        }
    public:
        CuckooHashTable(size_t size = 1024) : table1(size), table2(size) {}

        void insert(const K& key, const V& value) {
            if (find(key) != nullptr) {
                return; // Key already exists
            }
            K curr_key = key;
            V curr_value = value;
            size_t table_idx = 1;

            const size_t MAX_KICKS = 100; // Number of kicks before rehashing

            for (size_t i = 0; i < MAX_KICKS; ++i) {
                if (table_idx == 1) {
                    size_t idx = hash1(curr_key);
                    if (!table1[idx].occupied) {
                        table1[idx] = {curr_key, curr_value, true};
                        return;
                    } else {
                        std::swap(curr_key, table1[idx].key);
                        std::swap(curr_value, table1[idx].value);
                        table_idx = 2;
                    }
                } else {
                    size_t idx = hash2(curr_key);
                    if (!table2[idx].occupied) {
                        table2[idx] = {curr_key, curr_value, true};
                        return;
                    } else {
                        std::swap(curr_key, table2[idx].key);
                        std::swap(curr_value, table2[idx].value);
                        table_idx = 1;
                    }
                }
            }
            rehash();
            insert(curr_key, curr_value);
        }

        V* find(const K& key) {
            size_t idx1 = hash1(key);
            if (table1[idx1].occupied && table1[idx1].key == key) {
                return &table1[idx1].value;
            }
            size_t idx2 = hash2(key);
            if (table2[idx2].occupied && table2[idx2].key == key) {
                return &table2[idx2].value;
            }
            return nullptr;
        }
};

template<typename K, typename V>
using HashTable = CuckooHashTable<K, V>;

#define HASH_INSERT(ht, key, value) do { \
    if (auto* vec = (ht).find(key); vec == nullptr) { \
        (ht).insert(key, std::vector<size_t>{value}); \
    } else { \
        vec->push_back(value); \
    } \
} while(0)

#define HASH_FIND(ht, key) (ht).find(key)

// ============================================================================
// Standard Library Hash Table
// ============================================================================
#else

template<typename K, typename V>
using HashTable = std::unordered_map<K, V>;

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