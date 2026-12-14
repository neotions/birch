// Reproduce the footprint and CPU measurements in BIRCH_WEATHER_RESEARCH.md.
// Standalone research fixture. Only the optional sky comparison uses a GPU.
#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <string_view>

namespace {
using namespace birch;
constexpr int step = 16;
constexpr int side = kWeatherTile / step;
constexpr int tiles = 32;
constexpr WeatherState bank{39, {.26F, .60F, .18F}};
constexpr WeatherState overlap{39, {.53F, .60F, .36F}};
constexpr WeatherState full{39, {1, 1, 1}};

// From below, the union of the horizontal bottom faces is the exact vertical
// footprint. The finest cloud cell is 16 m and all edges are on that lattice.
void footprint(WeatherState state) {
    CloudLayer layer(state);
    std::vector<DrawVertex> vertices;
    std::array<int, 4> counts{};
    int empty{};
    for (int z = -tiles / 2; z < tiles / 2; ++z) {
        for (int x = -tiles / 2; x < tiles / 2; ++x) {
            const int left = x * kWeatherTile, top = z * kWeatherTile;
            std::array<int, side * side> mask{};
            vertices.clear();
            layer.append(vertices, {left + 320.F, 0, top + 320.F}, {0, 1, 0}, 450.F);
            for (std::size_t i = 0; i < vertices.size(); i += 6) {
                if (vertices[i].normal.y != -1.F)
                    continue;
                const auto a = vertices[i].position, b = vertices[i + 2].position;
                const int x0 = (static_cast<int>(std::min(a.x, b.x)) - left) / step;
                const int x1 = (static_cast<int>(std::max(a.x, b.x)) - left) / step;
                const int z0 = (static_cast<int>(std::min(a.z, b.z)) - top) / step;
                const int z1 = (static_cast<int>(std::max(a.z, b.z)) - top) / step;
                if (x0 < 0 || x1 > side || z0 < 0 || z1 > side)
                    continue; // Adjacent tiles are also in the output.
                const int type = a.y < 544 ? 0 : a.y < 672 ? 1 : 2;
                for (int row = z0; row < z1; ++row)
                    for (int col = x0; col < x1; ++col)
                        mask[row * side + col] |= 1 << type;
            }
            if (std::ranges::all_of(mask, [](int m) { return m == 0; }))
                ++empty;
            for (int bits : mask) {
                for (int type = 0; type < 3; ++type)
                    counts[type] += (bits >> type) & 1;
                counts[3] += bits != 0;
            }
        }
    }
    std::cout << "Footprint % (cumulus, stratus, cirrus, union)";
    for (int count : counts)
        std::cout << ' ' << 100.0 * count / (tiles * tiles * side * side);
    std::cout << "   empty tiles " << empty << '\n';
}

// No landscape or rain. Compare only existing inputs at a proposed eye point.
void sky(const std::filesystem::path &output) {
    std::filesystem::create_directories(output);
    Renderer renderer("Sky study", "engine/shaders", 768, 480, true);
    constexpr Vec3 eye{252, 31.6F, 165}, aim{-1, 0, 0};
    const auto capture = [&](const char *file, WeatherState weather, Atmosphere light) {
        std::vector<DrawVertex> vertices;
        CloudLayer(weather).append(vertices, eye, aim, 450, 78, 1.6F);
        renderer.draw({eye, eye + aim, 78, 450, 1, light}, {}, {}, {}, vertices);
        renderer.capture(output / file);
    };
    const auto fair = sample_atmosphere(16.75F, 1);
    capture("fair.bmp", {}, fair);
    capture("all-slots.bmp", full, fair);
    auto grey = sample_atmosphere(16.75F, 1, {.83F, .20F, 1.F});
    capture("gains.bmp", bank, grey);
    grey.horizon = {.30F, .38F, .42F, .02F};
    grey.zenith = {.16F, .21F, .27F, 0.F};
    grey.key[3] *= .04F;
    capture("bank.bmp", bank, grey);
}

// A synthetic horizontal sweep. Reuse the layer and output buffer after warmup.
void sweep(WeatherState state, float distance) {
    using Clock = std::chrono::steady_clock;
    CloudLayer layer(state);
    std::vector<DrawVertex> out;
    std::array<double, 360> times{};
    std::size_t total{}, peak{};
    for (int frame = -30; frame < static_cast<int>(times.size()); ++frame) {
        const Vec3 eye{630.F - 2.F * frame, 30.F, 300.F};
        out.clear();
        const auto begin = Clock::now();
        layer.append(out, eye, {1.F, .10F, 0.F}, distance, 78.F, 16.F / 9.F);
        const auto end = Clock::now();
        if (frame < 0)
            continue;
        times[frame] = std::chrono::duration<double, std::milli>(end - begin).count();
        total += out.size();
        peak = std::max(peak, out.size());
    }
    std::ranges::sort(times);
    std::cout << "range " << distance << "  vertices mean/peak " << double(total) / times.size()
              << ' ' << peak << "  ms p50/p95/p99/max " << times[179] << ' ' << times[341] << ' '
              << times[356] << ' ' << times.back() << '\n';
}
} // namespace

int main(int argc, char **argv) {
    if (argc == 3 && std::string_view{argv[1]} == "--sky") {
        sky(argv[2]);
        return 0;
    }
    std::cout << std::fixed << std::setprecision(4);
    std::cout << "Vertex bytes " << sizeof(birch::DrawVertex) << '\n';
    constexpr std::array states{birch::WeatherState{}, bank, overlap, full};
    constexpr std::array names{"default", "bank", "overlap", "full"};
    for (std::size_t i = 0; i < states.size(); ++i) {
        std::cout << names[i] << ' ';
        footprint(states[i]);
    }
    for (int run = 1; run <= 3; ++run) {
        for (float range : {450.F, 8192.F}) {
            for (std::size_t i = 0; i < states.size(); ++i) {
                std::cout << run << ' ' << names[i] << ' ';
                sweep(states[i], range);
            }
        }
    }
}
