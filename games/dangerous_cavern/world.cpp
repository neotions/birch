#include "world.hpp"

#include "voxel_textures.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace dangerous_cavern {
namespace {
using namespace birch;
using birch_demo::VoxelTexture;

constexpr int height = static_cast<int>(world_bounds.max.y);
constexpr WorldBounds valleyBounds{{640, 0, 448}, {2240, height, 2368}};
constexpr int creekLevel = 111;
constexpr int bridgeDeck = 114;
constexpr int caveX = 1868, caveZ = 1558, caveFloor = 237;
constexpr int hearthFloor = 116;
constexpr int starterShelfTop = hearthFloor + 3;
constexpr Vec3 metres(float x, float y, float z) noexcept {
    return Vec3{x, y, z} * kWorldVoxelSize;
}
constexpr Vec3 position(CellCoord c) noexcept {
    return metres(static_cast<float>(c.x) + .5F, static_cast<float>(c.y),
                  static_cast<float>(c.z) + .5F);
}
struct Waypoint { int x, y, z; };
// The shared walk starts at the mill bridge, crosses the feeder brook and
// then turns up the wooded eastern spur. Only the public route is on the map.
constexpr std::array approach{
    Waypoint{1400,115,850}, Waypoint{1400,bridgeDeck,925}, Waypoint{1400,115,960},
    Waypoint{1414,116,1020}, Waypoint{1460,124,1080}, Waypoint{1500,131,1135},
    Waypoint{1520,133,1187}, Waypoint{1563,133,1187}, Waypoint{1580,145,1254},
    Waypoint{1618,154,1305}, Waypoint{1643,165,1369},
    Waypoint{1686,178,1441}, Waypoint{1746,192,1488}
};
constexpr std::array outlook{
    approach.back(), Waypoint{1730,196,1526}, Waypoint{1694,195,1551}
};
constexpr std::array discovery{
    approach.back(), Waypoint{1781,203,1505}, Waypoint{1811,213,1530},
    Waypoint{1826,220,1559}, Waypoint{1846,227,1571}, Waypoint{1862,232,1570},
    Waypoint{caveX,caveFloor,caveZ}
};
constexpr std::array interiorPath{
    discovery.back(), Waypoint{1884,237,1558}, Waypoint{1901,235,1561},
    Waypoint{1915,233,1569}, Waypoint{1936,232,1575}
};
template <std::size_t A, std::size_t B>
constexpr auto joined(const std::array<Waypoint,A> &a,const std::array<Waypoint,B> &b) {
    std::array<Waypoint,A+B-1> result{};
    for (std::size_t i=0;i<A;++i) result[i]=a[i];
    for (std::size_t i=1;i<B;++i) result[A+i-1]=b[i];
    return result;
}
template <std::size_t N>
constexpr auto as_cells(const std::array<Waypoint,N> &route) {
    std::array<CellCoord,N> result{};
    for (std::size_t i=0;i<N;++i) result[i]={route[i].x,route[i].y,route[i].z};
    return result;
}
template <std::size_t N>
constexpr auto as_metres(const std::array<CellCoord,N> &cells) {
    std::array<Vec3,N> result{};
    for (std::size_t i=0;i<N;++i) result[i]=position(cells[i]);
    return result;
}
constexpr auto publicRoute=joined(approach,outlook);
constexpr auto publicCells=as_cells(publicRoute);
constexpr auto trailMetres=as_metres(as_cells(joined(approach,discovery)));
constexpr auto caveMetres=as_metres(as_cells(interiorPath));
constexpr Vec3 hearthSpawn = position({1372,hearthFloor,868});
constexpr std::array hearthExit{
    position({1374,hearthFloor,868}), position({1379,hearthFloor,868}),
    position({1384,115,868}), position({1400,115,868})
};
// Distributed across individual work surfaces. The middle aisle is always clear.
constexpr std::array<CellCoord, starterItemCount> hearthDisplays{{
    {1360,starterShelfTop,861}, {1366,starterShelfTop,861}, {1372,starterShelfTop,861},
    {1360,starterShelfTop,875}, {1366,starterShelfTop,875}, {1372,starterShelfTop,875}
}};

constexpr std::array ridgePath{
    Waypoint{1390,115,844}, Waypoint{1376,115,844}, Waypoint{1310,116,825}, Waypoint{1210,124,793},
    Waypoint{1090,142,747}, Waypoint{970,176,650}, Waypoint{900,205,607},
    Waypoint{843,230,570}, Waypoint{817,255,489}, Waypoint{772,282,572},
    Waypoint{732,309,489}, Waypoint{704,333,565}, Waypoint{680,364,479}
};
constexpr auto ridgeMetres = [] {
    std::array<Vec3, ridgePath.size()> out{};
    for (std::size_t i=0;i<ridgePath.size();++i) {
        const auto p=ridgePath[i];
        out[i]=position({p.x,p.y,p.z});
    }
    return out;
}();

// A short branch off the west ridge approach, well clear of Northbank and
// the cave trail. Keep the patrol and combat bench on one support plane:
// the current grounded actor API deliberately cannot step up a voxel riser.
constexpr int trollBenchY=124;
constexpr Waypoint trollCenter{1138,trollBenchY,705};
constexpr std::array trollApproach{
    ridgePath[3], Waypoint{1206,124,777}, Waypoint{1191,123,762},
    Waypoint{1174,123,746}, Waypoint{1160,124,730}, Waypoint{1156,124,717}
};
constexpr std::array trollPatrol{
    Waypoint{1155,trollBenchY,714}, Waypoint{1148,trollBenchY,687},
    Waypoint{1125,trollBenchY,688}, Waypoint{1117,trollBenchY,702},
    Waypoint{1127,trollBenchY,721}, Waypoint{1148,trollBenchY,723}
};
constexpr auto trollApproachMetres=as_metres(as_cells(trollApproach));
constexpr auto trollPatrolMetres=as_metres(as_cells(trollPatrol));

std::uint32_t hash(int x, int z) noexcept {
    auto h = static_cast<std::uint32_t>(x)*0x9e3779b1U ^
             static_cast<std::uint32_t>(z)*0x85ebca77U;
    h ^= h >> 15U;
    h *= 0x27d4eb2dU;
    return h ^ (h >> 13U);
}
constexpr float smooth(float t) noexcept {
    t = std::clamp(t,0.F,1.F);
    return t*t*(3.F-2.F*t);
}
float noise(float x, float z) noexcept {
    const int ix=static_cast<int>(std::floor(x)), iz=static_cast<int>(std::floor(z));
    const float u=smooth(x-static_cast<float>(ix)), v=smooth(z-static_cast<float>(iz));
    const auto sample=[](int a,int b) {
        return static_cast<float>(hash(a,b)&65535U)/65535.F;
    };
    return std::lerp(std::lerp(sample(ix,iz),sample(ix+1,iz),u),
                     std::lerp(sample(ix,iz+1),sample(ix+1,iz+1),u),v);
}
constexpr float sqr(float x) noexcept { return x*x; }
struct RouteSample { float distance2, y; };
template <std::size_t N>
RouteSample route(const std::array<Waypoint,N> &points, float x,float z) noexcept {
    RouteSample out{1e30F,0.F};
    for (std::size_t i=1;i<points.size();++i) {
        const auto a=points[i-1], b=points[i];
        const auto dx=static_cast<float>(b.x-a.x), dz=static_cast<float>(b.z-a.z);
        const auto px=x-static_cast<float>(a.x), pz=z-static_cast<float>(a.z);
        const auto t=std::clamp((px*dx+pz*dz)/(dx*dx+dz*dz),0.F,1.F);
        const auto d=sqr(px-t*dx)+sqr(pz-t*dz);
        if (d<out.distance2) {
            // Measure distance orthogonally, but terrace the walk surface
            // across its dominant axis. A transverse tread has one continuous
            // ledge, not diagonally touching voxel corners under the capsule.
            const auto gradeT=std::clamp(std::abs(dx)>std::abs(dz)?px/dx:pz/dz,0.F,1.F);
            out={d,std::lerp(static_cast<float>(a.y),static_cast<float>(b.y),gradeT)};
        }
    }
    return out;
}
float creek_center(float x) noexcept {
    return 925.F + 13.F*std::sin((x-1400.F)*.017F) +
        24.F*std::sin((x-1400.F)*.005F);
}
float creek_width(float x) noexcept {
    return 5.8F + 2.3F*noise(x*.045F,37.F);
}
bool town(int x,int z,int pad = 0) noexcept {
    return x>=1250-pad && x<=1540+pad && z>=765-pad && z<=982+pad;
}
constexpr bool rect(int x,int z,int x0,int x1,int z0,int z1) noexcept {
    return x>=x0 && x<=x1 && z>=z0 && z<=z1;
}

struct Peak { float x,z,sx,sz,h; };
// Unequal silhouettes, with a recognizable saddle north of the woods.
// Broad anisotropic shoulders and low-frequency noise are enough for LOD.
constexpr std::array peaks{
    Peak{335,491,585,450,333}, Peak{440,1030,415,560,263},
    Peak{245,1670,530,515,357}, Peak{479,2342,590,509,321},
    Peak{940,2570,567,534,376}, Peak{1460,2694,536,482,229},
    Peak{1994,2580,500,525,335}, Peak{2541,2360,577,586,409},
    Peak{2600,1500,547,520,313}, Peak{2635,910,540,477,410},
    Peak{2280,292,515,460,307}, Peak{1681,219,460,430,247},
    Peak{1050,180,562,426,336}, Peak{532,172,460,420,288}
};

// Inner scale: the settlement occupies a glacial bench, with two open folds
// below wooded ribs. The longer east lobes tie the cave shoulder into the
// mountain mass instead of making the cave an isolated bump in the valley.
constexpr std::array valleyForms{
    Peak{1245,1040,120,134,49}, Peak{1516,1023,81,93,41},
    Peak{1569,860,112,108,52}, Peak{1350,708,162,89,32},
    Peak{1593,1113,107,123,65}, Peak{1435,1260,106,132,46},
    Peak{1559,1367,136,110,58}, Peak{1690,1250,104,166,67},
    Peak{1735,1418,121,125,55}, Peak{1694,1577,126,159,64},
    Peak{1870,1510,164,171,86}, Peak{1927,1616,256,173,129},
    Peak{2142,1642,312,229,165}, Peak{2314,1572,319,234,175}
};
constexpr std::array feeder{
    Waypoint{1458,111,943}, Waypoint{1468,112,990}, Waypoint{1481,116,1044},
    Waypoint{1508,121,1093}, Waypoint{1529,125,1138}, Waypoint{1543,129,1187},
    Waypoint{1524,135,1231}, Waypoint{1542,145,1280}, Waypoint{1560,151,1320},
    Waypoint{1587,159,1374}
};

float hills(std::span<const Peak> forms,float x,float z) noexcept {
    float relief=0.F;
    for (const auto p:forms) {
        const auto t=1.F-.5F*(sqr((x-p.x)/p.sx)+sqr((z-p.z)/p.sz));
        const auto shoulder=smooth(t);
        relief=std::max(relief,p.h*shoulder*shoulder);
    }
    return relief;
}

constexpr int springX=1575,springZ=1276,springLevel=147;
bool spring(int x,int z) noexcept {
    return sqr(static_cast<float>(x-springX)/10.F)+sqr(static_cast<float>(z-springZ)/14.F)<1.F;
}

struct Crossing {
    bool alongX;
    int axis, halfWidth, start, end, deck;
};
constexpr std::array crossings{
    Crossing{false,1400,8,902,951,bridgeDeck},
    Crossing{false,1334,5,888,940,bridgeDeck},
    Crossing{true,1187,5,1524,1561,133}
};

struct BrookBed { float banks, bed; int water; };
BrookBed brook_at(int x,int z,float fx,float fz) noexcept {
    if (spring(x,z)) return {0.F,static_cast<float>(springLevel-3),springLevel};
    BrookBed out{1.F,0.F,0};
    const auto distance=std::abs(fz-creek_center(fx));
    if (x>=620&&x<2210&&distance<48.F) {
        const auto width=creek_width(fx);
        const float bed=106.F+2.5F*noise(fx*.042F,19.F);
        out={smooth((distance-width+.9F)/36.F),
             std::min(110.F,bed+.23F*distance),
             distance<width?creekLevel:0};
    }
    if (rect(x,z,1445,1607,938,1386)) {
        // A longitudinal grade creates short, supported steps, not a layer of
        // water floating over the uphill terrain. Wide banks shape the ravine;
        // only the small thalweg gets water.
        const auto current=route(feeder,fx,fz);
        const auto d=std::sqrt(current.distance2);
        const auto width=3.6F+1.9F*noise(fx*.035F,fz*.06F);
        const auto bankWidth=z<990?9.F:25.F+7.F*noise(fx*.013F,91.F);
        const auto banks=smooth((d-width+.35F)/bankWidth);
        if (banks<out.banks) {
            const auto step=static_cast<int>(std::floor(current.y));
            const auto water=d<width?step:0;
            out={banks,static_cast<float>(step)-std::max(1.1F,3.F-.32F*d),water};
        }
    }
    if (rect(x,z,1437,1441,914,936))
        return {0.F,107.F,creekLevel}; // Actual wet flume under the mill wheel.
    return out;
}

enum class Zone { meadow, bank, woodland, ravine, upland, crag };
enum class RouteSkin { none, lane, faint };
struct Grade {
    int y, water;
    Zone zone;
    RouteSkin route;
    bool trail;
    const Crossing *crossing;
};
Grade terrain_at(int x,int z) noexcept {
    const float fx=static_cast<float>(x), fz=static_cast<float>(z);
    const auto broad=noise(fx*.008F,fz*.008F);
    float y=115.F+5.F*broad+3.F*(noise(fx*.028F+15.F,fz*.028F)-.5F);
    y+=28.F*smooth((fz-1000.F)/700.F);
    const auto mountains=hills(peaks,fx,fz);
    const auto inner=rect(x,z,900,2670,610,1990)?hills(valleyForms,fx,fz):0.F;
    const auto relief=std::max(mountains,inner);
    y+=relief*(.77F+.29F*noise(fx*.0037F,fz*.0037F+37.F));
    y+=.13F*relief*(noise(fx*.012F-5.F,fz*.012F+19.F)-.5F);

    // Town retains its level thresholds, but its green, northbank
    // cottages and cultivated edges each settle into a separate leveled bench.
    const auto green=smooth(1.F-sqr((fx-1382.F)/166.F)-sqr((fz-872.F)/103.F));
    const auto northbank=smooth(1.F-sqr((fx-1390.F)/128.F)-sqr((fz-969.F)/72.F));
    const auto apron=std::max(green,northbank);
    if (apron>0.F) y=std::lerp(y,115.F+2.F*smooth((fx-1390.F)/95.F),smooth(apron*3.4F));

    const auto brook=brook_at(x,z,fx,fz);
    if (brook.banks<1.F) y=std::lerp(brook.bed,y,brook.banks);
    const Crossing *crossing=nullptr;
    auto skin=RouteSkin::none;
    bool clearPath=false;
    const auto groom=[&](RouteSample r,float clear,float feather,RouteSkin finish) {
        if (r.distance2>=sqr(clear+feather)) return;
        const auto d=std::sqrt(r.distance2);
        y=std::lerp(r.y,y,smooth((d-clear)/feather));
        if (d<clear+2.F) {
            clearPath=true;
            if (skin==RouteSkin::none) skin=finish;
        }
    };
    if (!brook.water && rect(x,z,1360,1775,815,1580))
        groom(route(publicRoute,fx,fz),4.F,25.F,RouteSkin::lane);
    if (!brook.water && rect(x,z,1723,1889,1465,1590))
        groom(route(discovery,fx,fz),4.F,18.F,RouteSkin::faint);
    if (!brook.water && rect(x,z,660,1390,450,880))
        groom(route(ridgePath,fx,fz),3.F,24.F,RouteSkin::lane);

    if (!brook.water && rect(x,z,1088,1246,663,813)) {
        groom(route(trollApproach,fx,fz),3.8F,14.F,RouteSkin::faint);
        const float edge=sqr((fx-static_cast<float>(trollCenter.x))/34.F)+
            sqr((fz-static_cast<float>(trollCenter.z))/29.F);
        if (edge<1.66F) {
            // Feather the ledge into the existing terrain outside the combat floor.
            y=std::lerp(static_cast<float>(trollBenchY),y,smooth((edge-1.F)/.66F));
            if (edge<1.10F) clearPath=true;
        }
    }

    if (rect(x,z,1848,1980,1529,1605)) {
        // The roof begins at an offset rock lip. Beyond the lip this is rock
        // mass, not a height-map painting; cave_cut supplies the air volume.
        const auto dz=static_cast<float>(z-caveZ);
        const auto lip=static_cast<float>(caveX)-4.F+.13F*dz+
            5.F*(noise(fx*.031F,fz*.065F)-.5F);
        const auto cliff=smooth((fx-lip)/11.F);
        const auto fence=smooth((34.F-std::abs(dz))/17.F);
        y=std::lerp(y,std::max(y,static_cast<float>(caveFloor+29)),cliff*fence);
    }
    if (brook.water) {
        y=std::min(y,static_cast<float>(brook.water-1));
    } else if ((x>=619 && x<=2210 && std::abs(fz-creek_center(fx))<=12.F) ||
               (rect(x,z,1444,1608,937,1387) && brook.banks<.14F) ||
               rect(x,z,springX-11,springX+11,springZ-15,springZ+15)) {
        // A dry bank must reach the adjoining waterline. The renderer should
        // still draw genuine drops between wet cells in the stepped feeder.
        constexpr std::array edges{std::array{1,0},std::array{-1,0},
                                   std::array{0,1},std::array{0,-1}};
        for (const auto &edge:edges) {
            const auto water=brook_at(x+edge[0],z+edge[1],
                static_cast<float>(x+edge[0]),static_cast<float>(z+edge[1])).water;
            if (water) y=std::max(y,static_cast<float>(water));
        }
    }

    for (const auto &span:crossings) {
        const int along=span.alongX?x:z, across=span.alongX?z:x;
        const int lateral=std::abs(across-span.axis);
        const int past=std::max(span.start-along,along-span.end);
        if (past<=0 && lateral<=span.halfWidth) {
            crossing=&span;
            // Stone under the last few planks meets the graded approach.
            const bool landing=past>=-3 && !brook.water;
            y=landing?static_cast<float>(span.deck-1):
                std::min(y,static_cast<float>(span.deck-1));
        } else if (!brook.water && past>0 && past<=12 && lateral<=span.halfWidth+3) {
            const auto weight=(1.F-smooth(static_cast<float>(past-1)/11.F))*
                (1.F-smooth(static_cast<float>(lateral-span.halfWidth)/3.F));
            y=std::lerp(y,static_cast<float>(span.deck),weight);
            if (lateral<span.halfWidth && past<=8) {
                clearPath=true;
                skin=RouteSkin::lane;
            }
        }
    }
    auto zone=Zone::woodland;
    if (mountains>144.F) zone=Zone::crag;
    else if (brook.banks<.44F) zone=Zone::bank;
    else if (brook.banks<.92F && z>=1020) zone=Zone::ravine;
    else if (inner>80.F || mountains>44.F) zone=Zone::upland;
    else if (town(x,z)||rect(x,z,1190,1540,955,1080)) zone=Zone::meadow;
    return {std::clamp(static_cast<int>(std::round(y)),4,height-30),brook.water,
            zone,skin,clearPath,crossing};
}


struct Palette {
    MaterialRegistry registry;
    MaterialId rock, ridge, granite, wetGranite, loam, grass, deepGrass, moss, silt, gravel, lane;
    MaterialId plank, beam, plaster, shingles, slate, brick, window, water, barley, bloom;
    MaterialId birchBark, darkBark, mapleLeaves, birchLeaves, beechLeaves, hemlockLeaves, fern, hobblebush;
    Palette() {
        const auto add=[&](std::string_view id, Color c, VoxelTextureLayer t=0,
                           bool solid=true,bool liquid=false) {
            return registry.add({"cavern:"+std::string(id),c,solid,true,liquid,t});
        };
        rock=add("bedrock",{.37F,.385F,.385F,1.F},VoxelTexture::stone);
        ridge=add("high-ridge",{.50F,.515F,.54F,1.F});
        granite=add("granite",{.44F,.46F,.47F,1.F},VoxelTexture::stone);
        wetGranite=add("damp-granite",{.385F,.405F,.411F,1.F},CavernTexture::dampStone);
        loam=add("leaf-litter",{.33F,.265F,.17F,1.F},VoxelTexture::dirt);
        grass=add("sunny-sod",{.445F,.58F,.285F,1.F},CavernTexture::meadowStipple);
        deepGrass=add("woodland-sod",{.285F,.435F,.247F,1.F},CavernTexture::forestStipple);
        moss=add("moss",{.245F,.38F,.235F,1.F},CavernTexture::forestStipple);
        silt=add("creek-bed",{.31F,.33F,.27F,1.F},VoxelTexture::stone);
        gravel=add("gravel",{.58F,.49F,.37F,1.F},VoxelTexture::dirt);
        lane=add("packed-earth",{.52F,.395F,.249F,1.F},VoxelTexture::dirt);
        plank=add("oak-plank",{.53F,.341F,.184F,1.F},VoxelTexture::deck);
        beam=add("smoked-beam",{.23F,.139F,.084F,1.F},VoxelTexture::bark);
        plaster=add("limewash",{.89F,.817F,.65F,1.F},CavernTexture::limewash);
        shingles=add("warm-shingles",{.43F,.204F,.136F,1.F},VoxelTexture::deck);
        slate=add("blue-slate",{.28F,.338F,.371F,1.F},VoxelTexture::stone);
        brick=add("kiln-brick",{.51F,.322F,.25F,1.F},VoxelTexture::stone);
        window=add("honey-window",{.96F,.76F,.34F,.58F});
        water=add("brook-water",{.15F,.43F,.46F,.52F},0,false,true);
        barley=add("garden-barley",{.80F,.68F,.32F,1.F},0,false);
        bloom=add("meadow-aster",{.79F,.65F,.79F,1.F},0,false);
        birchBark=add("birch-bark",{.68F,.622F,.502F,1.F},VoxelTexture::bark);
        darkBark=add("forest-bark",{.30F,.221F,.151F,1.F},VoxelTexture::bark);
        mapleLeaves=add("maple-leaf",{.39F,.53F,.216F,1.F},0,false);
        birchLeaves=add("birch-leaf",{.58F,.61F,.278F,1.F},0,false);
        beechLeaves=add("beech-leaf",{.36F,.50F,.252F,1.F},0,false);
        hemlockLeaves=add("hemlock-needle",{.205F,.359F,.249F,1.F},0,false);
        fern=add("fern",{.397F,.55F,.30F,1.F},0,false);
        hobblebush=add("hobblebush",{.274F,.433F,.224F,1.F},0,false);
    }
};

bool in_valley(int x,int z) noexcept { return valleyBounds.contains({x,0,z}); }

enum class Door { east,west,north,south };
struct House {
    int x0,x1,z0,z1,floor,eave;
    Door door;
    bool slate;
    std::string_view name;
};
constexpr std::array houses{
    House{1352,1377,856,880,hearthFloor,127,Door::east,false,"The Birch Hearth"},
    House{1421,1448,851,872,117,126,Door::west,true,"Carpenter's House"},
    House{1428,1452,894,914,117,133,Door::west,false,"Birch Brook Mill"},
    House{1328,1348,862,882,116,123,Door::south,true,"Riverside Workshop"},
    House{1364,1386,958,980,116,125,Door::east,true,"Northbank Cottage"},
    House{1424,1444,956,974,117,124,Door::west,false,"Bridgekeeper's Cottage"}
};
constexpr bool yard_path(int x,int z) noexcept {
    return rect(x,z,1377,1400,866,870) || rect(x,z,1392,1408,818,905) || rect(x,z,1369,1428,846,857) ||
        rect(x,z,1316,1390,848,853) || rect(x,z,1316,1322,848,888) ||
        rect(x,z,1316,1337,886,891) || rect(x,z,1330,1337,887,949) ||
        rect(x,z,1332,1372,942,948) || rect(x,z,1367,1374,941,961) ||
        rect(x,z,1368,1408,952,958) || rect(x,z,1401,1430,969,973) ||
        rect(x,z,1398,1430,898,903) || rect(x,z,1400,1428,856,861);
}
constexpr bool garden(int x,int z) noexcept {
    return rect(x,z,1340,1362,891,905) || rect(x,z,1360,1380,982,990);
}

struct Ray {
    std::span<MaterialId> cells;
    int top{};
    void set(int lower,int upper,MaterialId mat) noexcept {
        lower=std::max(0,lower);
        upper=std::min(upper,static_cast<int>(cells.size()));
        if (lower>=upper) return;
        std::fill(cells.begin()+lower,cells.begin()+upper,mat);
        if (mat) top=std::max(top,upper);
    }
    void trim() noexcept {
        while (top>0 && cells[static_cast<std::size_t>(top-1)]==MaterialId{}) --top;
    }
};

void draw_house(Ray &ray,const Palette &p,const House &h,int x,int z,int ground) noexcept {
    if (!rect(x,z,h.x0-1,h.x1+1,h.z0-1,h.z1+1)) return;
    const auto midX=(h.x0+h.x1)/2;
    const auto midZ=(h.z0+h.z1)/2;
    const int eaveHeight=h.eave+h.x1-midX+1-std::abs(x-midX);
    if (eaveHeight>=h.eave) {
        ray.set(eaveHeight,eaveHeight+1,h.slate?p.slate:p.shingles);
        if (std::abs(x-midX)==0) ray.set(eaveHeight+1,eaveHeight+2,p.beam);
    }
    if (!rect(x,z,h.x0,h.x1,h.z0,h.z1)) {
        if ((h.door==Door::east && x==h.x1+1 && std::abs(z-midZ)<=2) ||
            (h.door==Door::west && x==h.x0-1 && std::abs(z-midZ)<=2) ||
            (h.door==Door::north && z==h.z1+1 && std::abs(x-midX)<=2) ||
            (h.door==Door::south && z==h.z0-1 && std::abs(x-midX)<=2))
            ray.set(ground,h.floor,p.granite);
        return;
    }
    const bool wall=x==h.x0||x==h.x1||z==h.z0||z==h.z1;
    const bool frame=(x==h.x0||x==h.x1) ? (z-h.z0)%7==0||z==h.z1 : (x-h.x0)%7==0;
    if (ground>h.floor) ray.set(h.floor,ground,{});
    ray.set(std::min(ground,h.floor-2),h.floor-1,p.granite);
    ray.set(h.floor-1,h.floor,p.plank);
    if (wall) {
        ray.set(h.floor,h.eave-1,frame?p.beam:p.plaster);
        ray.set(h.eave-1,h.eave,p.beam);
        ray.set(h.eave,eaveHeight,frame?p.beam:p.plaster);
        const bool door=(h.door==Door::east&&x==h.x1&&std::abs(z-midZ)<=2) ||
            (h.door==Door::west&&x==h.x0&&std::abs(z-midZ)<=2) ||
            (h.door==Door::north&&z==h.z1&&std::abs(x-midX)<=2) ||
            (h.door==Door::south&&z==h.z0&&std::abs(x-midX)<=2);
        if (door) ray.set(h.floor,h.floor+7,{});
        else if ((x==h.x0||x==h.x1) ? (std::abs(z-midZ)==4 || std::abs(z-midZ)==5) :
                                      (std::abs(x-midX)==4 || std::abs(x-midX)==5))
            ray.set(h.floor+4,h.floor+7,p.window);
    } else {
        // Long, empty center aisle; cookstove/chimney and furniture off axis.
        if (rect(x,z,h.x0+3,h.x0+5,h.z0+3,h.z0+5)) {
            ray.set(h.floor,h.floor+3,p.granite);
            if (x==h.x0+4&&z==h.z0+4) ray.set(h.floor+3,eaveHeight+4,p.brick);
        }
        if (rect(x,z,h.x1-6,h.x1-3,h.z1-5,h.z1-3))
            ray.set(h.floor,h.floor+2,p.plank);
    }
}

constexpr int cave_center(int x) noexcept {
    if (x<=1886) return caveZ;
    if (x<=1916) return caveZ+(x-1886)/3;
    return caveZ+10+(x-1916)/3;
}
constexpr int cave_walk_y(int x) noexcept {
    return caveFloor-std::clamp((x-1886)/7,0,6);
}
bool cave_footprint(int x,int z) noexcept {
    if (x<caveX-7||x>1952) return false;
    const int offset=z-cave_center(x);
    const int gallery=x>=1916&&x<=1941?13:x>1941?9:7;
    return offset>-gallery && offset<gallery+(x>=1887?2:0);
}
bool cave_cut(Ray &ray,int x,int z,int exterior) noexcept {
    if (!cave_footprint(x,z)) return false;
    const auto offset=z-cave_center(x);
    const auto floor=cave_walk_y(x);
    const bool chamber=x>=1916&&x<=1941;
    // Faults in the granite make a broken, one-sided cleft in front and
    // a higher gallery after the first bend. The route keeps 3m headroom.
    const int lean=offset<0?2:0;
    const int arch=(chamber?18:14)+lean-(offset*offset)/(chamber?14:9);
    ray.set(floor,std::min(exterior,floor+std::max(5,arch)),{});
    return true;
}


enum class PlantKind { maple,birch,beech,hemlock,fern,shrubs,flowers,barley };
struct Plant {
    PlantKind kind;
    CellCoord root;
    int size;
    std::string_view name;
};
constexpr int treeCell=16, herbCell=10;
constexpr std::array ornamental{
    Waypoint{1382,0,838}, Waypoint{1416,0,843}, Waypoint{1372,0,893},
    Waypoint{1409,0,963}, Waypoint{1452,0,934}, Waypoint{1348,0,900},
    Waypoint{1388,0,980}, Waypoint{1432,0,992}
};
bool clear_root(int x,int z,Grade g) noexcept {
    return in_valley(x,z) && !g.trail && !g.crossing && !g.water &&
        !cave_footprint(x,z) && !rect(x,z,658,716,460,507) && g.zone!=Zone::crag;
}
std::optional<Plant> planted_tree(int x,int z,std::uint32_t seed,Grade g,bool ornamentalTree=false) noexcept {
    if (!clear_root(x,z,g)||(!ornamentalTree&&town(x,z))) return {};
    const auto chance=seed%100U;
    if (!ornamentalTree && chance>=(g.zone==Zone::meadow?18U:g.zone==Zone::upland?70U:95U))
        return {};
    if (g.zone==Zone::ravine || g.zone==Zone::upland) {
        if ((seed>>8U)%100U<68U)
            return Plant{PlantKind::hemlock,{x,g.y,z},19+static_cast<int>((seed>>14U)%12U),"Eastern hemlock"};
    }
    const auto mix=(seed>>3U)%10U;
    if (ornamentalTree||mix<4U)
        return Plant{PlantKind::birch,{x,g.y,z},16+static_cast<int>((seed>>12U)%8U),"Yellow birch"};
    if (mix<8U)
        return Plant{PlantKind::maple,{x,g.y,z},19+static_cast<int>((seed>>13U)%9U),"Sugar maple"};
    return Plant{PlantKind::beech,{x,g.y,z},15+static_cast<int>((seed>>12U)%8U),"American beech"};
}
std::optional<Plant> tree_candidate(int gx,int gz,int x,int z) noexcept {
    const auto h=hash(gx+1201,gz-771);
    const int rx=gx*treeCell+5+static_cast<int>(h%7U);
    const int rz=gz*treeCell+5+static_cast<int>((h>>6U)%7U);
    if (std::abs(x-rx)>6||std::abs(z-rz)>6||!in_valley(rx,rz)) return {};
    return planted_tree(rx,rz,h,terrain_at(rx,rz));
}
std::optional<Plant> herb_at(int x,int z,const Grade &g) noexcept {
    if (!clear_root(x,z,g)) return {};
    // Town flowers and gardens use small SceneResident meshes, rather
    // than making each bloom an entire terrain voxel.
    if (town(x,z)) return {};
    const auto h=hash(x/herbCell-613,z/herbCell+927);
    if (x%herbCell!=1+static_cast<int>(h%8U)||z%herbCell!=1+static_cast<int>((h>>6U)%8U))
        return {};
    const auto treeHash=hash(x/treeCell+1201,z/treeCell-771);
    // A seed plot is shared by the tree trunk and the undergrowth;
    // suppress the herb when both species would claim the same root.
    if (x%treeCell==5+static_cast<int>(treeHash%7U)&&
        z%treeCell==5+static_cast<int>((treeHash>>6U)%7U)) return {};
    if (g.zone==Zone::bank||g.zone==Zone::ravine)
        return (h>>9U)%5U<3U ? Plant{PlantKind::fern,{x,g.y,z},3,"Wood fern"} :
                               Plant{PlantKind::shrubs,{x,g.y,z},4,"Hobblebush"};
    if (g.zone==Zone::meadow)
        return Plant{PlantKind::flowers,{x,g.y,z},1,"Wood aster"};
    if ((h>>9U)%5U<3U)
        return Plant{PlantKind::fern,{x,g.y,z},2,"Wood fern"};
    return {};
}
template <typename Visit>
void visit_herbs(int x,int z,const Grade &grade,Visit visitor) {
    if (!in_valley(x,z)||town(x,z)) return;
    const int gx=x/herbCell,gz=z/herbCell;
    const int x0=x%herbCell==0?gx-1:gx,x1=x%herbCell==9?gx+1:gx;
    const int z0=z%herbCell==0?gz-1:gz,z1=z%herbCell==9?gz+1:gz;
    for (int tz=z0;tz<=z1;++tz) {
        for (int tx=x0;tx<=x1;++tx) {
            const auto h=hash(tx-613,tz+927);
            const int rx=tx*herbCell+1+static_cast<int>(h%8U);
            const int rz=tz*herbCell+1+static_cast<int>((h>>6U)%8U);
            const int dx=x-rx,dz=z-rz;
            if (std::abs(dx)>1||std::abs(dz)>1) continue;
            const auto g=dx||dz?terrain_at(rx,rz):grade;
            if (const auto herb=herb_at(rx,rz,g)) visitor(*herb,dx,dz);
        }
    }
}

std::pair<int,int> herb_extent(const Plant &herb,int dx,int dz) noexcept {
    const auto y=static_cast<int>(herb.root.y);
    if (dx==0&&dz==0)
        return {y,y+std::min(herb.size,2)};
    if ((dx==0)!=(dz==0) && (herb.kind==PlantKind::fern||herb.kind==PlantKind::shrubs)) {
        const bool tilt=(hash(static_cast<int>(herb.root.x),static_cast<int>(herb.root.z))&1U)!=0;
        const auto layer=(dx==0)==tilt?0:1;
        return {y+layer,y+layer+1};
    }
    // Give the shrub a lower broad foot, not a higher rectangular spike.
    if (dx&&dz&&herb.kind==PlantKind::shrubs&&dx==dz)
        return {y,y+1};
    return {};
}

template <typename Visit>
void visit_trees(int x,int z,Visit visitor) {
    if (!in_valley(x,z)) return;
    if (rect(x,z,1320,1460,826,1000)) {
        for (const auto &t:ornamental)
            if (std::abs(x-t.x)<=6 && std::abs(z-t.z)<=6)
                if (auto plant=planted_tree(t.x,t.z,hash(t.x,t.z),terrain_at(t.x,t.z),true))
                    visitor(*plant);
    }
    const int gx=x/treeCell,gz=z/treeCell;
    // The anchors are 5..11 in a 16-cell plot; most rays need one
    // candidate. Only crown rays near a plot edge check a neighbor.
    const int left=x%treeCell<=1?gx-1:gx;
    const int right=x%treeCell==15?gx+1:gx;
    const int behind=z%treeCell<=1?gz-1:gz;
    const int ahead=z%treeCell==15?gz+1:gz;
    for (int rz=behind;rz<=ahead;++rz)
        for (int rx=left;rx<=right;++rx)
            if (auto p=tree_candidate(rx,rz,x,z)) visitor(*p);
}
struct TreeRay {
    int trunk, leavesLow, leavesHigh;
    MaterialId bark, foliage;
};
TreeRay tree_ray(const Palette &m,const Plant &p,int x,int z) noexcept {
    const int dx=x-static_cast<int>(p.root.x),dz=z-static_cast<int>(p.root.z);
    const int d2=dx*dx+dz*dz, d=std::max(std::abs(dx),std::abs(dz));
    const int g=static_cast<int>(p.root.y),h=p.size;
    if (p.kind==PlantKind::hemlock) {
        if (d>5) return {};
        const int low=g+5+static_cast<int>(hash(dx,dz)%3U)+(d==5?3:0);
        const int shelf=(d>=3&&std::abs(dx-dz)<=1)?2:0;
        const int high=g+h+2-d*3+shelf;
        return {d2==0?g+h:0,low,high,m.darkBark,m.hemlockLeaves};
    }
    if (d2>36) return {};
    const auto irregular=static_cast<int>(hash(dx+z,dz-x)%4U);
    const int low=g+h-7+d/2+irregular/2;
    const int high=g+h+4-d2/8-irregular;
    const auto color=p.kind==PlantKind::maple?m.mapleLeaves:
        p.kind==PlantKind::birch?m.birchLeaves:m.beechLeaves;
    // Wide hardwood forks are angular on purpose. The center trunk
    // stays solid; the crown and the flexible fern tops are passable.
    const bool fork=d==1 && ((hash(x+11,z)>>12U)%4U<2U);
    return {d2==0?g+h:0,fork?low-2:low,high,p.kind==PlantKind::birch?m.birchBark:m.darkBark,color};
}

constexpr std::array logs{
    Waypoint{1484,0,1134}, Waypoint{1539,0,1210}, Waypoint{1554,0,1246},
    Waypoint{1605,0,1314}, Waypoint{1632,0,1383}, Waypoint{1681,0,1435},
    Waypoint{1702,0,1535}, Waypoint{1812,0,1546}
};

MaterialId surface_material(const Palette &p,int x,int z,const Grade &g) noexcept {
    if (g.water) return p.silt;
    if (g.route==RouteSkin::lane||yard_path(x,z))
        return g.zone==Zone::upland||g.zone==Zone::ravine?p.gravel:p.lane;
    if (g.route==RouteSkin::faint && noise(static_cast<float>(x)*.067F,static_cast<float>(z)*.095F)>.53F)
        return p.loam;
    if (garden(x,z)) return p.loam;
    if (g.zone==Zone::crag) return g.y>345?p.ridge:p.granite;
    if (g.zone==Zone::bank) return p.moss;
    if (g.zone==Zone::meadow) return p.grass;
    if (g.zone==Zone::ravine) return p.moss;
    return p.deepGrass;
}
bool stone_shoulder(int x,int z) noexcept {
    if (!rect(x,z,1810,1970,1511,1635)) return false;
    const auto dx=static_cast<float>(x-1888), dz=static_cast<float>(z-1556);
    const auto radial=sqr(dx/81.F)+sqr(dz/56.F);
    return radial < .52F + .47F*noise(static_cast<float>(x)*.062F,static_cast<float>(z)*.056F);
}
struct Erratic { int x,z,wx,wz,rise; };
constexpr std::array boulders{
    Erratic{1519,1216,6,5,6}, Erratic{1616,1349,7,8,6},
    Erratic{1729,1475,8,6,7}, Erratic{1790,1524,9,6,8},
    Erratic{1843,1548,10,10,13}, Erratic{1855,1550,8,6,9},
    Erratic{1858,1582,7,8,7}, Erratic{1882,1570,7,7,7}
};
int erratic_top(int x,int z) noexcept {
    if (!rect(x,z,1508,1895,1205,1598)) return 0;
    for (const auto b:boulders) {
        if (std::abs(x-b.x)>b.wx||std::abs(z-b.z)>b.wz) continue;
        const auto dx=static_cast<float>(x-b.x)/static_cast<float>(b.wx);
        const auto dz=static_cast<float>(z-b.z)/static_cast<float>(b.wz);
        const auto profile=std::max(std::abs(dx+.24F*dz),std::abs(dz))+
            .13F*noise(static_cast<float>(x)*.18F,static_cast<float>(z)*.18F);
        if (profile<1.F)
            return 1+static_cast<int>(static_cast<float>(b.rise)*(1.F-profile*.77F));
    }
    return 0;
}

void troll_woods_detail(Ray &ray,const Palette &p,int x,int z,const Grade &g) noexcept {
    if (!rect(x,z,1103,1172,677,739)) return;
    constexpr std::array cover{
        Erratic{1140,698,4,4,7}, Erratic{1129,709,4,3,6},
        Erratic{1110,696,3,5,4}, Erratic{1166,727,3,3,4}
    };
    for (const auto b:cover) {
        const float dx=static_cast<float>(x-b.x)/static_cast<float>(b.wx),
                    dz=static_cast<float>(z-b.z)/static_cast<float>(b.wz);
        const float d=sqr(dx+.19F*dz)+sqr(dz);
        if (d>=1.F) continue;
        const auto rise=std::max(1,b.rise-static_cast<int>(d*static_cast<float>(b.rise-1)));
        ray.set(g.y,g.y+rise,p.granite);
        if (((x+z)%4)!=0) ray.set(g.y+rise-1,g.y+rise,p.moss);
    }
    // The fallen birch is a recognizable marker at the mouth of the spur,
    // not a gate: both sides of the route and a clear retreat stay open.
    const int dx=x-1143;
    if (dx>=0&&dx<=13&&std::abs(z-(731+dx/6))<=1) {
        ray.set(g.y,g.y+2,p.birchBark);
        if (dx%4==0) ray.set(g.y+2,g.y+3,p.moss);
    }
}

void town_detail(Ray &ray,const Palette &p,int x,int z,const Grade &g) noexcept {
    for (const auto &h:houses) draw_house(ray,p,h,x,z,g.y);
    // Low walls and work surfaces terminate views without boxing in the town.
    if (rect(x,z,1350,1374,887,890))
        ray.set(g.y,g.y+2,p.granite);
    if (rect(x,z,1378,1380,866,870))
        ray.set(g.y,hearthFloor,p.granite);
    if (rect(x,z,1378,1383,871,875) || rect(x,z,1430,1436,884,887))
        ray.set(g.y,g.y+2,p.plank);
    if (rect(x,z,1340,1362,891,891) || rect(x,z,1340,1362,905,905) ||
        rect(x,z,1340,1340,891,905))
        ray.set(g.y,g.y+2,p.beam);
    // Mill waterwheel: a stepped dark rim and spokes on the creek-facing gable.
    if ((x==1436||x==1442)&&z>=918&&z<=930)
        ray.set(std::min(109,g.y),112,p.plank);
    if (z>=914&&z<=916&&x>=1431&&x<=1447) {
        const int dx=x-1439;
        for (int y=106;y<=122;++y) {
            const int dy=y-114,d2=dx*dx+dy*dy;
            if ((d2>=46&&d2<=72)||((dx==0||dy==0)&&d2<56))
                ray.set(y,y+1,p.beam);
        }
    }
    // A worn textile runner leads from the doorway to the keeper.
    if (rect(x,z,1359,1375,866,870))
        ray.set(hearthFloor-1,hearthFloor,(z==866||z==870) ? p.slate : p.brick);
    if (rect(x,z,1358,1374,860,876)) {
        for (std::size_t i = 0; i < hearthDisplays.size(); ++i) {
            const auto &display = hearthDisplays[i];
            if (!rect(x,z,static_cast<int>(display.x)-1,static_cast<int>(display.x)+1,
                       static_cast<int>(display.z)-1,static_cast<int>(display.z)+1))
                continue;
            ray.set(hearthFloor,starterShelfTop-1,i==3 ? p.granite : p.beam);
            ray.set(starterShelfTop-1,starterShelfTop,i==1||i==4 ? p.slate : p.plank);
        }
    }
    // Books along the far wall, not in the footpath or on a pickup stand.
    if (rect(x,z,1353,1354,863,873)) {
        ray.set(hearthFloor,hearthFloor+3,p.plank);
        if (z%4!=0)
            ray.set(hearthFloor+3,hearthFloor+5,z%3==0 ? p.brick : p.slate);
        ray.set(hearthFloor+5,hearthFloor+6,p.beam);
    }
    // A stone well marks the hearth green, outside the through lane.
    const int around=(x-1383)*(x-1383)+(z-852)*(z-852);
    if (around>=5&&around<=12) ray.set(g.y,g.y+2,p.granite);
    if ((x==1380||x==1386)&&z==852) ray.set(g.y+1,g.y+7,p.beam);
    if (rect(x,z,1379,1387,850,854)) ray.set(g.y+6,g.y+7,p.shingles);
}

constexpr Color russet{.51F,.313F,.169F,1.F}, cream{.78F,.681F,.525F,1.F};
constexpr Color dark{.17F,.14F,.101F,1.F};
constexpr std::array deerModel{
    SceneBox{{0,.91F,-.05F},{.36F,.46F,.84F},russet},
    SceneBox{{0,1.13F,.32F},{.24F,.54F,.24F},russet},
    SceneBox{{0,1.43F,.48F},{.26F,.29F,.33F},russet},
    SceneBox{{0,1.38F,.65F},{.19F,.14F,.18F},cream},
    SceneBox{{.13F,1.63F,.39F},{.16F,.13F,.12F},russet},
    SceneBox{{-.13F,1.63F,.39F},{.16F,.13F,.12F},russet},
    SceneBox{{.13F,.36F,.21F},{.085F,.72F,.095F},dark,1},
    SceneBox{{-.13F,.36F,.21F},{.085F,.72F,.095F},dark,-1},
    SceneBox{{.13F,.36F,-.34F},{.085F,.72F,.095F},dark,-1},
    SceneBox{{-.13F,.36F,-.34F},{.085F,.72F,.095F},dark,1},
    SceneBox{{0,.89F,-.53F},{.13F,.16F,.12F},cream}
};
constexpr std::array hareModel{
    SceneBox{{0,.19F,-.04F},{.22F,.27F,.34F},russet},
    SceneBox{{0,.27F,.126F},{.171F,.212F,.138F},russet},
    SceneBox{{.043F,.417F,.112F},{.038F,.166F,.052F},russet},
    SceneBox{{-.043F,.399F,.09F},{.04F,.133F,.06F},russet},
    SceneBox{{0,.145F,-.213F},{.092F,.10F,.071F},cream}
};
constexpr Color jayBlue{.22F,.421F,.623F,1.F}, jayGray{.47F,.54F,.56F,1.F};
constexpr std::array jayModel{
    SceneBox{{0,.123F,.01F},{.14F,.15F,.27F},jayBlue},
    SceneBox{{0,.21F,.12F},{.101F,.11F,.11F},jayGray},
    SceneBox{{0,.261F,.104F},{.065F,.053F,.10F},jayBlue},
    SceneBox{{0,.177F,.189F},{.055F,.05F,.08F},dark},
    SceneBox{{0,.099F,-.18F},{.092F,.051F,.16F},jayBlue},
    SceneBox{{.098F,.115F,-.005F},{.079F,.035F,.201F},jayBlue,1},
    SceneBox{{-.098F,.115F,-.005F},{.079F,.035F,.201F},jayBlue,-1}
};

constexpr Color gardenGreen{.29F,.43F,.22F,1.F}, petal{.67F,.56F,.77F,1.F};
constexpr std::array asterModel{
    SceneBox{{0,.14F,0},{.032F,.28F,.038F},gardenGreen},
    SceneBox{{.062F,.12F,0},{.15F,.032F,.051F},gardenGreen},
    SceneBox{{-.045F,.18F,.01F},{.125F,.032F,.052F},gardenGreen},
    SceneBox{{0,.283F,0},{.110F,.049F,.103F},petal},
    SceneBox{{0,.31F,0},{.045F,.018F,.042F},{.89F,.73F,.40F,1.F}}
};
constexpr std::array barleyModel{
    SceneBox{{-.082F,.16F,.04F},{.026F,.32F,.026F},gardenGreen},
    SceneBox{{.07F,.20F,-.03F},{.029F,.40F,.029F},gardenGreen},
    SceneBox{{.005F,.18F,-.064F},{.025F,.36F,.027F},gardenGreen},
    SceneBox{{-.082F,.32F,.04F},{.060F,.12F,.052F},{.71F,.56F,.26F,1.F}},
    SceneBox{{.07F,.395F,-.03F},{.060F,.12F,.052F},{.83F,.67F,.35F,1.F}},
    SceneBox{{.005F,.36F,-.064F},{.059F,.11F,.054F},{.77F,.62F,.29F,1.F}}
};

// Accent residents use sub-voxel shapes without turning every herb into a
// new terrain material. A few grouped individuals read better from the
// trail than another uniform carpet of ground cover.
constexpr Color jewelLeaf{.27F,.46F,.24F,1.F}, jewelGold{.92F,.57F,.20F,1.F};
constexpr std::array jewelweedModel{
    SceneBox{{0,.275F,0},{.026F,.55F,.027F},jewelLeaf},
    SceneBox{{-.086F,.22F,.011F},{.184F,.033F,.087F},jewelLeaf},
    SceneBox{{.097F,.37F,-.015F},{.196F,.037F,.093F},jewelLeaf},
    SceneBox{{-.064F,.467F,0},{.15F,.032F,.062F},gardenGreen},
    SceneBox{{.041F,.515F,.041F},{.112F,.052F,.066F},jewelGold},
    SceneBox{{.089F,.476F,.045F},{.049F,.060F,.047F},{.83F,.38F,.12F,1.F}},
    SceneBox{{-.036F,.450F,.065F},{.058F,.058F,.048F},jewelGold}
};
constexpr Color berryLeaf{.30F,.45F,.245F,1.F}, berryBract{.87F,.875F,.77F,1.F};
constexpr std::array bunchberryModel{
    SceneBox{{0,.10F,0},{.024F,.20F,.024F},gardenGreen},
    SceneBox{{0,.115F,0},{.32F,.030F,.095F},berryLeaf},
    SceneBox{{0,.116F,0},{.090F,.030F,.31F},berryLeaf},
    SceneBox{{0,.213F,0},{.132F,.032F,.055F},berryBract},
    SceneBox{{0,.215F,0},{.052F,.033F,.124F},berryBract},
    SceneBox{{0,.235F,0},{.036F,.024F,.035F},{.55F,.53F,.28F,1.F}}
};

constexpr Color squirrelRed{.58F,.29F,.14F,1.F}, squirrelTail{.41F,.215F,.13F,1.F};
constexpr std::array squirrelModel{
    SceneBox{{0,.155F,0},{.19F,.213F,.34F},squirrelRed},
    SceneBox{{0,.09F,.032F},{.145F,.116F,.235F},cream},
    SceneBox{{0,.224F,.184F},{.157F,.146F,.148F},squirrelRed},
    SceneBox{{0,.192F,.269F},{.091F,.063F,.077F},squirrelTail},
    SceneBox{{-.059F,.307F,.157F},{.042F,.071F,.041F},squirrelRed},
    SceneBox{{.059F,.307F,.157F},{.042F,.071F,.041F},squirrelRed},
    SceneBox{{-.075F,.239F,.225F},{.024F,.028F,.026F},dark},
    SceneBox{{.075F,.239F,.225F},{.024F,.028F,.026F},dark},
    SceneBox{{0,.18F,-.198F},{.17F,.177F,.123F},squirrelTail},
    SceneBox{{0,.296F,-.266F},{.149F,.21F,.136F},squirrelRed},
    SceneBox{{0,.413F,-.293F},{.106F,.095F,.117F},squirrelTail},
    SceneBox{{-.071F,.048F,-.097F},{.062F,.093F,.104F},squirrelTail,1},
    SceneBox{{.071F,.048F,-.097F},{.062F,.093F,.104F},squirrelTail,-1},
    SceneBox{{-.058F,.05F,.12F},{.046F,.091F,.074F},squirrelRed,-1},
    SceneBox{{.058F,.05F,.12F},{.046F,.091F,.074F},squirrelRed,1}
};

constexpr Color grouseGray{.44F,.40F,.34F,1.F}, grouseBar{.31F,.27F,.24F,1.F};
constexpr std::array grouseModel{
    SceneBox{{0,.194F,0},{.23F,.253F,.43F},grouseGray},
    SceneBox{{0,.164F,.113F},{.169F,.142F,.224F},cream},
    SceneBox{{0,.285F,.174F},{.162F,.166F,.154F},grouseBar},
    SceneBox{{0,.362F,.202F},{.131F,.107F,.135F},grouseGray},
    SceneBox{{0,.432F,.175F},{.081F,.064F,.080F},grouseBar},
    SceneBox{{0,.338F,.291F},{.048F,.038F,.072F},dark},
    SceneBox{{-.057F,.373F,.255F},{.025F,.029F,.025F},dark},
    SceneBox{{.057F,.373F,.255F},{.025F,.029F,.025F},dark},
    SceneBox{{0,.223F,-.215F},{.182F,.075F,.188F},grouseGray},
    SceneBox{{0,.263F,-.282F},{.255F,.063F,.109F},grouseBar},
    SceneBox{{0,.293F,-.313F},{.241F,.020F,.065F},grouseGray},
    SceneBox{{-.108F,.202F,-.052F},{.038F,.105F,.251F},grouseBar},
    SceneBox{{.108F,.202F,-.052F},{.038F,.105F,.251F},grouseBar},
    SceneBox{{-.063F,.051F,.043F},{.031F,.110F,.066F},dark,1},
    SceneBox{{.063F,.051F,.043F},{.031F,.110F,.066F},dark,-1}
};

struct HabitatPoint { int x,z; };
constexpr std::array brookJewelweed{
    HabitatPoint{1413,939},HabitatPoint{1415,940},HabitatPoint{1416,938},
    HabitatPoint{1422,945},HabitatPoint{1423,947},
    HabitatPoint{1544,1179},HabitatPoint{1545,1180},HabitatPoint{1547,1180},
    HabitatPoint{1538,1216},HabitatPoint{1539,1217},
    HabitatPoint{1571,1262},HabitatPoint{1570,1263},HabitatPoint{1569,1265}
};
constexpr std::array woodsBunchberry{
    HabitatPoint{1395,991},HabitatPoint{1397,992},HabitatPoint{1398,994},
    HabitatPoint{1425,1018},HabitatPoint{1424,1020},HabitatPoint{1427,1021},
    HabitatPoint{1464,1067},HabitatPoint{1464,1069},HabitatPoint{1466,1069},
    HabitatPoint{1631,1315},HabitatPoint{1632,1318},HabitatPoint{1634,1318},
    HabitatPoint{1680,1446},HabitatPoint{1681,1447},HabitatPoint{1682,1448},
    HabitatPoint{1833,1560},HabitatPoint{1834,1562},HabitatPoint{1836,1564}
};

class BrookScene final : public WorldSceneProvider {
  public:
    BrookScene() {
        // Figures use the same entity/simulation registry as every Birch actor.
        const auto npc=[&](std::string_view name,int x,int z,SceneRole role) {
            people_.push_back({name,position({x,terrain_at(x,z).y,z}),role});
        };
        npc("Iona, miller",1416,903,SceneRole::patrol);
        npc("Alden, carpenter",1414,862,SceneRole::notice);
        npc("Mara, innkeeper",1386,874,SceneRole::notice);
        people_.push_back({starterMentorName,position({1359,hearthFloor,868}),SceneRole::notice});
        npc("Wren, gardener",1349,887,SceneRole::patrol);
        npc("Elin, bridgekeeper",1416,949,SceneRole::wait);
        const auto planting=[&](std::string_view name,std::span<const SceneBox> model,int x,int z,float h) {
            creatures_.push_back({.name=name,.home={x,terrain_at(x,z).y,z},
                                  .radius=.18F,.height=h,.model=model,.plant=true});
        };
        for (int x=1342;x<1361;x+=4)
            for (int z=893;z<904;z+=3)
                planting("Barley",barleyModel,x,z,.47F);
        for (int x=1361;x<=1379;x+=4)
            for (int z=983;z<991;z+=3)
                planting("Barley",barleyModel,x,z,.47F);
        for (const auto [x,y,z]:std::array{
                Waypoint{1384,0,859},Waypoint{1383,0,860},Waypoint{1385,0,861},
                Waypoint{1411,0,875},Waypoint{1413,0,874},Waypoint{1412,0,877},
                Waypoint{1377,0,950},Waypoint{1378,0,952},Waypoint{1380,0,951},
                Waypoint{1411,0,935},Waypoint{1412,0,937},Waypoint{1414,0,937}})
            planting("Wood aster",asterModel,x,z,.34F);

        const auto plantingAccent=[&](const auto &points,std::string_view name,
                                      std::span<const SceneBox> model,float radius,float h) {
            for (const auto [x,z]:points) {
                const auto g=terrain_at(x,z);
                if (clear_root(x,z,g) && !yard_path(x,z) && !material({x,g.y,z}))
                    creatures_.push_back({.name=name,.home={x,g.y,z},.radius=radius,
                                          .height=h,.model=model,.plant=true});
            }
        };
        plantingAccent(brookJewelweed,"Spotted jewelweed",jewelweedModel,.24F,.55F);
        plantingAccent(woodsBunchberry,"Bunchberry",bunchberryModel,.17F,.25F);

        const auto wildlife=[&](std::string_view name,std::span<const SceneBox> model,
            int x,int z,int destX,int destZ,float radius,float h,float hop) {
            const auto home=CellCoord{x,terrain_at(x,z).y,z};
            const auto destination=CellCoord{destX,terrain_at(destX,destZ).y,destZ};
            // A visual resident is tied to its home column, not a permanent
            // entity marooned on an evicted chunk at the end of its loop.
            if (columnOf(home)!=columnOf(destination)) return;
            creatures_.push_back({.name=name,.home=home,.destination=destination,
                                  .radius=radius,.height=h,.model=model,.travelTicks=360,
                                  .pauseTicks=145U+hash(x,z)%210U,.hopHeight=hop,.strideTicks=34});
        };
        wildlife("Snowshoe hare",hareModel,1424,997,1435,1002,.17F,.50F,.28F);
        wildlife("Snowshoe hare",hareModel,1456,1078,1445,1082,.17F,.50F,.28F);
        wildlife("Snowshoe hare",hareModel,1542,1271,1548,1256,.17F,.50F,.28F);
        wildlife("White-tailed deer",deerModel,1498,1112,1505,1129,.54F,1.70F,0.F);
        wildlife("White-tailed deer",deerModel,1518,1401,1527,1390,.54F,1.70F,0.F);
        wildlife("White-tailed deer",deerModel,1549,1521,1558,1510,.54F,1.70F,0.F);
        wildlife("Blue jay",jayModel,1401,961,1401,979,.20F,.32F,2.4F);
        wildlife("Blue jay",jayModel,1542,1314,1557,1314,.20F,.32F,2.8F);
        wildlife("Blue jay",jayModel,1586,1594,1582,1574,.20F,.32F,3.0F);
        for (int z=725;z<1630;z+=67) {
            for (int x=1025;x<1900;x+=57) {
                const auto h=hash(x,z);
                if (h%100U>=26U||town(x,z)) continue;
                const bool deer=(h>>9U)%5U==0U,jay=(h>>16U)%5U==0U;
                const auto nx=x+((x%64)<42?11:-11);
                const auto nz=z+((z%64)<42?8:-8);
                auto a=terrain_at(x,z),b=terrain_at(nx,nz);
                if (!clear_root(x,z,a)||!clear_root(nx,nz,b)||std::abs(a.y-b.y)>4) continue;
                if (deer) wildlife("White-tailed deer",deerModel,x,z,nx,nz,.54F,1.70F,0.F);
                else if (jay) wildlife("Blue jay",jayModel,x,z,nx,nz,.2F,.32F,2.2F);
                else wildlife("Snowshoe hare",hareModel,x,z,nx,nz,.17F,.50F,.28F);
            }
        }
        const auto forestResident=[&](std::string_view name,std::span<const SceneBox> body,
                                      HabitatPoint a,HabitatPoint b,float radius,float h,
                                      unsigned travel,unsigned pause,float hop,unsigned stride) {
            const auto ground=[&](HabitatPoint p) { return terrain_at(p.x,p.z).y; };
            const auto ay=ground(a), by=ground(b);
            const CellCoord home{a.x,ay,a.z}, end{b.x,by,b.z};
            // The simple resident API interpolates a short leg inside its
            // home column. Keep the full body clear of terrain along that
            // line (rather than asking the generic engine for a pathfinder).
            const auto steps=std::max(std::abs(b.x-a.x),std::abs(b.z-a.z))*2;
            if (steps==0 || columnOf(home)!=columnOf(end)) return;
            for (int i=0;i<=steps;++i) {
                const auto t=static_cast<float>(i)/static_cast<float>(steps);
                const auto x=std::lerp(static_cast<float>(a.x)+.5F,static_cast<float>(b.x)+.5F,t);
                const auto z=std::lerp(static_cast<float>(a.z)+.5F,static_cast<float>(b.z)+.5F,t);
                const auto y=std::lerp(static_cast<float>(ay),static_cast<float>(by),t);
                const auto spread=radius/kWorldVoxelSize;
                for (const auto ox:{-spread,spread})
                    for (const auto oz:{-spread,spread}) {
                        const auto gx=static_cast<int>(std::floor(x+ox)),gz=static_cast<int>(std::floor(z+oz));
                        const auto g=terrain_at(gx,gz);
                        if (!clear_root(gx,gz,g) || yard_path(gx,gz) ||
                            std::abs(y-static_cast<float>(g.y))>1.F ||
                            p_.registry[material({gx,g.y,gz})].solid ||
                            p_.registry[material({gx,g.y+1,gz})].solid)
                            return;
                    }
            }
            creatures_.push_back({.name=name,.home=home,.destination=end,.radius=radius,.height=h,
                                  .model=body,.travelTicks=travel,.pauseTicks=pause,.hopHeight=hop,
                                  .strideTicks=stride});
        };
        // The squirrel bounds a few steps and pauses. The grouse walks low
        // through the shaded fringe with a short tail silhouette above it.
        forestResident("American red squirrel",squirrelModel,{1411,946},{1418,943},
                       .37F,.47F,190,116,.20F,24);
        forestResident("American red squirrel",squirrelModel,{1465,1064},{1466,1070},
                       .37F,.47F,199,162,.24F,26);
        forestResident("American red squirrel",squirrelModel,{1631,1314},{1634,1321},
                       .37F,.47F,208,137,.24F,23);
        forestResident("Ruffed grouse",grouseModel,{1426,1016},{1429,1022},
                       .36F,.47F,305,91,.03F,51);
        forestResident("Ruffed grouse",grouseModel,{1681,1447},{1684,1452},
                       .36F,.47F,330,210,.035F,47);
        forestResident("Ruffed grouse",grouseModel,{1830,1559},{1833,1565},
                       .36F,.47F,295,185,.035F,49);
        const auto sign=[&](std::string_view name,std::string_view direction,int x,int z) {
            const auto base=position({x,terrain_at(x,z).y,z});
            signs_.push_back({{name,{base+Vec3{-.50F,.73F,-.08F},
                                     base+Vec3{.50F,1.52F,.08F}}},direction});
        };
        sign("Birch Brook","Birch Brook Mill",1408,844);
        sign("Northbank Trail","Brook overlook",1407,956);
        sign("West ridge path","Ridge lookout",1371,845);
        sign("Old Cut","Birch copse",1202,789);
        sounds_={
            SoundSource{1,metres(1398,111,925),SoundCue::creek,.44F},
            SoundSource{2,metres(1439,111,925),SoundCue::creek,.49F},
            SoundSource{3,metres(1336,111,908),SoundCue::creek,.37F},
            SoundSource{4,metres(springX,springLevel,springZ),SoundCue::drop,.45F},
            SoundSource{5,metres(1544,129,1187),SoundCue::creek,.36F},
            SoundSource{6,metres(1528,136,1238),SoundCue::creek,.26F}
        };
        landmarks_={
            SceneLandmark{"birch-brook","Birch Brook",spawn(),{}},
            SceneLandmark{"birch-brook","Northbank Trail",trailMetres[2],publicCells},
            SceneLandmark{"birch-brook","West Ridge Lookout",ridge_lookout(),{}}
        };
    }

