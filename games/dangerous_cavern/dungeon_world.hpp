#pragma once

#include "voxel_textures.hpp"
#include "birch/world_scene.hpp"
#include "birch/packed_world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace dangerous_cavern::dungeon {
using birch::Aabb;
using birch::CellCoord;
using birch::Color;
using birch::Vec3;

// A cell-coordinate map so geometry, mounts, encounters and tests use the
// same authored anchors. Positive x is the opening direction on entry.
inline constexpr birch::WorldBounds bounds{{0,0,0},{320,128,192}};
constexpr Vec3 at(int x,int y,int z) noexcept {
    return {static_cast<float>(x)*birch::kWorldVoxelSize + birch::kWorldVoxelSize*.5F,
            static_cast<float>(y)*birch::kWorldVoxelSize,
            static_cast<float>(z)*birch::kWorldVoxelSize + birch::kWorldVoxelSize*.5F};
}
inline constexpr Vec3 spawn=at(15,68,85), exit=at(10,68,85);
inline constexpr float spawnYaw=1.57079633F;
inline constexpr Vec3 ziplineStart=at(85,62,85), ziplineEnd=at(127,56,85);
// Both controls flank the main approach, on the supported boarding deck.
inline constexpr Vec3 jammedPulley=at(83,62,88), winch=at(84,62,81);
inline constexpr Vec3 pulleyHandle=jammedPulley+Vec3{0.F,1.17F,0.F};
inline constexpr Vec3 winchHandle=winch+Vec3{0.F,1.05F,0.F};
inline constexpr Aabb portalDoor{{274*birch::kWorldVoxelSize,64*birch::kWorldVoxelSize,99*birch::kWorldVoxelSize},
                                {275*birch::kWorldVoxelSize,73*birch::kWorldVoxelSize,108*birch::kWorldVoxelSize}};
inline constexpr Aabb roomFive{at(278,60,84),at(315,105,122)};
inline constexpr Vec3 portalThreshold=at(288,66,103);
struct Room {
    std::string_view name;
    Vec3 center;
    Vec3 chest;
    Aabb approach;
};
inline constexpr std::array rooms{
    Room{"Root Hall", at(49,61,85), at(61,61,91), {at(29,57,73),at(66,80,98)}},
    Room{"Split Gorge",at(144,56,85),at(151,56,95), {at(129,52,74),at(155,78,99)}},
    Room{"Flooded Gallery",at(196,70,76),at(207,70,75), {at(170,50,62),at(212,90,116)}},
    Room{"Broken Vault",at(243,54,116),at(258,54,125), {at(222,49,98),at(264,86,135)}},
};

