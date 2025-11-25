#include <catch2/catch_test_macros.hpp>
#include <table.h>
#include <plan.h>

// cmake --build build -- -j $(nproc) unit_tests
// ./build/unit_tests "[late_materialization]"

namespace {
void sort(std::vector<std::vector<Data>>& table) {
    std::sort(table.begin(), table.end());
}
}

// Test 1: VARCHAR with NULL values
TEST_CASE("VARCHAR NULL handling in join", "[late_materialization][null]") {
    Plan plan;
    plan.new_scan_node(0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    plan.new_scan_node(1, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    plan.new_join_node(true, 0, 1, 0, 0, {{0, DataType::INT32}, {1, DataType::VARCHAR}, {3, DataType::VARCHAR}});
    
    using namespace std::string_literals;
    std::vector<std::vector<Data>> data1{
        {1, "hello"s},
        {2, std::monostate{}},  // NULL VARCHAR
        {3, "world"s},
    };
    std::vector<DataType> types{DataType::INT32, DataType::VARCHAR};
    Table table1(std::move(data1), std::move(types));
    ColumnarTable input1 = table1.to_columnar();
    ColumnarTable input2 = table1.to_columnar();
    plan.inputs.emplace_back(std::move(input1));
    plan.inputs.emplace_back(std::move(input2));
    plan.root = 2;
    
    auto* context = Contest::build_context();
    auto result = Contest::execute(plan, context);
    Contest::destroy_context(context);
    
    REQUIRE(result.num_rows == 3);
    REQUIRE(result.columns.size() == 3);
    
    auto result_table = Table::from_columnar(result);
    std::vector<std::vector<Data>> ground_truth{
        {1, "hello"s, "hello"s},
        {2, std::monostate{}, std::monostate{}},
        {3, "world"s, "world"s},
    };
    sort(result_table.table());
    REQUIRE(result_table.table() == ground_truth);
}

// Test 2: Empty strings vs NULL
TEST_CASE("Empty string vs NULL distinction", "[late_materialization][empty]") {
    Plan plan;
    plan.new_scan_node(0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    plan.new_scan_node(1, {{0, DataType::INT32}});
    plan.new_join_node(true, 0, 1, 0, 0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    
    using namespace std::string_literals;
    std::vector<std::vector<Data>> data1{
        {1, ""s},               // Empty string
        {2, std::monostate{}},  // NULL
        {3, "x"s},
    };
    std::vector<std::vector<Data>> data2{
        {1}, {2}, {3},
    };
    std::vector<DataType> types1{DataType::INT32, DataType::VARCHAR};
    std::vector<DataType> types2{DataType::INT32};
    Table table1(std::move(data1), std::move(types1));
    Table table2(std::move(data2), std::move(types2));
    ColumnarTable input1 = table1.to_columnar();
    ColumnarTable input2 = table2.to_columnar();
    plan.inputs.emplace_back(std::move(input1));
    plan.inputs.emplace_back(std::move(input2));
    plan.root = 2;
    
    auto* context = Contest::build_context();
    auto result = Contest::execute(plan, context);
    Contest::destroy_context(context);
    
    REQUIRE(result.num_rows == 3);
    auto result_table = Table::from_columnar(result);
    
    std::vector<std::vector<Data>> ground_truth{
        {1, ""s},
        {2, std::monostate{}},
        {3, "x"s},
    };
    sort(result_table.table());
    REQUIRE(result_table.table() == ground_truth);
}

// Test 3: Multiple VARCHAR columns
TEST_CASE("Multiple VARCHAR columns with late materialization", "[late_materialization][multiple_varchar]") {
    Plan plan;
    plan.new_scan_node(0, {{0, DataType::INT32}, {1, DataType::VARCHAR}, {2, DataType::VARCHAR}});
    plan.new_scan_node(1, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    plan.new_join_node(true, 0, 1, 0, 0, 
        {{0, DataType::INT32}, {1, DataType::VARCHAR}, {2, DataType::VARCHAR}, {4, DataType::VARCHAR}});
    
    using namespace std::string_literals;
    std::vector<std::vector<Data>> data1{
        {1, "alpha"s, "beta"s},
        {2, "gamma"s, "delta"s},
    };
    std::vector<std::vector<Data>> data2{
        {1, "one"s},
        {2, "two"s},
    };
    std::vector<DataType> types1{DataType::INT32, DataType::VARCHAR, DataType::VARCHAR};
    std::vector<DataType> types2{DataType::INT32, DataType::VARCHAR};
    Table table1(std::move(data1), std::move(types1));
    Table table2(std::move(data2), std::move(types2));
    ColumnarTable input1 = table1.to_columnar();
    ColumnarTable input2 = table2.to_columnar();
    plan.inputs.emplace_back(std::move(input1));
    plan.inputs.emplace_back(std::move(input2));
    plan.root = 2;
    
    auto* context = Contest::build_context();
    auto result = Contest::execute(plan, context);
    Contest::destroy_context(context);
    
    REQUIRE(result.num_rows == 2);
    REQUIRE(result.columns.size() == 4);
    
    auto result_table = Table::from_columnar(result);
    std::vector<std::vector<Data>> ground_truth{
        {1, "alpha"s, "beta"s, "one"s},
        {2, "gamma"s, "delta"s, "two"s},
    };
    sort(result_table.table());
    REQUIRE(result_table.table() == ground_truth);
}

// Test 4: Long strings (0xffff/0xfffe handling)
TEST_CASE("Long strings in VARCHAR columns", "[late_materialization][long_strings]") {
    Plan plan;
    plan.new_scan_node(0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    plan.new_scan_node(1, {{0, DataType::INT32}});
    plan.new_join_node(true, 0, 1, 0, 0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    
    using namespace std::string_literals;
    // Create a string larger than typical page capacity (requires 0xffff/0xfffe handling)
    std::string long_str(5000, 'X');  // 5KB string
    std::vector<std::vector<Data>> data1{
        {1, long_str},
        {2, "short"s},
    };
    std::vector<std::vector<Data>> data2{
        {1}, {2},
    };
    std::vector<DataType> types1{DataType::INT32, DataType::VARCHAR};
    std::vector<DataType> types2{DataType::INT32};
    Table table1(std::move(data1), std::move(types1));
    Table table2(std::move(data2), std::move(types2));
    ColumnarTable input1 = table1.to_columnar();
    ColumnarTable input2 = table2.to_columnar();
    plan.inputs.emplace_back(std::move(input1));
    plan.inputs.emplace_back(std::move(input2));
    plan.root = 2;
    
    auto* context = Contest::build_context();
    auto result = Contest::execute(plan, context);
    Contest::destroy_context(context);
    
    REQUIRE(result.num_rows == 2);
    auto result_table = Table::from_columnar(result);
    
    // Verify the long string is preserved
    REQUIRE(std::holds_alternative<std::string>(result_table.table()[0][1]));
    REQUIRE(std::get<std::string>(result_table.table()[0][1]).size() == 5000);
    REQUIRE(std::get<std::string>(result_table.table()[0][1])[0] == 'X');
    REQUIRE(std::get<std::string>(result_table.table()[0][1])[4999] == 'X');
}

// Test 5: Large result sets (memory efficiency)
TEST_CASE("Large result set with late materialization", "[late_materialization][large]") {
    Plan plan;
    plan.new_scan_node(0, {{0, DataType::INT32}});
    plan.new_scan_node(1, {{0, DataType::INT32}});
    plan.new_join_node(true, 0, 1, 0, 0, {{0, DataType::INT32}, {1, DataType::INT32}});
    
    // Create tables with 1000 rows each
    std::vector<std::vector<Data>> data;
    for (int i = 0; i < 1000; ++i) {
        data.push_back({i});
    }
    std::vector<DataType> types{DataType::INT32};
    Table table(data, std::move(types));
    ColumnarTable table1 = table.to_columnar();
    ColumnarTable table2 = table.to_columnar();
    plan.inputs.emplace_back(std::move(table1));
    plan.inputs.emplace_back(std::move(table2));
    plan.root = 2;
    
    auto* context = Contest::build_context();
    auto result = Contest::execute(plan, context);
    Contest::destroy_context(context);
    
    REQUIRE(result.num_rows == 1000);
    REQUIRE(result.columns.size() == 2);
    
    // Verify first and last entries
    auto result_table = Table::from_columnar(result);
    REQUIRE(std::holds_alternative<int32_t>(result_table.table()[0][0]));
    REQUIRE(std::holds_alternative<int32_t>(result_table.table()[999][0]));
}

// Test 6: VARCHAR only in output (not join keys)
TEST_CASE("VARCHAR columns only in output, not join keys", "[late_materialization][varchar_output]") {
    Plan plan;
    plan.new_scan_node(0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    plan.new_scan_node(1, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    // Join on INT32 columns (0), select VARCHAR columns (1, 3) in output
    plan.new_join_node(true, 0, 1, 0, 0, {{1, DataType::VARCHAR}, {3, DataType::VARCHAR}});
    
    using namespace std::string_literals;
    std::vector<std::vector<Data>> data1{
        {1, "apple"s},
        {2, "banana"s},
        {3, "cherry"s},
    };
    std::vector<std::vector<Data>> data2{
        {1, "red"s},
        {2, "yellow"s},
        {3, "red"s},
    };
    std::vector<DataType> types{DataType::INT32, DataType::VARCHAR};
    Table table1(std::move(data1), types);
    Table table2(std::move(data2), types);
    ColumnarTable input1 = table1.to_columnar();
    ColumnarTable input2 = table2.to_columnar();
    plan.inputs.emplace_back(std::move(input1));
    plan.inputs.emplace_back(std::move(input2));
    plan.root = 2;
    
    auto* context = Contest::build_context();
    auto result = Contest::execute(plan, context);
    Contest::destroy_context(context);
    
    REQUIRE(result.num_rows == 3);
    REQUIRE(result.columns.size() == 2);
    REQUIRE(result.columns[0].type == DataType::VARCHAR);
    REQUIRE(result.columns[1].type == DataType::VARCHAR);
    
    auto result_table = Table::from_columnar(result);
    std::vector<std::vector<Data>> ground_truth{
        {"apple"s, "red"s},
        {"banana"s, "yellow"s},
        {"cherry"s, "red"s},
    };
    sort(result_table.table());
    REQUIRE(result_table.table() == ground_truth);
}

// Test 7: All NULL VARCHAR column
TEST_CASE("All NULL VARCHAR column", "[late_materialization][all_null]") {
    Plan plan;
    plan.new_scan_node(0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    plan.new_scan_node(1, {{0, DataType::INT32}});
    plan.new_join_node(true, 0, 1, 0, 0, {{0, DataType::INT32}, {1, DataType::VARCHAR}});
    
    using namespace std::string_literals;
    std::vector<std::vector<Data>> data1{
        {1, std::monostate{}},
        {2, std::monostate{}},
        {3, std::monostate{}},
    };
    std::vector<std::vector<Data>> data2{
        {1}, {2}, {3},
    };
    std::vector<DataType> types1{DataType::INT32, DataType::VARCHAR};
    std::vector<DataType> types2{DataType::INT32};
    Table table1(std::move(data1), std::move(types1));
    Table table2(std::move(data2), std::move(types2));
    ColumnarTable input1 = table1.to_columnar();
    ColumnarTable input2 = table2.to_columnar();
    plan.inputs.emplace_back(std::move(input1));
    plan.inputs.emplace_back(std::move(input2));
    plan.root = 2;
    
    auto* context = Contest::build_context();
    auto result = Contest::execute(plan, context);
    Contest::destroy_context(context);
    
    REQUIRE(result.num_rows == 3);
    auto result_table = Table::from_columnar(result);
    
    // All VARCHAR values should be NULL
    for (size_t i = 0; i < 3; ++i) {
        REQUIRE(std::holds_alternative<std::monostate>(result_table.table()[i][1]));
    }
}