    WorldBounds bounds() const noexcept override { return world_bounds; }
    SceneBiome biome() const noexcept override { return {"birch-brook","Birch Brook"}; }
    const MaterialRegistry &materials() const noexcept override { return p_.registry; }
    Vec3 spawn() const noexcept override { return hearthSpawn; }
    MaterialId deep_material() const noexcept override { return p_.rock; }
    std::size_t plant_capacity() const noexcept override { return 120; }
    bool show_weather_hud() const noexcept override { return false; }
    std::span<const SceneSign> signs() const noexcept override { return signs_; }
    std::span<const SceneNpc> npcs() const noexcept override { return people_; }
    std::span<const SceneResident> residents() const noexcept override { return creatures_; }
    std::span<const SoundSource> shore_sounds() const noexcept override { return sounds_; }
    std::span<const SceneLandmark> landmarks() const noexcept override { return landmarks_; }

    int ground_height(std::int64_t x,std::int64_t z) const override {
        if (!bounds().contains({x,0,z})) return 0;
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        return walk_y(ix,iz,terrain_at(ix,iz));
    }
    DistantSurface navigation_surface(std::int64_t x,std::int64_t z) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        return nav(ix,iz,terrain_at(ix,iz));
    }
    DistantSurface exterior_surface(std::int64_t x,std::int64_t z) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        return exterior(ix,iz,terrain_at(ix,iz));
    }
    SceneColumnSample sample_column(std::int64_t x,std::int64_t z,std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        return sample(ix,iz,terrain_at(ix,iz),cells);
    }
    ScenePackRay pack_ray(std::int64_t x,std::int64_t z,std::span<MaterialId> cells,
                          std::vector<ScenePlant> &roots,bool views) const override {
        if (!bounds().contains({x,0,z})) return {};
        const auto ix=static_cast<int>(x),iz=static_cast<int>(z);
        const auto g=terrain_at(ix,iz);
        const auto ray=sample(ix,iz,g,cells);
        if (ray.plant) roots.push_back(*ray.plant);
        if (!views) return {ray.top};
        const auto navigation=nav(ix,iz,g);
        return {ray.top,walk_y(ix,iz,g),navigation,exterior(ix,iz,g),navigation.color};
    }
    MaterialId material(CellCoord c) const override {
        if (!bounds().contains(c)) return {};
        const auto x=static_cast<int>(c.x),z=static_cast<int>(c.z);
        const auto g=terrain_at(x,z);
        if (c.y<g.y-5 && !cave_footprint(x,z) && !spring(x,z)) return p_.rock;
        std::array<MaterialId,height> cells{};
        const auto ray=sample(x,z,g,cells);
        return c.y<ray.top ? cells[static_cast<std::size_t>(c.y)] : MaterialId{};
    }
    std::optional<CellCoord> plant_owner(CellCoord c,MaterialId id) const override {
        if (!bounds().contains(c)) return {};
        const int x=static_cast<int>(c.x),z=static_cast<int>(c.z),y=static_cast<int>(c.y);
        if (id==p_.fern||id==p_.hobblebush||id==p_.barley||id==p_.bloom) {
            std::optional<CellCoord> owner;
            const auto grade=terrain_at(x,z);
            visit_herbs(x,z,grade,[&](const Plant &herb,int dx,int dz) {
                const auto [lo,hi]=herb_extent(herb,dx,dz);
                if (id==herb_material(herb.kind)&&y>=std::max(lo,grade.y)&&y<hi)
                    owner=herb.root;
            });
            return owner;
        }
        if (id!=p_.birchBark&&id!=p_.darkBark&&id!=p_.mapleLeaves&&id!=p_.birchLeaves&&
            id!=p_.beechLeaves&&id!=p_.hemlockLeaves) return {};
        std::optional<CellCoord> owner;
        visit_trees(x,z,[&](const Plant &plant) {
            const auto ray=tree_ray(p_,plant,x,z);
            if ((id==ray.foliage&&y>=ray.leavesLow&&y<ray.leavesHigh)||
                (id==ray.bark&&y>=plant.root.y&&y<ray.trunk)) owner=plant.root;
        });
        return owner;
    }
    SoundCue step_sound(MaterialId id) const noexcept override {
        if (id==p_.plank || id==p_.beam || id==p_.birchBark || id==p_.darkBark) return SoundCue::wood;
        if (id==p_.granite || id==p_.wetGranite || id==p_.gravel || id==p_.silt ||
            id==p_.rock || id==p_.ridge) return SoundCue::gravel;
        if (id==p_.water) return SoundCue::wet;
        return id==p_.lane||id==p_.loam?SoundCue::dirt:SoundCue::grass;
    }
    int pond_depth(std::int64_t x,std::int64_t z) const noexcept override {
        if (!bounds().contains({x,0,z})) return 0;
        const int ix=static_cast<int>(x),iz=static_cast<int>(z);
        const auto g=terrain_at(ix,iz);
        return g.water?std::max(0,g.water-g.y):0;
    }

  private:
    MaterialId herb_material(PlantKind kind) const noexcept {
        return kind==PlantKind::fern?p_.fern:kind==PlantKind::shrubs?p_.hobblebush:
               kind==PlantKind::barley?p_.barley:p_.bloom;
    }
    int walk_y(int x,int z,const Grade &g) const noexcept {
        if (cave_footprint(x,z)) return std::min(g.y,cave_walk_y(x));
        if (g.crossing) return g.crossing->deck;
        if (town(x,z))
            for (const auto &h:houses)
                if (rect(x,z,h.x0,h.x1,h.z0,h.z1)) return h.floor;
        return g.y;
    }
    DistantSurface nav(int x,int z,const Grade &g) const noexcept {
        const auto id=g.crossing?p_.plank:g.water?p_.water:surface_material(p_,x,z,g);
        // Map reads only walking surfaces; a cave's exterior roof is separate.
        auto color=p_.registry[id].color;
        color.a=1.F;
        return {g.water&&!g.crossing?std::max(g.water,g.y):walk_y(x,z,g),color};
    }
    DistantSurface exterior(int x,int z,const Grade &g) const noexcept {
        if (town(x,z))
            for (const auto &h:houses)
                if (rect(x,z,h.x0,h.x1,h.z0,h.z1))
                    return {h.eave+h.x1-(h.x0+h.x1)/2+1-std::abs(x-(h.x0+h.x1)/2),
                            p_.registry[h.slate?p_.slate:p_.shingles].color};
        auto outside=nav(x,z,g);
        if (stone_shoulder(x,z)||cave_footprint(x,z)) {
            outside.height=g.y;
            outside.color=p_.registry[p_.granite].color;
        }
        return outside;
    }
    SceneColumnSample sample(int x,int z,Grade g,std::span<MaterialId> cells) const {
        Ray ray{cells};
        const bool pool=spring(x,z);
        const bool shoulder=stone_shoulder(x,z);
        auto skin=surface_material(p_,x,z,g);
        if (shoulder)
            skin=g.trail&&g.y<=walk_y(x,z,g)+1?p_.moss:
                noise(static_cast<float>(x)*.072F,static_cast<float>(z)*.054F)>.61F?
                p_.wetGranite:p_.rock;
        const auto bottom=std::max(0,g.y-3);
        // Uniform bedrock and a two-run skin keep background rays compact.
        ray.set(0,bottom,p_.rock);
        ray.set(bottom,g.y-1,g.zone==Zone::crag||shoulder?p_.rock:p_.loam);
        ray.set(g.y-1,g.y,skin);
        if (g.water) ray.set(g.y,g.water,p_.water);
        const bool voidHere=cave_cut(ray,x,z,g.y);
        if (voidHere) {
            const auto floor=cave_walk_y(x);
            if (floor<=g.y) ray.set(floor-1,floor,p_.gravel);
        }
        if (town(x,z)) town_detail(ray,p_,x,z,g);
        if (!g.water) troll_woods_detail(ray,p_,x,z,g);
        if (const auto *span=g.crossing) {
            const int along=span->alongX?x:z, across=span->alongX?z:x;
            const int fromEnd=std::min(along-span->start,span->end-along);
            const auto deck=span->deck;
            if (fromEnd<=3 && !g.water) ray.set(g.y-2,deck-1,p_.granite);
            ray.set(deck-1,deck,p_.plank);
            if (std::abs(across-span->axis)==span->halfWidth && fromEnd>=2) {
                if ((along-span->start-2)%6==0)
                    ray.set(std::min(g.y,deck-1),deck+3,p_.beam);
                else
                    ray.set(deck+2,deck+3,p_.plank);
            }
        }
        if (!voidHere&&!g.trail&&!g.water) {
            const auto b=erratic_top(x,z);
            if (b) {
                ray.set(g.y,g.y+b,p_.granite);
                if (b<4) ray.set(g.y+b-1,g.y+b,p_.moss);
            }
        }

        std::optional<ScenePlant> rooted;
        visit_trees(x,z,[&](const Plant &tree) {
            const auto shapes=tree_ray(p_,tree,x,z);
            const auto base=static_cast<int>(tree.root.y);
            // Do not paint branches through terrain or through roofs.
            const bool built=town(x,z)&&std::ranges::any_of(houses,[&](const House &h) {
                return rect(x,z,h.x0-1,h.x1+1,h.z0-1,h.z1+1);
            });
            if (!built && !pool) {
                ray.set(std::max(g.y,shapes.leavesLow),shapes.leavesHigh,shapes.foliage);
                ray.set(std::max(g.y,base),shapes.trunk,shapes.bark);
            }
            if (!built && !pool && tree.root.x==x&&tree.root.z==z)
                rooted=ScenePlant{tree.root,tree.name};
        });
        if (!rooted&&!g.crossing&&!g.trail&&!g.water) {
            visit_herbs(x,z,g,[&](const Plant &herb,int dx,int dz) {
                const auto [lo,hi]=herb_extent(herb,dx,dz);
                ray.set(std::max(g.y,lo),hi,herb_material(herb.kind));
                if (dx==0&&dz==0) rooted=ScenePlant{herb.root,herb.name};
            });
        }
        if (rect(x,z,1465,1830,1125,1560)) {
            for (const auto &log:logs) {
                const int dx=x-log.x,dz=z-log.z;
                if (dx<0||dx>12||std::abs(dz-dx/5)>1||g.trail||g.water||g.crossing) continue;
                ray.set(g.y,g.y+1,p_.darkBark);
                if (dx%4==1) ray.set(g.y+1,g.y+2,p_.moss);
            }
        }
        ray.trim();
        return {ray.top,rooted};
    }

    Palette p_;
    std::vector<SceneSign> signs_;
    std::vector<SceneResident> creatures_;
    std::vector<SceneNpc> people_;
    std::array<SoundSource,6> sounds_{};
    std::array<SceneLandmark,3> landmarks_{};
};
} // namespace

