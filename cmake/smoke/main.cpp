#include <Jolt/Jolt.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <iostream>
#include <sol/sol.hpp>
#include <yaml-cpp/yaml.h>
int main(int, char **) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    auto n = YAML::Load("value: 7");
    lua["value"] = n["value"].as<int>();
    auto r = lua.safe_script("return value + 1");
    if (!r.valid() || r.get<int>() != 8)
        return 1;
    std::cout << "SDL " << SDL_GetVersion() << ", Lua " << LUA_VERSION
              << ", sol2 and YAML verified\n";
    return 0;
}