namespace terrain {
using birch::MaterialId;
struct Basin { int x,z,sx,sz,y,h; float shear; };
// Each landmark combines anisotropic spaces with a different dominant axis;
// irregular shelf profiles are bounded surface detail, not navigation noise.
inline constexpr std::array basins{
    Basin{45,86,24,16,61,22,-.18F}, Basin{51,77,15,12,61,15,.11F},
    Basin{98,85,34,14,30,53,.12F}, Basin{102,93,16,30,29,57,.10F},
    Basin{143,86,16,20,56,25,-.18F}, Basin{143,98,10,11,56,15,.19F},
    Basin{175,94,19,20,50,36,.28F}, Basin{190,96,18,23,48,39,-.38F},
    Basin{196,76,21,15,70,24,-.24F}, Basin{207,80,10,13,70,22,.17F},
    Basin{242,119,24,21,54,38,-.38F}, Basin{241,106,20,10,54,25,.22F},
    Basin{253,132,14,9,54,23,-.37F},
    Basin{297,103,17,17,66,32,.18F}, Basin{303,104,10,11,66,25,.15F},
};
struct Way { int x,y,z; };
struct Lane { Way a,b; int radius,head; };
inline constexpr std::array lanes{
    Lane{{6,68,85},{25,68,85},5,9}, Lane{{25,68,85},{41,61,88},5,11},
    Lane{{41,61,88},{61,61,85},5,10},Lane{{61,61,85},{75,62,85},5,11},
    Lane{{75,62,85},{86,62,85},5,11},
    // The old service stair returns along the back of the fault. The
    // near-bank stair ends at a short drop onto the zipline deck.
    Lane{{83,68,92},{92,63,104},4,9}, Lane{{92,63,104},{105,58,113},4,9},
    Lane{{105,58,113},{116,54,112},4,9}, Lane{{116,54,112},{126,54,104},4,9},
    Lane{{126,54,104},{137,56,96},4,9}, Lane{{137,56,96},{139,56,88},4,9},
    Lane{{126,56,85},{151,56,85},6,12},
    Lane{{151,56,85},{160,55,89},5,10}, Lane{{160,55,89},{174,52,100},5,12},
    // The high shelf is approached via a switchback around the pool instead
    // of a uniform upward tunnel. The center of the basin remains submerged.
    Lane{{174,52,100},{175,54,110},5,11}, Lane{{175,54,110},{191,59,117},5,12},
    Lane{{191,59,117},{205,64,111},5,11}, Lane{{205,64,111},{210,66,97},5,11},
    Lane{{210,66,97},{204,69,86},5,10}, Lane{{204,69,86},{196,70,76},5,10},
    Lane{{196,70,76},{210,70,75},5,10}, Lane{{210,70,75},{222,64,82},5,11},
    Lane{{222,64,82},{228,59,94},5,12}, Lane{{228,59,94},{235,54,110},5,12},
    Lane{{235,54,110},{252,54,119},6,13}, Lane{{252,54,119},{262,56,116},5,11},
    Lane{{262,56,116},{268,61,109},5,11}, Lane{{268,61,109},{272,64,103},4,10},
    Lane{{272,64,103},{276,64,103},4,10}, Lane{{276,64,103},{285,66,103},4,10},
    Lane{{285,66,103},{301,66,103},5,14},
};
constexpr int abs_i(int value) noexcept { return value<0?-value:value; }
constexpr bool in(int x,int z,int x0,int x1,int z0,int z1) noexcept {
    return x>=x0&&x<=x1&&z>=z0&&z<=z1;
}
constexpr std::uint32_t hash(int x,int z) noexcept {
    auto h=static_cast<std::uint32_t>(x)*0x9e3779b1U ^ static_cast<std::uint32_t>(z)*0x85ebca77U;
    h=(h^(h>>16U))*0x7feb352dU;
    return h^(h>>15U);
}
struct Cut { int lo{},hi{}; bool path{}; };
constexpr float square(float v) { return v*v; }
constexpr int water_y(int x) noexcept { return x<128?31:52; }
constexpr bool wet_footprint(int x,int z) noexcept {
    if (x<128) return in(x,z,89,123,70,107)&&abs_i(x-(100+(z-85)/5))<8;
    return square(static_cast<float>(x-185)/17.F)+square(static_cast<float>(z-96)/16.F)<1.F;
}
inline Cut cut(int x,int z) noexcept {
    Cut s{};
    s.lo=128;
    for (const auto &b:basins) {
        if (abs_i(x-b.x)>b.sx+8||abs_i(z-b.z)>b.sz+7) continue;
        const float dz=static_cast<float>(z-b.z);
        const float dx=static_cast<float>(x-b.x)+dz*b.shear;
        const float r=square(dx/static_cast<float>(b.sx))+square(dz/static_cast<float>(b.sz));
        const int ribs=static_cast<int>(hash(x/5,z/5)%5U)-2;
        if (r>1.F+static_cast<float>(ribs)*.035F) continue;
        const auto lip=std::max(0.F,r-.69F);
        const int grade=b.y+static_cast<int>(lip*8.F);
        const int ceiling=b.y+b.h-static_cast<int>(r*static_cast<float>(b.h-9)*.55F)+ribs;
        if (grade<s.lo) s.lo=grade;
        if (ceiling>s.hi) s.hi=ceiling;
    }
    // Keep the traversable spine level across its width. Choose nearest
    // alignment at a bend so shoulders cannot create an isolated high lip.
    float best=1e10F;
    int walk=0;
    for (const auto &l:lanes) {
        if (!in(x,z,std::min(l.a.x,l.b.x)-l.radius,std::max(l.a.x,l.b.x)+l.radius,
                  std::min(l.a.z,l.b.z)-l.radius,std::max(l.a.z,l.b.z)+l.radius)) continue;
        const float px=static_cast<float>(x-l.a.x),pz=static_cast<float>(z-l.a.z);
        const float dx=static_cast<float>(l.b.x-l.a.x),dz=static_cast<float>(l.b.z-l.a.z);
        const auto t=std::clamp((px*dx+pz*dz)/(dx*dx+dz*dz),0.F,1.F);
        const auto d=square(px-t*dx)+square(pz-t*dz);
        if (d>static_cast<float>(l.radius*l.radius)) continue;
        const auto along=std::clamp(abs_i(l.b.x-l.a.x)>abs_i(l.b.z-l.a.z)?px/dx:pz/dz,0.F,1.F);
        const auto y=static_cast<int>(std::lround(std::lerp(static_cast<float>(l.a.y),static_cast<float>(l.b.y),along)));
        if (d<best) {
            best=d;
            walk=y;
        }
        s.hi=std::max(s.hi,y+l.head);
    }
    if (best<1e10F) {
        s.lo=walk;
        s.path=true;
    }
    // The mount needs dry terminal decks and empty space over the ravine.
    if (in(x,z,80,86,80,90)) s={62,std::max(78,s.hi),true};
    if (in(x,z,126,133,79,91)) s={56,std::max(75,s.hi),true};
    if (in(x,z,87,125,80,90)) s={29,std::max(83,s.hi),false};
    // Narrow the last doorway to match its actual collision box; a wide
    // procedural cavity here could silently bypass the four-key gate.
    if (in(x,z,274,274,0,191)) return in(x,z,274,274,99,107)?Cut{64,73,true}:Cut{};
    // Dry pads authored at the actual encounter and chest coordinates.
    if (in(x,z,56,64,88,94)) s={61,std::max(74,s.hi),true};
    if (in(x,z,147,154,92,98)) s={56,std::max(68,s.hi),true};
    if (in(x,z,202,211,71,79)) s={70,std::max(83,s.hi),true};
    if (in(x,z,253,261,122,129)) s={54,std::max(70,s.hi),true};
    constexpr std::array pads{
        Way{45,61,82},Way{56,61,81},Way{49,61,93},
        Way{139,56,78},Way{151,56,82},Way{139,56,94},
        Way{189,70,72},Way{199,70,68},Way{201,70,83},
        Way{234,54,112},Way{243,54,104},Way{251,54,113},Way{238,54,125},Way{249,54,130}
    };
    for (const auto &p:pads) {
        if (in(x,z,p.x-3,p.x+3,p.z-3,p.z+3))
            s={p.y,std::max(s.hi,p.y+11),true};
    }
    if (s.hi<=s.lo) return {};
    // A dry cell touching water reaches its surface. The basin can never
    // produce a vertical free face or an unsupported water sheet at its edge.
    if (!s.path&&!wet_footprint(x,z)) s.lo=std::max(s.lo,water_y(x));
    if (s.hi<=s.lo) return {};
    return s;
}

struct Palette {
    birch::MaterialRegistry registry;
    MaterialId granite,wet,slate,grit,moss,root,oak,brick,calcite,water,doorWood,doorIron;
    Palette() {
        using birch_demo::VoxelTexture;
        const auto add=[&](std::string_view id,Color color,birch::VoxelTextureLayer tile,bool solid=true,bool liquid=false) {
            return registry.add({"cavern:dungeon-"+std::string(id),color,solid,true,liquid,tile});
        };
        granite=add("granite",{.47F,.36F,.30F,1.F},VoxelTexture::stone);
        wet=add("damp-granite",{.28F,.32F,.33F,1.F},CavernTexture::dampStone);
        slate=add("basalt-seam",{.21F,.23F,.30F,1.F},CavernTexture::dampStone);
        grit=add("ground",{.34F,.29F,.255F,1.F},VoxelTexture::dirt);
        moss=add("moss",(Color{.38F,.48F,.23F,1.F}),CavernTexture::forestStipple);
        root=add("root",{.31F,.205F,.125F,1.F},VoxelTexture::bark);
        oak=add("oak-platform",{.44F,.31F,.185F,1.F},VoxelTexture::deck);
        brick=add("ruin",{.42F,.32F,.31F,1.F},VoxelTexture::stone);
        calcite=add("mineral-streak",{.54F,.58F,.48F,1.F},CavernTexture::dampStone);
        water=add("still-water",{.13F,.32F,.37F,.58F},0,false,true);
        doorWood=add("portal-black-oak",{.25F,.155F,.115F,1.F},VoxelTexture::deck);
        doorIron=add("portal-iron",{.46F,.37F,.27F,1.F},VoxelTexture::stone);
    }
};

inline bool is_pool(int x,int z,Cut c) noexcept {
    if (c.path||!c.hi) return false;
    return wet_footprint(x,z)&&c.lo<water_y(x);
}
inline constexpr std::array polypody{
    birch::SceneBox{{0,.12F,0},{.065F,.29F,.068F},{.30F,.43F,.18F,1}},
    birch::SceneBox{{-.13F,.24F,0},{.21F,.053F,.09F},{.47F,.57F,.23F,1}},
    birch::SceneBox{{.14F,.21F,.02F},{.23F,.058F,.10F},{.37F,.52F,.20F,1}},
    birch::SceneBox{{0,.32F,-.11F},{.10F,.06F,.22F},{.51F,.62F,.27F,1}}
};
inline constexpr std::array shelves{
    birch::SceneBox{{0,.045F,0},{.38F,.09F,.23F},{.35F,.22F,.14F,1}},
    birch::SceneBox{{-.09F,.111F,.022F},{.23F,.045F,.20F},{.48F,.72F,.32F,1}},
    birch::SceneBox{{.11F,.163F,.033F},{.16F,.045F,.15F},{.58F,.76F,.38F,1}},
    birch::SceneBox{{.12F,.196F,.01F},{.11F,.032F,.11F},{.68F,.81F,.46F,1}}
};
inline constexpr std::array salamander{
    birch::SceneBox{{0,.047F,0},{.072F,.071F,.21F},{.35F,.19F,.13F,1}},
    birch::SceneBox{{0,.054F,.12F},{.11F,.073F,.09F},{.49F,.29F,.16F,1}},
    birch::SceneBox{{.018F,.026F,-.145F},{.044F,.043F,.15F},{.53F,.31F,.15F,1}},
    birch::SceneBox{{-.042F,.028F,-.039F},{.11F,.032F,.045F},{.39F,.24F,.17F,1},1},
    birch::SceneBox{{.041F,.028F,.061F},{.11F,.032F,.045F},{.39F,.24F,.17F,1},-1}
};
inline constexpr std::array bat{
    birch::SceneBox{{0,.075F,0},{.10F,.12F,.18F},{.27F,.19F,.155F,1}},
    birch::SceneBox{{-.14F,.081F,0},{.22F,.041F,.13F},{.35F,.25F,.22F,1},1},
    birch::SceneBox{{.14F,.081F,0},{.22F,.041F,.13F},{.35F,.25F,.22F,1},-1},
    birch::SceneBox{{0,.129F,.1F},{.085F,.075F,.06F},{.37F,.25F,.195F,1}}
};
inline constexpr std::array crayfish{
    birch::SceneBox{{0,.044F,0},{.091F,.075F,.20F},{.80F,.69F,.61F,1}},
    birch::SceneBox{{0,.038F,-.139F},{.13F,.048F,.073F},{.73F,.62F,.56F,1}},
    birch::SceneBox{{-.072F,.043F,.112F},{.058F,.049F,.094F},{.86F,.76F,.65F,1},1},
    birch::SceneBox{{.072F,.043F,.112F},{.058F,.049F,.094F},{.86F,.76F,.65F,1},-1}
};
} // namespace terrain