std::shared_ptr<const birch::WorldSceneProvider> world() {
    static const auto scene=std::make_shared<const BrookScene>();
    return scene;
}
birch::WorldBounds playable_bounds() noexcept { return valleyBounds; }
birch::Vec3 cave_entrance() noexcept { return trailMetres.back(); }
birch::Vec3 shade_spawn() noexcept { return caveMetres.back(); }

std::array<birch::Vec3, 3> night_shade_homes() {
    // North of the last town plots: two 32-voxel chunks past town, on
    // opposite shoulders of the wooded trail and clear of the feeder.
    const auto authored = world();
    const auto pad = [&authored](int x, int z) {
        for (int dz = 0; dz <= 5; ++dz) {
            const auto y = authored->ground_height(x, z + dz);
            const auto at = [&, z](int dy) -> const birch::Material & {
                return authored->materials()[authored->material({x,y+dy,z+dz})];
            };
            if (at(-1).solid && !at(0).visible && !at(2).visible && !at(4).visible)
                return position({x,y,z+dz});
        }
        throw std::logic_error("No dry Night Shade home on the authored forest shoulder");
    };
    return {shade_spawn(), pad(1414,1049), pad(1468,1063)};
}

birch::Vec3 highwayman_home() {
    constexpr int x=1460, z=1080;
    return position({x,world()->ground_height(x,z),z});
}

