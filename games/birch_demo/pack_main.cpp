#include "world_packs.hpp"
#include "birch/path.hpp"

int main(int argc, char *argv[]) {
    try {
        if (argc != 4)
            throw std::invalid_argument("Usage: birch_pack_worlds bake|verify DIRECTORY WORLD");
        const auto path = birch::path_from_utf8(argv[2]);
        const std::string_view command = argv[1];
        if (command == "bake")
            birch_demo::bake_demo_world_pack(path, argv[3]);
        else if (command == "verify")
            birch_demo::verify_demo_world_pack(path, argv[3]);
        else
            throw std::invalid_argument("Unknown pack command");
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Birch world pack: " << error.what() << '\n';
        return 1;
    }
}
