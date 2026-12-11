#pragma once

#include "birch/packed_world.hpp"
#include "birch/world_scene.hpp"
#include "voxel_textures.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace dangerous_cavern::dungeon {
using birch::Aabb;
using birch::CellCoord;
using birch::Color;
using birch::Vec3;
inline constexpr birch::WorldBounds bounds{{0,0,0},{256,128,256}};
constexpr Vec3 at(int x,int y,int z) noexcept {
    constexpr auto m=birch::kWorldVoxelSize;
    return {(static_cast<float>(x)+.5F)*m,static_cast<float>(y)*m,(static_cast<float>(z)+.5F)*m};
}

namespace terrain {
struct Box {
    int x0,y0,z0,x1,y1,z1;
    constexpr bool covers(int x,int z) const noexcept { return x>=x0&&x<x1&&z>=z0&&z<z1; }
};
struct Stair {
    Box run;
    int begin,end;
    bool xAxis;
    [[nodiscard]] int floor(int x,int z) const noexcept {
        const int i=xAxis?x-run.x0:z-run.z0;
        const int length=xAxis?run.x1-run.x0:run.z1-run.z0;
        // Symmetric rounding matches the flat landing exactly at both ends.
        return static_cast<int>(std::lround(std::lerp(static_cast<float>(begin),
            static_cast<float>(end),static_cast<float>(i)/static_cast<float>(length-1))));
    }
};
constexpr Aabb box(Box b) noexcept {
    constexpr auto m=birch::kWorldVoxelSize;
    return {{static_cast<float>(b.x0)*m,static_cast<float>(b.y0)*m,static_cast<float>(b.z0)*m},
            {static_cast<float>(b.x1)*m,static_cast<float>(b.y1)*m,static_cast<float>(b.z1)*m}};
}
inline constexpr Box portalGate{221,82,54,222,93,64};
inline constexpr Box spillwayGate{170,29,172,171,39,183};
inline constexpr Box plungePool{104,14,105,137,22,139};
inline constexpr Box sideChannel{163,29,172,170,32,183};
// Deliberately one connected fracture rather than a chain of underground rooms.
// Solid ledges are overlaid after carving the full-height cavity.
inline constexpr std::array ledges{
    Box{31,91,95,47,106,128}, Box{46,91,74,76,112,151},
    Box{69,91,135,77,105,144},
    Box{115,29,164,143,46,192}, Box{136,29,151,164,52,198},
    Box{161,29,172,176,44,183}, Box{174,29,169,190,43,190},
    Box{174,53,124,213,81,163}, Box{184,53,120,206,70,131},
    Box{173,82,43,217,106,73}, Box{185,82,70,205,103,80},
    Box{213,82,54,229,96,64}, Box{222,82,47,247,100,72},
    Box{237,82,56,245,119,65}, Box{229,110,53,240,121,66}
};
inline constexpr std::array stairs{
    Stair{{177,0,160,190,0,190},53,29,false},
    Stair{{191,0,73,205,0,128},82,53,false},
};
inline constexpr std::array piers{
    Box{49,91,82,54,105,93}, Box{58,91,125,64,107,132},
    Box{142,29,163,149,41,176}, Box{153,29,186,158,43,191},
    Box{186,53,137,196,71,150}, Box{202,53,126,208,67,133},
    Box{186,82,52,194,99,60}, Box{200,82,65,206,99,71},
};
inline constexpr unsigned hash(int x,int z) noexcept {
    auto n=static_cast<unsigned>(x)*0x9e3779b1U^static_cast<unsigned>(z)*0x85ebca77U;
    n=(n^(n>>16U))*0x7feb352dU;
    return n^(n>>15U);
}
} // namespace terrain

