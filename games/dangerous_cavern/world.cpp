#include "world.hpp"
#include "../birch_demo/gullrock_tower.hpp"
#include "../shared/brook_cats.hpp"

#include "voxel_textures.hpp"
#include "birch/distant_terrain.hpp"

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
    Waypoint{1391,117,1018}, Waypoint{1430,119,1062}, Waypoint{1439,126,1135},
    Waypoint{1520,133,1187}, Waypoint{1563,133,1187}, Waypoint{1602,143,1225},
    Waypoint{1620,155,1307}, Waypoint{1668,164,1350},
    Waypoint{1686,178,1441}, Waypoint{1746,192,1488}
};
constexpr std::array outlook{
    approach.back(), Waypoint{1730,196,1526}, Waypoint{1694,195,1551}
};
constexpr std::array discovery{
    approach.back(), Waypoint{1795,202,1501}, Waypoint{1796,214,1547},
    Waypoint{1815,223,1558}, Waypoint{1837,237,1558}, Waypoint{1855,237,1556},
    Waypoint{caveX,caveFloor,caveZ}
};
// The broad phase must include the entire transition back to the hillside,
// even when a bend extends further than either end of the path.
constexpr int discoveryClear=4, discoveryFeather=18;
constexpr int discoveryMargin=discoveryClear+discoveryFeather;
constexpr auto discoveryX=std::ranges::minmax(discovery,{},&Waypoint::x);
constexpr auto discoveryZ=std::ranges::minmax(discovery,{},&Waypoint::z);
constexpr std::array interiorPath{
    discovery.back(), Waypoint{1886,237,1558}, Waypoint{1903,235,1550},
    Waypoint{1918,233,1552}, Waypoint{1939,231,1562}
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
RouteSample route(const std::array<Waypoint,N> &points, float x,float z,bool easeTurns=false) noexcept {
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
            auto gradeT=std::clamp(std::abs(dx)>std::abs(dz)?px/dx:pz/dz,0.F,1.F);
            if (easeTurns) {
                // Adjacent runs can choose different dominant axes. Bring the
                // treads back to the projected grade through each bend so the
                // inside corner cannot put two risers in the same cell.
                const auto edge=std::sqrt(std::min(sqr(px)+sqr(pz),sqr(px-dx)+sqr(pz-dz)));
                gradeT=std::lerp(gradeT,t,std::clamp((9.F-edge)/4.F,0.F,1.F));
            }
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
// The watershed has three shelves. At the coast the enclosing cliffs
// separate to leave a long view down the sound. South-facing ridges
// overlap the backs of the wooded hills above the settlement.
constexpr std::array peaks{
    Peak{511,362,412,344,329}, Peak{356,1544,332,373,239},
    Peak{735,2080,410,627,315}, Peak{1060,2470,430,412,268},
    Peak{1460,2550,517,528,378}, Peak{2050,2512,533,485,302},
    Peak{2530,2112,417,574,406}, Peak{2500,1550,448,480,375},
    Peak{2370,990,540,397,327}, Peak{2170,390,483,410,370},
    Peak{1690,284,472,338,289}, Peak{1090,321,430,341,277}
};
constexpr std::array valleyForms{
    Peak{1043,1325,128,270,94}, Peak{1232,1600,274,220,87},
    Peak{1450,1392,128,166,78}, Peak{1100,1070,86,110,42},
    Peak{1318,1037,99,120,37}, Peak{1548,802,123,169,78},
    Peak{1385,620,175,130,102}, Peak{1184,606,125,130,41},
    Peak{1615,1126,141,133,79}, Peak{1719,1326,223,226,98},
    Peak{1881,1521,196,230,126}, Peak{2035,1772,380,321,182},
    Peak{1821,1938,352,382,170}, Peak{1617,1774,259,369,114}
};

constexpr std::array feeder{
    Waypoint{1458,111,943}, Waypoint{1468,112,990}, Waypoint{1481,116,1044},
    Waypoint{1508,121,1093}, Waypoint{1529,125,1138}, Waypoint{1543,129,1187},
    Waypoint{1524,135,1231}, Waypoint{1542,145,1280}, Waypoint{1560,151,1320},
    Waypoint{1587,159,1374}, Waypoint{1612,167,1434}, Waypoint{1607,176,1490},
    Waypoint{1642,185,1543}, Waypoint{1652,189,1645}, Waypoint{1680,203,1710},
    Waypoint{1764,216,1753}, Waypoint{1814,245,1854}, Waypoint{1894,264,1893},
    Waypoint{1948,311,1901}, Waypoint{2011,326,1968}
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
// The lower trail leaves the north end of the Old Cut bridge. The upper
// trail climbs from the public lookout, clear of the cave's hidden branch.
constexpr std::array coastPath{
    Waypoint{1185,114,939}, Waypoint{1156,115,968}, Waypoint{1101,115,961},
    Waypoint{1060,114,991}, Waypoint{1002,114,981}, Waypoint{963,114,1036},
    Waypoint{921,114,1051}, Waypoint{874,114,1027}, Waypoint{844,114,990},
    Waypoint{808,118,981}, Waypoint{763,127,1011}, Waypoint{747,132,1043}, Waypoint{734,132,1043}
};
constexpr std::array alpinePath{
    outlook.back(), Waypoint{1724,208,1594}, Waypoint{1773,218,1605},
    Waypoint{1821,229,1651}, Waypoint{1887,245,1647}, Waypoint{1937,261,1701},
    Waypoint{1910,274,1741}, Waypoint{1858,286,1753}, Waypoint{1877,296,1802},
    Waypoint{1935,302,1824}, Waypoint{1977,308,1824}, Waypoint{2025,308,1824}
};
// Both ends of the timber loop are on public roads, outside the ring.
constexpr std::array flumePath{
    Waypoint{1185,114,939}, Waypoint{1200,120,1002}, Waypoint{1230,127,1048},
    Waypoint{1207,137,1111}, Waypoint{1168,138,1171}, Waypoint{1150,134,1216},
    Waypoint{1197,146,1260}, Waypoint{1197,151,1319}, Waypoint{1236,160,1370},
    Waypoint{1284,160,1404}
};
constexpr std::array bellPath{
    alpinePath.back(), Waypoint{2036,308,1837}, Waypoint{2036,308,1875},
    Waypoint{2009,316,1900}, Waypoint{1984,326,1904}, Waypoint{1984,326,1964},
    Waypoint{1945,339,1972},
    Waypoint{1947,355,2011}
};
constexpr auto flumeCells=as_cells(flumePath);
constexpr auto bellCells=as_cells(bellPath);
constexpr auto flumeMetres=as_metres(flumeCells);
constexpr auto bellMetres=as_metres(bellCells);
constexpr auto coastCells = as_cells(coastPath);
constexpr auto alpineCells = as_cells(alpinePath);
constexpr auto coastMetres = as_metres(coastCells);
constexpr auto alpineMetres = as_metres(alpineCells);
constexpr int lightX = 711, lightZ = 1043, lightFloor = 132;
constexpr bool keeperYard(int x, int z) {
    return rect(x,z,723,741,1047,1070);
}
constexpr bool headland(int x, int z) {
    return rect(x,z,lightX-16,lightX+15,lightZ-16,lightZ+15);
}
constexpr bool alpineVillage(int x, int z) { return rect(x,z,1975,2090,1765,1884); }
// The valley opens up along the feeder. Two spurs frame the road, leaving
// the low saddle between them for the cave trail and the Snowcap climb.
// Each summit uses two different slopes across/along its tilted rock ribs.
struct Summit { float x, z, top, across, along, tilt; };
constexpr std::array summits{
    Summit{1694,1150,413,2.35F,1.9F, .28F},
    Summit{1770,1242,529,2.12F,1.68F,-.26F},
    Summit{1886,1296,435,1.4F,1.85F, .45F},
    Summit{1932,1410,478,1.83F,2.0F,-.38F},
    Summit{2040,1554,521,1.66F,1.45F,.22F},
    Summit{1527,1510,412,1.91F,1.82F,-.29F},
    Summit{1583,1636,536,2.13F,1.54F,.14F},
    Summit{1730,1792,466,1.42F,1.96F,.36F},
    Summit{1807,1962,433,1.22F,1.49F,-.23F},
    Summit{2156,1687,474,1.45F,1.34F,.32F},
    Summit{2280,1930,526,1.15F,1.42F,-.25F},
    Summit{1997,2100,508,1.52F,1.18F,.27F}
};

float mountain_height(float x, float z, float ground) noexcept {
    float crest=0;
    for (const auto &s:summits) {
        const float dx=x-s.x, dz=z-s.z;
        const float u=std::abs(dx+s.tilt*dz)*s.across;
        const float v=std::abs(dz-s.tilt*dx)*s.along;
        crest=std::max(crest,s.top-std::max(u,v)-.52F*std::min(u,v));
    }
    if (crest+54 < ground) return ground;
    // Offset the shoulders at two scales. Leave summit positions stable
    // so that the skyline remains legible in the coarse exterior mesh.
    const float folds=std::abs(noise(.013F*x-.006F*z,.009F*z)-.5F);
    const float ribs=std::abs(noise(.037F*x+.009F*z,.014F*z)-.5F);
    const float rock=crest+(108*folds-23)*smooth((520-crest)/120)+
                     29*ribs+10*(noise(.083F*x,.059F*z)-.5F);
    const float edge=smooth((x-1390)/85)*smooth((z-985)/105);
    return std::lerp(ground,std::max(ground,rock),edge);
}

bool snowline(int x, int z, int y) noexcept {
    if (x<1390 || z<985 || y<219) return false;
    const float drift=32*noise(.022F*x,.017F*z)+12*noise(.082F*x,.068F*z);
    return y>=219+drift;
}
constexpr std::array denPath{
    approach[6], Waypoint{1485,136,1214}, Waypoint{1467,148,1263},
    Waypoint{1410,169,1296}, Waypoint{1395,182,1347}, Waypoint{1354,184,1373},
    Waypoint{1308,171,1359}, Waypoint{1284,160,1404}, Waypoint{1284,160,1446}
};
constexpr auto denCells = as_cells(denPath);
constexpr auto denMetres = as_metres(denCells);
constexpr int denFloor = 160;
constexpr bool den(int x, int z) { return rect(x,z,1220,1348,1386,1506); }

// A secondary walk from the west woods back to the public ridge road.
constexpr std::array cutPath{
    Waypoint{1111,124,701}, Waypoint{1079,142,740}, Waypoint{1060,144,782},
    Waypoint{1108,131,827}, Waypoint{1145,126,831}, Waypoint{1170,124,837}, Waypoint{1185,114,881},
    Waypoint{1185,114,939}, Waypoint{1200,120,1002}, Waypoint{1265,134,1103},
    Waypoint{1364,133,1157}, Waypoint{1467,133,1182}, Waypoint{1520,133,1187}
};
constexpr std::array landingCut{
    Waypoint{1258,113,884},Waypoint{1237,113,884},Waypoint{1213,114,881},
    Waypoint{1187,114,881}
};
constexpr std::array crossings{
    Crossing{false,1185,3,885,935,114},
    Crossing{false,1400,8,902,951,bridgeDeck},
    Crossing{false,1334,5,888,940,bridgeDeck},
    Crossing{true,1187,5,1524,1561,133},
    Crossing{false,1984,4,1912,1956,326}
};

struct BrookBed { float banks, bed; int water; };
BrookBed brook_at(int x,int z,float fx,float fz) noexcept {
    if (spring(x,z)) return {0.F,static_cast<float>(springLevel-3),springLevel};
    BrookBed out{1.F,0.F,0};
    const auto distance=std::abs(fz-creek_center(fx));
    if (x>=620&&x<1630&&distance<48.F) {
        const auto width=creek_width(fx);
        const float bed=106.F+2.5F*noise(fx*.042F,19.F);
        out={smooth((distance-width+.9F)/36.F),
             std::min(110.F,bed+.23F*distance),
             distance<width?creekLevel:0};
    }
    if (rect(x,z,1445,2048,938,2008) && x<1580+std::max(30,z-1280)) {
        // A longitudinal grade creates short, supported steps, not a layer of
        // water floating over the uphill terrain. Wide banks shape the ravine;
        // only the small thalweg gets water.
        const auto current=route(feeder,fx,fz);
        const auto d=std::sqrt(current.distance2);
        const auto width=(z<1380 ? 3.6F : 5.F+3.F*smooth((fz-1380)/130))+1.9F*noise(fx*.035F,fz*.06F);
        const auto bankWidth=z<990?9.F:(z>1380?32.F:25.F)+7.F*noise(fx*.013F,91.F);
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
enum class RouteSkin { none, lane, faint, boards };
struct Grade {
    int y, water;
    Zone zone;
    RouteSkin route;
    bool trail;
    const Crossing *crossing;
};
// The visible lip and the daylight profile use the same cross sections.
constexpr int ledge_edge(int z) { return 1862+(z-1558)/3; }
constexpr int ledge_top(int z) { return std::clamp(252-(z-1558)/2,247,259); }
constexpr bool ravine(int x,int z) { return x>=1826 && x<=1885 && z>=1520 && z<=1598; }
constexpr bool cascade(int x,int z) {
    const int offset=z-1572;
    return offset>=0 && offset<=8 && x>=1854+offset/3 && x<1857+offset/3;
}
constexpr int waterline(int x,int z) {
    if (cascade(x,z)) return 236+4*((z-1571)/2);
    const int shore=x>=1852 && x<=1858 ? 1561 : x>=1848 && x<=1863 ? 1562 : 1563;
    if (x<1834 || z<shore || z>1573 || (x>=1866 && z>1566+(x/4)%3)) return 0;
    if (z>1568 && (x<=1841 || x>=1862)) return 0;
    return 236;
}
// The lower lane follows the water through the inn. Two independent
// grades climb to the bridge so the overhead road never fills the arch.
constexpr bool landing(int x,int z) { return rect(x,z,1249,1328,855,982); }
constexpr bool landing_arrival(int x,int z) {
    return rect(x,z,1285,1378,883,886) || rect(x,z,1376,1381,869,886);
}
constexpr int arrival_floor(int x) { return 113+std::clamp((x-1310)/14,0,2); }
constexpr int smith_stair(int z) { return 113+std::clamp(z-913,0,28); }
constexpr bool brook_arch(int x,int z) { return rect(x,z,1313,1319,906,943); }
Grade landing_grade(int x,int z) {
    const int dx=x-1290, dz=z-906;
    const int eastBank=1305+(z/4)%3;
    const bool basin=x<eastBank && dx*dx*7+dz*dz*4 < 3660 + 115*((z/3)%3);
    const bool arm=z>=900 && z<=908 && (x<=1280 || x>=1323);
    const int flumeCenter=1279+((z-928)/8)%3;
    const int flumeHalf=4+static_cast<int>(hash(1279,z/4)%2);
    const bool flume=rect(x,z,flumeCenter-flumeHalf,flumeCenter+flumeHalf,916,975);
    const bool back=rect(x,z,1324,1326,907,932) || rect(x,z,1305,1326,928,932);
    const bool inlet=rect(x,z,1299,1303,920,932);
    // At either seam, use the original bank profile to join onto the river.
    const bool atSeam=x<=1251 || x>=1327;
    const auto original=brook_at(x,z,static_cast<float>(x),static_cast<float>(z));
    if (atSeam ? original.water!=0 : (flume || basin || arm || inlet || back)) {
        const int level=flume && z>=931 ? 111+std::min(32,3*((z-927)/3)) : 111;
        const int below=flume ? 5 : 4 + int(hash(x/4,z/3)%4);
        return {level-below,level,Zone::bank,RouteSkin::none,false,nullptr};
    }
    int y=113;
    if(z<875) y+=std::min(3,(875-z)/3);
    if(z>=924) {
        const int ledges=2*int(hash(x/7,z/8)%4)-3;
        y+=std::clamp((z-925+ledges)*2,0,28);
        if (x>=1285 && x<=1306) y=std::min(y,113+std::max(0,z-934)*2);
    }
    if(z>=956) y=141+std::min(13,(z-956)/2);
    if (x>=1307 && x<=1323 && z>=909 && z<=927) y=113;
    if(x<=1258 && z>907) y=std::min(141,113+std::max(0,z-909));
    if(rect(x,z,1250,1256,916,954)) y=smith_stair(z);
    if(rect(x,z,1251,1274,894,916)) y=113;
    if(x>=1316 && z>=933) y=std::max(116,141-std::max(0,x-1316)*2);
    if(rect(x,z,1307,1323,933,942)) y=123;
    if(rect(x,z,1285,1299,928,942)) y=113;
    if(rect(x,z,1294,1309,943,964)) y=141;
    if(rect(x,z,1310,1326,945,978)) y=141+std::clamp((z-946)/2,0,3);
    if (x>=1324 && z>=933) y=116;
    if(z>=964 && x<1310) y=std::max(116,y-2*(z-964));
    if(landing_arrival(x,z)) y=arrival_floor(x);
    if(rect(x,z,1313,1319,884,905)) y=113;
    if(rect(x,z,eastBank,1312,892,925)) y=112+static_cast<int>((x+z/3)%3!=0);
    const bool road=z<877 || x<=1258 || x>=1316 || (z>=938 && z<=947) || (x>=1306 && z<=930);
    return {y,0,Zone::meadow,road ? RouteSkin::lane : RouteSkin::none,true,nullptr};
}
// The road from the mill bridge ends in two flights. The second turns east
// around a shelf of kitchen gardens. Grade the actual ground so that physics,
// planting and the map all see the same steps and landings.
constexpr bool green_steps(int x,int z) noexcept {
    return rect(x,z,1396,1403,826,841) || rect(x,z,1415,1421,808,819);
}
constexpr bool green_walk(int x,int z) noexcept {
    return green_steps(x,z) || rect(x,z,1396,1421,820,825) ||
           rect(x,z,1397,1421,804,807) || rect(x,z,1433,1438,826,844) ||
           rect(x,z,1422,1438,821,825);
}
constexpr bool orchard_walk(int x,int z) noexcept {
    return rect(x,z,1434,1469,879,885);
}
float village_grade(int x,int z,float y) noexcept {
    const auto fx=static_cast<float>(x), fz=static_cast<float>(z);
    if (rect(x,z,1340,1468,762,845)) {
        // Let the shoulders die into the valley, keeping the ridge road below.
        const float edge=std::min({(fx-1340)/36,(1468-fx)/27,(fz-762)/24,(845-fz)/18});
        const float back=std::min({(fx-1350)/33,(1452-fx)/30,(fz-762)/23,(825-fz)/18});
        const float shoulder=noise(fx*.071F,fz*.056F)-.5F;
        y=std::lerp(y,123.F+12.F*smooth(back)+2.F*shoulder,smooth(edge));
        if (rect(x,z,1382,1422,786,808)) return 135;
        if (rect(x,z,1415,1421,809,819)) return static_cast<float>(943-z);
        if (rect(x,z,1377,1414,809,819)) {
            const int front=818-std::abs(x-1399)/6;
            if(z>=front) return 123;
            return z>=front-4 ? 129.F : 135.F;
        }
        if (rect(x,z,1380,1441,820,826)) return 123;
        if (rect(x,z,1396,1403,827,841)) return float(115+(842-z)/2);
        if (rect(x,z,1433,1438,827,844)) return float(116+std::clamp((842-z)/2,0,7));
        if (rect(x,z,1388,1411,827,841)) return z<832 ? 122.F : z<837 ? 118.F : 115.F;
    }
    if (rect(x,z,1449,1528,831,912)) {
        // A lower spur beyond the carpenter closes the view from the Hearth.
        const float edge=std::min({(fx-1449)/21,(1528-fx)/33,(fz-831)/28,(912-fz)/22});
        y=std::lerp(y,130.F+3.F*noise(fx*.06F,fz*.06F),smooth(edge));
        if (rect(x,z,1465,1492,868,894)) return 130;
        if (orchard_walk(x,z)) return float(117+std::clamp(x-1452,0,13));
    }
    return y;
}

Grade terrain_at(int x,int z) noexcept {
    if (landing(x,z)) return landing_grade(x,z);
    const float fx=static_cast<float>(x), fz=static_cast<float>(z);
    const auto broad=noise(fx*.008F,fz*.008F);
    // Fan out from a narrow glacial cut to a low alluvial floor. Bend
    // the ridges across the fall line and split the open ground into
    // hayfields, rather than using the same rolling hills in every biome.
    const float warp = 69.F*(noise(.004F*fx,.005F*fz)-.5F);
    const float mountains=hills(peaks,fx+warp,fz-warp);
    const float inner=hills(valleyForms,fx-warp*.45F,fz+warp*.7F);
    const float uplandRise=smooth((fz-980)/930);
    const float roughness=noise(fx*.028F+15.F,fz*.028F)-.5F;
    const float relief=std::max(mountains,inner);
    float y=114.F+6*broad+roughness*3+41*uplandRise+
        relief*(.82F+.29F*noise(fx*.004F,fz*.005F+37.F)+.07F*roughness);
    // Shallow pasture below the hill between the old cut and the fork.
    const float pasture=smooth(1-sqr((fx-1380)/169)-sqr((fz-1114)/111));
    y=std::lerp(y,119+6*broad+13*uplandRise,pasture);

    // Town retains its level thresholds, but its green, northbank
    // cottages and cultivated edges each settle into a separate leveled bench.
    const auto green=smooth(1.F-sqr((fx-1382.F)/166.F)-sqr((fz-872.F)/103.F));
    const auto northbank=smooth(1.F-sqr((fx-1390.F)/128.F)-sqr((fz-969.F)/72.F));
    const auto apron=std::max(green,northbank);
    if (apron>0.F) y=std::lerp(y,115.F+2.F*smooth((fx-1390.F)/95.F),smooth(apron*3.4F));

    if (x>1390 && z>985) y=mountain_height(fx,fz,y);
    // The road alternates between a sheltered shoulder and three
    // open cuts. The icefall breaks the wall behind the frozen tarn.
    if (rect(x,z,1350,1790,981,1500)) {
        const float bank=1400+.61F*(fz-982)+23*std::sin(.023F*(fz-982));
        const float basin=smooth((fz-982)/85)*smooth((1500-fz)/132)*
                          smooth((128-std::abs(fx-bank))/87);
        y=std::lerp(y,std::min(y,115+.126F*(fz-982)+11*broad),basin);
    }
    if (rect(x,z,1860,2220,1840,2160)) {
        const float lake=sqr((fx-2051+.21F*(fz-1982))/92)+sqr((fz-1982)/60)+.19F*roughness;
        const float wall=std::abs(fz-2062+29*(noise(fx*.027F,fz*.012F)-.5F)+.23F*(fx-2060));
        const float serac=77*std::abs(noise(fx*.055F,fz*.008F)-.5F)+26*broad;
        const float lip=std::min({fx-1860,2220-fx,fz-1840,2160-fz});
        y=std::lerp(y,std::max(y,476+serac-wall*1.64F-std::abs(fx-2060)*.91F),smooth(lip/36));
        y=std::lerp(326.F,y,smooth((lake-1.F)/1.35F));
    }
    // The outer edge rises abruptly on the far side of a talus slope.
    // Keep each collision limit behind solid, continuous terrain.
    const float rim=std::min({2240-fx,2368-fz,fz-448});
    if (rim<100 && fx>=640) {
        const float toe=40+27*broad+13*roughness;
        const float cliff=smooth((toe-rim)/12);
        y=std::min(545.F,y+(73+48*broad)*cliff);
    }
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
    // Downstream the brook braids through low salt grass and opens into
    // the sound. Fade back into the old ridge before the cabin and Old Cut.
    if (x < 1165 && z > 200 && z < 2020) {
        const float delta = fz - creek_center(fx);
        const float widening = smooth((1150.F - fx) / 260.F);
        const float width = 54 + widening * 142 + 26 * std::sin(fx * .024F);
        const float sea = smooth((916.F - fx) / 190.F);
        // Open the sound toward the western horizon. Let the valley walls
        // descend over a long shoulder instead of shearing off at the water.
        const float reach = std::max(width, sea * (285 + 32 * std::sin(.025F * fx)));
        const float shoulder = 88 + 330 * sea;
        const float south = smooth((fz - 800 + 560 * sea) / (64 + 175 * sea));
        const float blend = smooth((1165.F - fx) / 65) * south *
                            smooth((reach + shoulder - std::abs(delta)) / shoulder);
        if (blend<=0 && x>=640 && x<680) {
            const float crestX=658+6*std::sin(.042F*fz)+3*std::sin(.15F*fz);
            y+=65*smooth((10-std::abs(fx-crestX))/8.F);
        }
        if (blend > 0) {
            const float tidal = noise(fx * .034F, fz * .034F) * 7 + 2 * noise(fx * .115F, fz * .115F);
            const float flats=107.4F+tidal-21*sea;
            const float braid=std::abs(delta-60*std::sin(fx*.021F)-33);
            const float channel=103+std::max(0.F,std::min(std::abs(delta),braid)-7)*.48F;
            float bed=std::min(flats,channel);
            // An exposed granite tongue hides the base of the lighthouse
            // until the path rounds the final notch.
            const float head=std::hypot((fx-lightX)*.83F,fz-lightZ);
            bed=std::max(bed,132-std::max(0.F,head-27)*.94F);
            const float knoll=std::hypot((fx-781)*.69F,fz-1046);
            bed=std::max(bed,152+19*roughness-knoll*1.14F);
            // Broken skerries protect the cove. The lowest saddle is still
            // above a swimmer's reach. Deep water continues out to sea.
            const float reef=658+6*std::sin(.042F*fz)+3*std::sin(.15F*fz);
            const float crest=121+9*std::sin(.037F*fz)+13*broad;
            bed=std::max(bed,std::max(123.F,crest)-3.6F*std::abs(fx-reef));
            // The far horn of the bay is visible over the reef when you
            // turn north from the mill, leaving the western channel open.
            const float horn=std::hypot((fx-475)*.7F,fz-1268);
            bed=std::max(bed,265+26*roughness-horn*1.21F);
            if (rect(x,z,934,1042,974,1059)) {
                const float islet=std::hypot(fx-995,fz-1016);
                bed=std::max(bed,114-std::max(0.F,islet-14)*.44F);
            }
            // A single dwelling tucked against the lee of the tower.
            // The porch meets the last turn on the public trail at grade.
            const float yard = std::max(std::abs(fx-732.F)-9.F, std::abs(fz-1058.F)-12.F);
            bed=std::lerp(bed,float(lightFloor),smooth((9.F-yard)/9.F));
            const auto path = route(coastPath,fx,fz,true);
            const float distance = std::sqrt(path.distance2);
            const bool deck = x >= 855 && x <= 1085 && distance <= 4;
            if (deck) return {114,0,Zone::bank,RouteSkin::boards,true,nullptr};
            if (distance < 22) {
                const float edge = smooth(std::max(855.F-fx,fx-1085.F)/12.F);
                bed = std::lerp(bed,path.y,edge*smooth((22-distance)/17));
            }
            y = std::lerp(y, bed, blend);
            if (distance <= 4 && x < 1115) y = path.y;
            if (x>=640 && x<680 && blend<1)
                y+=65*(1-blend)*smooth((10-std::abs(fx-reef))/8.F);
            if (blend > .999F || (y < creekLevel && !brook.water)) {
                const int ground = int(std::round(y));
                const bool wet = ground < creekLevel;
                const bool road = distance <= 5 && !wet;
                const bool verge = x < 830 && ground > 114 && distance < 14.F + 6.F*roughness;
                return {ground,wet ? creekLevel : 0, head < 48 || verge ? Zone::meadow : Zone::bank,
                        road ? RouteSkin::lane : RouteSkin::none,road || head < 19 || keeperYard(x,z),nullptr};
            }
        }
    }
    if (x>=640 && x<680 && z>=2020 && !brook.water) {
        const float reef=658+6*std::sin(.042F*fz)+3*std::sin(.15F*fz);
        y+=65*smooth((10-std::abs(fx-reef))/8.F);
    }
    // Contain the tidal water where it meets the old narrow creek banks.
    if (x == 1165 && std::abs(fz-creek_center(fx)) < 50 && !brook.water)
        y = std::max(y, float(creekLevel));
    if (rect(x,z,1086,1196,932,1002) && !brook.water)
        groom(route(coastPath,fx,fz,true),4.F,12.F,RouteSkin::lane);
    if (rect(x,z,1906,2158,1695,1953) && !brook.water) {
        const float shelf = std::max(std::abs(fx-2032)-62,std::abs(fz-1824)-65);
        y = std::lerp(308.F,y,smooth(shelf/64));
        if (shelf < 0) clearPath=true;
    }
    if (rect(x,z,1650,2070,1507,1868) && !brook.water)
        groom(route(alpinePath,fx,fz,true),4.F,31.F,RouteSkin::lane);
    if (rect(x,z,1880,2100,1810,2070) && !brook.water) {
        const auto lookout=std::hypot(fx-1947,fz-2011);
        y=std::lerp(355.F,y,smooth((lookout-16)/31));
        if (lookout<17) clearPath=true;
        groom(route(bellPath,fx,fz,true),4.F,17.F,RouteSkin::lane);
    }
    if (rect(x,z,1160,1520,1187,1580) && !brook.water) {
        const float edge = std::hypot(fx-1284,fz-1446)+17.F*(broad-.5F);
        y += 48 * smooth(1 - sqr((fx-1370)/122) - sqr((fz-1354)/95));
        y = std::lerp(160.F,y,smooth((edge-58)/69));
        if (edge < 57) clearPath=true;
        groom(route(denPath,fx,fz,true),3.5F,15.F,RouteSkin::faint);
    }
    if (!brook.water && rect(x,z,1100,1340,937,1450)) {
        const float cleft=smooth(1-sqr((fz-1250)/72)-sqr((fx-1158)/53));
        y+=33*smooth(1-sqr((fx-1158)/112)-sqr((fz-1250)/134))-52*cleft;
        groom(route(flumePath,fx,fz,true),3.5F,13.F,RouteSkin::lane);
    }
    if (!brook.water && rect(x,z,1360,1775,815,1580))
        groom(route(publicRoute,fx,fz),4.F,25.F,RouteSkin::lane);
    if (!brook.water && rect(x,z,discoveryX.min.x-discoveryMargin,discoveryX.max.x+discoveryMargin,
                                  discoveryZ.min.z-discoveryMargin,discoveryZ.max.z+discoveryMargin))
        groom(route(discovery,fx,fz,true),discoveryClear,discoveryFeather,RouteSkin::faint);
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

    if (!brook.water && rect(x,z,1010,1521,682,1210)) {
        groom(route(cutPath,fx,fz,true),3.F,16.F,RouteSkin::faint);
        const auto bench=[&](int cx,int cz,int radius,int floor) {
            const int d=std::max(std::abs(x-cx),std::abs(z-cz))-radius;
            if (d<10) y=std::lerp(static_cast<float>(floor),y,smooth(static_cast<float>(d)/10.F));
            if (d<=0) clearPath=true;
        };
        bench(1050,782,12,144);
        bench(1149,843,16,126);
        bench(1265,1118,18,134);
        bench(1514,1197,6,133);
    }
    if (!brook.water && rect(x,z,1178,1251,867,896))
        groom(route(landingCut,fx,fz,true),3.F,9.F,RouteSkin::lane);
    if (rect(x,z,1412,1424,891,909)) {
        y=116.F;
        clearPath=true;
    }

    if (!brook.water && !clearPath && rect(x,z,1340,1528,762,912)) {
        y=village_grade(x,z,y);
        if (green_walk(x,z) || orchard_walk(x,z)) {
            skin=RouteSkin::lane;
            clearPath=true;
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
        // Keep the granite lip out of the ascending lane. Ease onto the
        // flat cave floor before the rock closes over the trail.
        if (clearPath && x<caveX)
            y=std::max(y,static_cast<float>(caveFloor)-.75F*static_cast<float>(caveX-x));
        else
            y=std::lerp(y,std::max(y,static_cast<float>(caveFloor+29)),cliff*fence);
    }
    // Grade across each entire turn, including the inside diagonal.
    // Interpolate the same plane on both sides of the trail centreline.
    if (rect(x,z,1747,1837,1485,1566)) {
        const auto trail=route(discovery,fx,fz,true);
        const float ramp=192.F + .135F*std::clamp(fx-1746.F,0.F,50.F)
            + .26F*std::clamp(fz-1488.F,0.F,59.F)
            + (9.F/19.F)*std::clamp(fx-1796.F,0.F,19.F)
            + (14.F/22.F)*std::clamp(fx-1815.F,0.F,22.F);
        const float w=smooth((fx-1747.F)/12.F)*smooth((9.F-std::sqrt(trail.distance2))/4.F);
        y=std::lerp(y,ramp,w);
    }
    if (ravine(x,z)) {
        const auto lane=route(discovery,fx,fz,true);
        const int offset=z-caveZ;
        const auto water=waterline(x,z);
        const float grain=noise(.12F*fx,.13F*fz);
        int surface=237;
        if (lane.distance2<=16.F || (x>=caveX && std::abs(offset)<=4))
            surface=static_cast<int>(std::round(x<1837 ? y : lane.y));
        else if (water) {
            surface=cascade(x,z) ? 234 : water-3;
            if (!cascade(x,z) && (z>=1571 || z==1563 || x<1838)) surface=235;
        } else {
            // Stepped terraces close in on a winding shingle beach.
            const float edge=offset<0 ? -offset-5.F-2.5F*std::sin(.28F*fx) :
                offset-15.F+2.3F*std::sin(.34F*fx);
            const float rise=std::max(0.F,edge+grain*3.F-1.5F);
            surface=237+int(std::min(24.F,1.35F*rise+3.F*std::floor(rise/5.F)));
            if (x>=ledge_edge(z)) surface=ledge_top(z)+std::min(9,(x-ledge_edge(z))/3);
            if (x>=1858 && z>=1572) surface=std::max(surface,248+(z-1572)/2);
            if (x>=1854 && x<1864 && z>=1571 && z<1576 && !cascade(x,z))
                surface=std::max(surface,247);
            if (z>=1571 && z<=1580 && x>=1848 && x<1854+(z-1572)/3)
                surface=std::clamp(237+(z-1573)*2+(1852-x)/2,237,249);
            if (offset < -6 && offset >= -12 && x>=1842 && x<ledge_edge(z))
                surface=std::max(surface,238+int((-offset-5)*1.2F)+int(2.F*grain));
            if (x>1859 && x<ledge_edge(z) && z>=1567 && z<=1572)
                surface=std::max(surface,237+(z-1567)*2);
        }
        const float blend=std::min({1.F,(fx-1826.F)/8.F,(1598.F-fz)/10.F,(fz-1520.F)/10.F});
        y=std::lerp(y,float(surface),smooth(blend));
        if (water) return {surface,water,Zone::ravine,RouteSkin::none,false,nullptr};
    }
    if (brook.water) {
        y=std::min(y,static_cast<float>(brook.water-1));
    } else if ((x>=619 && x<=2210 && std::abs(fz-creek_center(fx))<=12.F) ||
               (rect(x,z,1444,2049,937,2009) && brook.banks<.14F) ||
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
    if (landing_arrival(x,z) && !brook.water && !crossing) {
        y=static_cast<float>(arrival_floor(x));
        clearPath=true;
        skin=RouteSkin::lane;
    }
    auto zone=Zone::woodland;
    if (mountains>144.F || (x>=640 && rim<48)) zone=Zone::crag;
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
    MaterialId yellow{}, shell{}, turf{}, greenRoof{}, landingWater{};
    MaterialId red,white,iron,teal,snow,ice,cedar,reed,seedhead,peat,sea;
    Palette() {
        const auto add=[&](std::string_view id, Color c, VoxelTextureLayer t=0,
                           bool solid=true,bool liquid=false) {
            return registry.add({"cavern:"+std::string(id),c,solid,true,liquid,t});
        };
        rock=add("bedrock",{.37F,.385F,.385F,1.F}, CavernTexture::slateDetail);
        ridge=add("high-ridge",{.50F,.515F,.54F,1.F}, CavernTexture::slateDetail);
        granite=add("granite",{.44F,.46F,.47F,1.F}, CavernTexture::slateDetail);
        wetGranite=add("damp-granite",{.385F,.405F,.411F,1.F},CavernTexture::dampStone);
        loam=add("leaf-litter",{.33F,.265F,.17F,1.F}, CavernTexture::gravelDetail);
        grass=add("sunny-sod",{.445F,.58F,.285F,1.F},CavernTexture::meadowStipple);
        deepGrass=add("woodland-sod",{.285F,.435F,.247F,1.F},CavernTexture::forestStipple);
        moss=add("moss",{.245F,.38F,.235F,1.F}, CavernTexture::mossDetail);
        silt=add("creek-bed",{.31F,.33F,.27F,1.F}, CavernTexture::gravelDetail);
        gravel=add("gravel",{.58F,.49F,.37F,1.F}, CavernTexture::gravelDetail);
        lane=add("packed-earth",{.52F,.395F,.249F,1.F}, CavernTexture::gravelDetail);
        plank=add("oak-plank",{.53F,.341F,.184F,1.F}, CavernTexture::grainDetail);
        beam=add("smoked-beam",{.23F,.139F,.084F,1.F}, CavernTexture::pineDetail);
        plaster=add("limewash",{.89F,.817F,.65F,1.F},CavernTexture::limewash);
        shingles=add("warm-shingles",{.43F,.204F,.136F,1.F}, CavernTexture::shinglesDetail);
        slate=add("blue-slate",{.28F,.338F,.371F,1.F}, CavernTexture::slateDetail);
        brick=add("kiln-brick",{.51F,.322F,.25F,1.F}, CavernTexture::brickDetail);
        window=add("honey-window",{.96F,.76F,.34F,.58F});
        water=add("brook-water",{.15F,.43F,.46F,.52F},0,false,true);
        barley=add("garden-barley",{.80F,.68F,.32F,1.F}, CavernTexture::foliageDetail,false);
        bloom=add("meadow-aster",{.79F,.65F,.79F,1.F}, CavernTexture::foliageDetail,false);
        birchBark=add("birch-bark",{.68F,.622F,.502F,1.F}, CavernTexture::birchDetail);
        darkBark=add("forest-bark",{.30F,.221F,.151F,1.F}, CavernTexture::pineDetail);
        mapleLeaves=add("maple-leaf",{.39F,.53F,.216F,1.F}, CavernTexture::foliageDetail,false);
        birchLeaves=add("birch-leaf",{.58F,.61F,.278F,1.F}, CavernTexture::foliageDetail,false);
        beechLeaves=add("beech-leaf",{.36F,.50F,.252F,1.F}, CavernTexture::foliageDetail,false);
        hemlockLeaves=add("hemlock-needle",{.205F,.359F,.249F,1.F}, CavernTexture::foliageDetail,false);
        fern=add("fern",{.397F,.55F,.30F,1.F}, CavernTexture::foliageDetail,false);
        turf=add("ravine-turf",{.33F,.51F,.18F,1.F},mossDetail);
        yellow=add("golden-birch",{.84F,.78F,.14F,1.F},foliageDetail,false);
        shell=add("paper-birch",{.88F,.85F,.76F,1.F},birchDetail);
        greenRoof=add("lichen-shingles",{.345F,.378F,.195F,1.F},CavernTexture::shinglesDetail);
        landingWater=add("landing-water",{.058F,.30F,.325F,.57F},0,false,true);
        hobblebush=add("hobblebush",{.274F,.433F,.224F,1.F}, CavernTexture::foliageDetail,false);
        red=add("vermilion",{.96F,.16F,.11F,1});
        white=add("chalk",{1.F,.977F,.88F,1});
        iron=add("iron",{.115F,.15F,.195F,1});
        teal=add("shutters",{.12F,.36F,.37F,1});
        snow=add("snow",{.93F,.97F,1.F,1});
        ice=add("glacial-ice",{.51F,.77F,.91F,1},CavernTexture::slateDetail);
        cedar=add("cedar",{.43F,.245F,.136F,1},CavernTexture::grainDetail);
        reed=add("reed",{.57F,.61F,.20F,1},CavernTexture::foliageDetail,false);
        seedhead=add("cattail",{.47F,.25F,.09F,1},0,false);
        peat=add("peat",{.47F,.51F,.18F,1},CavernTexture::gravelDetail);
        sea=add("sound",{.075F,.385F,.49F,.82F},0,false,true);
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
constexpr std::array lightStation{
    House{724,740,1055,1069,lightFloor,lightFloor+9,Door::south,true,"Lightkeeper's House"}
};
constexpr House hillCottage{1389,1411,787,803,135,145,Door::north,false,"Larkspur Cottage"};
constexpr House orchardHouse{1470,1488,872,890,130,139,Door::west,true,"Orchard House"};
constexpr std::array houses{
    hillCottage, orchardHouse,
    House{1352,1377,856,880,hearthFloor,127,Door::east,false,"The Birch Hearth"},
    House{1421,1448,851,872,117,126,Door::west,true,"Carpenter's House"},
    House{1428,1452,894,914,117,133,Door::west,false,"Birch Brook Mill"},
    House{1330,1348,862,882,116,123,Door::south,true,"Riverside Workshop"},
    House{1364,1386,958,980,116,125,Door::east,true,"Northbank Cottage"},
    House{1424,1444,956,974,117,124,Door::west,false,"Bridgekeeper's Cottage"}
};
constexpr std::array cabins{
    House{1987,2007,1789,1809,308,318,Door::north,true,"Pine Lodge"},
    House{2020,2044,1780,1802,308,320,Door::north,true,"Snowcap Lodge"},
    House{2056,2074,1801,1819,308,317,Door::west,true,"Trapper's Cabin"},
    House{2005,2023,1841,1859,308,317,Door::south,true,"Juniper Cabin"}
};
constexpr std::array hideout{
    House{1239,1257,1414,1431,denFloor,169,Door::east,false,"Lookout's Hut"},
    House{1311,1331,1453,1473,denFloor,170,Door::west,false,"The Purse"},
    House{1269,1299,1481,1496,denFloor,170,Door::south,false,"Rogues' Hall"}
};
constexpr bool yard_path(int x,int z) noexcept {
    return rect(x,z,1405,1436,879,885) || rect(x,z,1432,1439,843,851) || rect(x,z,1377,1400,866,870) || rect(x,z,1394,1406,841,905) || rect(x,z,1369,1428,846,857) ||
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

// The gallery, windows and lantern use the same voxel painter as Gullrock.
struct LightColumn {
    Ray &ray;
    void fill(int a, int b, MaterialId id) { ray.set(a + lightFloor - 60,b + lightFloor - 60,id); }
    void put(int y, MaterialId id) { fill(y,y+1,id); }
};
// Built into the same columns as the walkable terrain. The posts, planks,
// walls and roof undersides all participate in collision and shelter.
void valley_detail(Ray &ray,const Palette &p,int x,int z,const Grade &g) {
    if (rect(x,z,939,1040,948,1060)) {
        // Rows of pollarded apple trees, one crown left on the high hummock.
        constexpr std::array rows{std::pair{1017,1007},std::pair{1017,1027},
            std::pair{996,1007},std::pair{996,1027},std::pair{975,1007},std::pair{975,1027},
            std::pair{1017,966},std::pair{996,966},std::pair{975,966}};
        for (const auto &[cx,cz]:rows) {
            const int dx=x-cx, dz=z-cz;
            const int d=dx*dx+dz*dz;
            if (d>40) continue;
            const bool living=cx==996 && cz==1027;
            const int top=119+int(hash(cx,cz)%5U);
            if (!d) ray.set(g.y,top+1,p.darkBark);
            for (int i=1;i<=4;++i)
                if ((std::abs(dx)==i && dz==0) || (dx==0 && dz==i))
                    ray.set(top-4+i,top-2+i,p.darkBark);
            if (living && d<34) {
                const int low=top-1+d/16;
                ray.set(low,top+4-d/10,p.beechLeaves);
                if (d>6 && hash(x,z)%8==0) ray.set(low-1,low,p.red);
            }
        }
        if (z==1040 && x>=981 && x<1035)
            ray.set(g.y,115-(x-981)/10+int(hash(x,z)%2U),p.wetGranite);
        const int dx=x-993, dz=z-1014;
        if (std::abs(dx)<=4 && std::abs(dz)<=2) {
            ray.set(g.y-1,115,p.granite);
            if (std::abs(dx)==4 && dz==0) ray.set(115,123,p.beam);
            if (!dz) ray.set(122,124,p.cedar);
            if (!dx && !dz) ray.set(117,126,p.iron);
            if (!dz && std::abs(dx)<=2) ray.set(125,126,p.beam);
            if (dx*dx+dz*dz<=5) {
                ray.set(115,118,p.cedar);
                ray.set(118,119,p.iron);
            }
        }
    }
    if (rect(x,z,1157,1171,1185,1340)) {
        const int dx=std::abs(x-1164);
        const int deck=163+(z-1185)/6;
        const int pier=(z-1185)%18;
        const bool intact=z<1220-dx || z>1256+dx;
        if (!pier && dx==5) {
            ray.set(g.y,deck,p.beam);
            ray.set(deck-3,deck-2,p.iron);
        }
        if ((pier==0 && dx<=6) || (pier==1 && dx<=5))
            ray.set(deck-2,deck,p.cedar);
        // The breach lines up with the footpath under the trestles.
        if (dx==5 && pier && intact) {
            // Diagonal braces provide a silhouette below the empty chute.
            const int brace=deck-4-std::min(pier,18-pier);
            ray.set(brace,brace+2,p.beam);
        }
        if (intact) {
            if (dx<=3) ray.set(deck-1,deck+1,p.plank);
            if (dx==4) ray.set(deck-1,deck+3,p.beam);
        }
    }
    if (rect(x,z,1934,1960,1998,2024)) {
        const int dx=std::abs(x-1947),dz=std::abs(z-2017);
        if (dx==6 && dz<=1) {
            ray.set(355,373,p.cedar);
            ray.set(355,358,p.granite);
            ray.set(368,369,p.iron);
        }
        if (dx<=8 && dz<=4) {
            const int top=376-dz;
            ray.set(top-1,top,p.beam);
            ray.set(top,top+1,p.snow);
            if (dz<2) ray.set(371,top,p.beam);
        }
        const int d=dx*dx+dz*dz;
        if (d==0) ray.set(361,372,p.iron);
        if (d<=4) ray.set(366,370,p.brick);
        if (d>=3 && d<=10) ray.set(364,368,p.brick);
        if (d>=7 && d<=17) ray.set(363,365,p.teal);
        if (d==0) ray.set(361,363,p.brick);
    }
    if (alpineVillage(x,z)) {
        const int dx=x-2014,dz=z-1813;
        const int d=dx*dx+dz*dz;
        if (d<=16) ray.set(308,310,d>=9?p.granite:p.darkBark);
        if (d<=4) ray.set(310,312+int(hash(x,z)%3U),p.window);
        if (std::abs(dx)<=6 && std::abs(dz)==7)
            ray.set(308,310,p.beam);
        // Pairs of skis set against the front of the lodge.
        if (x==2024 || x==2026) {
            if (z==1804) ray.set(308,312,p.red);
            if (z==1803) ray.set(311,316,p.red);
            if (z==1804) ray.set(315,316,p.red);
        }
    }
}

void keeper_house(Ray &ray,const Palette &p,int x,int z,int ground) {
    draw_house(ray,p,lightStation.front(),x,z,ground);
    if (!rect(x,z,726,738,1047,1054)) return;
    const int dx = std::abs(x-732);
    if (z >= 1049 || dx <= 2) ray.set(lightFloor-1,lightFloor,p.plank);
    if (z < 1049) return;
    // Low red porch roof, a lamp beside the steps and an open aisle.
    const int roof = lightFloor+8+(z-1049)/4;
    ray.set(roof,roof+1,p.red);
    if (z==1049 && (dx==6 || dx==3)) ray.set(lightFloor,roof,p.beam);
    if (z==1049 && dx>3 && dx<6) ray.set(lightFloor+2,lightFloor+3,p.white);
    if (dx==4 && z==1050) {
        ray.set(lightFloor+5,lightFloor+7,p.window);
        ray.set(lightFloor+7,roof,p.iron);
    }
}

void lighthouse(Ray &ray,const Palette &p,int x,int z) {
    LightColumn column{ray};
    birch_demo::gullrock::Tower{p.rock,p.granite,p.red,p.white,p.iron,p.snow,p.window,p.teal,p.brick}
        .paint(column,x-lightX,z-lightZ);
}

// The path through the snow forks to each porch. Keep the east side
// of the shelf open for future buildings.
bool cabin_walk(int x,int z) {
    return rect(x,z,2018,2056,1822,1826) || rect(x,z,1995,1999,1809,1824) ||
           rect(x,z,2030,2034,1802,1824) || rect(x,z,2012,2016,1824,1841) ||
           rect(x,z,2050,2054,1808,1824) || rect(x,z,2052,2056,1808,1812);
}

void settlement(Ray &ray,const Palette &p,int x,int z,int y) {
    if (alpineVillage(x,z)) {
        for (const auto &h: cabins) {
            const int span=std::abs(h.door==Door::west ? z-(h.z0+h.z1)/2 : x-(h.x0+h.x1)/2);
            const int out=h.door==Door::west ? h.x0-x : h.door==Door::north ? z-h.z1 : h.z0-z;
            if (out>=1 && out<=6 && span<=7) {
                ray.set(y-1,y,p.plank);
                if (out==5 && span==6) ray.set(y,y+8,p.beam);
                const int top=y+8+(6-out)/3;
                ray.set(top,top+1,p.beam);
                ray.set(top+1,top+2,p.snow);
                if (out==5 && span>=4) ray.set(y+2,y+3,p.cedar);
            }
            if (!rect(x,z,h.x0-1,h.x1+1,h.z0-1,h.z1+1)) continue;
            draw_house(ray,p,h,x,z,y);
            const auto roof = h.eave + (h.x1-h.x0)/2 + 1 - std::abs(x-(h.x0+h.x1)/2);
            for (int i=h.floor;i<roof;++i)
                if (ray.cells[i] == p.plaster) ray.cells[i] = i%3 ? p.cedar : p.plank;
            ray.set(roof+1,roof+2,p.snow);
            if (rect(x,z,h.x0+3,h.x0+5,h.z0+3,h.z0+5)) {
                const int cap=h.eave+10;
                ray.set(roof,cap,p.granite);
                ray.set(cap,cap+1,p.slate);
                ray.set(cap+1,cap+2,p.snow);
            }
        }
        // Split rails on the lookout side leave the climbing track open.
        if (x==1978 && (z<=1816 || z>=1832) && z>=1784 && z<=1864) {
            if ((z-1784)%8==0) ray.set(y,y+4,p.beam);
            ray.set(y+2,y+3,p.plank);
            ray.set(y+3,y+4,p.snow);
        }
    } else if (den(x,z)) {
        for (const auto &h: hideout) {
            if (!rect(x,z,h.x0-1,h.x1+1,h.z0-1,h.z1+1)) continue;
            draw_house(ray,p,h,x,z,y);
            for (int i=h.floor; i<=h.eave+(h.x1-h.x0)/2+1; ++i) {
                if (ray.cells[i]==p.plaster) ray.cells[i] = i<h.floor+2 ? p.granite : p.cedar;
                if (ray.cells[i]==p.shingles) ray.cells[i] = p.slate;
            }
            // Red pennants over the hall echo the ring ropes.
            if (h.door==Door::south && z==h.z0-1 && std::abs(x-(h.x0+h.x1)/2)<=2)
                ray.set(h.eave+1+std::abs(x-(h.x0+h.x1)/2),h.eave+7,p.red);
        }
        const int dx=x-1284, dz=z-1446;
        const int d=dx*dx+dz*dz;
        if (d<=26*26) {
            ray.set(y-1,y,d>24*24 ? p.beam : d>=23*23 || (d>=16 && d<=25) ? p.white :
                           (z/4)%2 ? p.plank : p.cedar);
            if (d>=25*25 && std::min(std::abs(dx),std::abs(dz))>4) {
                if (dx%7==0 || dz%7==0) ray.set(y,y+4,p.beam);
                ray.set(y+2,y+3,p.red);
            }
        }
        if (d>=31*31 && d<=36*36 && std::abs(dx)>8 && dz>0)
            ray.set(y,y+1+(d>33*33),p.beam);
        // Raised canvas above the spectators with a clear aisle behind.
        // Leave all four breaks in the arena open, including the Flume exit.
        const int span=std::abs(dx)-20;
        if (std::abs(span)<=10 && dz>=21 && dz<=34) {
            if (std::abs(span)==9 && (dz==22 || dz==33))
                ray.set(y,y+12,p.darkBark);
            const int roof=y+12-std::abs(dz-27)/2;
            ray.set(roof,roof+1,(span+10)%6<2?p.white:p.red);
            if (dz==21 && (span+10)%3!=0) ray.set(roof-1,roof,p.red);
        }
        if (d>37*37 && d<50*50 && dz<-23 && std::abs(dx)>13) {
            if (dz==-33 && std::abs(dx)<=32) ray.set(y,y+1,p.beam);
            if (std::abs(dx)==25 && dz<-40) ray.set(y,y+2,p.granite);
        }
    }
}

constexpr int cave_center(int x) noexcept {
    if (x<=1886) return caveZ;
    if (x<=1903) return caveZ-(x-1886)/2;
    if (x<=1918) return caveZ-8+(x-1903)/7;
    return caveZ-6+(x-1918)/2;
}
constexpr int cave_walk_y(int x) noexcept {
    return caveFloor-std::clamp((x-1886)/7,0,6);
}
bool cave_footprint(int x,int z) noexcept {
    if (x<caveX-7||x>1952) return false;
    const int offset=z-cave_center(x);
    const int gallery=x>=1916&&x<=1941?15:x>1941?10:9;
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
    Waypoint{1388,0,980}, Waypoint{1432,0,992},
    Waypoint{1383,0,805}, Waypoint{1370,0,814}, Waypoint{1429,0,798},
    Waypoint{1417,0,784}, Waypoint{1429,0,831}, Waypoint{1448,0,839},
    Waypoint{1362,0,838}, Waypoint{1462,0,861}, Waypoint{1464,0,893},
    Waypoint{1496,0,887}, Waypoint{1444,0,877}, Waypoint{1353,0,843},
    Waypoint{1414,0,888}, Waypoint{1386,0,887}
};
bool clear_root(int x,int z,Grade g) noexcept {
    return in_valley(x,z) && !g.trail && !g.crossing && !g.water &&
        !cave_footprint(x,z) && !rect(x,z,658,716,460,507) && g.zone!=Zone::crag;
}
std::optional<Plant> planted_tree(int x,int z,std::uint32_t seed,Grade g,bool ornamentalTree=false) noexcept {
    if (rect(x,z,680,850,933,1120)) return {}; // Salt wind keeps the headland open.
    if ((x<684 && z>590) || (g.y==326 && rect(x,z,1950,2150,1910,2050))) return {};
    if (!clear_root(x,z,g)||(!ornamentalTree&&town(x,z))) return {};
    if (x<1120 && g.zone==Zone::bank && z>840 && z<1150) return {};
    if (!ornamentalTree && rect(x,z,1350,1830,968,1548)) {
        // Keep groups of trees on the sides of the valley, with open
        // meadows at the bridge, stream crossing and last trail junction.
        const float lane=1402 + .61F*(z-968);
        const float width=24 + 42*noise(.006F*x,.018F*z);
        if (std::abs(x-lane)<width || (z>1435 && x>1650 && seed%10U<8U)) return {};
    }
    if (snowline(x,z,g.y)) {
        if (g.y>318 || seed%100U>38U) return {};
        return Plant{PlantKind::hemlock,{x,g.y,z},18+int(seed%13),"Eastern hemlock"};
    }
    if (rect(x,z,1100,1480,1175,1540) && seed%100U<78U)
        return Plant{PlantKind::hemlock,{x,g.y,z},25+int(seed%13),"Eastern hemlock"};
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
    if (!clear_root(x,z,g) || snowline(x,z,g.y)) return {};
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
    if (rect(x,z,1320,1502,778,1000)) {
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
    if (g.route==RouteSkin::boards) return p.plank;
    if (g.y==326 && rect(x,z,1950,2150,1910,2050)) return p.ice;
    if (rect(x,z,1950,2160,2012,2100) && g.y>345 && g.y<455) return p.ice;
    if (snowline(x,z,g.y)) {
        if (g.trail && g.route!=RouteSkin::none) return p.gravel;
        if (alpineVillage(x,z)) return cabin_walk(x,z) ? p.gravel : p.snow;
        // Exposed dark ribs break up the ice faces below the summit snow.
        const float seams=noise(.037F*x+.009F*z,.014F*z);
        if (g.y<397 && seams<.23F) return p.ridge;
        return g.y<449 && seams>.57F ? p.ice : p.snow;
    }
    if (x<684 && z>590) return g.y<117?p.wetGranite:p.granite;
    if (x<1100 && g.zone==Zone::bank && g.route==RouteSkin::none && z>840 && z<1150)
        return g.y<=114 ? p.peat : p.granite;
    if (green_steps(x,z) || (orchard_walk(x,z) && x>=1452 && x<=1466) ||
        rect(x,z,1433,1438,827,842)) return p.granite;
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

#include "brook_landing.inc"
#include "brook_hillside.inc"

void town_detail(Ray &ray,const Palette &p,int x,int z,const Grade &g) noexcept {
    if(landing(x,z)) { landing_detail(ray,p,x,z,g); return; }
    for (const auto &h:houses) draw_house(ray,p,h,x,z,g.y);
    if (rect(x,z,1350,1498,780,915)) hillside_detail(ray,p,x,z,g);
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
            if ((d2>=46&&d2<=72)||d2<=2)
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
    HabitatPoint{1571,1262},HabitatPoint{1570,1263},HabitatPoint{1569,1265},
    HabitatPoint{1847,1567},HabitatPoint{1848,1566},HabitatPoint{1850,1565}
};
constexpr std::array woodsBunchberry{
    HabitatPoint{1395,991},HabitatPoint{1397,992},HabitatPoint{1398,994},
    HabitatPoint{1425,1018},HabitatPoint{1424,1020},HabitatPoint{1427,1021},
    HabitatPoint{1464,1067},HabitatPoint{1464,1069},HabitatPoint{1466,1069},
    HabitatPoint{1631,1315},HabitatPoint{1632,1318},HabitatPoint{1634,1318},
    HabitatPoint{1680,1446},HabitatPoint{1681,1447},HabitatPoint{1682,1448},
    HabitatPoint{1833,1560},HabitatPoint{1834,1562},HabitatPoint{1836,1564}
};

// Cut timbers, sunken adit and a spring hidden by a broken overhang.
void outpost_detail(Ray &r,const Palette &p,int x,int z,int floor) {
    if (rect(x,z,1038,1061,771,793)) {
        constexpr House cabin{1041,1057,774,790,145,153,Door::east,true,"Forester's cabin"};
        draw_house(r,p,cabin,x,z,floor);
        if (x<=1044 && z>=786) r.set(153,167,{}); // storm damage
        if (x==1060 && z>=774 && z<=777) r.set(144,146,p.darkBark);
    }
    // Combine broken shoulders rather than exposing one flat cut face.
    const auto shale = [&](int dx, int dz, int radius, int rise, int base) {
        const int d=dx*dx+dz*dz;
        if (d>=radius*radius) return;
        const int n=static_cast<int>(hash(x/3,z/3)%3U);
        const int top=base+rise-(rise*d)/(radius*radius+radius)+n;
        const int band=base+rise/3+(x/3)%3;
        r.set(std::min(floor,base)-1,top,p.wetGranite);
        r.set(band,top,p.granite);
        r.set(band,std::min(band+1,top),p.ridge);
        r.set(top-1,top,n ? p.moss : p.deepGrass);
        if (hash(x,z)%6U==0) r.set(top,top+1,p.fern);
    };
    if (rect(x,z,1134,1171,833,869)) {
        const int dx=x-1152,dz=z-851;
        const int ring=dx*dx+dz*dz;
        shale(dx-2,dz-8,11,17,126);
        shale(dx+8,dz-3,7,13,126);
        shale(dx-9,dz,6,9,126);
        shale(dx+8,dz+4,4,4,126);
        shale(dx-6,dz+5,3,3,126);
        if (ring<80 && dz<7 && std::abs(dx)<6) {
            const int bed=119+ring/15;
            r.set(bed-1,bed,p.wetGranite);
            r.set(bed,126,p.water);
            if (dz<0) r.set(126,145,{});
        }
        if (dz>=-1 && dz<8 && std::abs(dx)<=4) {
            r.set(126,133,{});
            if (dz>=1) r.set(133,136,p.wetGranite);
            if (dz==-1 || dz==4) {
                if (std::abs(dx)==4) r.set(119,135,p.beam);
                if (std::abs(dx)==3) r.set(131,133,p.plank);
                r.set(132,134,p.beam);
                if (dz==-1 && dx==-3) r.set(129,131,p.window);
            }
        }
        if (dz<3 && dz>=-11) {
            if (dz%3==0 && std::abs(dx)<=3) r.set(125,126,p.beam);
            if (std::abs(dx)==2) r.set(125,127+std::min(0,dz/-4-1),p.slate);
        }
        if (dx==6 && dz>=-10 && dz<=-8) {
            r.set(126,131,p.beam);
            r.set(130,131,p.gravel);
        }
    }
    if (rect(x,z,1246,1284,1105,1139)) {
        const int dx=x-1265,dz=z-1122;
        const int ring=dx*dx+dz*dz;
        shale(dx,dz-5,13,27,134);
        shale(dx+10,dz-1,9,22,134);
        shale(dx-10,dz+2,8,16,134);
        shale(dx+11,dz+6,6,9,134);
        shale(dx-9,dz+9,5,6,134);
        shale(dx+7,dz+11,3,3,134);
        if (ring<212 && dz>=-3 && std::abs(dx)<11 && dz<10) {
            const int lip=148-std::abs(dx)/3+(x/2+z/3)%2;
            r.set(134,lip,{});
            if (dz>=0) r.set(133,134,p.silt);
            if (dz>=0 && dz<=8 && std::abs(dx)<6) r.set(lip,156,p.wetGranite);
            // The source is a notch in the mossy ledge, with a broken
            // secondary ribbon alongside it and a walkable bank to the east.
            if (dx>=-5 && dx<=4 && dz>=0 && dz<5) {
                r.set(155,166,{});
                r.set(dz==0 ? 133 : 154,156,p.water);
                if (dz==0) r.set(132,133,p.wetGranite);
            }
            if (dz<0 && dx>=-5 && dx<=4) r.set(134,166,{});
            if (std::abs(dx)>=6 && dz<=0 && hash(x,z)%3U==1)
                r.set(lip-3-static_cast<int>(hash(x,z)%6U),lip+2,p.hemlockLeaves);
        }
        if (dz<-3 && std::abs(dx)<=5) r.set(134,166,{});
        if (dz<0 && dx*dx+(dz+5)*(dz+5)<85 && (std::abs(dx)<=5 || dz<-9)) {
            const int bed=(dz==-1 || std::abs(dx)>=5 || dz<=-12) ? 133 :
                (dz==-2 || std::abs(dx)==4 || dz<=-11) ? 132 : 131;
            r.set(bed-1,bed,p.wetGranite);
            r.set(bed,134,p.water);
        }
        if (dz==5 && std::abs(dx)==7) r.set(134,139,p.beam);
        if (dz<0 && std::abs(dx)==8 && dz>=-6)
            r.set(133,135+(dz+6)/3,p.moss);
        if (dz==0 && dx==-7) r.set(133,151,p.water);
        if (dz==-1 && dx==-7) r.set(133,134,p.water);
    }
    // A striped awning over the mill counter. Leave both sides open.
    if (rect(x,z,1415,1423,894,906)) {
        if ((x==1416 || x==1422) && (z==895 || z==905)) r.set(116,124,p.beam);
        r.set(123+(x-1415)/3,124+(x-1415)/3,(z/2)%2 ? p.shingles : p.plaster);
        if (x==1422) r.set(116,118,p.plank);
    }
}

class BrookScene final : public WorldSceneProvider {
  public:
    BrookScene() {
        // Figures use the same entity/simulation registry as every Birch actor.
        const auto npc=[&](std::string_view name,int x,int z,SceneRole role) {
            people_.push_back({name,position({x,terrain_at(x,z).y,z}),role});
        };
        people_.push_back({"Iona, miller",position({1294,113,930}),SceneRole::patrol});
        people_.push_back({"Alden, carpenter",position({1267,113,905}),SceneRole::notice});
        people_.push_back({"Mara, innkeeper",position({1311,123,907}),SceneRole::notice});
        people_.push_back({starterMentorName,position({1359,hearthFloor,868}),SceneRole::notice});
        people_.push_back({"Wren, gardener",position({1317,144,963}),SceneRole::patrol});
        npc("Elin, bridgekeeper",1416,949,SceneRole::wait);
        static constexpr std::array millPath{
            position({1292,113,930}),position({1292,113,926})};
        static constexpr std::array deliveryPath{
            position({1254,113,905}),position({1254,113,914}),position({1254,141,942}),
            position({1266,141,942}),position({1286,141,942})};
        static constexpr std::array gardenPath{
            position({1317,144,961}),position({1317,144,959})};
        static constexpr std::array lamps{position({1415,116,944}),position({1415,116,936})};
        people_[0].eveningRoute=millPath;
        people_[1].eveningRoute=deliveryPath;
        people_[4].eveningRoute=gardenPath;
        people_[5].eveningRoute=lamps;
        constexpr std::array day{"Hear that? Eight paddles. One still knocks.",
            "Lost a good saw up the Old Cut.","Leave your muddy boots by the door.",
            "Take the shield by the door before you head out.","The bees like those orange ones best.","Stay high till the water turns east."};
        constexpr std::array dusk{"A wheel sounds different after dark.",
            "Mara always saves me the corner seat.","Another bowl? There's plenty left.",
            "There's a bed here when you get back. Mind the step.","The deer have been in my garden again.","Last lantern. All yours."};
        for(std::size_t i=0;i<people_.size();++i) {
            people_[i].greeting=day[i];
            people_[i].eveningGreeting=dusk[i];
        }
        using namespace brook_cats;
        creatures_.push_back({.name="Pixel", .home={1287,113,892},.destination={1289,113,893},
            .radius=.17F,.height=.51F,.model=kPixelModel,.travelTicks=160,.pauseTicks=590,.strideTicks=60});
        creatures_.push_back({.name="Echo", .home={1313,123,904},.destination={1319,123,904},
            .radius=.17F,.height=.51F,.model=kEchoModel,.travelTicks=194,.pauseTicks=270,.strideTicks=50});
        people_.push_back({"Bram, smith",position({1266,141,947}),SceneRole::notice,
            Animal::human,{},"Mind the forge. I leave it hot through dusk.",
            "The high bridge carries farther than you'd think in the quiet."});
        people_.push_back({"Ivy, herbalist",position({1301,141,949}),SceneRole::notice,
            Animal::human,{},"Nell sells the potions. I dry the herbs.",
            "The brook's still loud. Everything else has quieted."});
        static constexpr std::array bats{
            SceneBox{{0,.09F,0},{.09F,.13F,.21F},{.21F,.16F,.25F,1}},
            SceneBox{{-.135F,.11F,0},{.20F,.045F,.14F},{.32F,.23F,.33F,1},1},
            SceneBox{{.135F,.11F,0},{.20F,.045F,.14F},{.32F,.23F,.33F,1},-1}};
        for(int i=0;i<3;++i)
            creatures_.push_back({.name="Cave bat",.home={1875+i,246+i,1558},
                .destination={1860+i,239+i,1568},.radius=.25F,.height=.22F,.model=bats,
                .travelTicks=235U+unsigned(i)*36,.pauseTicks=9,.hopHeight=1.4F,.strideTicks=18,
                .activity=SceneResident::Activity::nocturnal,.restHeight=1.25F});
        static constexpr std::array trout{
            SceneBox{{0,.06F,0},{.105F,.12F,.42F},{.42F,.64F,.61F,1}},
            SceneBox{{0,.05F,-.24F},{.14F,.086F,.12F},{.65F,.47F,.24F,1},1}};
        // The north bank shifted with the mill approach. Follow the water
        // under the mill instead of cutting from the old, dry bank to it.
        for(int i=0;i<4;++i)
            creatures_.push_back({.name="Brook trout",.home={1430+i,creekLevel-2,935+i%2},
                .destination={1435+i,creekLevel-2,938},.radius=.26F,.height=.16F,.model=trout,
                .travelTicks=310U+unsigned(i)*31,.pauseTicks=65,.strideTicks=24,.alertRadius=3.2F});
        for(int i=0;i<5;++i)
            creatures_.push_back({.name="Silverfin",.home={1289+i,109,904+i%2},
                .destination={1283+i,109,908+i%2},.radius=.2F,.height=.16F,.model=trout,
                .travelTicks=170U+unsigned(i)*21,.pauseTicks=42,.strideTicks=18});
        const auto planting=[&](std::string_view name,std::span<const SceneBox> model,int x,int z,float h) {
            creatures_.push_back({.name=name,.home={x,terrain_at(x,z).y,z},
                                  .radius=.18F,.height=h,.model=model,.plant=true});
        };
        for (int x=1385;x<1413;x+=2) {
            const int z=815-std::abs(x-1399)/6;
            planting("Wood aster",asterModel,x,z,.34F);
            planting("Spotted jewelweed",jewelweedModel,x,z-3,.55F);
        }
        for (int x=1389;x<=1411;x+=2) {
            if (x>=1395 && x<=1404) continue;
            planting("Spotted jewelweed",jewelweedModel,x,830,.55F);
            planting("Wood aster",asterModel,x,835,.34F);
        }
        for (int x=1426;x<=1430;x+=2)
            for (int z=815;z<=819;z+=2)
                planting("Barley",barleyModel,x,z,.47F);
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
                                  .pauseTicks=145U+hash(x,z)%210U,.hopHeight=hop,.strideTicks=34,
                                  .alertRadius=name=="White-tailed deer"?7.F:3.5F,
                                  .activity=name=="Blue jay"?SceneResident::Activity::daylight:SceneResident::Activity::always,
                                  .restHeight=name=="Blue jay"?2.4F:0.F});
        };
        wildlife("Snowshoe hare",hareModel,1424,997,1435,1002,.17F,.50F,.28F);
        wildlife("Snowshoe hare",hareModel,1456,1078,1445,1082,.17F,.50F,.28F);
        wildlife("Snowshoe hare",hareModel,1542,1271,1548,1256,.17F,.50F,.28F);
        wildlife("White-tailed deer",deerModel,1498,1112,1505,1129,.54F,1.70F,0.F);
        wildlife("White-tailed deer",deerModel,1518,1401,1527,1390,.54F,1.70F,0.F);
        wildlife("White-tailed deer",deerModel,1549,1521,1558,1510,.54F,1.70F,0.F);
        wildlife("White-tailed deer",deerModel,1812,1552,1815,1548,.54F,1.70F,0.F);
        wildlife("Blue jay",jayModel,1785,1507,1791,1512,.20F,.32F,2.4F);
        wildlife("Snowshoe hare",hareModel,1800,1539,1805,1549,.17F,.50F,.28F);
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
        sign("The landing","Fishing, timber yard and Hearth steps",1350,882);
        sign("High bridge","Forge, herb shop and gardens",1250,913);
        sign("Old Cut path","Follow the west bank to the ridge",1250,887);
        sign("Old Cut","Birch copse",1202,789);
        sign("Gullrock Light","Across the marsh",1177,951);
        sign("Rogue's Den","West over the wooded hill",1511,1181);
        sign("Snowcap","Cabins above the treeline",1701,1556);
        sign("Bell of Winter","Follow the old pass beyond Juniper Cabin",2042,1840);
        sign("Broken Flume","Footpath to Old Cut below the trestle",1277,1396);
        sign("Drowned Orchard","High water took the road. Keep to the boards.",1063,987);
        sign("Sparring ring","Enter the painted circle to fight",1276,1417);
        sounds_={
            SoundSource{1,metres(1398,111,925),SoundCue::creek,.44F},
            SoundSource{2,metres(1439,111,925),SoundCue::creek,.49F},
            SoundSource{3,metres(1336,111,908),SoundCue::creek,.37F},
            SoundSource{4,metres(springX,springLevel,springZ),SoundCue::drop,.45F},
            SoundSource{5,metres(1544,129,1187),SoundCue::creek,.36F},
            SoundSource{6,metres(1528,136,1238),SoundCue::creek,.26F},
            SoundSource{7,metres(1439,114,915),SoundCue::none,.44F,wheelLoop},
            SoundSource{8,metres(1863,237,1575),SoundCue::drop,.54F},
            SoundSource{9,metres(1279,113,928),SoundCue::drop,.53F},
            SoundSource{10,metres(1285,117,925),SoundCue::none,.48F,wheelLoop},
            SoundSource{11,metres(722,112,1000),SoundCue::shore,.58F},
            SoundSource{12,metres(765,112,1083),SoundCue::shore,.52F},
            SoundSource{13,metres(964,111,1005),SoundCue::creek,.28F}
        };
        landmarks_={
            SceneLandmark{"birch-brook","Birch Brook",spawn(),{}},
            SceneLandmark{"birch-brook","Northbank Trail",trailMetres[2],publicCells},
            SceneLandmark{"birch-brook","West Ridge Lookout",ridge_lookout(),{}},
            SceneLandmark{"birch-brook","Gullrock Light",coastMetres.back(),coastCells},
            SceneLandmark{"birch-brook","Snowcap",alpineMetres.back(),alpineCells},
            SceneLandmark{"birch-brook","Rogue's Den",denMetres.back(),denCells},
            SceneLandmark{"birch-brook","Broken Flume",flumeMetres[6],flumeCells},
            SceneLandmark{"birch-brook","Drowned Orchard",coastMetres[4],{}},
            SceneLandmark{"birch-brook","Bell of Winter",bellMetres.back(),bellCells}
        };
    }

    WorldBounds bounds() const noexcept override { return world_bounds; }
    SceneBiome biome() const noexcept override { return {"birch-brook","Birch Brook"}; }
    const MaterialRegistry &materials() const noexcept override { return p_.registry; }
    Vec3 spawn() const noexcept override { return hearthSpawn; }
    bool water_motion() const noexcept override { return true; }
    Vec3 liquid_current(Vec3 p) const noexcept override {
        const auto x=p.x*3.F, z=p.z*3.F;
        if(x>=1249 && x<1329 && z>=855 && z<983) {
            if (z>921 && x<1286) return {.04F,.86F,-1.F};
            if (z>899 && z<912) return {.86F,.36F,-.13F};
            return {.12F,.04F,-.03F};
        }
        if (x>1825 && x<1890 && z>1558 && z<1590)
            return z>1572 ? Vec3{0,.38F,-1.F} : Vec3{.07F,.025F,-.02F};
        if (z>1100 && z<1143 && x>1245 && x<1285)
            return {0.F,std::abs(z-1122.F)<2.F ? .92F:.23F,-1.F};
        if (x<855) return {.44F,.21F,-.14F};
        if (z<936 && z>860) return {-1.F,.34F,.17F};
        if (x>1520 && z>=1390) return {-.67F,.46F,-.74F};
        if (x>1445 && x<1610 && z>936 && z<1390) return {-.32F,.55F,-.95F};
        return {};
    }
    MaterialId deep_material() const noexcept override { return p_.rock; }
    std::size_t plant_capacity() const noexcept override { return 184; }
    // Brook 16 contains 25,018 roots including the unplayable perimeter.
    // The pack writer checks this bound on every bake.
    std::optional<std::size_t> total_plant_capacity() const noexcept override { return 32768; }
    void decorate_packed_section(SectionMesh &mesh, std::span<const ScenePlant> roots,
                                 const SceneTintAt &, std::size_t budget) const override {
        constexpr auto cost = 20U * (4U * sizeof(Vertex) + 6U * sizeof(std::uint32_t));
        for (const auto &plant : roots) {
            const auto c=plant.root;
            if (plant.name!="Grass tuft" || sectionOf({c.x,c.y-1,c.z})!=mesh.section) continue;
            if (mesh.vertices.size()*sizeof(Vertex)+mesh.indices.size()*sizeof(std::uint32_t)+cost>budget)
                throw std::length_error("meadow exceeds column mesh budget");
            const auto shade = hash(static_cast<int>(c.x),static_cast<int>(c.z));
            const auto id = (shade&2U) ? p_.deepGrass : p_.grass;
            append_grass_tuft(mesh,c,p_.registry[id].color,id,CellHash::mix(shade));
        }
    }
    bool show_weather_hud() const noexcept override { return false; }
    std::optional<WeatherProfile> weather_profile() const noexcept override {
        // The front crosses the west edge at 40 s, the hearth at 78 s and
        // the eastern ridge at 120 s. Leave the opening walk in fair weather.
        return WeatherProfile{.periodSeconds = 360,
                              .cloudPhases = {24, 80, 198, 269},
                              .bankCoverage = {.32F, .69F, .24F},
                              .direction = {1, 0, 0},
                              .cloudSpeed = 8,
                              .frontSpeed = 12,
                              .frontOrigin = -480,
                              .rise = 18, .hold = 70, .fade = 24,
                              .horizon = {.26F, .33F, .40F},
                              .zenith = {.11F, .16F, .23F},
                              .keyGain = .12F, .ambientGain = .64F, .diskGain = .08F,
                              .cloudDirection = Vec3{.8F, 0, -.6F},
                              .cloudDistance = 3200.F,
                              .wind = {2.8F, 0, -1.6F}, .gustSpeed = 15.F, .snow = SnowBand{73.F,94.F}};
    }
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
        if (c.y<g.y-5 && g.route!=RouteSkin::boards && !rect(x,z,1376,1465,809,886) && !landing(x,z) && !rect(x,z,1820,1910,1510,1610) &&
            !cave_footprint(x,z) && !spring(x,z)) return p_.rock;
        std::array<MaterialId,height> cells{};
        const auto ray=sample(x,z,g,cells);
        return c.y<ray.top ? cells[static_cast<std::size_t>(c.y)] : MaterialId{};
    }
    std::optional<CellCoord> plant_owner(CellCoord c,MaterialId id) const override {
        if (!bounds().contains(c)) return {};
        const int x=static_cast<int>(c.x),z=static_cast<int>(c.z),y=static_cast<int>(c.y);
        if (id==p_.reed || id==p_.seedhead) {
            const auto g=terrain_at(x,z);
            if (material(c)==id) return CellCoord{x,g.y,z};
            return {};
        }
        if(landing(x,z) && (id==p_.shell || id==p_.darkBark || id==p_.yellow ||
                            id==p_.birchLeaves || id==p_.hemlockLeaves)) {
            std::optional<CellCoord> owner;
            landing_trees(p_,x,z,terrain_at(x,z),[&](int low,int high,MaterialId material,
                                                     CellCoord root) {
                if(y>=low && y<high && material==id) owner=root;
            });
            return owner;
        }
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
        if (id==p_.water || id==p_.landingWater || id==p_.sea) return SoundCue::wet;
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
        if (landing(x,z)) return landing_walk(x,z,g);
        if (cave_footprint(x,z)) return std::min(g.y,cave_walk_y(x));
        if (g.crossing) return g.crossing->deck;
        if (town(x,z))
            for (const auto &h:houses)
                if (rect(x,z,h.x0,h.x1,h.z0,h.z1)) return h.floor;
        return g.y;
    }
    DistantSurface nav(int x,int z,const Grade &g) const noexcept {
        if (landing(x,z) && landing_walk(x,z,g)!=g.y)
            return {landing_walk(x,z,g),p_.registry[p_.plank].color};
        const auto id=g.crossing?p_.plank:g.water?p_.water:surface_material(p_,x,z,g);
        // Map reads only walking surfaces; a cave's exterior roof is separate.
        auto color=p_.registry[id].color;
        color.a=1.F;
        return {g.water&&!g.crossing?std::max(g.water,g.y):walk_y(x,z,g),color};
    }
    DistantSurface exterior(int x,int z,const Grade &g) const noexcept {
        if (landing(x,z)) {
            for(const auto &h:tradeHouses)
                if(rect(x,z,h.x0,h.x1,h.z0,h.z1))
                    return {roof_at(h,x,z)+1,p_.registry[roof_material(p_,h)].color};
            return nav(x,z,g);
        }
        if (town(x,z))
            for (const auto &h:houses)
                if (rect(x,z,h.x0,h.x1,h.z0,h.z1))
                    return {h.eave+h.x1-(h.x0+h.x1)/2+1-std::abs(x-(h.x0+h.x1)/2),
                            p_.registry[h.slate?p_.slate:p_.shingles].color};
        if (headland(x,z)) {
            std::array<MaterialId,height> cells{};
            Ray ray{cells};
            lighthouse(ray,p_,x,z);
            if (ray.top) return {ray.top,p_.registry[cells[ray.top-1]].color};
        }
        const auto roof=[&](const auto &buildings) -> DistantSurface {
            for (const auto &h: buildings)
                if (rect(x,z,h.x0,h.x1,h.z0,h.z1))
                    return {h.eave+(h.x1-h.x0)/2+2-std::abs(x-(h.x0+h.x1)/2),
                            p_.registry[h.slate?p_.snow:p_.shingles].color};
            return nav(x,z,g);
        };
        if (keeperYard(x,z)) return roof(lightStation);
        if (alpineVillage(x,z)) return roof(cabins);
        if (den(x,z)) return roof(hideout);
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
        const bool frozen=skin==p_.snow || skin==p_.ice;
        // A thin cap on every steep column creates alternating horizontal
        // stripes. Carry glacial ice down through the full exposed face.
        const bool rockFace=g.zone==Zone::crag || (x<850 && z>790 && z<1200);
        const int depth=frozen ? 32 : rockFace ? 10 : 3;
        const auto bottom=std::max(0,g.y-depth);
        ray.set(0,bottom,p_.rock);
        const bool stone=g.zone==Zone::crag || shoulder || skin==p_.ridge;
        ray.set(bottom,g.y-1,frozen ? skin : rockFace ? p_.granite : stone ? p_.rock : p_.loam);
        ray.set(g.y-1,g.y,skin);
        if (g.water) ray.set(g.y,g.water,x<855?p_.sea:landing(x,z)?p_.landingWater:p_.water);
        if (g.route==RouteSkin::boards) {
            ray.set(108,111,p_.water);
            ray.set(111,113,{});
            if (x%8==0 && route(coastPath,float(x),float(z),true).distance2>8)
                ray.set(108,116,p_.beam);
        }
        valley_detail(ray,p_,x,z,g);
        if (headland(x,z)) lighthouse(ray,p_,x,z);
        if (keeperYard(x,z)) keeper_house(ray,p_,x,z,g.y);
        if (den(x,z) || alpineVillage(x,z)) settlement(ray,p_,x,z,g.y);
        const bool voidHere=cave_cut(ray,x,z,g.y);
        if (voidHere) {
            const auto floor=cave_walk_y(x);
            if (floor<=g.y) ray.set(floor-1,floor,p_.gravel);
            // The brook sinks through the granite alongside the dry shelf.
            if (x>caveX+discoveryClear&&x<1932&&z-cave_center(x)>=4&&floor<=g.y) {
                ray.set(floor-3,floor-2,p_.wetGranite);
                ray.set(floor-2,floor,p_.water);
            }
        }
        if (town(x,z) || landing(x,z)) town_detail(ray,p_,x,z,g);
        if (!g.water) troll_woods_detail(ray,p_,x,z,g);
        if (rect(x,z,1037,1284,767,1139) || rect(x,z,1412,1424,891,909))
            outpost_detail(ray,p_,x,z,g.y);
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
        if (landing(x,z)) rooted=landing_trees(p_,x,z,g,[&](int low,int high,MaterialId material,
                                                           CellCoord) {ray.set(low,high,material);});
        else visit_trees(x,z,[&](const Plant &tree) {
            const auto shapes=tree_ray(p_,tree,x,z);
            const auto base=static_cast<int>(tree.root.y);
            // Do not paint branches through terrain or through roofs.
            const bool built=rect(x,z,1038,1061,771,793) || rect(x,z,1247,1283,1101,1136) || (town(x,z)&&std::ranges::any_of(houses,[&](const House &h) {
                return rect(x,z,h.x0-1,h.x1+1,h.z0-1,h.z1+1);
            }));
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
        // The longer upper trail passes between two broken slabs. A snapped
        // birch catches across them above the walking lane.
        if (rect(x,z,1778,1815,1512,1538)) {
            const int flank=std::abs(x-1796);
            const int rise=14-std::abs(z-1524)-std::abs(flank-9);
            if (rise>0 && flank>=6) {
                rooted.reset();
                const int peak=std::max(g.y,209+rise);
                ray.set(g.y,peak,p_.granite);
                ray.set(peak-1,peak,p_.moss);
                if (hash(x,z)%3==0) ray.set(peak,peak+1,p_.fern);
            }
            if (flank<=10 && std::abs(z-1524-(x-1796)/5)<=1) {
                const int trunk=220+(x-1796)/4;
                ray.set(trunk,trunk+2,x%5==0?p_.birchBark:p_.shell);
                if (x==1799) ray.set(trunk+2,trunk+5,p_.shell);
            }
        }
        if (ravine(x,z)) {
            rooted.reset();
            ray.set(0,205,p_.rock);
            ray.set(205,height,{});
            const int dz=z-caveZ;
            const int lip=ledge_edge(z);
            const bool covered=x>=lip;
            const int throat=std::max(6,12-std::max(0,x-1863)/2);
            const bool opening=covered && dz>=-throat && dz<=throat+3;
            const int roof=std::clamp(246-dz/2+(x-lip)/8,244,252);
            int top=g.y;
            if (opening && !g.water) {
                const int edge= x<1867 ? 6:4;
                top=237+std::max(0,(-dz-edge)*2);
                if (dz>=9) top=238+int((x/3)%3)+std::max(0,dz-10);
            }
            if (!g.water && x>1844 && x<1865 && dz==-6 && !g.trail)
                top=237+int((x/4)%3!=0);
            if (!g.water && dz==-7 && x>=1842 && x<1880)
                top=238+(x/3)%2;
            const int rim=ledge_top(z)+std::min(9,(x-lip)/3);
            if (covered && !opening) top=std::max(top,rim);
            const auto h=hash(x,z);
            ray.set(205,top,p_.wetGranite);
            if (g.water) {
                ray.set(top,g.water,p_.water);
                if ((x-1848)*(x-1848)+(z-1568)*(z-1568)<4 ||
                    (x-1859)*(x-1859)+(z-1572)*(z-1572)<6 || (x==1847 && z==1565))
                    ray.set(top,237+(x==1848),p_.wetGranite);
            } else if (top<=237) {
                const int edge=-2+int(1.7F*std::sin(.37F*x));
                ray.set(top-1,top,dz<edge ? p_.turf:p_.silt);
            }
            if (opening) {
                // Step successive beds back under the projecting lip.
                const int reveal=std::max(0,4-(x-lip));
                ray.set(std::min(rim-1,roof+reveal/2),rim,p_.wetGranite);
                top=rim;
            }
            if (top>237 && !g.water) {
                if(top>240 && h%11==0) ray.set(top-2,top-1,p_.loam);
                ray.set(top-1,top,p_.turf);
                if (h%19==0 && std::abs(dz)>6) ray.set(top,top+1,p_.fern);
            }

            // A staggered tree line encloses the two sides of the cut.
            for (auto [a,b,size]:std::array{
                    std::array{1868,1577,20},std::array{1873,1561,22},std::array{1868,1544,24},
                    std::array{1853,1584,19},std::array{1847,1578,24},std::array{1840,1541,21},
                    std::array{1858,1538,22},std::array{1871,1584,22},std::array{1836,1578,19},
                    std::array{1843,1586,18},std::array{1868,1553,21},std::array{1878,1572,23}}) {
                const int r=std::max(std::abs(x-a),std::abs(z-b));
                if(r>6) continue;
                const int peak=std::max(terrain_at(a,b).y,ledge_top(b))+size;
                if (r<=1) {
                    ray.set(top,peak,p_.darkBark);
                    if(!r) rooted=ScenePlant{{x,top,z},"Hemlock"};
                }
                for(int k=0;k<4;++k)
                    if(r<=5-k) ray.set(peak-12+4*k,peak-7+4*k-r/2,p_.hemlockLeaves);
            }
            for (auto [a,b]:std::array{std::pair{1879,1568},std::pair{1875,1580},
                        std::pair{1870,1566},std::pair{1869,1574},std::pair{1853,1589},std::pair{1870,1538}}) {
                const int r=std::abs(x-a)+std::abs(z-b);
                if (r>9) continue;
                const int peak=std::max(terrain_at(a,b).y,ledge_top(b))+13;
                if (r==0) ray.set(top,peak,p_.shell);
                const int thick=std::max(1,(10-r)/2);
                if(r<7+int(h%3)) ray.set(peak-thick,peak+thick,p_.yellow);
            }
            // Uprooted yellow birch, caught on the far rim.
            const int trunk=250+(1572-z)/6;
            if (z>=1542 && z<=1572 && x>=1858 && x<=1859)
                ray.set(trunk-((1572-z)%6==0),trunk+1,p_.shell);
            if (x>=1857 && x<=1862 && z>=1570 && z<=1575 && !g.water) {
                ray.set(249-int(h%3),251,p_.darkBark);
                ray.set(251,252,p_.turf);
            }
            for(auto [a,b,y,r]:std::array{std::array{1858,1544,255,6},std::array{1856,1549,253,5},
                    std::array{1860,1553,254,4},std::array{1858,1538,256,5}}) {
                const int radial=std::abs(x-a)+std::abs(z-b);
                if (radial>r+int(h%2)) continue;
                const int t=std::max(1,(r-radial)/2+int(h%3));
                ray.set(y-t,y+t,p_.yellow);
            }
        }
        if (rect(x,z,855,1090,858,1110) && g.water && g.y>=109 && hash(x,z)%7==0) {
            const int tip=creekLevel+2+int(hash(z,x)%3);
            ray.set(g.y,tip,p_.reed);
            if (hash(x,z)%3==0) ray.set(tip,tip+1,p_.seedhead);
            rooted=ScenePlant{{x,g.y,z},"Marsh reed"};
        }
        ray.trim();
        if (!rooted && g.y==ray.top && !g.trail && !g.water && !g.crossing &&
            (skin==p_.grass || skin==p_.deepGrass || skin==p_.moss) && !yard_path(x,z)) {
            const unsigned seed=hash(x/8,z/8);
            if ((seed&7U)==unsigned(x%8) && ((seed>>3U)&7U)==unsigned(z%8))
                rooted=ScenePlant{{x,g.y,z},"Grass tuft"};
        }
        return {ray.top,rooted};
    }

    Palette p_;
    std::vector<SceneSign> signs_;
    std::vector<SceneResident> creatures_;
    std::vector<SceneNpc> people_;
    std::array<SoundSource,13> sounds_{};
    std::array<SceneLandmark,9> landmarks_{};
};
} // namespace

std::span<const birch::DistantStructure> distant_structures() {
    // Mesh the same painted cells once. In particular the glass, gallery and
    // bands must keep their shapes when the two real columns arrive separately.
    static const auto tower = [] {
        const Palette p;
        World shell{p.registry, kWorldVoxelSize, world_bounds};
        std::vector<VoxelEdit> cells;
        int top = lightFloor;
        for (int z = lightZ - 16; z < lightZ + 16; ++z)
            for (int x = lightX - 16; x < lightX + 16; ++x) {
                std::array<MaterialId, height> data{};
                Ray ray{data};
                lighthouse(ray, p, x, z);
                top = std::max(top, ray.top);
                for (int y = lightFloor; y < ray.top; ++y)
                    if (data[y])
                        cells.push_back({{x, y, z}, data[y], {}});
            }
        if (const auto result = shell.edit(cells); !result)
            throw std::runtime_error("Gullrock distant mesh: " + result.error);
        DistantStructure model{{{lightX - 16, lightFloor, lightZ - 16}, {lightX + 16, top, lightZ + 16}},
                               p.registry[p.granite].color, {}};
        static_assert(kColumnWidth % kSectionSize == 0);
        for (const auto &[section, mesh] : shell.meshes()) {
            auto &vertices = model.columns[columnOf({section.x * kSectionSize, 0, section.z * kSectionSize})];
            for (const auto i : mesh.indices) {
                const auto &v = mesh.vertices[i];
                vertices.push_back({mesh.origin + v.position, v.normal, v.color});
            }
        }
        return model;
    }();
    return {&tower, 1};
}

std::shared_ptr<const birch::WorldSceneProvider> world() {
    static const auto scene=std::make_shared<const BrookScene>();
    return scene;
}
birch::WorldBounds playable_bounds() noexcept { return valleyBounds; }
std::span<const birch::Vec3> coast_waypoints() noexcept { return coastMetres; }
std::span<const birch::Vec3> alpine_waypoints() noexcept { return alpineMetres; }
std::span<const birch::Vec3> den_waypoints() noexcept { return denMetres; }
std::span<const birch::Vec3> flume_waypoints() noexcept { return flumeMetres; }
std::span<const birch::Vec3> bell_waypoints() noexcept { return bellMetres; }
std::optional<int> grass_floor(int x, int z) noexcept {
    const auto grade = terrain_at(x, z);
    if (grade.trail || grade.water || grade.crossing || yard_path(x, z))
        return {};
    return grade.y;
}
birch::Vec3 cave_entrance() noexcept { return trailMetres.back(); }
birch::Vec3 shade_spawn() noexcept { return caveMetres.back(); }

std::array<birch::Vec3, 4> night_shade_homes() {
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
    return {shade_spawn(), pad(1414,1049), pad(1468,1063), pad(1200,1002)};
}

birch::Vec3 highwayman_home() {
    constexpr int x=1460, z=1080;
    return position({x,world()->ground_height(x,z),z});
}

birch::AtmosphereLighting atmosphere_lighting(float hour) noexcept {
    // Preserve the warm sky at sunset; once twilight drops out, let a
    // held torch provide the usable light instead of boosting moonlight.
    const float nightWeight = std::max(smooth((hour - 18.6F) / 1.6F), smooth((5.8F - hour) / 1.4F));
    return {std::lerp(1.17F,.035F,nightWeight), std::lerp(1.F,.60F,nightWeight),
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
std::span<const TownLantern> town_lanterns() noexcept {
    // Anchor heights are voxel faces, measured from the same datum as the
    // decks. Use the actual terrain grade for freestanding road lanterns.
    const auto mount=[](int x,int support,int z,float offset,float radius=7.5F) {
        const auto anchor=position({x,support,z});
        const auto center=anchor+Vec3{0,offset*kWorldVoxelSize,0};
        const Vec3 tint=offset<0 ? Vec3{.80F,.47F,.225F} : Vec3{.84F,.49F,.225F};
        return TownLantern{{center,radius,tint},anchor};
    };
    const auto roadside=[&](int x,int z,int base=0) { return mount(x,terrain_at(x,z).y+base,z,6); };
    const auto landmark=[](TownLantern lamp) { lamp.landmark=true; return lamp; };
    static const std::array fixtures{
        // Birch Hearth, well and green. Two pendants flank the pickup aisle.
        mount(1360,137,868,-12), mount(1372,133,868,-8), mount(1378,127,866,-4),
        mount(1383,terrain_at(1383,852).y+6,852,-1.8F,6.F),
        roadside(1394,864), roadside(1406,880), roadside(1394,896),
        // Upper steps, hill cottage, carpenter's gallery and the orchard turn.
        landmark(mount(1395,122,840,.65F)), mount(1404,122,840,.65F,6.F),
        mount(1395,129,826,.65F,6.F), landmark(mount(1404,129,826,.65F)),
        landmark(mount(1403,142,808,-1.2F)), mount(1422,130,815,3),
        roadside(1437,841), mount(1417,123,859,-1.6F),
        roadside(1434,880), mount(1455,123,886,3), mount(1466,136,882,-1.2F),
        // Nell's stall, mill wheel and alternating rail lights to the cottages.
        landmark(mount(1418,124,900,-1.1F)), mount(1427,133,904,-8),
        mount(1436,112,919,7,9.F), landmark(mount(1408,117,910,3)),
        mount(1392,117,928,3), mount(1408,117,946,3),
        mount(1387,125,969,-2), mount(1423,124,965,-1.3F), roadside(1395,955),
        // Two lanes around the starting house lead to the landing.
        roadside(1382,883), roadside(1364,888,2), roadside(1346,886),
        roadside(1363,848), roadside(1342,849), roadside(1321,850), roadside(1318,869),
        landmark(mount(1339,117,890,3)), mount(1329,117,908,3), mount(1339,117,926,3),
        roadside(1344,945), roadside(1366,947),
        // Fishing porch, splitting bench and the uphill walk to the forge.
        mount(1314,113,883,6), mount(1299,115,890,4),
        mount(1285,121,883,-1.3F), mount(1266,113,885,6),
        mount(1269,124,902,-3), mount(1265,124,910,-3),
        landmark(mount(1274,113,915,6,9.F)), mount(1251,113,913,6),
        mount(1256,126,926,5), mount(1251,139,939,5),
        // Wheelhouse, inn balcony, covered lane and cookhouse.
        landmark(mount(1294,113,924,6,9.F)), mount(1305,113,916,6),
        mount(1316,122,913,-1.6F), landmark(mount(1316,121,931,-1.3F)),
        mount(1305,121,896,3), mount(1326,122,896,3),
        landmark(mount(1310,132,905,-1.6F)), mount(1316,140,916,-8),
        mount(1315,135,935,-4),
        // Upper span and the farm terrace.
        mount(1266,156,945,-7), mount(1275,145,938,2),
        landmark(mount(1295,145,944,2)), mount(1310,145,938,2),
        mount(1301,157,950,-9), mount(1315,144,957,6),
        // Light on the sheltered side of the Den and below the bell.
        mount(1275,160,1418,6), mount(1293,160,1418,6),
        mount(1250,160,1444,6), mount(1316,160,1442,6),
        mount(1941,355,2011,6), mount(1953,355,2011,6),
        // Snowcap porch pendants and the arrival rail.
        mount(1993,317,1811,-3), mount(2036,317,1804,-3),
        mount(2018,317,1839,-3), mount(2054,317,1814,-3),
        mount(1978,312,1816,3), mount(1978,312,1832,3)
    };
    return fixtures;
}

std::optional<birch::LightingVolume> cave_lighting(birch::Vec3 eye,
    std::optional<birch::PointLight> cast) noexcept {
    // Lamps on both sides of the old town/landing boundary share a single
    // volume. Keep the covered street's skylight falloff local to the arch.
    constexpr float townLightRange = 54.F;
    constexpr Aabb townBounds{metres(1220,88,772),metres(1500,181,1012)};
    const auto nearestTown = Vec3{std::clamp(eye.x, townBounds.min.x, townBounds.max.x), eye.y,
                                  std::clamp(eye.z, townBounds.min.z, townBounds.max.z)};
    constexpr Aabb cabinBounds{metres(1970,290,1758),metres(2098,350,1892)};
    const auto nearestCabin = Vec3{std::clamp(eye.x,cabinBounds.min.x,cabinBounds.max.x),eye.y,
                                   std::clamp(eye.z,cabinBounds.min.z,cabinBounds.max.z)};
    const bool inCabins=lengthSquared(eye-nearestCabin)<townLightRange*townLightRange;
    constexpr Aabb denBounds{metres(1210,148,1378),metres(1356,194,1514)};
    constexpr Aabb bellBounds{metres(1912,338,1980),metres(1982,385,2040)};
    const bool inDen=lengthSquared(eye-denMetres.back())<70.F*70.F;
    const bool byBell=lengthSquared(eye-bellMetres.back())<38.F*38.F;
    if (byBell || inDen || inCabins || lengthSquared(eye - nearestTown) < townLightRange * townLightRange) {
        const float open=(inCabins || inDen || byBell) ? 1.F : smooth((eye.x-441.F)/6.F);
        LightingVolume townLights{byBell ? bellBounds : inDen ? denBounds : inCabins ? cabinBounds : townBounds,std::lerp(.48F,1.F,open)};
        townLights.skyFalloff=2.7F;
        for (int i=0;i<16;++i) {
            const int z=772+16*i;
            townLights.roof[i]=z>=907 && z<=942 && open<1.F
                ? LightingVolume::RoofSample{1314*kWorldVoxelSize,122*kWorldVoxelSize}
                : LightingVolume::RoofSample{0.F,0.F};
        }
        // Protect the immediate four metres. Beyond that, keep a landmark
        // such as the wheel readable across the water when a cluster of
        // nearer street lights would otherwise take every slot.
        struct Candidate { float score{}, distance{}; const TownLantern *lamp{}; };
        std::array<Candidate,std::tuple_size_v<decltype(townLights.lights)>+1> nearby{};
        nearby.fill({townLightRange, townLightRange, nullptr});
        for (const auto &lamp:town_lanterns()) {
            const float d2=lengthSquared(eye-lamp.light.position);
            if (d2>=townLightRange*townLightRange) continue;
            const float d=std::sqrt(d2);
            const float score=lamp.landmark?d-std::clamp((d-4.F)*.8F,0.F,9.F):d;
            if (score>=nearby.back().score) continue;
            const auto slot=std::ranges::upper_bound(nearby,score,{},&Candidate::score);
            std::move_backward(slot,nearby.end()-1,nearby.end());
            *slot={score,d,&lamp};
        }
        // Fade at the moving cutoff before a fixture leaves the set. Order
        // the survivors by distance so casts and peers displace the tail.
        const auto cutoff=nearby.back().score;
        std::sort(nearby.begin(),nearby.end()-1,[](const auto &a,const auto &b) {
            return a.distance<b.distance;
        });
        const std::size_t first=cast?1:0;
        if (cast) townLights.lights[0]=*cast;
        const auto count=townLights.lights.size()-first;
        for (std::size_t i=0;i<count && nearby[i].lamp;++i) {
            auto light=nearby[i].lamp->light;
            light.color=light.color*(smooth((cutoff-nearby[i].score)/2.4F)*
                                     smooth((townLightRange-nearby[i].distance)/10.F));
            townLights.lights[first+i]=light;
        }
        // The expanded observer range only mounts this volume when an
        // authored fixture can contribute to the town in view.
        if (nearby.front().lamp)
            return townLights;
    }
    const Aabb bounds{metres(1840,210,1531),metres(1954,260,1591)};
    if (eye.x<bounds.min.x-45.F || eye.x>bounds.max.x+12.F ||
        eye.z<bounds.min.z-30.F || eye.z>bounds.max.z+30.F) return {};
    LightingVolume cave{bounds,.037F};
    cave.skyFalloff=6.6F;
    for (int i=0;i<16;++i) {
        const int z=1531+4*i;
        cave.roof[i]={ledge_edge(z)*kWorldVoxelSize,ledge_top(z)*kWorldVoxelSize};
    }
    if (cast) cave.lights[0]=*cast;
    return cave;
}
} // namespace dangerous_cavern