birch::AtmosphereLighting atmosphere_lighting(float hour) noexcept {
    // Preserve the warm sky at sunset; once twilight drops out, let a
    // held torch provide the usable light instead of boosting moonlight.
    const float nightWeight = std::max(smooth((hour - 18.6F) / 1.6F), smooth((5.8F - hour) / 1.4F));
    return {std::lerp(1.F,.035F,nightWeight), std::lerp(1.F,.60F,nightWeight),
            std::lerp(1.F,.16F,nightWeight)};
}
std::span<const birch::Vec3> cave_waypoints() noexcept { return caveMetres; }
std::array<birch::Vec3, starterItemCount> starter_item_positions() noexcept {
    std::array<birch::Vec3, starterItemCount> positions{};
    for (std::size_t i = 0; i < positions.size(); ++i)
        positions[i] = position(hearthDisplays[i]) + Vec3{0.F,.27F,0.F};
    return positions;
}
std::span<const birch::Vec3> starter_exit_waypoints() noexcept { return hearthExit; }
std::span<const birch::Vec3> trail_waypoints() noexcept { return trailMetres; }
birch::Vec3 ridge_lookout() noexcept { return ridgeMetres.back(); }
bool in_birch_brook(birch::Vec3 feet, int paddingCells) noexcept {
    return town(static_cast<int>(std::floor(feet.x / kWorldVoxelSize)),
                static_cast<int>(std::floor(feet.z / kWorldVoxelSize)), paddingCells);
}
birch::Vec3 wood_troll_clearing() noexcept {
    return position({trollCenter.x,trollCenter.y,trollCenter.z});
}
std::span<const birch::Vec3> wood_troll_approach() noexcept { return trollApproachMetres; }
std::span<const birch::Vec3> wood_troll_patrol() noexcept { return trollPatrolMetres; }
std::span<const birch::Vec3> ridge_waypoints() noexcept { return ridgeMetres; }
std::optional<birch::LightingVolume> cave_lighting(birch::Vec3 eye,
    std::optional<birch::PointLight> cast) noexcept {
    const Aabb bounds{metres(caveX,224,1539),metres(1954,258,1600)};
    if (eye.x<bounds.min.x||eye.x>bounds.max.x||eye.y<bounds.min.y||
        eye.y>bounds.max.y||eye.z<bounds.min.z||eye.z>bounds.max.z) return {};
    const auto inside=smooth((eye.x-static_cast<float>(caveX)*kWorldVoxelSize)/6.F);
    LightingVolume cave{bounds,std::lerp(.72F,.16F,inside)};
    if (cast) cave.lights[0]=*cast;
    return cave;
}
} // namespace dangerous_cavern
