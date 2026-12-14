#include "knockwater_scene.hpp"
#include "birch/packed_world.hpp"
#include "birch/path.hpp"

#include <iostream>

int main(int argc, char **argv) {
    try {
        if (argc!=2) throw std::invalid_argument("Usage: birch_pack_dungeon PATH");
        const auto path=birch::path_from_utf8(argv[1]);
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
        using namespace dangerous_cavern::knockwater;
        const birch::WorldDefinition source{scene()};
        birch::write_world_pack(path,source,{},birch::PackedCoverage::complete,packRevision);
        const auto mounted=load_pack(path);
        for (unsigned i = 0; i < 5; ++i)
            for (const auto &edit : edits(source, i, true))
                if (mounted.material(edit.cell) != source.material(edit.cell))
                    throw std::runtime_error("Dungeon pack lost authored gate collision");
        const auto info=birch::inspect_world_pack(path);
        std::cout<<"Packed dungeon: "<<info.columns<<" columns, "<<info.fileBytes<<" bytes\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr<<"Dungeon pack: "<<error.what()<<'\n';
        return 1;
    }
}