inline constexpr std::array serviceReturn{
    at(139,56,88),at(137,56,96),at(126,54,104),at(116,54,112),
    at(105,58,113),at(92,63,104),at(83,68,92),at(83,62,88)
};

class DungeonScene final : public birch::WorldSceneProvider {
    using MaterialId = birch::MaterialId;
    struct Point { int x,z; };

  public:
    DungeonScene() {
        using namespace terrain;
        const auto herbs=[&](std::string_view name, std::span<const birch::SceneBox> model,
                             Point center, int radius, unsigned spacing, float height) {
            for (int dz=-radius;dz<=radius;++dz) {
                for (int dx=-radius;dx<=radius;++dx) {
                    const auto d=dx*dx+dz*dz;
                    if (d>radius*radius) continue;
                    const auto x=center.x+dx,z=center.z+dz;
                    const auto c=cut(x,z);
                    if (!c.hi||c.path||is_pool(x,z,c)||hash(x,z)%spacing!=0U) continue;
                    if (material({x,c.lo,z})!=0) continue;
                    residents_.push_back({.name=name,.home={x,c.lo,z},.radius=.16F,
                                          .height=height,.model=model,.plant=true});
                }
            }
        };
        herbs("Rock polypody",polypody,{33,80},9,6,.36F);
        herbs("Rock polypody",polypody,{43,99},11,5,.36F);
        herbs("Rock polypody",polypody,{56,74},7,5,.36F);
        herbs("Foxfire shelves",shelves,{140,69},8,7,.22F);
        herbs("Foxfire shelves",shelves,{184,78},8,8,.22F);
        herbs("Foxfire shelves",shelves,{225,121},9,7,.22F);
        herbs("Foxfire shelves",shelves,{255,134},7,8,.22F);
        const auto animal=[&](std::string_view name,std::span<const birch::SceneBox> model,
                              Point a,Point b,int dy,float hop) {
            const auto home=cut(a.x,a.z),dest=cut(b.x,b.z);
            if (!home.hi||!dest.hi||terrain::abs_i(home.lo-dest.lo)>1) return;
            const CellCoord start{a.x,home.lo+dy,a.z},end{b.x,dest.lo+dy,b.z};
            if (birch::columnOf(start)!=birch::columnOf(end)||materials()[material(start)].solid||
                materials()[material(end)].solid) return;
            residents_.push_back({.name=name,.home=start,.destination=end,.radius=.14F,.height=.18F,
                                   .model=model,.travelTicks=430,.pauseTicks=154U+hash(a.x,a.z)%240U,
                                   .hopHeight=hop,.strideTicks=24});
        };
        animal("Little brown bat",bat,{40,80},{55,82},11,.95F);
        animal("Little brown bat",bat,{136,78},{150,78},10,.81F);
        animal("Two-lined salamander",salamander,{47,94},{50,96},0,0);
        animal("Spring salamander",salamander,{169,92},{173,92},0,0);
        animal("Pale cave crayfish",crayfish,{103,80},{108,82},0,0);
        animal("Pale cave crayfish",crayfish,{184,96},{187,96},0,0);
    }

