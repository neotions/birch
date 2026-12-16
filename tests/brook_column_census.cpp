// Stream CSV rather than retaining a whole world's meshes just to measure them.
#include "../games/dangerous_cavern/world.hpp"
#include "birch/draw_vertex.hpp"
#include <chrono>
#include <iostream>

int main() {
    using namespace birch;
    const WorldDefinition world(dangerous_cavern::world());
    const auto bounds = world.bounds();
    std::cout << "x,z,storage_bytes,draw_bytes,build_us\n";
    for (auto z = bounds.min.z; z < bounds.max.z; z += kColumnWidth)
        for (auto x = bounds.min.x; x < bounds.max.x; x += kColumnWidth) {
            const auto key = columnOf({x, 0, z});
            const auto start = std::chrono::steady_clock::now();
            const auto column = build_column(world, key, 48U << 20);
            const auto elapsed = std::chrono::steady_clock::now() - start;
            std::size_t bytes{};
            for (const auto &mesh : column.sections)
                bytes += mesh.indices.size() * sizeof(DrawVertex);
            std::cout << key.x << ',' << key.z << ',' << column.storage_bytes() << ',' << bytes
                      << ',' << std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count() << '\n';
        }
}
