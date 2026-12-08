#include "../games/birch_demo/demo_worlds.hpp"
#include "birch/world_scene.hpp"
#include <bit>
#include <chrono>
#include <iostream>
#include <string_view>

namespace {
using namespace birch;
using namespace birch_demo;
std::uint64_t digest = 14695981039346656037ULL;
void hash(std::uint64_t value) {
    digest = (digest ^ value) * 1099511628211ULL;
}
void bits(float value) {
    hash(std::bit_cast<std::uint32_t>(value));
}
void vector(Vec3 v) {
    bits(v.x);
    bits(v.y);
    bits(v.z);
}
} // namespace

int main(int argc, char **argv) {
    const bool verify = argc == 2 && std::string_view(argv[1]) == "verify";
    DemoWorldDefinition w;
    // Time only the builder; the optional parity pass also reads every voxel
    // and hashes ordered mesh data. Compare builds with the same compiler.
    double sample = 0, mesh = 0;
    std::size_t sections = 0, vertices = 0, bytes = 0;
    for (int rep = 0; rep < (verify ? 1 : 3); ++rep)
        for (int z = 0; z < kWorldSceneBounds.max.z / kChunkSize; ++z)
            for (int x = 0; x < kWorldSceneBounds.max.x / kChunkSize; ++x) {
                auto c = build_column(w, {x, z});
                sample += c.sample_ms;
                mesh += c.mesh_ms;
                sections += c.sections.size();
                bytes += c.storage_bytes();
                for (const auto &s : c.sections)
                    vertices += s.vertices.size();
                if (!verify)
                    continue;
                hash(c.sections.size());
                for (const auto &chunk : c.chunks)
                    for (int y = 0; y < kChunkSize; ++y)
                        for (int iz = 0; iz < kChunkSize; ++iz)
                            for (int ix = 0; ix < kChunkSize; ++ix)
                                hash(chunk.at(ix, y, iz));
                for (const auto &s : c.sections) {
                    hash(static_cast<std::uint64_t>(s.section.x));
                    hash(static_cast<std::uint64_t>(s.section.y));
                    hash(static_cast<std::uint64_t>(s.section.z));
                    vector(s.origin);
                    for (const auto &v : s.vertices) {
                        vector(v.position);
                        vector(v.normal);
                        bits(v.color.r);
                        bits(v.color.g);
                        bits(v.color.b);
                        bits(v.color.a);
                        hash(v.material);
                    }
                    for (const auto i : s.indices)
                        hash(i);
                    for (const auto v : s.collisionVertices)
                        vector(v);
                    for (const auto i : s.collisionIndices)
                        hash(i);
                }
            }
    std::cout << "sample_ms=" << sample << " mesh_ms=" << mesh << " sections=" << sections
              << " vertices=" << vertices << " bytes=" << bytes << " digest=" << std::hex << digest
              << "\n";
}
