// Replay the production scheduler to completion at each position. No worker,
// rendering or pressure model. Feed the matching brook_column_census CSV on stdin.
#include "birch/chunk_streamer.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace {
using namespace birch;
using Costs = std::map<ColumnCoord, std::size_t>;
void replay(const Costs &cost, int radius, int cells, int extra, bool reverse) {
    ChunkStreamer policy({{0, 0, 0}, {2880, 576, 2880}}, {1, radius, radius + extra, cells});
    std::size_t bytes{}, peak{}, total{}, changes{}, burst{}, initial{}, count{};
    const auto step = [&](int x, int z) {
        for (const auto key : policy.moveObserver({kColumnWidth * x, 116, kColumnWidth * z}))
            bytes -= cost.at(key);
        std::size_t added{};
        while (const auto request = policy.takeRequest()) {
            bytes += cost.at(request->column);
            if (!policy.markResident(*request)) throw std::logic_error("unexpected stale ticket");
            ++added;
        }
        if (!total) initial = added;
        else {
            changes += added != 0;
            burst = std::max(burst, added);
        }
        total += added;
        peak = std::max(peak, bytes);
        ++count;
    };
    const auto start = std::chrono::steady_clock::now();
    if (reverse) {
        for (int i = 0; i < 81; ++i) step(19 + i % 2, 19 + i % 2);
    } else {
        for (int i = 0; i <= 80; ++i) step(2 + std::min(i, 80 - i), 22);
    }
    const auto time = std::chrono::steady_clock::now() - start;
    std::cout << (reverse ? "boundary" : "crossing") << ',' << radius << ',' << cells << ','
              << extra << ',' << count << ',' << initial << ',' << changes << ',' << burst << ',' << total << ','
              << peak / 1048576.0 << ',' << std::chrono::duration<double, std::milli>(time).count() << '\n';
}
} // namespace

int main() {
    Costs costs;
    std::string header;
    std::getline(std::cin, header);
    int x{}, z{};
    std::size_t cpu{}, draw{}, micros{};
    char sep{};
    while (std::cin >> x >> sep >> z >> sep >> cpu >> sep >> draw >> sep >> micros)
        costs[{x, z}] = cpu;
    if (costs.size() != 2025) return 1;
    std::cout << "route,radius,cells,extra,samples,initial,refills,max_burst,requests,peak_mib,replay_ms\n";
    for (int run = 0; run < 5; ++run)
        for (int radius : {4, 12, 24, 44})
            for (int cells : {64, 128, 256})
                for (int extra : {2, 4})
                    for (bool reverse : {false, true}) replay(costs, radius, cells, extra, reverse);
}
