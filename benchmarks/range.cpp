#include "range.h"
#include "core.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
constexpr int SEARCH_COUNT = 1000;
constexpr unsigned RANDOM_SEED = 42;
using Clock = std::chrono::steady_clock;
std::int64_t Measure(const Table& iTable, const std::vector<int>& iKeys, const bool iIndexed, std::uint64_t& oChecksum)
{
    const auto start = Clock::now();
    for (const int key : iKeys) {
        if (iIndexed) {
            const auto result = iTable.FindIndexedRows(0 /* key column */, Cell(key));
            if (!result) { throw std::runtime_error("Missing B+ index"); }
            for (const int row : *result) { oChecksum += static_cast<unsigned>(row); }
        } else {
            for (int i = 0; i < iTable.GetRowCount(); ++i) {
                if (iTable.SelectAll()[i].GetCell(0 /* key column */).GetInt() == key) { oChecksum += static_cast<unsigned>(i); }
            }
        }
    }
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
}
}
void RunRangeBenchmark()
{
    std::cout << "rows,searches,build_ms,linear_ns_per_lookup,bplus_ns_per_lookup,speedup\n";
    for (const int count : {1000, 10000, 100000}) { // benchmark sizes
        Table table("BENCHMARK");
        table.AddColumn(Column("K", DataType::INT));
        for (int i = 0; i < count; ++i) {
            Row row; row.AddCell(Cell(i / 4 /* four duplicate keys */)); table.InsertRow(row);
        }
        table.CreateIndex(0 /* key column */, "IX");
        const auto start = Clock::now();
        (void)table.FindIndexedRows(0 /* key column */, Cell(0));
        const double build = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        std::mt19937 generator(RANDOM_SEED);
        std::uniform_int_distribution<int> distribution(0, (count - 1) / 4);
        std::vector<int> keys;
        for (int i = 0; i < SEARCH_COUNT; ++i) { keys.push_back(distribution(generator)); }
        std::uint64_t scanChecksum = 0, treeChecksum = 0;
        (void)Measure(table, keys, false, scanChecksum); (void)Measure(table, keys, true, treeChecksum);
        scanChecksum = treeChecksum = 0;
        const auto scan = Measure(table, keys, false, scanChecksum);
        const auto tree = Measure(table, keys, true, treeChecksum);
        if (scanChecksum != treeChecksum) { throw std::runtime_error("Lookup checksums differ"); }
        std::cout << count << ',' << SEARCH_COUNT << ',' << build << ',' << static_cast<double>(scan) / SEARCH_COUNT << ',' << static_cast<double>(tree) / SEARCH_COUNT << ',' << static_cast<double>(scan) / tree << '\n';
    }
}

int main()
{
    RunRangeBenchmark();
}
