#include "launch.hpp"
#include "birch/path.hpp"

#include <iostream>

int main(int argc, char **argv) {
    try {
        if (argc != 3)
            throw std::invalid_argument("Usage: birch_pack_cavern bake|verify PATH");
        const auto path = birch::path_from_utf8(argv[2]);
        const std::string_view command = argv[1];
        if (command == "bake") {
            if (path.has_parent_path())
                std::filesystem::create_directories(path.parent_path());
            std::cout << "Baking Dangerous Cavern" << std::endl;
            birch::write_world_pack(path, birch::WorldDefinition{dangerous_cavern::world()},
                {}, birch::PackedCoverage::complete, dangerous_cavern::packRevision);
        } else if (command != "verify") {
            throw std::invalid_argument("Unknown Dangerous Cavern pack command");
        }
        const auto info = birch::inspect_world_pack(path);
        const auto packed = dangerous_cavern::load(path);
        const birch::WorldDefinition authored{dangerous_cavern::world()};
        for (const auto waypoint : dangerous_cavern::trail_waypoints()) {
            const auto cells = waypoint / birch::kWorldVoxelSize;
            const auto x = static_cast<std::int64_t>(cells.x), z = static_cast<std::int64_t>(cells.z);
            const auto pa = packed.exterior_surface(x, z), au = authored.exterior_surface(x, z);
            if (pa.height != au.height || pa.color != au.color ||
                packed.ground_height(x,z) != authored.ground_height(x,z))
                throw std::runtime_error("Dangerous Cavern pack surface differs from authored trail");
            for (auto y = static_cast<std::int64_t>(cells.y)-2; y < static_cast<std::int64_t>(cells.y)+7; ++y)
                if (packed.material({x,y,z}) != authored.material({x,y,z}))
                    throw std::runtime_error("Dangerous Cavern pack occupancy differs from authored trail");
        }
        std::cout << "Dangerous Cavern pack: " << info.columns << " columns, " << info.fileBytes << " bytes\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Dangerous Cavern pack: " << error.what() << '\n';
        return 1;
    }
}