inline constexpr Vec3 spawn=at(39,91,108),exit=at(34,91,113);
inline constexpr float spawnYaw=1.57079633F;
inline constexpr Vec3 ziplineStart=at(76,91,140),ziplineEnd=at(125,29,175);
inline constexpr Vec3 ziplineDrop=at(84,91,145);
inline constexpr Vec3 spillwayControl=at(159,29,170);
inline constexpr Vec3 liftStart=at(241,82,61),liftEnd=at(241,110,61),liftLanding=at(235,110,61);
inline constexpr Vec3 waterfallTop=at(118,116,122),waterfallFoot=at(118,22,122);
inline constexpr Aabb portalDoor=terrain::box(terrain::portalGate);
inline constexpr Aabb roomFive=terrain::box({222,81,47,247,108,72});
inline constexpr Vec3 portalThreshold=at(229,82,59);
struct Room { std::string_view name; Vec3 center,chest; Aabb approach; };
inline constexpr std::array rooms{
    Room{"Hanging Galleries",at(58,91,106),at(67,91,135),terrain::box({45,90,74,78,110,151})},
    Room{"Plunge Basin",at(153,29,174),at(158,29,182),terrain::box({114,28,151,164,45,198})},
    Room{"Split-Stone Ring",at(194,53,151),at(205,53,146),terrain::box({173,52,123,213,74,164})},
    Room{"Lantern Crown",at(202,82,62),at(210,82,47),terrain::box({172,81,43,217,103,79})}
};
inline constexpr std::array aqueductRoute{at(53,91,107),at(68,91,111),at(68,91,135),at(72,91,140)};
inline constexpr std::array cisternRoute{at(133,29,182),at(155,29,182),at(157,29,176),at(165,29,177)};
inline constexpr std::array quarryRoute{at(175,29,177),at(175,29,187),at(181,30,188),at(181,53,159),at(181,53,152),at(204,53,152)};
inline constexpr std::array upperRoute{at(199,53,152),at(199,53,131),at(199,82,73),at(197,82,62),at(209,82,62),at(213,82,59),at(217,82,59)};

struct Fixture { Vec3 position; float radius; Vec3 tint; bool lantern; };
inline constexpr std::array fixtures{
    Fixture{at(51,96,112),9.F,{1.35F,.92F,.56F},true},
    Fixture{at(57,99,94),8.F,{.63F,.99F,1.2F},false},
    Fixture{at(72,96,141),8.F,{1.5F,1.F,.55F},true},
    Fixture{at(118,96,122),15.F,{.35F,.80F,1.28F},false},
    Fixture{at(118,64,122),15.F,{.28F,.70F,1.12F},false},
    Fixture{at(118,28,122),13.F,{.40F,1.07F,1.27F},false},
    Fixture{at(128,34,174),10.F,{1.1F,.75F,.35F},true},
    Fixture{at(153,35,159),10.F,{.4F,1.05F,1.05F},false},
    Fixture{at(158,34,170),8.F,{1.4F,.85F,.42F},true},
    Fixture{at(182,46,171),7.F,{.56F,.58F,1.11F},false},
    Fixture{at(180,59,154),9.F,{1.21F,.84F,.52F},true},
    Fixture{at(199,59,138),11.F,{.7F,.58F,1.11F},false},
    Fixture{at(198,71,98),9.F,{1.3F,.70F,.33F},true},
    Fixture{at(186,88,60),11.F,{.64F,.52F,1.25F},false},
    Fixture{at(212,89,57),11.F,{1.25F,.73F,.44F},true},
    Fixture{at(221,89,60),12.F,{.85F,.43F,1.46F},false},
    Fixture{at(235,89,59),9.F,{.62F,.49F,1.18F},false},
    Fixture{at(239,113,61),7.F,{1.10F,.75F,.42F},true}
};


inline constexpr std::array foxfire_shelves{
    birch::SceneBox{{0,.1F,0},{.07F,.20F,.07F},{.29F,.43F,.29F,1}},
    birch::SceneBox{{-.10F,.19F,0},{.22F,.05F,.12F},{.37F,.53F,.38F,1},1},
    birch::SceneBox{{.11F,.23F,.03F},{.24F,.055F,.13F},{.50F,.60F,.39F,1},-1}
};

