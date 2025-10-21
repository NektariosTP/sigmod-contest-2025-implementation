#include <hardware.h>
#include <plan.h>
#include <table.h>
#include <cuckoo_hash_table.h>

// Uncomment the desired hash table implementation
// #define USE_STD_UNORDERED_MAP  
#define USE_ROBIN_HOOD
// #define USE_HOPSCOTCH           
#define USE_CUCKOO   


// ============================================================================
// Robin Hood
// ============================================================================
#if defined(USE_ROBIN_HOOD)

template <typename K, typename V>
class RobinHoodHashTable {
    private:
        struct RobinHoodEntry {
            K key;
            V value;
            size_t PSL = 0;
            bool occupied = false;
        };

        std::vector<RobinHoodEntry> table;
        size_t entry_count = 0;
        double max_load_factor = 0.5;

        // Overloading insert() to be used in case of rehashing so that it can accept a RobinHoodEntry as parameter
        // Deals with the fact that every entry is re-declared otherwise (inefficient)
        void insert(RobinHoodEntry entry_to_insert) {
            entry_to_insert.PSL = 0;

            // Find which bucket "key" should ideally be in.
            size_t index = std::hash<K>{}(entry_to_insert.key) % table.size();

            // Start scan from said bucket.
            while (true) {

                // If empty bucket is encountered, place "key".
                if (!table[index].occupied) {
                    entry_count += 1;
                    entry_to_insert.occupied = true;
                    table[index] = std::move(entry_to_insert);
                    return;
                }

                // Otherwise, compare PSL of "key" to be placed with PSL of pre-existing key.  
                // If "key" to be placed PSL's greater, than swap the keys.
                if (entry_to_insert.PSL > table[index].PSL) {
                    std::swap(entry_to_insert, table[index]);
                } 
                
                // Else if "key" to be placed PSL's equal or smaller, continue scanning.
                // Use of modulo in order to continue search from the first bucket if the last one is checked.
                index = (index + 1) % table.size();

                // Also, increment PSL of "key".
                entry_to_insert.PSL += 1;
            }
        }

        void check_rehash() {
            if (entry_count + 1 > max_load_factor * table.size()) {

                size_t old_size = table.size();
                std::vector<RobinHoodEntry> old_table = std::move(table);

                // Double table size.
                table.resize(2 * old_size);
                
                entry_count = 0;

                // Iterate through every occupied bucket from the old table.
                for (auto& entry_from_old_table : old_table) {
                    if (entry_from_old_table.occupied) {
                        
                        // Overload of insert() is necessary to be used in case of rehashing so that it can accept a RobinHoodEntry as parameter.
                        // Deals with the fact that every entry is re-declared (inefficient) and increments entry_count (incorrect).
                        insert(std::move(entry_from_old_table));
                    }
                }
            }
        }
    public:
        // Constructor (Using prime number because it's supposed to be more efficient :P)
        RobinHoodHashTable(size_t initial_size = 1024) {
            table.resize(std::max(initial_size, (size_t)2));
        }

        void insert(const K& key, V value) {
            check_rehash();

            // Declare RobinHoodEntry with given key, value pair.
            RobinHoodEntry entry = {key, value, 0, false};

            // Call the overloadead insert
            insert(std::move(entry));
        }

        V* find(const K& key) {
            size_t current_PSL = 0;

            // Find which bucket "key" should be in.
            size_t index = std::hash<K>{}(key) % table.size();

            // Start scan from said bucket.
            while (true) {
                
                //  If empty bucket is encountered return nullptr.
                if (!table[index].occupied) {
                    return nullptr;
                }

                // If the "key" is found return address of value.
                if (table[index].key == key) {
                    return &table[index].value;
                }

                // Otherwise continue scanning.
                // Use of modulo in order to continue search from the first bucket if the last one is checked.
                index = (index + 1) % table.size();
                current_PSL += 1;
            }
        }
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