    [[nodiscard]] birch::WorldBounds bounds() const noexcept override { return dungeon::bounds; }
    [[nodiscard]] birch::SceneBiome biome() const noexcept override { return {"dangerous-cavern-dungeon","Dangerous Cavern"}; }
    [[nodiscard]] const birch::MaterialRegistry &materials() const noexcept override { return palette_.registry; }
    [[nodiscard]] Vec3 spawn() const noexcept override { return dungeon::spawn; }
    [[nodiscard]] MaterialId deep_material() const noexcept override { return palette_.granite; }
    [[nodiscard]] bool show_weather_hud() const noexcept override { return false; }
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept override { return 0.F; }
    [[nodiscard]] birch::AtmosphereLighting atmosphere_lighting() const noexcept override { return {.38F,.06F,0.F}; }
    [[nodiscard]] birch::TerrainPresentation terrain_presentation() const noexcept override { return {320,false}; }
    [[nodiscard]] std::span<const birch::SceneResident> residents() const noexcept override { return residents_; }
    [[nodiscard]] std::span<const birch::SoundSource> shore_sounds() const noexcept override { return audio_; }

    [[nodiscard]] birch::SceneColumnSample sample_column(std::int64_t x,std::int64_t z,
                                                         std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        const auto c=terrain::cut(ix,iz);
        for (int y=0;y<112&&static_cast<std::size_t>(y)<cells.size();++y)
            cells[static_cast<std::size_t>(y)]=voxel(ix,y,iz,c);
        return {112,{}};
    }
    [[nodiscard]] MaterialId material(CellCoord p) const override {
        if (!bounds().contains(p)||p.y>=112) return 0;
        const auto x=static_cast<int>(p.x),z=static_cast<int>(p.z);
        return voxel(x,static_cast<int>(p.y),z,terrain::cut(x,z));
    }
    [[nodiscard]] birch::DistantSurface navigation_surface(std::int64_t x,std::int64_t z) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        const auto s=terrain::cut(ix,iz);
        if (!s.hi) return {0,{.105F,.105F,.12F,1.F}};
        const bool wet=terrain::is_pool(ix,iz,s);
        return {s.lo,materials()[wet?palette_.water:s.path?palette_.grit:palette_.wet].color};
    }
    [[nodiscard]] birch::DistantSurface exterior_surface(std::int64_t x,std::int64_t z) const override {
        if (!bounds().contains({x,0,z})) return {};
        return {112,materials()[palette_.granite].color};
    }
    [[nodiscard]] int pond_depth(std::int64_t x,std::int64_t z) const noexcept override {
        if (!bounds().contains({x,0,z})) return 0;
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        const auto s=terrain::cut(ix,iz);
        return terrain::is_pool(ix,iz,s)?terrain::water_y(ix)-s.lo:0;
    }
    [[nodiscard]] birch::SoundCue step_sound(MaterialId id) const noexcept override {
        return id==palette_.oak||id==palette_.root?birch::SoundCue::wood:
               id==palette_.water?birch::SoundCue::wet:birch::SoundCue::gravel;
    }

  private:
    [[nodiscard]] MaterialId voxel(int x,int y,int z,terrain::Cut c) const noexcept {
        using terrain::in;
        using terrain::abs_i;
        if (x==274&&y>=64&&y<73&&z>=99&&z<108) {
            const auto radial=abs_i(y-68)+abs_i(z-103);
            return y==65||y==71||z==99||z==107||radial==2?palette_.doorIron:palette_.doorWood;
        }
        const auto stripe=(x+z/2+y/3)%23;
        if (!c.hi) return y>23&&y<96&&(stripe<3||stripe==8)?palette_.slate:palette_.granite;
        if (y<c.lo-1 || y>=c.hi+2) return palette_.granite;
        if (y>=c.hi) return stripe<5?palette_.slate:palette_.wet;
        const bool wet=terrain::is_pool(x,z,c);
        const bool landing=in(x,z,78,86,80,90)||in(x,z,126,135,80,90);
        const bool ruins=in(x,z,229,263,104,133);
        if (y==c.lo-1) {
            if (landing) return palette_.oak;
            if (wet) return palette_.wet;
            if (x<62&&!c.path&&terrain::hash(x/3,z/4)%9U<6U) return palette_.moss;
            if (ruins&&c.path&&(x+2*z)%7!=0) return palette_.brick;
            return c.path?palette_.grit:stripe<5?palette_.slate:palette_.wet;
        }
        if (wet && y<terrain::water_y(x)) return palette_.water;
        // Pendant roots follow diagonal fissures. Ends and thickness vary
        // along each sweep, but never occupy the headroom along the trail.
        if (x>24&&x<69&&!c.path&&abs_i(z-77-(x-36)/4)%9<=1&&
            y>=std::max(c.lo+7,c.hi-10-static_cast<int>(terrain::hash(x/4,z/5)%6U)))
            return palette_.root;
        // Break up the gorge ceiling with pale mineral streaks while keeping
        // the 14m ride corridor and the landing capsule clean.
        if (in(x,z,89,121,74,106)&&!c.path&&y>c.hi-7&&stripe<3)
            return palette_.calcite;
        // Gorge fixtures are grounded on deck edges, outside the mount sweep.
        if ((in(x,z,80,81,89,90)||in(x,z,130,131,89,90))&&y<c.lo+9) return palette_.oak;
        if ((in(x,z,79,81,89,90)||in(x,z,127,131,89,90))&&y==c.lo+7) return palette_.oak;
        // Broken masonry splits encounter sightlines while leaving two
        // body-width lanes around every column and all spawn pads unobstructed.
        for (const auto p:std::array{Point{237,102},Point{242,117},Point{253,106},
                                     Point{230,123},Point{254,135}}) {
            if (abs_i(x-p.x)<=1&&abs_i(z-p.z)<=1&&y<c.lo+8+
                static_cast<int>(terrain::hash(p.x,p.z)%12U)) return palette_.brick;
        }
        return 0;
    }

    terrain::Palette palette_;
    std::vector<birch::SceneResident> residents_;
    const std::array<birch::SoundSource,4> audio_{{
        {41,at(99,31,91),birch::SoundCue::creek,.30F},
        {42,at(181,52,94),birch::SoundCue::drop,.38F},
        {43,at(192,52,99),birch::SoundCue::shore,.19F},
        {44,at(241,54,127),birch::SoundCue::drop,.19F},
    }};
};

