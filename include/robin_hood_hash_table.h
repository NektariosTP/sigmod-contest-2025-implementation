#pragma once

#include <vector>
#include <functional>
#include <utility>
#include <cstddef>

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
                table[index] = entry_to_insert;
                return;
            }

            // Otherwise, compare PSL of "key" to be placed and pre-existing key.
            // If "key" to be placed PSL's greater, than swap the keys.
            if (entry_to_insert.PSL > table[index].PSL) {
                entry_to_insert.occupied = true;
                std::swap(entry_to_insert, table[index]);
                entry_to_insert.occupied = false;
            }

            // Continue scanning regardless of which key we are trying to insert at current point.
            index = (index + 1) % table.size();
            entry_to_insert.PSL += 1;
        }
    }

    void check_rehash() {
        if (entry_count + 1 > max_load_factor * table.size()) {
            
            // Double table size.
            size_t old_size = table.size();
            std::vector<RobinHoodEntry> old_table = std::move(table);
            table.assign(2 * old_size, RobinHoodEntry());
            entry_count = 0;

            // Iterate through every occupied bucket from the old table.
            for (auto& entry_from_old_table : old_table) {
                if (entry_from_old_table.occupied) {

                    // Overload of insert() is necessary to be used in case of rehashing so that it can accept a RobinHoodEntry as parameter.
                    // Deals with the fact that every entry is re-declared (inefficient).
                    insert(std::move(entry_from_old_table));
                }
            }
        }
    }

public:
    // Constructor
    RobinHoodHashTable(size_t initial_size = 1024) {
        table.resize(initial_size);
    }

    void insert(const K& key, V value) {
        check_rehash();

        // Declare RobinHoodEntry with given key, value pair.
        RobinHoodEntry entry = {key, value, 0, false};

        insert(std::move(entry));
    }

    V* find(const K& key) {
        size_t current_PSL = 0;

        // Find which bucket "key" should ideally be in.
        size_t index = std::hash<K>{}(key) % table.size();

        // Start scan from said bucket.
        while (true) {

            // If empty bucket is encountered or early stopping through PSL is possible return nullptr.
            if (!table[index].occupied || current_PSL > table[index].PSL) {
                return nullptr;
            }

            // If the "key" is found return address of value.
            if (table[index].key == key) {
                return &table[index].value;
            }

            // Otherwise continue scanning.
            index = (index + 1) % table.size();
            current_PSL += 1;
        }
    }
};