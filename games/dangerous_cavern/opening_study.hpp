#pragma once

#include "descent_layout.hpp"
#include "cavern_ecology.hpp"
#include "birch/render.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

namespace dangerous_cavern::opening {
using birch::CellCoord;
using birch::Color;
using birch::MaterialId;
using birch::Vec3;
using dungeon::at;
inline constexpr birch::WorldBounds bounds{{0,0,0},{192,128,192}};
inline constexpr Vec3 spawn=at(23,73,87),overlook=at(61,73,98),bank=at(139,30,105);
struct ShelfPoint { int x,y,z; float width; };
inline constexpr std::array trail{
    ShelfPoint{23,73,87,5.0F}, ShelfPoint{39,73,88,5.3F},
    ShelfPoint{51,73,94,5.0F}, ShelfPoint{61,73,98,6.6F},
    ShelfPoint{65,73,108,6.4F}, ShelfPoint{72,69,121,6.0F},
    ShelfPoint{87,62,130,5.5F}, ShelfPoint{106,51,138,5.8F},
    ShelfPoint{126,41,137,5.6F}, ShelfPoint{139,34,123,6.2F},
    ShelfPoint{139,30,105,7.0F}, ShelfPoint{132,30,96,7.4F},
};
inline constexpr std::array route{
    at(36,73,88),at(49,73,93),overlook,at(65,73,108),at(72,69,121),
    at(87,62,130),at(106,51,138),at(126,41,137),at(139,34,123),bank,at(132,30,96)
};
inline constexpr auto mushroomShape=dungeon::foxfire_shelves;
inline constexpr CellCoord inlet{120,96,82}, firstLanding{107,65,83},
                            secondLanding{102,43,88}, poolMouth{100,29,95};
inline constexpr Vec3 foamCentre=at(100,29,95),
                      shrine=at(124,69,117);
inline constexpr Color flowTint{.21F,.54F,.62F,.72F};

// Authored air cells and rock beds for Birch's stock connected flow. The
// provider supplies no liquid geometry: the engine resolves every wet cell.
inline constexpr std::array channel{
    dungeon::terrain::Box{106,96,81,112,97,85}, // Open lip of the feeder.
    dungeon::terrain::Box{111,96,82,121,97,84}, // Feeder recessed behind the rock face.
    dungeon::terrain::Box{106,65,82,108,96,85},
    dungeon::terrain::Box{101,65,82,109,66,90},
    dungeon::terrain::Box{100,43,86,103,65,90},
    dungeon::terrain::Box{98,43,86,104,44,98},
    dungeon::terrain::Box{98,29,94,101,43,98}
};
constexpr bool in_channel(CellCoord cell) noexcept {
    for (const auto &section:channel)
        if (cell.y>=section.y0&&cell.y<section.y1&&
            section.covers(static_cast<int>(cell.x),static_cast<int>(cell.z))) return true;
    return false;
}
inline constexpr unsigned hash(int x,int z) noexcept {return dungeon::terrain::hash(x,z);}
struct Shelf { int y{}; float distance=1e6F,width{}; };
inline Shelf nearest_shelf(int x,int z) {
    Shelf best;
    for (std::size_t i=1;i<trail.size();++i) {
        const auto a=trail[i-1],b=trail[i];
        const auto dx=static_cast<float>(b.x-a.x), dz=static_cast<float>(b.z-a.z);
        const auto ox=static_cast<float>(x-a.x), oz=static_cast<float>(z-a.z);
        const auto t=std::clamp((ox*dx+oz*dz)/(dx*dx+dz*dz),0.F,1.F);
        const auto ex=ox-t*dx,ez=oz-t*dz;
        const auto score=ex*ex+ez*ez;
        if (score<best.distance) best={
            static_cast<int>(std::lround(std::lerp(static_cast<float>(a.y),static_cast<float>(b.y),t))),
            score,std::lerp(a.width,b.width,t)};
    }
    best.distance=std::sqrt(best.distance);
    return best;
}

class OpeningScene final : public birch::WorldSceneProvider {
    using Column=std::array<MaterialId,128>;
    using Box=dungeon::terrain::Box;
public:
    explicit OpeningScene(bool complete=false) : complete_(complete) {
        using birch_demo::VoxelTexture;
        const auto add=[&](const char *name,Color tint,birch::VoxelTextureLayer texture,bool water=false) {
            return materials_.add({name,tint,!water,true,water,texture});
        };
        shale_=add("opening:blue-slate",{.244F,.275F,.313F,1},CavernTexture::dampStone);
        dark_=add("opening:wet-slate",{.164F,.224F,.260F,1},CavernTexture::dampStone);
        calcite_=add("opening:calcite",{.49F,.463F,.36F,1},CavernTexture::dampStone);
        moss_=add("opening:dark-moss",{.301F,.365F,.231F,1},VoxelTexture::grotto);
        path_=add("opening:gravel",{.34F,.355F,.36F,1},VoxelTexture::stone);
        ruin_=add("opening:cut-sandstone",{.54F,.394F,.27F,1},VoxelTexture::stone);
        copper_=add("opening:oxidized-copper",{.26F,.45F,.42F,1},VoxelTexture::stone);
        water_=add("opening:pool",{.095F,.285F,.30F,.72F},0,true);
        // Foxfire remains a real resident using the approved model. Cluster it
        // on damp shelves, and let the walkway itself remain uncluttered.
        for (const auto &cluster:std::array{
            CellCoord{62,73,106},CellCoord{68,71,118},CellCoord{84,64,132},
            CellCoord{109,49,141},CellCoord{133,39,134},CellCoord{139,30,107},
            CellCoord{133,30,97},CellCoord{122,30,95}}) {
            for (int dz=-5;dz<=5;++dz) for (int dx=-5;dx<=5;++dx) {
                if (dx*dx+dz*dz>23||hash(static_cast<int>(cluster.x)+dx,static_cast<int>(cluster.z)+dz)%4U!=0)
                    continue;
                for (int dy=4;dy>=-4;--dy) {
                    const CellCoord p{cluster.x+dx,cluster.y+dy,cluster.z+dz};
                    if (material(p)!=0||!materials_[material({p.x,p.y-1,p.z})].solid) continue;
                    residents_.push_back({.name="Foxfire shelves",.home=p,.radius=.16F,.height=.28F,
                                          .model=mushroomShape,.plant=true});
                    break;
                }
            }
        }
        if (complete_) {
            using enum ecology::Plant;
            constexpr std::array patches{
                ecology::PlantPatch{veilFern,{54,73,100},3}, ecology::PlantPatch{veilFern,{68,73,112},3},
                ecology::PlantPatch{dripvine,{107,72,149},4}, ecology::PlantPatch{dripvine,{115,66,153},4},
                ecology::PlantPatch{slateRosette,{97,51,146},3}, ecology::PlantPatch{slateRosette,{116,51,151},3},
                ecology::PlantPatch{rootbrush,{136,30,101},4}, ecology::PlantPatch{rootbrush,{151,30,105},3},
            };
            for (const auto &patch:patches)
                ecology::add_patch(residents_,patch,[this](CellCoord c){return material(c);},materials_);
            const auto life=[&](std::string_view name,CellCoord home,CellCoord away,
                                std::span<const birch::SceneBox> model,float hop,unsigned pause){
                if(birch::columnOf(home)!=birch::columnOf(away)||material(home)!=0||material(away)!=0) return;
                residents_.push_back({.name=name,.home=home,.destination=away,.radius=.17F,.height=.16F,
                    .model=model,.travelTicks=680,.pauseTicks=pause,.hopHeight=hop,.strideTicks=23});
            };
            life("Little brown bat",{53,81,104},{59,82,110},bat_,.53F,173U);
            life("Little brown bat",{101,63,146},{108,65,152},bat_,.65F,286U);
            life("Spring salamander",{137,30,102},{142,30,99},salamander_,0.F,310U);
        }
    }
    [[nodiscard]] birch::WorldBounds bounds() const noexcept override {return opening::bounds;}
    [[nodiscard]] birch::SceneBiome biome() const noexcept override {return {"cavern-opening-study","Dangerous Cavern"};}
    [[nodiscard]] const birch::MaterialRegistry &materials() const noexcept override {return materials_;}
    [[nodiscard]] Vec3 spawn() const noexcept override {return opening::spawn;}
    [[nodiscard]] MaterialId deep_material() const noexcept override {return shale_;}
    [[nodiscard]] std::optional<birch::LiquidSource> liquid_source() const noexcept override {
        return birch::LiquidSource{inlet,water_,flowTint};
    }
    [[nodiscard]] birch::LiquidSpace liquid_space(CellCoord cell) const noexcept override {
        using birch::LiquidSpace;
        if (!bounds().contains(cell)) return LiquidSpace::blocked;
        if (in_channel(cell)) return LiquidSpace::flowable;
        if (cell.y==28&&in_channel({cell.x,29,cell.z})&&material(cell)==water_)
            return LiquidSpace::receivingWater;
        return LiquidSpace::blocked;
    }
    [[nodiscard]] bool show_weather_hud() const noexcept override {return false;}
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept override {return 0.F;}
    [[nodiscard]] birch::AtmosphereLighting atmosphere_lighting() const noexcept override {return {.15F,.045F,0.F};}
    [[nodiscard]] birch::TerrainPresentation terrain_presentation() const noexcept override {return {192,false};}
    [[nodiscard]] std::span<const birch::SceneResident> residents() const noexcept override {return residents_;}
    [[nodiscard]] std::span<const birch::SoundSource> shore_sounds() const noexcept override {return audio_;}
    [[nodiscard]] birch::SceneColumnSample sample_column(std::int64_t x,std::int64_t z,
                                                        std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto c=column(static_cast<int>(x),static_cast<int>(z));
        std::copy_n(c.begin(),std::min(c.size(),cells.size()),cells.begin());
        return {125,{}};
    }
    [[nodiscard]] MaterialId material(CellCoord c) const override {
        if (!bounds().contains(c)) return 0;
        return column(static_cast<int>(c.x),static_cast<int>(c.z))[static_cast<std::size_t>(c.y)];
    }
    [[nodiscard]] birch::DistantSurface navigation_surface(std::int64_t x,std::int64_t z) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto c=column(static_cast<int>(x),static_cast<int>(z));
        for (int y=113;y>=17;--y) {
            const auto m=c[static_cast<std::size_t>(y)], below=c[static_cast<std::size_t>(y-1)];
            if (m==water_) return {y+1,materials_[water_].color};
            if (!m&&below&&c[static_cast<std::size_t>(y+3)]==0) return {y,materials_[below].color};
        }
        return {};
    }
    [[nodiscard]] birch::DistantSurface exterior_surface(std::int64_t x,std::int64_t z) const override {
        return bounds().contains({x,0,z})?birch::DistantSurface{125,materials_[shale_].color}:birch::DistantSurface{};
    }
    [[nodiscard]] int pond_depth(std::int64_t x,std::int64_t z) const noexcept override {
        if (!bounds().contains({x,0,z})) return 0;
        const auto c=column(static_cast<int>(x),static_cast<int>(z));
        return static_cast<int>(std::count(c.begin(),c.end(),water_));
    }
    [[nodiscard]] birch::SoundCue step_sound(MaterialId id) const noexcept override {
        return id==water_?birch::SoundCue::wet:birch::SoundCue::gravel;
    }

private:
    [[nodiscard]] Column column(int x,int z) const {
        Column out{};
        const auto fill=[&](int lo,int hi,MaterialId value){
            if (lo<hi) std::fill(out.begin()+lo,out.begin()+hi,value);
        };
        const auto paint=[&](Box b,MaterialId value){
            if (b.covers(x,z)) fill(b.y0,b.y1,value);
        };
        const auto sx=static_cast<float>(x), sz=static_cast<float>(z);
        const auto wave=std::sin(sx*.138F+sz*.119F);
        const auto seam=std::sin(sx*.249F-sz*.184F);
        const auto rough=.105F*wave+.07F*seam;
        for (int y=0;y<125;++y) {
            // Broad, tilted strata, not per-voxel salt and pepper.
            const auto band=std::sin(static_cast<float>(y)*.143F+sx*.062F-sz*.078F+1.8F*wave);
            const auto vein=std::abs(static_cast<float>(y)-(49.F+sx*.31F-sz*.24F+4.F*seam));
            out[y]=vein<1.2F&&seam>.04F?calcite_:band>.02F?shale_:dark_;
        }
        const auto ellipse=[&](float cx,float cz,float rx,float rz) {
            const float a=(sx-cx)/rx,b=(sz-cz)/rz;
            return a*a+b*b;
        };
        // Connected lobes: opening ledge, falling-water rift and a low
        // catchment beyond it. The wall's horizontal cross-section shifts
        // with height, so it cannot read as a single extruded cylinder.
        const auto r1=ellipse(86.F,105.F,37.F,32.F);
        const auto r2=ellipse(111.F,95.F,35.F,33.F);
        const auto r3=ellipse(133.F,117.F,28.F,28.F);
        for (int y=21;y<111;++y) {
            const auto h=(static_cast<float>(y)-68.F)*.020F;
            const auto shelf=(y/7)%4;
            const auto ridges=.045F*static_cast<float>(shelf);
            const auto aperture=std::min({r1+h*h+ridges, r2+.72F*h*h+.027F*static_cast<float>((y/5)%3),
                                         r3+1.14F*(h+.42F)*(h+.42F)+ridges})+rough;
            if (aperture<1.F) out[y]=0;
        }

        const auto pool=ellipse(103.F,104.F,27.F,20.F)+.07F*wave+.05F*seam;
        if (pool<1.F) {
            const auto floor=21+static_cast<int>(pool*pool*7.F);
            fill(15,floor,dark_);
            fill(floor,29,water_);
            fill(29,35,0);
        } else if (pool<1.24F) {
            const auto bankY=29+static_cast<int>((pool-1.F)*16.F);
            fill(18,bankY-1,dark_);
            fill(bankY-1,bankY,(seam>-.08F)?moss_:path_);
        }

        // The stream exits an actual cut in the ledge. Two irregular lips
        // project into it; the rendered current follows these same anchors.
        const auto spill=[&](float cx,float cz,float rx,float rz,int top,int thickness) {
            const auto e=ellipse(cx,cz,rx,rz)+rough;
            if(e<1.F) {
                // Tapered stone layers rather than a cylindrical plinth.
                const auto inset=static_cast<int>(std::max(0.F,e)*static_cast<float>(thickness-2));
                fill(top-thickness+inset,top-((e>.80F)?2:0),e<.88F?dark_:shale_);
            }
        };
        spill(119.F,80.F,14.F,7.3F,96,10);
        spill(107.F,87.F,10.F,8.F,65,8);
        spill(108.F,95.F,12.F,7.8F,43,10);
        
        paint({108,93,80,120,96,84},dark_);
        const auto buttress=ellipse(119.F,82.F,12.F,10.F)+rough;
        if (buttress<.78F && !(x<128&&z>=77&&z<86))
            fill(40,104-2*static_cast<int>(buttress*3.F),shale_);

        // A continuous rock spine visually and physically roots both lips
        // in the far wall. Its toes widen into the pool's bed.
        const auto spine=[&](float cx,float cz,float rx,float rz,int lo,int hi) {
            const auto e=ellipse(cx,cz,rx,rz)+rough;
            if(e<1.F) fill(lo,hi-static_cast<int>(std::max(0.F,e)*12.F),e<.52F?dark_:shale_);
        };
        spine(116.F,91.F,13.F,8.F,26,67);
        spine(119.F,89.F,16.F,8.F,40,97);
        spine(128.F,84.F,13.F,13.F,50,105);

        const auto s=nearest_shelf(x,z);
        const auto sideWidth=s.width+std::clamp(wave+seam*.45F,-1.2F,1.2F);
        if (s.distance<sideWidth) {
            const auto rim=s.distance>sideWidth-1.4F;
            const auto base=s.y-5-static_cast<int>((s.width-s.distance)*1.6F);
            fill(base,s.y-1,shale_);
            fill(s.y-1,s.y,rim&&wave>-.35F?moss_:path_);
            fill(s.y,s.y+(x<55?9+static_cast<int>(wave+1.F):10),0);
            if (x<55) fill(s.y+10,s.y+15,shale_);
        }
        // Staggered stone spurs project from the ceiling and side. None of
        // these profiles intersects the authored route corridor.
        if (s.distance>s.width+3.F) {
            for (const auto b:std::array{
                std::array{70,83,105,25,6},std::array{89,66,105,33,8},
                std::array{130,92,98,35,11},std::array{111,126,93,22,7},
                std::array{145,110,96,29,8},std::array{56,104,98,23,7}}) {
                const auto e=ellipse(static_cast<float>(b[0]),static_cast<float>(b[1]),
                                     static_cast<float>(b[4]),static_cast<float>(b[4]+2));
                if (e<1.F) {
                    const auto length=static_cast<int>((1.F-e)*static_cast<float>(b[3]));
                    fill(b[2]-length,b[2]+6,e<.45F?calcite_:shale_);
                }
            }
        }

        // The upper refuge is cut into a projecting shoulder, not an
        // unattached slab. Only its balcony and portal recess are visible
        // from this opening study; no combat or key logic lives here.
        for (const auto block:std::array{Box{116,60,109,137,65,125},
            Box{122,52,109,139,60,125},Box{130,38,111,136,52,123}})
            paint(block,ruin_);
        paint({116,65,109,133,80,126},0);
        paint({116,64,109,137,65,126},ruin_);
        paint({116,65,109,118,67,112},copper_);
        paint({116,65,123,118,67,126},copper_);
        paint({125,65,110,129,79,125},ruin_);
        if (x>=125&&x<129&&z>=113&&z<122) {
            const auto rise=std::min({z-113,121-z,4});
            fill(65,70+rise,0);
            fill(70+rise,71+rise,calcite_);
        }
        if (x>=119&&x<=123&&(z==111||z==123)) fill(65,75,ruin_);
        paint({119,75,110,126,76,124},calcite_);
        if (x>=116&&x<119&&z>=110&&z<125) {
            const auto arch=std::min({z-110,124-z,4});
            const auto inner=std::min({z-112,122-z,4});
            if (z<112||z>122) fill(65,74+arch/2,ruin_);
            else fill(70+std::max(0,inner),74+arch/2,(z%3==0)?copper_:calcite_);
            if (z==110||z==124) {
                fill(64,67,calcite_);
                fill(71,72,copper_);
            }
        }
        if (complete_) descent::shape_column(x,z,rough,fill,ellipse,shale_,dark_,path_,moss_,calcite_,copper_);
        // Preserve the real motor's headroom on the outside switchback where
        // the high gallery and its zipline sit above the descending shelf.
        if (complete_ && x>=106 && x<=139 && z>=124 && s.distance<s.width-1.F)
            fill(s.y,s.y+9,0);
        // Lay the landing floors, then chisel a connected notch all the way
        // through the rock. The open face is where the standard fluid drops.
        paint({106,95,81,123,96,85},dark_);
        paint({111,98,80,122,102,86},shale_);
        paint({111,96,80,121,99,82},shale_);
        paint({112,96,84,123,100,86},dark_);
        paint({121,96,81,124,101,85},dark_);
        paint({111,97,82,121,98,84},0);
        paint({101,64,82,109,65,90},dark_);
        paint({98,42,86,104,43,98},dark_);
        for (const auto &section:channel) paint(section,0);
        return out;
    }
    bool complete_{};
    birch::MaterialRegistry materials_;
    MaterialId shale_{},dark_{},calcite_{},moss_{},path_{},ruin_{},copper_{},water_{};
    std::vector<birch::SceneResident> residents_;
    static constexpr std::array bat_{
        birch::SceneBox{{0,.04F,0},{.14F,.11F,.21F},{.25F,.19F,.17F,1.F}},
        birch::SceneBox{{-.15F,.045F,0},{.24F,.033F,.16F},{.32F,.23F,.19F,1.F}},
        birch::SceneBox{{.15F,.045F,0},{.24F,.033F,.16F},{.32F,.23F,.19F,1.F}},
    };
    static constexpr std::array salamander_{
        birch::SceneBox{{0,.035F,0},{.12F,.073F,.29F},{.33F,.22F,.13F,1.F}},
        birch::SceneBox{{.04F,.025F,-.21F},{.044F,.044F,.17F},{.42F,.27F,.13F,1.F}},
        birch::SceneBox{{-.014F,.051F,.14F},{.122F,.065F,.083F},{.48F,.34F,.16F,1.F}},
    };
    static constexpr std::array audio_{


        birch::SoundSource{93,at(45,76,91),birch::SoundCue::drop,.19F}
    };
};

inline std::shared_ptr<const birch::WorldSceneProvider> scene(bool complete=false) {
    static const auto provider=std::make_shared<const OpeningScene>();
    if (!complete) return provider;
    static const auto campaign=std::make_shared<const OpeningScene>(true);
    return campaign;
}

} // namespace dangerous_cavern::opening