class DungeonScene final : public birch::WorldSceneProvider {
    using MaterialId=birch::MaterialId;
    using Column=std::array<MaterialId,128>;
  public:
    DungeonScene() {
        using birch_demo::VoxelTexture;
        const auto add=[&](std::string id,Color tint,birch::VoxelTextureLayer tile,
                           bool solid=true,bool liquid=false) {
            return materials_.add({"cavern:vertical-"+id,tint,solid,true,liquid,tile});
        };
        rock_=add("bedrock",{.24F,.267F,.285F,1},CavernTexture::dampStone);
        seam_=add("mineral",{.40F,.49F,.49F,1},CavernTexture::dampStone);
        brick_=add("masonry",{.31F,.346F,.33F,1},VoxelTexture::stone);
        oak_=add("oak",{.41F,.293F,.19F,1},VoxelTexture::deck);
        gate_=add("sealed-iron",{.28F,.21F,.33F,1},VoxelTexture::stone);
        trim_=add("bronze-trim",{.56F,.42F,.32F,1},VoxelTexture::stone);
        water_=add("water",{.13F,.31F,.37F,.66F},0,false,true);
        constexpr std::array patches{
            std::array{49,91,102},std::array{70,91,126},std::array{129,29,185},
            std::array{152,29,156},std::array{178,53,146},std::array{210,53,151},
            std::array{180,82,62},std::array{211,82,69}
        };
        for (const auto &p:patches) for (int dz=-4;dz<=4;++dz) for (int dx=-4;dx<=4;++dx) {
            if (dx*dx+dz*dz>18||terrain::hash(p[0]+dx,p[2]+dz)%5U!=0) continue;
            const CellCoord home{p[0]+dx,p[1],p[2]+dz};
            if (material(home)!=0||!materials_[material({home.x,home.y-1,home.z})].solid) continue;
            residents_.push_back({.name=p[1]==29?"Foxfire shelves":"Cave polypody",.home=home,
                                  .radius=.16F,.height=.28F,.model=foxfire_shelves,.plant=true});
        }
        const auto resident=[&](std::string_view name,CellCoord a,CellCoord b,
                                std::span<const birch::SceneBox> model,float hop) {
            if (birch::columnOf(a)!=birch::columnOf(b)||material(a)!=0||material(b)!=0) return;
            residents_.push_back({.name=name,.home=a,.destination=b,.radius=.16F,.height=.18F,
                .model=model,.travelTicks=384,.pauseTicks=190U+terrain::hash(static_cast<int>(a.x),static_cast<int>(a.z))%180U,
                .hopHeight=hop,.strideTicks=22});
        };
        resident("Little brown bat",{69,103,93},{77,103,97},bat_,.76F);
        resident("Little brown bat",{111,75,117},{122,75,125},bat_,.68F);
        resident("Spring salamander",{133,29,185},{140,29,188},salamander_,0.F);
        resident("Spring salamander",{204,53,148},{209,53,154},salamander_,0.F);
    }
    [[nodiscard]] birch::WorldBounds bounds() const noexcept override { return dungeon::bounds; }
    [[nodiscard]] birch::SceneBiome biome() const noexcept override { return {"dangerous-cavern-dungeon","Dangerous Cavern"}; }
    [[nodiscard]] const birch::MaterialRegistry &materials() const noexcept override { return materials_; }
    [[nodiscard]] Vec3 spawn() const noexcept override { return dungeon::spawn; }
    [[nodiscard]] MaterialId deep_material() const noexcept override { return rock_; }
    [[nodiscard]] bool show_weather_hud() const noexcept override { return false; }
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept override { return 0.F; }
    [[nodiscard]] birch::AtmosphereLighting atmosphere_lighting() const noexcept override { return {.35F,.055F,0.F}; }
    [[nodiscard]] birch::TerrainPresentation terrain_presentation() const noexcept override { return {256,false}; }
    [[nodiscard]] std::span<const birch::SceneResident> residents() const noexcept override { return residents_; }
    [[nodiscard]] std::span<const birch::SoundSource> shore_sounds() const noexcept override { return audio_; }
    [[nodiscard]] birch::SceneColumnSample sample_column(std::int64_t x,std::int64_t z,
                                                        std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto c=column(static_cast<int>(x),static_cast<int>(z));
        std::copy_n(c.begin(),std::min(c.size(),cells.size()),cells.begin());
        return {124,{}};
    }
    [[nodiscard]] MaterialId material(CellCoord p) const override {
        if (!bounds().contains(p)) return 0;
        return column(static_cast<int>(p.x),static_cast<int>(p.z))[static_cast<std::size_t>(p.y)];
    }
    [[nodiscard]] birch::DistantSurface navigation_surface(std::int64_t x,std::int64_t z) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto c=column(static_cast<int>(x),static_cast<int>(z));
        for (int y=116;y>=24;--y) {
            const auto m=c[static_cast<std::size_t>(y)],below=c[static_cast<std::size_t>(y-1)];
            if (m==water_) return {y+1,materials_[water_].color};
            if (!m&&below&&below!=water_&&c[static_cast<std::size_t>(y+3)]==0)
                return {y,materials_[below].color};
        }
        return {0,{.10F,.10F,.13F,1}};
    }
    [[nodiscard]] birch::DistantSurface exterior_surface(std::int64_t x,std::int64_t z) const override {
        return bounds().contains({x,0,z}) ? birch::DistantSurface{124,materials_[rock_].color} :
                                           birch::DistantSurface{};
    }
    [[nodiscard]] int pond_depth(std::int64_t x,std::int64_t z) const noexcept override {
        if (!bounds().contains({x,0,z})) return 0;
        const auto c=column(static_cast<int>(x),static_cast<int>(z));
        return static_cast<int>(std::count(c.begin(),c.end(),water_));
    }
    [[nodiscard]] birch::SoundCue step_sound(MaterialId id) const noexcept override {
        if (id==oak_) return birch::SoundCue::wood;
        if (id==water_) return birch::SoundCue::wet;
        return birch::SoundCue::gravel;
    }
  private:
    [[nodiscard]] Column column(int x,int z) const noexcept {
        using namespace terrain;
        Column c{};
        std::fill_n(c.begin(),124,rock_);
        const auto fill=[&](int lo,int hi,MaterialId m) {std::fill(c.begin()+lo,c.begin()+hi,m);};
        const auto paint=[&](Box b,MaterialId m) {if (b.covers(x,z)) fill(b.y0,b.y1,m);};
        const float dx=(static_cast<float>(x)-121.F)/79.F;
        const float dz=(static_cast<float>(z)-119.F)/71.F;
        const auto ripple=.045F*std::sin(.18F*x+.095F*z)+.037F*std::sin(.22F*z-.09F*x);
        const float ring=dx*dx+dz*dz+ripple;
        if (ring<1.F) {
            const auto roof=std::clamp(120-static_cast<int>(15.F*ring)+
                static_cast<int>(3.F*std::sin(.19F*x)*std::cos(.14F*z)),102,123);
            const auto bed=13+static_cast<int>(7.F*ring);
            fill(bed,roof,0);
            if (ring>.82F) {
                const auto rib=static_cast<int>(hash(x/4,z/4)%16U);
                fill(roof-rib,roof+1,seam_);
                fill(bed,bed+static_cast<int>(hash(x/3,z/3)%7U),seam_);
            }
        }
        // Two irregular flowstone formations rise from the floor rather
        // than repeating the square supports of the built paths.
        auto flowstone=[&](int cx,int cz,int base,int height,int radius) {
            const int ux=x-cx,uz=z-cz;
            const int radial=ux*ux+uz*uz;
            if (radial>=radius*radius) return;
            const float shape=1.F-static_cast<float>(radial)/static_cast<float>(radius*radius);
            const auto tip=base+static_cast<int>(static_cast<float>(height)*shape)
                +static_cast<int>(hash(x,z)%3U);
            if (tip>base) {
                fill(base,tip,rock_);
                for (int y=base+2;y<tip;y+=7)
                    if ((x+z+y)%6<4) fill(y,std::min(y+2,tip),seam_);
            }
        };
        flowstone(86,103,15,64,11);
        flowstone(153,93,15,49,13);
        flowstone(105,147,15,27,8);
        // The plunge pool is in a separate low catch basin. Its bed is solid
        // and its moving spray never changes swimming or crossing rules.
        const auto poolX=(static_cast<float>(x)-119.F)/16.F;
        const auto poolZ=(static_cast<float>(z)-122.F)/17.F;
        if (plungePool.covers(x,z)&&poolX*poolX+poolZ*poolZ<1.F) {
            fill(13,14,brick_);
            fill(14,22,water_);
        }
        for (const auto b:ledges) if (b.covers(x,z)) {
            const int depth=3+static_cast<int>(hash(x/3,z/4)%5U);
            fill(b.y0-depth,b.y0-1,rock_);
            fill(b.y0-1,b.y0,brick_);
            fill(b.y0,b.y1,0);
        }
        // The boarding block has no lip in the swept direction. Past its
        // last grounded cell, the trajectory descends diagonally into air.
        paint({70,90,135,77,91,144},oak_);
        paint({121,28,170,131,29,181},oak_);
        // The wheel controls a solid grille on a narrow service crossing.
        // The route stays behind the grille until Birch commits the edit.
        paint({164,29,165,172,45,172},rock_);
        paint({164,29,183,172,45,190},rock_);
        paint({170,39,172,171,52,183},rock_);
        for (const auto &step:stairs) if (step.run.covers(x,z)) {
            const int y=step.floor(x,z);
            fill(y-3,y-1,rock_);
            fill(y-1,y,brick_);
            fill(y,y+10,0);
        }
        for (const auto b:piers) paint(b,seam_);
        paint(spillwayGate,gate_);
        if (portalGate.covers(x,z)) for(int y=portalGate.y0;y<portalGate.y1;++y) {
            const auto frame=z==portalGate.z0||z==portalGate.z1-1||y==portalGate.y0||
                             y==portalGate.y1-1||std::abs(z-59)+std::abs(y-87)==3;
            c[static_cast<std::size_t>(y)]=frame?trim_:gate_;
        }
        return c;
    }
    birch::MaterialRegistry materials_;
    MaterialId rock_{},seam_{},brick_{},oak_{},gate_{},trim_{},water_{};
    std::vector<birch::SceneResident> residents_;

    static constexpr std::array bat_{
        birch::SceneBox{{0,.075F,0},{.10F,.12F,.18F},{.32F,.23F,.20F,1}},
        birch::SceneBox{{-.14F,.081F,0},{.23F,.048F,.15F},{.40F,.27F,.23F,1},1},
        birch::SceneBox{{.14F,.081F,0},{.23F,.048F,.15F},{.40F,.27F,.23F,1},-1}
    };
    static constexpr std::array salamander_{
        birch::SceneBox{{0,.06F,0},{.091F,.077F,.23F},{.48F,.31F,.13F,1}},
        birch::SceneBox{{0,.07F,.14F},{.11F,.081F,.10F},{.61F,.42F,.17F,1}},
        birch::SceneBox{{.016F,.025F,-.15F},{.047F,.040F,.16F},{.56F,.33F,.13F,1}},
        birch::SceneBox{{.052F,.027F,.04F},{.10F,.035F,.06F},{.52F,.32F,.14F,1},-1}
    };
    static constexpr std::array audio_{
        birch::SoundSource{51,at(118,25,122),birch::SoundCue::drop,.45F},
        birch::SoundSource{52,at(120,57,122),birch::SoundCue::shore,.30F},
        birch::SoundSource{53,at(158,30,172),birch::SoundCue::creek,.30F}
    };
};