inline std::shared_ptr<const birch::WorldSceneProvider> scene() {
    static const auto source=std::make_shared<const DungeonScene>();
    return source;
}

inline constexpr std::string_view packName = "cavern-dungeon.birchpack";
inline constexpr std::uint64_t packRevision = 1U;

inline birch::WorldDefinition load_pack(const std::filesystem::path &path) {
    return birch::mount_world_pack(path,birch::WorldDefinition{scene()},
                                  birch::PackedCoverage::complete,packRevision);
}

inline std::array<birch::VoxelEdit,81> portal_edits() {
    std::array<birch::VoxelEdit,81> edits{};
    const auto authored=scene();
    std::size_t i=0;
    for (int y=64;y<73;++y) {
        for (int z=99;z<108;++z) {
            const CellCoord cell{274,y,z};
            edits[i++]={cell,0,authored->material(cell)};
        }
    }
    return edits;
}

struct Fixture { Vec3 position; float radius; Vec3 tint; bool lantern; };
inline constexpr std::array fixtures{
    Fixture{at(18,73,83),4.F,{1.65F,1.04F,.52F},true},
    Fixture{at(47,65,91),4.3F,{1.45F,.79F,.37F},true},
    Fixture{at(77,66,89),4.7F,{1.55F,.91F,.46F},true},
    Fixture{at(113,44,91),6.0F,{.23F,.57F,.71F},false},
    Fixture{at(131,61,90),5.0F,{1.46F,.87F,.43F},true},
    Fixture{at(157,60,92),4.F,{1.51F,.88F,.40F},true},
    Fixture{at(177,57,101),6.8F,{.25F,.63F,.81F},false},
    Fixture{at(203,70,99),5.6F,{.24F,.56F,.68F},false},
    Fixture{at(202,75,78),5.1F,{1.41F,.88F,.44F},true},
    Fixture{at(229,62,97),4.1F,{1.43F,.81F,.44F},true},
    Fixture{at(245,60,123),5.2F,{1.42F,.69F,.32F},true},
    Fixture{at(266,65,111),4.4F,{1.37F,.85F,.45F},true},
};
inline std::optional<birch::LightingVolume> lighting(Vec3 eye,
    std::optional<birch::PointLight> cast={}) noexcept {
    constexpr Aabb volumeBounds{{0,0,0},{320*birch::kWorldVoxelSize,128*birch::kWorldVoxelSize,192*birch::kWorldVoxelSize}};
    birch::LightingVolume result{volumeBounds,.20F};
    std::array<float,2> weights{};
    for (const auto &f:fixtures) {
        const auto d=birch::length(f.position-eye);
        const auto w=1.F-d/(f.radius+1.F);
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
