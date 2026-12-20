#include "search.h"
#include "core.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
constexpr int SEARCH_COUNT = 1000;
constexpr unsigned int RANDOM_SEED = 42;

std::int64_t MeasureLinear(const Table& iTable, const std::vector<int>& iKeys, std::int64_t& oChecksum)
{
    const auto start = std::chrono::steady_clock::now();
    const auto& rows = iTable.SelectAll();
    for (const int key : iKeys) {
        for (const auto& row : rows) {
            if (row.GetCell(0 /* key column */).GetInt() == key) {
                oChecksum += row.GetCell(0 /* key column */).GetInt();
                break;
            }
        }
    }
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
}

std::int64_t MeasureIndexed(const Table& iTable, const std::vector<int>& iKeys, std::int64_t& oChecksum)
{
    const auto start = std::chrono::steady_clock::now();
    for (const int key : iKeys) {
        const auto result = iTable.FindIndexedRows(0 /* key column */, Cell(key));
        if (!result || result->size() != 1) { throw std::runtime_error("Unexpected lookup result"); }
        oChecksum += iTable.SelectAll().at(result->front()).GetCell(0 /* key column */).GetInt();
    }
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
}
}

void RunSearchBenchmark()
{
    std::cout << "rows,searches,linear_ns_per_lookup,indexed_ns_per_lookup,speedup\n";
    for (const int count : {1000, 10000, 100000}) { // benchmark dataset sizes
        Table table("BENCHMARK");
        table.AddColumn(Column("ID", DataType::INT, true));
        for (int id = 0; id < count; ++id) {
            Row row;
            row.AddCell(Cell(id));
            table.InsertRow(row);
        }
        std::mt19937 generator(RANDOM_SEED);
        std::uniform_int_distribution<int> distribution(0, count - 1);
        std::vector<int> keys;
        keys.reserve(SEARCH_COUNT);
        for (int i = 0; i < SEARCH_COUNT; ++i) { keys.push_back(distribution(generator)); }
        // Warm both paths before measuring the same queries.
        std::int64_t linearChecksum = 0, indexedChecksum = 0;
        (void)MeasureLinear(table, keys, linearChecksum);
        (void)MeasureIndexed(table, keys, indexedChecksum);
        linearChecksum = 0;
        indexedChecksum = 0;
        const auto linear = MeasureLinear(table, keys, linearChecksum);
        const auto indexed = MeasureIndexed(table, keys, indexedChecksum);
        if (linearChecksum != indexedChecksum) { throw std::runtime_error("Lookup checksums differ"); }
        std::cout << count << ',' << SEARCH_COUNT << ',' << static_cast<double>(linear) / SEARCH_COUNT << ','
                  << static_cast<double>(indexed) / SEARCH_COUNT << ',' << static_cast<double>(linear) / indexed << '\n';
    }
}

int main()
{
    RunSearchBenchmark();
}