inline std::shared_ptr<const birch::WorldSceneProvider> scene() {
    static const auto source=std::make_shared<const DungeonScene>();
    return source;
}
inline constexpr std::string_view packName="cavern-vertical.birchpack";
inline constexpr std::uint64_t packRevision=3U;
inline birch::WorldDefinition load_pack(const std::filesystem::path &path) {
    return birch::mount_world_pack(path,birch::WorldDefinition{scene()},
                                  birch::PackedCoverage::complete,packRevision);
}
inline std::vector<birch::VoxelEdit> gate_edits(terrain::Box b) {
    std::vector<birch::VoxelEdit> edits;
    const auto authored=scene();
    for (int y=b.y0;y<b.y1;++y) for (int z=b.z0;z<b.z1;++z) for (int x=b.x0;x<b.x1;++x) {
        const CellCoord cell{x,y,z};
        edits.push_back({cell,0,authored->material(cell)});
    }
    return edits;
}
inline std::vector<birch::VoxelEdit> portal_edits() { return gate_edits(terrain::portalGate); }

inline std::optional<birch::LightingVolume> lighting(Vec3 eye,
    std::optional<birch::PointLight> cast={}) noexcept {
    // Keep unlit rock dark without reducing authored lamps or carried light.
    birch::LightingVolume result{terrain::box({0,0,0,256,128,256}),.10F};
    std::array<float,2> weights{};
    for (const auto &f:fixtures) {
        const float w=1.F-birch::length(f.position-eye)/(f.radius+1.F);
        if (w<=weights[1]) continue;
        const auto light=birch::PointLight{f.position,f.radius,f.tint*std::clamp(w*3.F,0.F,1.F)};
        if (w>weights[0]) {
            weights[1]=weights[0];
            result.lights[1]=result.lights[0];
            weights[0]=w;
            result.lights[0]=light;
        } else {
            weights[1]=w;
            result.lights[1]=light;
        }
    }
    if (cast) result.lights[1]=*cast;
    return result;
}
} // namespace dangerous_cavern::dungeon
