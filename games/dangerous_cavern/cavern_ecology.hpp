#pragma once

#include "birch/world_scene.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace dangerous_cavern::ecology {
enum class Plant { veilFern, dripvine, slateRosette, rootbrush };
struct PlantPatch { Plant species; birch::CellCoord anchor; int spread = 3; };

namespace detail {
using birch::Color;
using birch::SceneBox;
constexpr Color stem{.26F,.35F,.19F,1}, leaf{.34F,.44F,.24F,1};
constexpr Color sage{.40F,.45F,.36F,1}, olive{.20F,.29F,.18F,1};
constexpr Color bark{.31F,.23F,.17F,1}, rust{.44F,.35F,.18F,1};
inline constexpr std::array fern{
    SceneBox{{0,.21F,0},{.052F,.42F,.054F},stem},
    SceneBox{{-.115F,.24F,0},{.20F,.039F,.075F},leaf},
    SceneBox{{-.237F,.27F,0},{.11F,.040F,.059F},sage},
    SceneBox{{.115F,.26F,.03F},{.19F,.039F,.08F},leaf},
    SceneBox{{.218F,.29F,.034F},{.105F,.038F,.062F},sage},
    SceneBox{{-.04F,.34F,-.085F},{.07F,.04F,.14F},leaf},
    SceneBox{{-.06F,.37F,-.18F},{.06F,.035F,.095F},sage},
    SceneBox{{.035F,.18F,.075F},{.082F,.041F,.16F},olive},
    SceneBox{{.061F,.21F,.19F},{.06F,.035F,.12F},leaf},
    SceneBox{{.011F,.429F,0},{.09F,.048F,.08F},sage},
};
inline constexpr std::array vine{
    SceneBox{{0,.149F,0},{.06F,.36F,.06F},stem},
    SceneBox{{-.09F,-.01F,.01F},{.24F,.047F,.052F},olive},
    SceneBox{{-.18F,-.17F,.02F},{.054F,.34F,.05F},stem},
    SceneBox{{-.26F,-.16F,.035F},{.17F,.069F,.105F},leaf},
    SceneBox{{-.147F,-.30F,-.014F},{.09F,.065F,.13F},sage},
    SceneBox{{.105F,.027F,0},{.26F,.054F,.049F},stem},
    SceneBox{{.21F,-.14F,-.011F},{.059F,.34F,.053F},olive},
    SceneBox{{.27F,-.10F,.02F},{.16F,.08F,.106F},leaf},
    SceneBox{{.16F,-.24F,-.04F},{.146F,.075F,.124F},leaf},
    SceneBox{{.233F,-.307F,-.012F},{.082F,.067F,.08F},sage},
};
inline constexpr std::array rosette{
    SceneBox{{0,.040F,0},{.28F,.080F,.30F},olive},
    SceneBox{{0,.108F,0},{.15F,.14F,.15F},stem},
    SceneBox{{-.138F,.084F,0},{.15F,.057F,.10F},sage},
    SceneBox{{.139F,.09F,.017F},{.17F,.054F,.078F},sage},
    SceneBox{{.016F,.078F,-.153F},{.11F,.052F,.16F},sage},
    SceneBox{{-.032F,.081F,.142F},{.097F,.061F,.18F},sage},
    SceneBox{{0,.191F,0},{.085F,.04F,.082F},rust},
};
inline constexpr std::array brush{
    SceneBox{{0,.056F,0},{.31F,.112F,.22F},bark},
    SceneBox{{-.16F,.12F,0},{.11F,.19F,.063F},bark},
    SceneBox{{-.216F,.24F,0},{.05F,.15F,.053F},rust},
    SceneBox{{-.103F,.202F,.065F},{.055F,.19F,.055F},stem},
    SceneBox{{-.089F,.318F,.096F},{.045F,.096F,.055F},sage},
    SceneBox{{.039F,.21F,-.076F},{.06F,.37F,.055F},bark},
    SceneBox{{.08F,.353F,-.091F},{.098F,.06F,.075F},rust},
    SceneBox{{.157F,.15F,.041F},{.072F,.264F,.059F},bark},
    SceneBox{{.197F,.302F,.058F},{.051F,.112F,.077F},rust},
    SceneBox{{.058F,.157F,.116F},{.062F,.206F,.061F},stem},
    SceneBox{{.074F,.28F,.14F},{.06F,.071F,.078F},sage},
};
struct Definition { std::string_view name; std::span<const SceneBox> model; float radius, height; bool overhead; };
inline constexpr std::array definitions{
    Definition{"Veil fern",fern,.29F,.47F,false},
    Definition{"Dripvine",vine,.34F,.35F,true},
    Definition{"Slate rosette",rosette,.25F,.21F,false},
    Definition{"Silt rootbrush",brush,.25F,.40F,false},
};

constexpr std::uint32_t hash(std::int64_t x, std::int64_t z, Plant species) noexcept {
    auto h=static_cast<std::uint32_t>(x)*0x9e3779b9U^static_cast<std::uint32_t>(z)*0x85ebca6bU^
        (static_cast<unsigned>(species)+1)*0xc2b2ae35U;
    h=(h^(h>>16U))*0x7feb352dU;
    return h^(h>>15U);
}
} // namespace detail

// Authored habitats use stable, rooted residents rather than scatter meshes.
// They receive light without emitting it; Foxfire uses its existing model.
template <typename MaterialAt>
void add_patch(std::vector<birch::SceneResident>& out, PlantPatch patch,
               MaterialAt&& materialAt, const birch::MaterialRegistry& materials) {
    using birch::CellCoord;
    const auto& def=detail::definitions[static_cast<unsigned>(patch.species)];
    const auto reach=std::clamp(patch.spread,0,8);
    const auto occupied=[&](CellCoord home) {
        return std::ranges::any_of(out,[&](const birch::SceneResident& p){return p.home==home;});
    };
    for (int dz=-reach;dz<=reach;++dz) for (int dx=-reach;dx<=reach;++dx) {
        if (dx*dx+dz*dz>reach*reach) continue;
        const auto x=patch.anchor.x+dx,z=patch.anchor.z+dz;
        if ((dx||dz)&&detail::hash(x,z,patch.species)%5U!=0U) continue;
        for (const auto dy:std::array{0,1,-1,2,-2,3,-3}) {
            const auto y=patch.anchor.y+dy;
            const CellCoord p{x,y,z};
            const auto anchor=materialAt(CellCoord{x,y+(def.overhead?1:-1),z});
            const auto adjacent=materialAt(CellCoord{x,y+(def.overhead?-1:1),z});
            if (materialAt(p)!=0||!materials[anchor].solid||adjacent!=0||occupied(p)) continue;
            out.push_back({.name=def.name,.home=p,.radius=def.radius,.height=def.height,
                           .model=def.model,.plant=true});
            break;
        }
    }
}
} // namespace dangerous_cavern::ecology
