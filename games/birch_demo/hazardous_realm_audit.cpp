// Standalone audit of authored content; no window, Jolt, or graphics device.
#include "hazardous_realm.hpp"
#include "birch/draw_vertex.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <exception>
#include <iostream>
#include <string_view>
#include <thread>
#include <vector>

namespace {

struct ColumnResult {
    std::size_t roots{}, bytes{}, faces{}, packedBytes{}, retainedBytes{};
    double sampleMs{}, meshMs{};
    std::exception_ptr error{};
};

void audit(birch_demo::RainforestDensity density) {
    using namespace birch;
    using Ms = std::chrono::duration<double, std::milli>;
    const auto begun = std::chrono::steady_clock::now();
    const auto provider = birch_demo::hazardous_realm(density);
    const WorldDefinition world{provider};
    const auto authoredMs = Ms(std::chrono::steady_clock::now() - begun).count();
    const auto bounds = world.bounds();
    const auto side = static_cast<int>((bounds.max.x - bounds.min.x) / kColumnWidth);
    const int count = side * side;
    std::vector<ColumnResult> results(static_cast<std::size_t>(count));
    std::atomic<int> cursor{};
    const auto compile = [&] {
        for (;;) {
            const auto i = cursor.fetch_add(1);
            if (i >= count)
                break;
            auto &result = results[static_cast<std::size_t>(i)];
            try {
                const auto column = build_column(world, {i % side, i / side});
                result.bytes = column.storage_bytes();
                result.roots = column.plants.size();
                result.retainedBytes = result.bytes;
                result.sampleMs = column.sample_ms;
                result.meshMs = column.mesh_ms;
                // Match the worker's simultaneous indexed + draw vertex and
                // section table lifetimes, not just the retained BuiltColumn.
                result.packedBytes = result.bytes + (column.sections.size() + 1) *
                    2 * sizeof(std::size_t);
                for (const auto &section : column.sections) {
                    result.faces += section.faceCount();
                    result.packedBytes += section.indices.size() * sizeof(DrawVertex);
                    // The runtime discards the indexed visual arrays after packing.
                    result.retainedBytes -= section.vertices.capacity() * sizeof(Vertex) +
                                            section.indices.capacity() * sizeof(std::uint32_t);
                }
            } catch (...) {
                result.error = std::current_exception();
            }
        }
    };
    std::vector<std::jthread> workers;
    for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency(), 1U, 8U); ++i)
        workers.emplace_back(compile);
    workers.clear();
    for (int i = 0; i < count; ++i) {
        if (const auto failure = results[static_cast<std::size_t>(i)].error) {
            std::cerr << "Column (" << i % side << ',' << i / side << "): ";
            std::rethrow_exception(failure);
        }
    }

    // Every sampled ray uses the same material and identity as a precise query,
    // including at both sides of selected storage boundaries.
    std::array<MaterialId, 128> ray{};
    for (int z = 512; z <= 704; z += 13)
        for (int x = 447; x <= 577; x += 17) {
            ray.fill(0);
            const auto sampled = provider->sample_column(x, z, ray);
            for (int y = 0; y < static_cast<int>(ray.size()); ++y)
                if (world.material({x, y, z}) != ray[static_cast<std::size_t>(y)])
                    throw std::runtime_error("precise cell and bulk sample disagree");
            if (sampled.plant && !world.plant_owner(sampled.plant->root,
                                                   world.material(sampled.plant->root)))
                throw std::runtime_error("sampled plant does not own its root voxel");
        }
    std::vector<double> work;
    std::size_t roots{}, faces{}, peakBytes{}, peakPackedBytes{}, retainedBytes{};
    int peak{}, peakPacked{};
    for (int i = 0; i < count; ++i) {
        const auto &result = results[static_cast<std::size_t>(i)];
        roots += result.roots;
        faces += result.faces;
        retainedBytes += result.retainedBytes;
        if (result.bytes > peakBytes) {
            peakBytes = result.bytes;
            peak = i;
        }
        if (result.packedBytes > peakPackedBytes) {
            peakPackedBytes = result.packedBytes;
            peakPacked = i;
        }
        work.push_back(result.sampleMs + result.meshMs);
    }
    if (peakPackedBytes > birch_demo::kHazardousColumnWorkerBytes)
        throw std::runtime_error("packed draw path exceeds Hazardous Realm's worker slot");
    std::ranges::sort(work);
    std::cout << "density=" << static_cast<int>(density) << " columns=" << count
              << " roots=" << roots << " exposed_faces=" << faces << " max_bytes=" << peakBytes
              << " peak_column=" << peak % side << ',' << peak / side
              << " all_retained_column_bytes=" << retainedBytes
              << " all_draw_vertex_bytes=" << faces * 6 * sizeof(DrawVertex)
              << " max_packed_bytes=" << peakPackedBytes
              << " peak_packed_column=" << peakPacked % side << ',' << peakPacked / side
              << " mount_ms=" << authoredMs << " workers=up_to_8"
              << " worker_column_p50_ms=" << work[work.size() / 2]
              << " worker_column_p95_ms=" << work[work.size() * 95 / 100] << '\n';
}

} // namespace

int main(int argc, char **argv) {
    try {
        auto density = birch_demo::RainforestDensity::dense;
        if (argc > 1 && std::string_view{argv[1]} == "12")
            density = birch_demo::RainforestDensity::light;
        if (argc > 1 && std::string_view{argv[1]} == "24")
            density = birch_demo::RainforestDensity::medium;
        audit(density);
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
