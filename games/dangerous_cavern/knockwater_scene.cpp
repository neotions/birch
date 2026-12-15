#include "knockwater_scene.hpp"

#include "cavern_ecology.hpp"
#include "knockwater_lights.hpp"
#include "birch/terrain_delta.hpp"
#include "voxel_textures.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace dangerous_cavern::knockwater {
namespace {
using namespace birch;

constexpr auto height = static_cast<int>(knockwater::bounds.max.y);
using Ray = std::array<MaterialId, height>;
constexpr int cells(float metres) {
    return static_cast<int>(metres * 3.F);
}
constexpr CellCoord cell(Vec3 v) {
    return {cells(v.x), cells(v.y), cells(v.z)};
}
constexpr float square(float v) {
    return v * v;
}
constexpr float range2(float x, float z, Vec3 p) {
    return square(x - p.x) + square(z - p.z);
}
constexpr bool inside(float v, float a, float b) {
    return v >= a && v < b;
}
constexpr std::uint32_t noise(int x, int z) {
    auto n = static_cast<unsigned>(x) * 0x85ebca6bU ^ static_cast<unsigned>(z) * 0xc2b2ae35U;
    n = (n ^ (n >> 16U)) * 0x7feb352dU;
    return n ^ (n >> 15U);
}

struct Barrier {
    int x, y, z;
};
constexpr std::array barriers{Barrier{338, 144, 121}, Barrier{406, 94, 200}, Barrier{135, 80, 212},
                              Barrier{256, 56, 263}, Barrier{436, 36, 245}};

// The lip is fed from rock to the north. Across the nine neighbouring cells
// the connected source spills into a common deep receiving pool.
constexpr CellCoord feeder{1218, 420, 534};
constexpr int lipWest = 1214, lipEast = 1223;
constexpr int poolSurface = 282;
bool falls(CellCoord p) {
    if (p.x < lipWest || p.x >= lipEast)
        return false;
    if (p.y == feeder.y && p.z >= 534 && p.z <= 537)
        return true;
    return p.z == 537 && p.y >= poolSurface && p.y < feeder.y;
}

struct Stone {
    MaterialRegistry registry;
    MaterialId rock, shadow, ledge, gravel, moss, cream, calcite, oxide, red, teal, wood, plank,
        bark, white, gold, umber, water, amber, quartz, marl, lichen, rust, lemon, jade, flint,
        plum, loam, foam, limestone, wetStone, chalk;
    Stone() {
        using birch_demo::VoxelTexture;
        const auto add = [&](const char *id, Color tint,
                             VoxelTextureLayer texture = CavernTexture::dampStone) {
            return registry.add({std::string("kw:") + id, tint, true, true, false, texture});
        };
        rock = add("slate", {.30F, .35F, .40F, 1}, CavernTexture::slateDetail);
        shadow = add("basalt", {.16F, .20F, .27F, 1});
        ledge = add("scree", {.39F, .43F, .46F, 1}, CavernTexture::gravelDetail);
        gravel = add("gravel", {.49F, .48F, .44F, 1}, CavernTexture::gravelDetail);
        moss = add("moss", {.36F, .47F, .26F, 1}, CavernTexture::mossDetail);
        cream = add("rib", {.87F, .77F, .58F, 1}, CavernTexture::boneDetail);
        calcite = add("calcite", {.67F, .60F, .47F, 1}, CavernTexture::flowstoneDetail);
        oxide = add("ochre", {.70F, .35F, .19F, 1});
        red = add("iron", {.46F, .18F, .15F, 1});
        teal = add("verdigris", {.19F, .47F, .43F, 1}, CavernTexture::slateDetail);
        wood = add("oak", {.36F, .22F, .14F, 1}, CavernTexture::pineDetail);
        plank = add("timber", {.63F, .40F, .21F, 1}, CavernTexture::grainDetail);
        bark = add("birch-knot", {.21F, .18F, .20F, 1}, CavernTexture::pineDetail);
        white = add("birch", {.84F, .81F, .72F, 1}, CavernTexture::birchDetail);
        gold = add("ochre-leaf", {.98F, .66F, .13F, 1}, CavernTexture::foliageDetail);
        umber = add("umber-leaf", {.70F, .35F, .06F, 1}, CavernTexture::foliageDetail);
        water = registry.add({"kw:brook", {.055F, .31F, .37F, .74F}, false, true, true, 0});
        limestone = add("blue-limestone", {.44F, .51F, .56F, 1});
        wetStone = add("blue-karst", {.23F, .30F, .36F, 1});
        chalk = add("flowstone", {.70F, .72F, .65F, 1}, CavernTexture::flowstoneDetail);
        amber = add("honey-glass", {1.F, .69F, .23F, 1}, CavernTexture::flowstoneDetail);
        quartz = add("amethyst", {.53F, .36F, .67F, 1}, CavernTexture::flowstoneDetail);
        marl = add("marl", {.50F, .49F, .41F, 1}, CavernTexture::slateDetail);
        lichen = add("water-moss", {.14F, .32F, .24F, 1}, CavernTexture::mossDetail);
        rust = add("leaf-litter", {.61F, .23F, .11F, 1}, CavernTexture::gravelDetail);
        lemon = add("sun-leaf", {1.F, .89F, .35F, 1}, CavernTexture::foliageDetail);
        jade = add("copper-bloom", {.40F, .77F, .61F, 1}, CavernTexture::limewash);
        flint = add("flint", {.29F, .30F, .35F, 1}, VoxelTexture::stone);
        plum = add("violet-shale", {.33F, .24F, .44F, 1});
        loam = add("loam", {.38F, .32F, .24F, 1}, CavernTexture::gravelDetail);
        foam = add("rime", {.68F, .81F, .85F, 1}, CavernTexture::limewash);
    }
};

struct Passage {
    Vec3 a, b;
    float horizontal, apronA, apronB, width;
    unsigned region;
};
struct Slice {
    int x0, x1, y0, y1, z0, z1;
    MaterialId id;
};
struct Tile {
    std::vector<Passage> paths;
    std::vector<Slice> structures;
};
struct Channel {
    float d2 = std::numeric_limits<float>::max(), altitude = 0, radius = 0;
    bool side = false;
};

class KnockwaterScene final : public WorldSceneProvider {
    // A compact index of local curves and authored pieces, reused by the pack
    // writer, exact occupancy, habitat placement and the tier map.
    static constexpr int step = 48, columns = 1536 / step;
    std::array<Tile, columns * (1152 / step)> index_;
    Stone m;
    std::vector<SceneResident> life_;
    static constexpr std::array audio_{SoundSource{157, {72, 164, 100}, SoundCue::drop, .28F},
                                       SoundSource{158, {188, 155, 128}, SoundCue::drop, .26F},
                                       SoundSource{159, {415, 142, 102}, SoundCue::drop, .19F},
                                       SoundSource{160, {224, 86, 182}, SoundCue::drop, .31F},
                                       SoundSource{161, {324, 52, 285}, SoundCue::drop, .21F},
                                       SoundSource{162, {404, 96, 179}, SoundCue::drop, .35F},
                                       SoundSource{163, {400, 94, 175}, SoundCue::drop, .29F}};
    template <class Insert> void near_tiles(int x0, int z0, int x1, int z1, Insert insert) {
        for (int z = std::max(z0, 0) / step; z <= std::min(z1, 1151) / step; ++z)
            for (int x = std::max(x0, 0) / step; x <= std::min(x1, 1535) / step; ++x)
                insert(index_[z * columns + x]);
    }
    void path(Vec3 a, Vec3 b, unsigned region, float width, float apronA, float apronB) {
        const auto d = std::hypot(a.x - b.x, a.z - b.z);
        const auto margin = width + (region == 4U && a == route[41] ? 20.F : 9.F);
        near_tiles(cells(std::min(a.x, b.x) - margin), cells(std::min(a.z, b.z) - margin),
                   cells(std::max(a.x, b.x) + margin), cells(std::max(a.z, b.z) + margin),
                   [=](Tile &t) { t.paths.push_back({a, b, d, apronA, apronB, width, region}); });
    }
    void box(Vec3 lo, Vec3 hi, MaterialId id) {
        const Slice b{cells(lo.x), cells(hi.x), cells(lo.y), cells(hi.y),
                      cells(lo.z), cells(hi.z), id};
        near_tiles(b.x0, b.z0, b.x1, b.z1, [=](Tile &t) { t.structures.push_back(b); });
    }
    void beam(Vec3 a, Vec3 b, float radius, MaterialId id) {
        const int n = std::max(1, static_cast<int>(std::ceil(length(b - a) * 3.F)));
        const Vec3 r{radius, radius, radius};
        for (int i = 0; i <= n; ++i) {
            const Vec3 p = a + (b - a) * (static_cast<float>(i) / n);
            box(p - r, p + r, id);
        }
    }
    void passages();
    void structures();
    void wildlife();
    [[nodiscard]] Ray ray(int ix, int iz) const;
    [[nodiscard]] DistantSurface floor(const Ray &ray, int high, int low) const;

  public:
    KnockwaterScene() {
        passages();
        structures();
        wildlife();
    }
    WorldBounds bounds() const noexcept override {
        return knockwater::bounds;
    }
    SceneBiome biome() const noexcept override {
        return {"knockwater-cave", "Knockwater Cave"};
    }
    const MaterialRegistry &materials() const noexcept override {
        return m.registry;
    }
    Vec3 spawn() const noexcept override {
        return knockwater::spawn;
    }
    MaterialId deep_material() const noexcept override {
        return m.shadow;
    }
    std::optional<LiquidSource> liquid_source() const noexcept override {
        return LiquidSource{feeder, m.water, {.19F, .69F, .86F, .82F}};
    }
    bool water_motion() const noexcept override { return true; }
    Vec3 liquid_current(Vec3 p) const noexcept override {
        if (p.x > 396.F && p.x < 417.F && p.z > 166.F && p.z < 201.F && p.y >= 93.F) {
            // The seam of bubbles works back under the curtain. Beyond the
            // eddy a second stream leads to the ravine.
            if (p.y > 94.01F && inside(p.z, 175, 184))
                return {.14F, .85F, .68F};
            if (inside(p.z, 178, 181) && inside(p.x, 401, 412))
                return {0, .92F, .74F};
            if (p.x < 404.5F)
                return {.16F, .22F, .35F};
            if (p.x < 409.F)
                return {-.09F, .76F, -.74F};
            return {-.22F, .42F, .44F};
        }
        if (p.y > 138.F && p.y <= 140.01F && inside(p.x, 422, 428) && inside(p.z, 93, 100))
            return {.51F, .48F, -.45F};
        if (p.y < 43 && inside(p.x, 473, 477) && inside(p.z, 239, 242))
            return {-.18F, .82F, .62F};
        if (p.y < 25 && inside(p.x, 477, 481) && inside(p.z, 242, 248))
            return {.28F, .16F, 0};
        return {};
    }
    LiquidSpace liquid_space(CellCoord p) const noexcept override {
        if (falls(p))
            return LiquidSpace::flowable;
        if (p.y == poolSurface - 1 && falls({p.x, p.y + 1, p.z}))
            return LiquidSpace::receivingWater;
        return LiquidSpace::blocked;
    }
    bool show_weather_hud() const noexcept override {
        return false;
    }
    std::optional<float> fixed_solar_hour() const noexcept override {
        return 0.F;
    }
    AtmosphereLighting atmosphere_lighting() const noexcept override {
        return {.065F, .012F, 0.F};
    }
    TerrainPresentation terrain_presentation() const noexcept override {
        return {240, false};
    }
    // All cave flora are residents. Neither sample_column nor pack_ray emits
    // plant roots, even when a cold arrival streams two neighborhoods.
    std::size_t plant_capacity() const noexcept override {
        return 0;
    }
    std::span<const SceneResident> residents() const noexcept override {
        return life_;
    }
    std::span<const SoundSource> shore_sounds() const noexcept override {
        return audio_;
    }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> out) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        const auto c = ray(static_cast<int>(x), static_cast<int>(z));
        std::copy_n(c.begin(), std::min(c.size(), out.size()), out.begin());
        return {height, {}};
    }
    ScenePackRay pack_ray(std::int64_t x, std::int64_t z, std::span<MaterialId> out,
                          std::vector<ScenePlant> &, bool views) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        const auto c = ray(static_cast<int>(x), static_cast<int>(z));
        std::copy_n(c.begin(), std::min(c.size(), out.size()), out.begin());
        if (!views)
            return {height};
        auto nav = floor(c, height - 5, 1);
        return {height, nav.height, nav, exterior_surface(x, z), nav.color};
    }
    MaterialId material(CellCoord p) const override {
        if (!bounds().contains(p))
            return 0;
        return ray(static_cast<int>(p.x), static_cast<int>(p.z))[p.y];
    }
    DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        return floor(ray(static_cast<int>(x), static_cast<int>(z)), height - 5, 1);
    }
    DistantSurface tier_surface(unsigned layer, std::int64_t x, std::int64_t z) const {
        if (!bounds().contains({x, 0, z}) || layer > 2)
            return {};
        constexpr int high[]{height - 5, 354, 219};
        constexpr int low[]{355, 220, 1};
        return floor(ray(static_cast<int>(x), static_cast<int>(z)), high[layer], low[layer]);
    }
    DistantSurface exterior_surface(std::int64_t x, std::int64_t z) const override {
        return bounds().contains({x, 0, z}) ? DistantSurface{height, m.registry[m.rock].color}
                                            : DistantSurface{};
    }
    int pond_depth(std::int64_t x, std::int64_t z) const noexcept override {
        if (!bounds().contains({x, 0, z}))
            return 0;
        const auto c = ray(static_cast<int>(x), static_cast<int>(z));
        return static_cast<int>(std::count(c.begin(), c.end(), m.water));
    }
    SoundCue step_sound(MaterialId id) const noexcept override {
        if (id == m.water || id == m.wetStone) return SoundCue::wet;
        if (id == m.plank || id == m.wood || id == m.bark || id == m.white) return SoundCue::wood;
        return id == m.moss || id == m.lichen ? SoundCue::grass : SoundCue::gravel;
    }
};

void KnockwaterScene::passages() {
    const auto shelf = [](Vec3 p) {
        if (p == knockwater::spawn)
            return 8.F;
        if (std::ranges::find(camps, p) != camps.end())
            return 7.8F;
        if (p == fishery || p == huntStart || p == route[18] || p == route[23])
            return 4.F;
        return 2.0F;
    };
    for (std::size_t i = 1; i < route.size() - 1; ++i) {
        const auto a = route[i - 1], b = route[i];
        const auto section = i <= 6    ? 0U
                             : i <= 17 ? 1U
                             : i <= 28 ? 2U
                             : i <= 37 ? 3U
                             : i <= 47 ? 4U
                                       : 5U;
        const auto radius = std::max(shelf(a), shelf(b)) + 5.25F;
        path(a, b, section, radius, shelf(a), shelf(b));
    }
    for (std::size_t i = 1; i < approach.size(); ++i)
        path(approach[i - 1], approach[i], 6U, 5.25F, 2.F, 2.F);
    // A separate way round each choke. Three of these arms dip underwater.
    const auto link = [this, shelf](std::initializer_list<Vec3> points, float width) {
        for (auto p = points.begin() + 1; p != points.end(); ++p)
            path(p[-1], *p, 7U, width, shelf(p[-1]) > 4.F ? shelf(p[-1]) : 1.F,
                 shelf(*p) > 4.F ? shelf(*p) : 1.F);
    };
    link({route[1], {81, 161, 113}, {99, 158, 105}, route[4]}, 5);
    link({route[7],
          {228, 145, 132},
          {246, 143, 113},
          {251, 144, 95},
          {251, 146, 84},
          {251, 147, 76},
          route[9]},
         5);
    link({route[12], {325, 149, 139}, {345, 149, 139}, route[13]}, 4);
    link({route[17], {418, 140, 92}, {428, 140, 84}, knockBanks[0]}, 5);
    link({knockBanks[0], {444, 140, 63}, {454, 140, 64}, knockBanks[1]}, 4);
    link({route[31], {308, 86, 231}, {267, 85, 228}, route[34]}, 5);
    link({route[36], {147, 79, 227}, {133, 79, 226}, {124, 79, 221}, {124, 79, 212}, route[37]}, 4);
    link({route[41], {119, 74, 311}, route[42]}, 3);
    link({route[46], {250, 59, 279}, {262, 59, 277}, route[47]}, 3);
    link({route[48], {321, 48, 261}, {342, 43, 248}, huntStart}, 4);
    link({{228, 145, 132}, cacheSites[0]}, 3);
    link({route[24], cacheSites[1]}, 3);
    link({{267, 85, 228}, cacheSites[2]}, 3);
    link({{119, 74, 311}, cacheSites[3]}, 3);
}

Ray KnockwaterScene::ray(int ix, int iz) const {
    Ray result;
    result.fill(m.shadow);
    const Tile &tile = index_[(iz / step) * columns + ix / step];
    if (tile.paths.empty() && tile.structures.empty() &&
        !(ix >= 1060 && ix < 1490 && iz >= 140 && iz < 815))
        return result;
    const float x = (ix + .5F) / 3.F, z = (iz + .5F) / 3.F;
    const float ripple = std::sin(.79F * x + .43F * z) + .54F * std::sin(x * .31F - z * 1.37F);
    const float sweep = std::sin(.26F * x - .17F * z) + .19F * ripple;
    const float seam = std::sin(.091F * x + .137F * z) + .75F * std::cos(.19F * x - .121F * z);
    const float flake = .6F * ripple + .9F * sweep + .95F * seam;
    const auto hash = noise(ix / 3, iz / 3);
    const auto grain = noise(ix, iz);
    const auto fill = [&](int lo, int hi, MaterialId id) {
        lo = std::max(0, lo);
        hi = std::min(height, hi);
        if (lo < hi)
            std::fill(result.begin() + lo, result.begin() + hi, id);
    };
    const auto ellipse = [&](Vec3 p, float rx, float rz) {
        return square((x - p.x) / rx) + square((z - p.z) / rz);
    };
    std::array<Channel, 8> cuts{};
    for (const auto &p : tile.paths) {
        const float along = std::clamp(
            ((x - p.a.x) * (p.b.x - p.a.x) + (z - p.a.z) * (p.b.z - p.a.z)) / p.horizontal, 0.F,
            p.horizontal);
        const float d2 = range2(x, z, p.a + (p.b - p.a) * (along / p.horizontal));
        auto &c = cuts[p.region];
        if (d2 >= c.d2)
            continue;
        const float t = std::clamp(
            (along - p.apronA) / std::max(.01F, p.horizontal - p.apronA - p.apronB), 0.F, 1.F);
        const float mouth = std::min(along, p.horizontal - along);
        const float opening = std::clamp((mouth - 3.F) * .16F, 0.F, 1.F);
        const float radius = p.region == 7 ? p.width : std::lerp(p.width, p.width * .66F, opening);
        c = {d2, std::lerp(p.a.y, p.b.y, t), radius, p.region == 7};
    }

    // The Cathedral is a set of intersecting clefts. Each opens at a
    // different altitude, with a sliver of sky-height stone between aisles.
    // Looking down the cage line gives a narrow view of the far cascade.
    const bool nave = inside(x, 355, 470) && inside(z, 106, 203);
    bool vaulted = false;
    if (nave) {
        const float along = z - 107.F;
        const float lip = square((x - 443.F + along * .5F) / 14.4F) +
                          square((z - 134.F) / 29.F);
        const float east = ellipse({444, 0, 152}, 18, 36);
        const float choir = ellipse({416, 0, 173}, 30, 25);
        const float west = ellipse({388, 0, 161}, 23, 37);
        const float lower = ellipse({393, 0, 186}, 21, 14);
        const float field = std::min({lip, east, choir, west, lower}) -
                            (.014F * ripple + .047F * sweep + .035F * seam);
        if (field < 1.23F) {
            const float lateral = std::clamp(field, 0.F, 1.F);
            const int bed = 266 + static_cast<int>(4 * sweep + 2 * flake + 14 * lateral);
            const int cap = cells(lip < .84F ? 161.F : east < .57F ? 151.F : west < .64F ? 143.F
                                                        : choir < .74F ? 158.F : 137.F) +
                            static_cast<int>(4 * flake + 3 * seam - 12 * lateral);
            // Oblique sediment seams continue across the divides. The same
            // beds show in the roof teeth and on the submerged footwalls.
            const int datum = static_cast<int>(x * .31F - z * .22F + sweep + 2.6F * seam);
            const auto rock = [&](int j) {
                const int stripe = (j + datum) % 32;
                return stripe <= 1 && flake > -.48F   ? m.chalk
                       : stripe < 6                  ? m.limestone
                       : j < 286 || stripe > 26       ? m.wetStone
                       : sweep > .58F                 ? m.rock
                                                    : m.flint;
            };
            // Pillars grow from broad buttresses at the waterline, pinch
            // inward and break into flutes as they reach the vaulted ceiling.
            const float core = std::min({
                ellipse({435, 0, 137}, 4.4F, 11), ellipse({425, 0, 157}, 5, 7),
                ellipse({438, 0, 168}, 5.2F, 4.5F), ellipse({420, 0, 182}, 4, 7),
                ellipse({392, 0, 153}, 7, 13), ellipse({382, 0, 171}, 5, 8),
                ellipse({414, 0, 169}, 2.4F, 4.2F), ellipse({413, 0, 187}, 2.F, 2.7F)}) +
                .034F * ripple + .036F * std::sin(x * 2.6F - z * 1.8F) + .047F * sweep;
            const float intrusion = std::max(0.F, std::max((1.95F - core) * .75F,
                                                         3.85F * (lateral - .74F)));
            const int base = bed + static_cast<int>(40.F * intrusion * intrusion);
            const int tooth = static_cast<int>(12.F * std::max(0.F, ripple - .57F));
            const int vault = cap - static_cast<int>(62.F * intrusion) - tooth;
            vaulted = field < 1.F && core > .73F && base + 8 < vault;
            if (vaulted) {
                fill(base, poolSurface, m.water);
                fill(std::max(poolSurface, base), vault, 0);
                fill(base - 3, base, m.wetStone);
                fill(base - 1, base, sweep > .51F ? m.limestone : m.wetStone);
                fill(vault, vault + 3, rock(vault));
                if (tooth > 5 && grain % 7U < 4U)
                    fill(vault, vault + 2, m.chalk);
            }
            if (!vaulted || intrusion > .03F) {
                for (int j = std::max(bed - 3, 0); j < std::min(cap + 5, height); ++j)
                    if (result[j] == m.shadow)
                        result[j] = rock(j);
            }
        }
    }

    // Side cuts first. A join always inherits the walking surface of the
    // main station. The high and low routes can occupy the same XZ cell.
    for (unsigned pass = 0; pass < cuts.size(); ++pass) {
        const unsigned region = pass ? pass - 1 : 7;
        const auto &c = cuts[region];
        const bool side = region == 7;
        if (c.radius == 0.F)
            continue;
        const bool wood = region == 4U;
        // The lower birches occupy a flooded blowout. A shelf runs along its
        // western edge, so the whole depth of the wood opens in one view.
        const float grove =
            wood && z > 266.F ? std::max(0.F, 1.F - square((x - 121.F) / 24.F)) : 0.F;
        const float w = std::max(3.5F, c.radius + (side ? .45F : 1.15F) * flake + 12.F * grove);
        if (c.d2 >= square(w + 3.F) || (region == 5U && x > 370.F && z < 261.F) ||
            (region == 6U && x >= 481.F))
            continue;
        // At adjoining region stations the nearest centreline owns the
        // floor. A laterally overlapping shoulder cannot bury that route.
        if (std::ranges::any_of(cuts, [&](const Channel &other) {
                return other.d2 < c.d2 && std::abs(other.altitude - c.altitude) < 15.F &&
                       other.d2 < square(other.radius);
            }))
            continue;
        const float d = std::sqrt(c.d2);
        const float edge = d / w;
        int y = static_cast<int>(std::round(c.altitude * 3.F));
        const bool flutes = region == 1U;
        const bool cathedral = region == 2U;
        const bool whale = region == 3U;
        const bool tarn = region == 5U || region == 6U;
        const float heightM = side     ? 5.F
                              : flutes ? 18.F
                              : whale  ? 21.F
                              : wood   ? 16.F + grove * 5.F
                                       : 12.F;
        const auto wall = flutes   ? m.calcite
                          : cathedral ? m.wetStone
                          : whale  ? m.ledge
                          : tarn   ? m.plum
                          : wood   ? m.flint
                                   : m.rock;
        const auto band = flutes   ? m.marl
                          : cathedral ? m.limestone
                          : whale  ? m.marl
                          : tarn   ? m.rock
                          : wood   ? m.lichen
                                   : m.ledge;
        const auto vein = flutes   ? m.cream
                          : cathedral ? m.chalk
                          : whale  ? m.cream
                          : tarn   ? m.quartz
                          : wood   ? m.moss
                                   : m.calcite;
        const bool balcony = vaulted && (cathedral || side);
        // The bedded edge continues into the wall. Only replace deep rock
        // here, so a seam can never fill a lower trail or exposed ledge.
        const auto strata = y + static_cast<int>(4.F * seam + 1.3F * sweep + 5.F);
        if (!balcony && d > w - 3.F) {
            for (int j = std::max(0, y - 4); j < std::min(height, y + cells(heightM)); ++j) {
                const int s = (j - strata + 64) % 16;
                if (result[j] == m.shadow)
                    result[j] = s == 0 && ripple > -.9F ? vein
                                : s < 5                 ? band
                                : s < 13                ? wall
                                                        : m.flint;
            }
        }
        if (d >= w)
            continue;
        const float arch = edge * edge;
        const int roof =
            y + std::max(d < 2.F ? 11 : 3, cells((1.F - .91F * arch * arch) * heightM +
                                                 1.4F * sweep + .57F * ripple + .91F * seam));
        const auto top = whale ? m.marl : wood ? m.loam : cathedral ? m.limestone : m.gravel;
        const bool shoulder = d > 3.F && !side && !cathedral;
        if (shoulder && edge > .56F) {
            const auto bank = (edge - .56F) * (12.F + 5.F * seam);
            y += std::max(0, static_cast<int>(bank + 1.25F * ripple + sweep));
        }
        if (whale && inside(z, 206, 216) && inside(x, 127, 141))
            y = std::max(y, 240 - static_cast<int>(std::clamp((133.F - x) * .75F, 0.F, 3.F)));
        if (balcony) {
            const bool westBank = cathedral && x < 386.F && inside(z, 132, 179);
            const float width = westBank ? 6.F :
                std::clamp(4.1F + .59F * sweep + .42F * seam, 3.F, 6.F);
            if (d > width && std::ranges::none_of(camps, [&](Vec3 p) {
                    return range2(x, z, p) < 67.F;
                }))
                continue;
            // Bedded aprons taper into the overhang instead of ending in a
            // vertical plank. Low shelves meet the bottom of the lake.
            const int base = westBank || y <= 305 ? 258 :
                y - cells(1.4F + .85F * std::max(0.F, width - d));
            fill(base, y - 2, m.wetStone);
            fill(y - 3, y, m.limestone);
            if (sweep > .3F)
                fill(y - 4, y - 3, m.chalk);
        } else
            fill(y - 6, y, wall);
        const float margin = d - 1.4F - .5F * ripple - .4F * sweep;
        const auto grass = wood || region == 0;
        const auto dirt = grass    ? (sweep > .24F ? m.lichen : m.moss)
                          : flutes ? m.marl
                          : whale  ? m.rock
                                   : wall;
        auto surface = edge > .81F ? wall : margin > .7F ? dirt : top;
        if (margin > -.4F && margin < .75F)
            surface = hash % 5 < 2 ? dirt : grain % 3 ? band : top;
        if (edge < .84F && grain % 19 == 0)
            surface = wood ? (hash % 2 ? m.umber : m.rust) : m.ledge;
        if (balcony && d > 1.65F && ripple > .55F)
            surface = seam > .51F ? m.lichen : m.chalk;
        fill(y - 1, y, surface);
        fill(y, roof, 0);
        if (!balcony) {
            fill(roof, roof + 4, flake > 1.F ? band : wall);
            // Each tooth tapers out from a wider root. Use a different
            // wavelength from the wall folds to break up the silhouette.
            const float pocket = std::sin(x * 1.71F + z * .39F) + std::cos(z * 1.61F - x * .32F);
            if (pocket > .78F && d > 1.8F) {
                const int tip =
                    std::max(y + 9, roof - static_cast<int>((pocket - .78F) * (pocket - .78F) *
                                                            (6.F + 2.F * seam)));
                if (tip < roof) {
                    fill(tip, roof, hash % 3 ? band : wall);
                    if (tip + 2 < roof)
                        fill(tip, tip + 2, vein);
                }
            }
            if (shoulder && edge > .64F) {
                // Undercut the mineral shelves, leaving a dark break beneath.
                const int shelf = std::max(y + 5, strata + 5);
                if (edge > .83F - .09F * ripple) {
                    fill(shelf, std::min(shelf + 3, roof), band);
                    fill(shelf + 3, std::min(shelf + 4, roof), vein);
                }
                if (hash % 4 == 0) {
                    fill(y, y + 1 + static_cast<int>(hash % 3), band);
                    if (grass && grain % 7 == 0)
                        fill(y, y + 3, m.lichen);
                }
            }
        }
        if (side) {
            const bool shortDive = inside(x, 88, 100) && z > 103 && z < 116;
            const bool pool = shortDive || (inside(x, 235, 248) && inside(z, 105, 122)) ||
                              (inside(x, 138, 145) && inside(z, 221, 230));
            if (pool) {
                const int depth = static_cast<int>(std::min(9.F, std::max(0.F, (w - d) * 3.F)));
                fill(y - depth, y, m.water);
                if (depth == 9 && ((shortDive && inside(x, 92, 96)) || inside(x, 140, 143) ||
                                   (inside(x, 242, 248) && inside(z, 110, 113))))
                    fill(y, roof, m.rock);
            }
        }
        if (flutes && d > 3.2F && edge < .92F && hash % 17U == 0U) {
            const int length = static_cast<int>(hash % 7U) + 2 + static_cast<int>(grain % 3);
            fill(y, y + length, m.calcite);
            fill(y + length - 1, y + length, m.cream);
        }
        if (wood && grove > .2F && d > 1.5F + .25F * ripple && edge < .82F) {
            const float pocket = std::sin(x * .87F + z * .4F) + std::cos(z * 1.1F - x * .23F);
            const int bottom = y - std::min(8, std::max(1, static_cast<int>((d - 1.4F) * 1.5F)));
            fill(bottom - 2, bottom, m.teal);
            fill(bottom, y, m.water);
            if (d > 4.F && pocket > 1.64F) {
                fill(bottom, y, m.lichen);
                fill(y, y + 1, grain % 5 ? m.moss : m.rust);
            }
        }
    }

    // Three cathedral pipes, each striped differently and split at its lip.
    for (auto p : std::array{Vec3{236, 147, 91}, Vec3{251, 147, 84}, Vec3{265, 147, 68}}) {
        const auto dx = x - p.x, dz = z - p.z;
        const float r = std::hypot(dx, dz);
        if (r > 7.F)
            continue;
        const int flute = static_cast<int>(std::floor(std::atan2(dz, dx) * 7.F));
        const float radius = 4.9F + .34F * std::sin(flute * 1.8F);
        const int lip = 505 + static_cast<int>(8.F * ripple);
        fill(442, lip + 8, 0);
        if (std::abs(dx) < 1.48F && p.x == 251)
            continue;
        if (r < radius && r > 3.25F)
            fill(442, lip, flute % 3 ? m.calcite : m.cream);
        else if (r > radius && flute % 3 == 0)
            fill(442, 448 + static_cast<int>(4.F * sweep), m.calcite);
    }

    // The mill pond, elevated house and shallow lunge circuit.
    const float pond = ellipse({431, 0, 88}, 23, 15);
    if (pond > .65F && pond < 1.16F) {
        for (int j = 414; j < 459; ++j)
            if (result[j] == m.shadow)
                result[j] = (j + static_cast<int>(3.F * seam)) % 10 < 3 ? m.teal : m.rock;
    }
    if (pond < 1.F + .045F * sweep) {
        fill(406, 420, m.water);
        fill(420, 459 - static_cast<int>(pond * 16.F + 5.F * flake), 0);
        if (pond > .77F && z < 97.F) {
            const int bank = 417 + static_cast<int>((pond - .77F) * 30 + ripple * 2);
            fill(406, bank, m.rock);
            fill(bank, bank + 1, hash % 6 ? m.lichen : m.jade);
        }
        if ((inside(x, 415, 422) && z >= 90) ||
            (inside(x, 417, 439) && std::abs(z - (92 - (x - 418) * .88F)) < 2.1F)) {
            fill(418, 419, m.wood);
            fill(419, 420, (ix % 5) ? m.plank : m.wood);
        }
    }
    const auto drum = range2(x, z, oldKnock);
    if (drum > 160.F && drum < 410.F) {
        for (int j = 418; j < 473; ++j)
            if (result[j] == m.shadow) {
                const int layer = (j + static_cast<int>(4.F * seam + ripple)) % 13;
                result[j] = layer < 2 ? m.calcite : layer < 5 ? m.teal : m.rock;
            }
    }
    if (drum < square(16.F + .86F * ripple + sweep)) {
        fill(416, 420, m.rock);
        const int crown = 470 - static_cast<int>(drum * .095F + 4.F * flake);
        fill(420, crown, 0);
        fill(crown, crown + 3, flake > .5F ? m.teal : m.rock);
        fill(419, 420, flake > .25F ? m.gravel : m.marl);
        if (drum > 155.F && z < 80 && std::abs(x - 448.F) < 12.F && z > 66.F) {
            const int stepUp = 421 + static_cast<int>((drum - 155.F) * .055F + 1.2F * ripple);
            fill(420, stepUp, m.rock);
            fill(stepUp, stepUp + 1, hash % 4 ? m.lichen : m.moss);
        }
        if (drum < square(7.1F + .53F * ripple))
            fill(420, 421, m.water);
    }

    // The Tarn shares one support plane around both fins, even at the ford.
    const float bowl = ellipse(hart, 25, 20);
    if (bowl > .6F && bowl < 1.28F) {
        for (int j = 101; j < 174; ++j)
            if (result[j] == m.shadow) {
                const int stripe = (j + static_cast<int>(flake * 3.F)) % 14;
                result[j] = stripe < 2 ? m.plum : stripe < 7 ? m.rock : m.flint;
            }
    }
    if ((bowl < 1.F + .05F * ripple || (std::abs(x - 400) < 22.8F && std::abs(z - 245) < 12.F))) {
        fill(99, 108, m.rock);
        fill(107, 108, flake > 1.F ? m.ledge : flake > -.5F ? m.rock : m.flint);
        const int dome = 172 - static_cast<int>(bowl * 36.F + 5 * flake);
        fill(108, dome, 0);
        fill(dome, dome + 3, sweep < -.5F ? m.rock : m.plum);
        if (bowl > .62F && std::abs(z - 245.F) > 12.F) {
            const int ledge = 108 + static_cast<int>((bowl - .6F) * 14.F + 1.5F * ripple);
            fill(108, ledge, m.flint);
            fill(ledge, ledge + 1, m.plum);
            if (hash % 3 == 0) {
                const int spire = ledge + 4 + static_cast<int>(hash % 13 + grain % 3);
                fill(ledge, spire, m.quartz);
                fill(spire - 1, spire, m.foam);
            }
        }
        const float edge = std::abs(z - 245.F);
        if (inside(x, 396, 404) && edge > 9.5F)
            fill(99, 108, m.water);
        if (inside(x, 397, 403) && edge <= 9.5F)
            fill(108, 109, m.water);
        for (Vec3 p : fins) {
            const float r = ellipse(p, 1.5F, 2.5F);
            if (r < 1.F) {
                const int h = 134 - static_cast<int>(r * 11.F + 3.F * sweep);
                fill(108, h, sweep < 0.F ? m.flint : m.plum);
                fill(114 + static_cast<int>(3 * seam), 116 + static_cast<int>(3 * seam), m.quartz);
                fill(h - 2, h, m.quartz);
            }
        }
    }
    if (x >= 466.F && x < 481.F && ellipse(portal, 13, 11) < 1.F + .04F * sweep) {
        // A scalloped bank bends around the entire reflection. At the
        // aperture a single submerged step lets the player wade up to it.
        const float dz = z - portal.z;
        const float shore = 469.6F + .25F * dz * dz + .45F * ripple;
        const int roof = 121 - static_cast<int>(std::abs(dz) * 2 + 4 * flake);
        fill(61, 72, m.wetStone);
        fill(71, 72, flake > .6F ? m.chalk : grain % 4 ? m.marl : m.calcite);
        fill(72, roof, 0);
        if (dz < 2.65F + .36F * sweep && x > shore) {
            const int depth = x >= 476.33F && x < 478 ? 1 :
                              std::clamp(cells(x - shore), 1, 6);
            fill(72 - depth, 72, m.water);
        }
        const auto margin = std::abs(dz) - (3.5F + .55F * sweep);
        if (margin > 0 && (x > 478 || dz < 0 || dz > 6)) {
            const int foot = 69 + static_cast<int>(margin * 3.F + 2.F * sweep);
            fill(63, foot, m.shadow);
            fill(foot, foot + 1, m.wetStone);
            fill(roof - static_cast<int>(std::abs(6.F * ripple)), roof, m.shadow);
        }
        if (x >= 479.7F) {
            fill(66, 128, m.shadow);
            const int rim = static_cast<int>(79 + 1.56F * std::abs(dz));
            fill(rim, rim + 1, m.plum);
        }
    }

    for (auto p : camps)
        if (range2(x, z, p) < square(7.8F)) {
            const int y = cells(p.y);
            fill(y - 2, y,
                 p.y == 135 || p.y == 124 ? (sweep > .24F ? m.limestone : m.rock)
                 : flake > .9F            ? m.ledge
                 : flake < -.15F          ? m.rock
                                          : m.gravel);
            fill(y, y + 16, 0);
        }
    for (std::size_t i = 0; i < camps.size(); ++i)
        for (int sign : {-1, 1}) {
            const auto p = cover(i, sign);
            if (range2(x, z, p) < 1.F) {
                const int y = cells(p.y);
                fill(y, y + 7, m.shadow);
                fill(y + 7, y + 8 + static_cast<int>(hash % 3), m.ledge);
            }
        }
    // A clear sweep through the inclined haulage line. The last metre of
    // each dock stays solid and flush with the adjacent trail.
    const auto ride = skipBottom - skipTop;
    const float t = std::clamp(((x - skipTop.x) * ride.x + (z - skipTop.z) * ride.z) /
                                   (square(ride.x) + square(ride.z)),
                               0.F, 1.F);
    const auto seat = skipTop + ride * t;
    if (range2(x, z, seat) < 4.F) {
        const int rail = cells(seat.y);
        fill(rail + 1, rail + 12, 0);
        if (t < .018F || t > .91F) {
            const int y = t < .5F ? 420 : 372;
            fill(y - 2, y, m.plank);
            fill(y, y + 11, 0);
        }
    }
    for (const auto &b : tile.structures)
        if (ix >= b.x0 && ix < b.x1 && iz >= b.z0 && iz < b.z1)
            fill(b.y0, b.y1, b.id);

    // Keep the four off-trail pockets out of the walking ray. The lip of
    // each niche belongs to the same tier as its path rather than the roof.
    for (const auto p : cacheSites) {
        if (range2(x, z, p) > 5.F)
            continue;
        const int y = cells(p.y);
        fill(y - 3, y, flake > 0 ? m.rock : m.ledge);
        fill(y, y + 10, 0);
    }

    // The bank behind the fall can be reached on foot by turning left at
    // the pool, or directly by swimming through the bright return current.
    if (inside(x, 393, 419) && inside(z, 170, 195)) {
        const float pool = ellipse({406, 94, 179}, 10, 6) - .081F * sweep;
        const bool dry = (std::abs(x - 398) < 1.57F && inside(z, 174, 194)) ||
                         (inside(x, 397, 408) && std::abs(z - 175) < 1.55F) ||
                         (inside(x, 397, 407) && std::abs(z - 192) < 1.55F);
        if (pool < 1.F || dry) {
            // A submerged step runs along the back of the curtain. Swimmers
            // can stand up against the bank without finding a precise corner.
            const int depth = dry ? 0 : std::clamp(static_cast<int>((.99F - pool) * 13.F),
                                                   1, z < 177.5F ? 2 : 11);
            fill(262, poolSurface - depth, m.wetStone);
            fill(poolSurface - depth - 1, poolSurface - depth, sweep > .1F ? m.limestone : m.rock);
            fill(poolSurface - depth, poolSurface, m.water);
            fill(poolSurface, poolSurface + 12, 0);
        }
        // The way on foot passes a thin limestone screen. Its visible
        // undercut joins both banks and frames the spray from behind.
        if (inside(x, 399.8F, 401.6F) && inside(z, 177.2F, 182.2F)) {
            const int bench = 291 + static_cast<int>(4.F * ripple);
            fill(270, bench, m.wetStone);
            fill(bench, bench + 1, m.chalk);
        }
    }
    // The limestone lip and two smaller terraced falls feed the same basin.
    // A rock plug extends to the roof, so the live source has a real ledge.
    if (inside(x, 399, 414) && inside(z, 167, 184)) {
        const float dx = std::abs(x - 406.F);
        if (z < 178.F && dx < 5.F + .67F * sweep) {
            const int bottom = 308 + static_cast<int>(2.7F * dx + 5.F * sweep);
            fill(bottom, 420, m.wetStone);
            for (int j = 0; j < 6; ++j) {
                const int line = 329 + 15 * j + static_cast<int>(2 * flake);
                fill(std::max(line, bottom), line + 2, m.limestone);
            }
            fill(418, 420, m.chalk);
            fill(420, 434, 0);
            if (dx < 2.1F + .26F * ripple)
                fill(420, 421, m.water);
        }
        // Vertical side streams break at two offset ledges. Their cells
        // never overlap the moving source's shaft or its immutable bed.
        if ((ix < lipWest || ix >= lipEast) && dx < 4.55F + .38F * ripple && z >= 178.F) {
            const bool left = ix < lipWest;
            const int lip = (left ? 395 : 383) - static_cast<int>(4.F * dx);
            const int ledge = (left ? 319 : 349) - static_cast<int>(1.4F * dx);
            if (iz == 534)
                fill(ledge, lip + 1, m.limestone);
            if (iz >= 535 && iz < 537) {
                fill(ledge - 5, ledge, m.wetStone);
                fill(ledge, ledge + 1, m.chalk);
            }
            if (dx < (left ? 3.66F : 2.89F)) {
                if (iz == 535)
                    fill(ledge + 1, lip + 1, m.water);
                if (iz == 536)
                    fill(ledge + 1, ledge + 2, m.water);
                if (iz == 537)
                    fill(poolSurface, ledge + 2, m.water);
            }
        }
    }
    if (ix >= lipWest && ix < lipEast && iz >= 534 && iz <= 537) {
        if (iz < 537) {
            fill(417, 420, m.limestone);
            fill(420, 426, 0);
        } else {
            fill(poolSurface, 422, 0);
            fill(poolSurface - 9, poolSurface, m.water);
        }
    }

    // A transverse gorge is the only way under the limestone arch. The
    // short stair on the western wall returns a fall to the near bank.
    if (iz >= spanStart.z && iz < spanStart.z + spanLength && std::abs(x - 406.F) < 17.F) {
        const int along = iz - static_cast<int>(spanStart.z);
        const float d = std::abs(x - 406.F);
        if (d > 7.F + .34F * sweep) {
            fill(252, 350, m.wetStone);
            fill(285, 288, m.limestone);
        } else {
            fill(249, 258, m.shadow);
            fill(258, 269, m.water);
            fill(269, 311 + static_cast<int>(3 * flake), 0);
            if (inside(x, 401.F, 403.F) && along <= 26) {
                const int stair = poolSurface - 1 - along / 2;
                fill(254, stair, m.wetStone);
                fill(stair - 1, stair, m.limestone);
            }
        }
    }
    if (iz >= spanStart.z - 4 && iz < spanStart.z &&
        inside(x, 400.67F, 407.33F)) {
        fill(257, poolSurface, m.limestone);
        fill(poolSurface, 298, 0);
    }
    if (iz >= spanStart.z + spanLength && iz < spanStart.z + spanLength + 4 &&
        inside(x, 400, 412))
        fill(257, poolSurface, m.limestone);

    // Frame the four removable panels. Opening 1 adds a bridge instead.
    for (std::size_t i = 0; i < barriers.size(); ++i) {
        if (i == 1)
            continue;
        const auto b = barriers[i];
        const int dx = ix - 3 * b.x, dz = iz - 3 * b.z, y = 3 * b.y;
        if (std::abs(dx) > 1 || std::abs(dz) > 27)
            continue;
        const bool opening = dz >= -5 && dz < 5;
        if (i == 3 && std::abs(dz) > 21)
            continue;
        if (!opening || dx == 0)
            fill(y, y + 22, i == 3 ? m.bark : i == 4 ? m.quartz : m.wood);
        if (opening) {
            fill(y - 1, y, m.ledge);
            if (dx != 0)
                fill(y, y + 11, 0);
            fill(y + 11, y + 25, m.shadow);
            if (dx == 0)
                fill(y, y + 11, i == 2 ? m.cream : i == 3 ? m.bark : i == 4 ? m.quartz : m.plank);
        }
    }
    return result;
}

void KnockwaterScene::structures() {
    // Remains of a fallen silver birch over the drowned fork.
    beam({79, 169, 84}, {91, 166, 96}, .66F, m.white);
    beam({84, 168, 89}, {78, 172, 91}, .31F, m.bark);
    beam({86, 167, 91}, {95, 172, 88}, .29F, m.bark);
    for (float n : {0.F, 3.F, 7.F, 10.F})
        box({79 + n, 169 - n * .25F, 84 + n}, {80 + n, 169.6F - n * .25F, 84.8F + n}, m.bark);
    // Broken curtain of roots just past the threshold.
    for (float s : {-1.F, 1.F}) {
        beam({47, 168, 108 + 5 * s}, {53, 173, 108 + s}, .57F, m.bark);
        beam({53, 173, 108 + s}, {60, 171, 108 + 4 * s}, .37F, m.wood);
        for (int k = 0; k < 7; ++k) {
            const Vec3 start{49.F + k, 172.F + static_cast<float>(k % 3),
                             108.F + s * (4.F - .35F * k)};
            beam(start + Vec3{0, 4, 0}, start - Vec3{0, static_cast<float>(k % 4), 0}, .24F,
                 m.lichen);
            box(start - Vec3{.52F, .44F, .53F}, start + Vec3{.51F, .82F, .53F}, m.moss);
        }
    }

    // Fishery: timber frame on piles, scalloped roof, lantern windows, two
    // real doorways and an oak feed wheel. The glass is set into the walls.
    box({414, 139, 92}, {423, 140, 103}, m.plank);
    box({414, 140, 92}, {423, 144, 103}, 0);
    for (float x : {414.F, 422.33F}) {
        box({x, 140, 92}, {x + .66F, 144, 103}, m.plank);
        for (float z : {92.F, 97.F, 102.F})
            box({x, 135, z}, {x + .66F, 144.3F, z + .66F}, m.wood);
        for (float z : {93.66F, 99.F})
            box({x, 141, z}, {x + .66F, 142.7F, z + 1.66F}, m.amber);
    }
    for (float z : {92.F, 102.7F}) {
        box({414, 140, z}, {423, 144, z + .67F}, m.wood);
        box({417, 140, z}, {420, 143, z + .67F}, 0);
        for (float x : {415.F, 420.66F})
            box({x, 141, z}, {x + 1.33F, 142.66F, z + .67F}, m.amber);
    }
    for (int i = 0; i < 11; ++i) {
        const float x = 413.F + i;
        const float h = 143.66F + .67F * static_cast<float>(5 - std::abs(i - 5));
        box({x, 143.66F, 91}, {x + 1, h + .67F, 104}, m.wood);
        box({x, h + .67F, 91}, {x + 1, h + 1.F, 104}, m.red);
    }
    box({415, 144, 94}, {416, 149, 95}, m.ledge);
    for (int k = 0; k < 12; ++k) {
        const float angle = .5235988F * k;
        const Vec3 hub{424.7F, 140.4F, 97};
        const auto point = hub + Vec3{0, 2.1F * std::sin(angle), 2.1F * std::cos(angle)};
        beam(hub, point, .19F, m.wood);
        box(point - Vec3{.82F, .27F, .38F}, point + Vec3{.82F, .27F, .38F}, m.plank);
    }
    for (float z : {92.F, 97.F, 102.F}) {
        beam({423, 140, z}, {422.8F, 144.2F, z}, .25F, m.wood);
        beam({423, 142.6F, z}, {424, 143.6F, z}, .2F, m.plank);
    }
    for (float x : {415.F, 421.F}) {
        box({x, 139.7F, 103.3F}, {x + .4F, 144, 103.8F}, m.wood);
        box({x - .2F, 142.5F, 103.7F}, {x + .5F, 143.2F, 104.2F}, m.amber);
    }

    // Split flowstone around the perched spring. Behind this organ-like
    // face the stream emerges from a fissure and spreads across the lip.
    for (int k = -6; k <= 6; ++k) {
        const float x = 406.F + k * .84F;
        const float y = 141.2F + .36F * std::abs(k) +
                        .86F * static_cast<float>(noise(k, 8) % 4);
        const float z = 173.F + .57F * std::abs(k);
        beam({x - .45F, 160, z - 3.5F}, {x, y, z}, .74F, m.wetStone);
        box({x - .65F, y - 1, z - .6F}, {x + .65F, y, z + .6F}, m.limestone);
        box({x - .43F, y - 1.32F, z - .31F}, {x + .42F, y - 1, z + .43F}, m.chalk);
    }
    for (float s : {-1.F, 1.F}) {
        const auto lip = Vec3{406 + s * 5.1F, 138, 176};
        beam(lip, lip + Vec3{s * 2.1F, 19, -6}, 1.16F, m.wetStone);
        for (int i = 0; i < 6; ++i) {
            const Vec3 end = lip + Vec3{.48F * i * s, -2.5F - static_cast<float>(noise(i, 11) % 8), 1.8F};
            beam(lip + Vec3{0, 10, 0}, end, .27F, m.bark);
            beam(end, end + Vec3{-.71F * s, -1.42F, .22F}, .2F, m.lichen);
        }
    }
    // Only the cage docks retain a small frame. Splayed braces wedged
    // into the sills leave the shaft and the walk unobstructed.
    for (Vec3 p : {skipTop, skipBottom}) {
        for (float dx : {-3.F, 3.F}) {
            const Vec3 post = p + Vec3{dx, 0, 0};
            box(post - Vec3{.36F, 2, .36F}, post + Vec3{.36F, 5, .36F}, m.wood);
            beam(post + Vec3{0, 3, 0}, post + Vec3{-.41F * dx, 4.75F, 0}, .24F, m.plank);
        }
        box(p + Vec3{-3.5F, 4.67F, -.5F}, p + Vec3{3.5F, 5.33F, .5F}, m.plank);
    }
    beam(skipTop + Vec3{0, 4.3F, 0}, skipBottom + Vec3{0, 4.3F, 0}, .22F, m.teal);
    // Three broad piers bear the east loop. Only the shoulders branch out
    // into ribs, keeping the streamable walls below them uninterrupted.
    for (auto i : {19, 21, 22}) {
        const Vec3 p = route[i];
        const Vec3 heel = p + Vec3{-1.F, -2.F, .6F};
        box({heel.x - 2.F, 88, heel.z - 2.F}, heel + Vec3{2, 0, 2}, m.wetStone);
        for (int k = 0; k < 5; ++k) {
            const auto dir = Vec3{std::cos(1.257F * k), 0, std::sin(1.257F * k)};
            beam(heel + dir * .72F - Vec3{0, 6, 0}, p + dir * 3.74F - Vec3{0, 1, 0}, .54F,
                 m.limestone);
        }
    }

    // Whalefall. Build the coastal terraces under a sweeping spine, with
    // uneven tapered ribs reaching down on either side of the walking shelf.
    for (int i = 0; i < 18; ++i) {
        const float x = 313.F - i * 4.2F;
        const float y = 97.F + 2.5F * std::sin(i * .175F);
        const float z = 210.F + std::sin(i * .28F) * 1.5F;
        const Vec3 spine{x, y, z};
        box(spine - Vec3{2.06F, .75F, .9F}, spine + Vec3{2.1F, .82F, .9F}, m.cream);
        beam(spine, spine + Vec3{1.75F, 2.6F, 0}, .33F, m.calcite);
        if (i > 14)
            continue;
        for (float side : {-1.F, 1.F}) {
            if ((i == 0 || i == 1 || i == 2) && side > 0.F)
                continue;
            if (i >= 10 && side < 0.F)
                continue;
            const auto p = spine + Vec3{-.9F, -1.F, side * 5.F};
            const auto q = spine + Vec3{-2.1F, -4.F, side * 7.6F};
            beam(spine, p, .55F, m.cream);
            beam(p, q, .48F, m.cream);
            if ((i + 1) % 4 || side < 0)
                beam(q, {x - 1.F, 88, z + side * 6.F}, .35F, m.calcite);
        }
    }
    for (float side : {-1.F, 1.F}) {
        beam({159, 82, 212 + side * 5.F}, {146, 88, 212 + side * 4.5F}, .78F, m.cream);
        beam({146, 88, 212 + side * 4.5F}, {127, 80, 212 + side * 3.F}, .64F, m.cream);
        beam({146, 88, 212 + side * 4.5F}, {146, 89, 212}, .84F, m.cream);
        for (float x = 141; x < 154; x += 1.2F)
            box({x, 80, 212 + side * 4.F}, {x + .6F, 82, 212.67F + side * 4.F}, m.cream);
    }

    // Small, torn fans of leaves at the branch tips. Alternating stepped
    // layers let the white stems show through the canopy from below.
    const auto leaves = [&](Vec3 center, int seed) {
        for (int dz = -3; dz <= 3; ++dz)
            for (int dx = -3; dx <= 3; ++dx) {
                const auto speck = noise(seed + dx, dz);
                const int distance = dx * dx + dz * dz;
                if (distance > 8 + static_cast<int>(speck % 5) || speck % 13 == 0)
                    continue;
                const Vec3 p = center + Vec3{dx / 3.F, (dx + dz) / 8.F, dz / 3.F};
                const float thick = distance < 5 ? .72F : .36F;
                box(p - Vec3{0, thick, 0}, p + Vec3{.34F, .34F, .34F},
                    speck % 4   ? (seed % 3 ? m.gold : m.umber)
                    : speck % 3 ? m.lemon
                                : m.rust);
            }
    };
    const auto birch = [&](Vec3 p, int seed, float lean) {
        const Vec3 fork = p + Vec3{lean, 3, .72F};
        const Vec3 elbow = fork + Vec3{-1.15F, 5, -1.36F};
        beam(elbow, elbow + Vec3{2, 15, 1.5F}, .61F, m.white);
        beam(fork, elbow, .4F, m.white);
        beam(p, fork, .29F, m.white);
        for (int j = 1; j < 10; ++j) {
            auto t = j < 5 ? fork + (elbow - fork) * (.2F * j)
                           : elbow + Vec3{.23F, 1.55F, .15F} * static_cast<float>(j - 5);
            t.x += j % 2 ? -.28F : .28F;
            box(t - Vec3{.36F, .14F, .59F}, t + Vec3{.39F, .2F, .58F}, m.bark);
        }
        for (int k = 0; k < 6; ++k) {
            const float angle = 1.047F * k + seed * .5F;
            const Vec3 dir{std::sin(angle), 0, std::cos(angle)};
            const Vec3 knot = p + dir * 1.45F + Vec3{0, 1.75F + k * .6F, 0};
            const Vec3 tip = knot + dir * (1.05F + .3F * (k % 3)) - Vec3{0, 1.08F, 0};
            beam(fork + Vec3{0, .45F * k, 0}, knot, .26F, m.white);
            beam(knot, tip, .19F, m.bark);
            leaves(tip, seed + k);
            if (k % 2)
                leaves(tip + dir * .63F - Vec3{0, .36F, 0}, seed + k + 9);
        }
    };
    for (std::size_t i = 39; i <= 46; ++i) {
        const auto a = route[i], b = route[i + 1];
        const auto n = normalized(Vec3{b.z - a.z, 0, a.x - b.x});
        if (i == 41)
            continue;
        for (int j = 0; j < 4; ++j) {
            const auto h = noise(static_cast<int>(i), j);
            const auto v = a + (b - a) * ((j + .5F) / 4.F);
            const auto p = v + n * ((j % 2 ? -1.F : 1.F) * (4.8F + (h % 10) * .17F));
            birch(p + Vec3{0, 5.F + (h % 4), 0}, static_cast<int>(h % 71), j % 2 ? -1.F : 1.F);
        }
    }
    int seed = 2;
    for (Vec3 p : {Vec3{112, 71, 288}, Vec3{116, 72, 302}, Vec3{118, 74, 285}, Vec3{120, 80, 294},
                   Vec3{122, 78, 310}, Vec3{124, 69, 287}, Vec3{128, 74, 301}, Vec3{134, 72, 289},
                   Vec3{140, 76, 301}}) {
        birch(p, seed, seed % 2 ? -1.4F : 1.3F);
        ++seed;
    }

    // The future shore shows through a split in the far bank. Fold the
    // fault outwards at the base and carry it into the overhanging roof.
    for (int i = -9; i <= 9; ++i) {
        const int k = std::abs(i);
        const float z = portal.z + .72F * i;
        const float depth = static_cast<float>(noise(i, 5) % 5) * .33F;
        const float foot = 23.F + std::max(0.F, .97F * k - 1.F);
        const float roof = 32.65F + static_cast<float>(noise(i, 7) % 4) * .33F - .15F * k;
        box({478.F - depth, roof, z - .36F}, {480.F, 41.F, z + .36F}, m.shadow);
        if (k < 2)
            continue;
        const float heel = 478.8F - depth * .44F;
        box({heel, 22, z - .36F}, {480.F, foot, z + .36F}, m.wetStone);
        if (k >= 5) {
            box({heel, foot, z - .36F}, {480.F, roof + .4F, z + .36F}, m.shadow);
            box({heel - .34F, foot, z - .36F}, {heel, foot + .37F, z + .36F}, m.plum);
        }
    }
    // A thin blue side spring folds beneath the lip of the rift.
    box({473.33F, 22, 239.67F}, {476.33F, 38, 240.34F}, m.wetStone);
    box({473.66F, 21, 240.34F}, {476.F, 24, 241.67F}, m.water);
    box({474.F, 24, 240.34F}, {475.67F, 37, 240.67F}, m.water);
    box({474.F, 36.67F, 239.67F}, {476.F, 41, 240.67F}, m.wetStone);
}

void KnockwaterScene::wildlife() {
    constexpr Color wing{.23F, .18F, .21F, 1}, pearl{.86F, .87F, .78F, 1},
        rust{.84F, .36F, .16F, 1};
    static constexpr std::array bat{SceneBox{{0, .08F, 0}, {.15F, .15F, .20F}, wing},
                                    SceneBox{{-.18F, .10F, 0}, {.27F, .04F, .18F}, wing, 1},
                                    SceneBox{{.18F, .10F, 0}, {.27F, .04F, .18F}, wing, -1}};
    static constexpr std::array fish{
        SceneBox{{0, .08F, 0}, {.11F, .14F, .35F}, {.42F, .68F, .72F, 1}},
        SceneBox{{0, .13F, 0}, {.07F, .08F, .25F}, pearl},
        SceneBox{{0, .1F, -.21F}, {.055F, .17F, .11F}, pearl, 1}};
    static constexpr std::array bird{SceneBox{{0, .14F, 0}, {.17F, .17F, .35F}, pearl},
                                     SceneBox{{0, .28F, .13F}, {.14F, .16F, .16F}, pearl},
                                     SceneBox{{0, .26F, .23F}, {.08F, .06F, .1F}, rust},
                                     SceneBox{{.18F, .12F, 0}, {.21F, .08F, .25F}, pearl, 1},
                                     SceneBox{{-.18F, .12F, 0}, {.21F, .08F, .25F}, pearl, -1}};
    static constexpr std::array salamander{
        SceneBox{{0, .04F, 0}, {.10F, .08F, .28F}, rust},
        SceneBox{{.02F, .04F, -.18F}, {.06F, .05F, .15F}, rust, 1},
        SceneBox{{0, .06F, .14F}, {.14F, .09F, .11F}, rust}};
    static constexpr std::array bracket{SceneBox{{0, .11F, 0}, {.10F, .22F, .09F}, wing},
                                        SceneBox{{0, .24F, 0}, {.31F, .09F, .29F}, rust},
                                        SceneBox{{0, .29F, 0}, {.19F, .04F, .17F}, pearl}};
    static constexpr std::array caps{
        SceneBox{{0, .22F, 0}, {.08F, .47F, .075F}, pearl},
        SceneBox{{-.23F, .17F, -.11F}, {.061F, .34F, .07F}, pearl},
        SceneBox{{.23F, .17F, .11F}, {.065F, .34F, .063F}, pearl},
        SceneBox{{.08F, .035F, 0}, {.64F, .083F, .26F}, {.15F, .34F, .26F, 1}}};
    static constexpr std::array moth{
        SceneBox{{0, 0, 0}, {.014F, .026F, .082F}, wing},
        SceneBox{{-.047F, .005F, 0}, {.087F, .017F, .063F}, pearl, 1},
        SceneBox{{.047F, .005F, 0}, {.087F, .017F, .063F}, pearl, -1}};
    static constexpr std::array scavenger{
        SceneBox{{0, .07F, 0}, {.24F, .12F, .26F}, {.47F, .37F, .28F, 1}},
        SceneBox{{0, .14F, 0}, {.15F, .075F, .2F}, pearl},
        SceneBox{{-.13F, .04F, .06F}, {.14F, .039F, .07F}, wing, -1},
        SceneBox{{.13F, .04F, .06F}, {.14F, .039F, .07F}, wing, 1},
        SceneBox{{-.11F, .071F, .16F}, {.087F, .076F, .09F}, rust, 1}};
    for (const auto &light : caveLights)
        if (light.kind == Beacon::caps) {
            auto p = cell(light.origin);
            p.y = std::lround((light.origin.y - .48F) * 3.F);
            life_.push_back({.name = "Silt cap", .home = p, .radius = .41F, .height = .56F,
                             .model = caps, .plant = true});
        }
    const auto fauna = [&](std::string_view name, Vec3 from, Vec3 to,
                           std::span<const SceneBox> model, float hop) {
        const auto p = cell(from);
        auto q = cell(to);
        if (columnOf(p) != columnOf(q))
            q = cell(from + (to - from) * .25F);
        if (columnOf(p) != columnOf(q))
            return;
        life_.push_back({.name = name,
                         .home = p,
                         .destination = q,
                         .radius = .35F,
                         .height = .42F,
                         .model = model,
                         .travelTicks = 268U,
                         .pauseTicks = 131U,
                         .hopHeight = hop,
                         .strideTicks = 31U});
    };
    for (auto p : camps) {
        for (int i = -1; i <= 1; i += 2) {
            ecology::add_patch(
                life_, {ecology::Plant::veilFern, cell(p + Vec3{5.F * i, 0, 0}), 3},
                [this](CellCoord c) { return material(c); }, m.registry);
            const auto q = cell(p + Vec3{0, 0, 3.F * i});
            for (auto y = q.y + 12; y < q.y + 65; ++y) {
                if (material({q.x, y, q.z})) {
                    ecology::add_patch(
                        life_, {ecology::Plant::dripvine, {q.x, y - 1, q.z}, 2},
                        [this](CellCoord c) { return material(c); }, m.registry);
                    break;
                }
            }
        }
        fauna("Little brown bat", p + Vec3{0, 4, 0}, p + Vec3{3, 4, -3}, bat, .74F);
    }
    for (std::size_t i = 1; i < route.size() - 1; ++i) {
        if (i == 28)
            continue;
        const auto a = route[i - 1], b = route[i];
        const auto n = normalized(Vec3{b.z - a.z, 0, a.x - b.x});
        for (int k = 1; k < 4; ++k) {
            const auto pos = a + (b - a) * (.25F * k) + n * (k % 2 ? 2.8F : -2.6F);
            const auto species =
                i <= 6 || (i >= 39 && i <= 47)
                    ? (k == 2 ? ecology::Plant::rootbrush : ecology::Plant::veilFern)
                    : ecology::Plant::slateRosette;
            ecology::add_patch(
                life_, {species, cell(pos), k == 2 ? 3 : 2}, [this](CellCoord c) { return material(c); },
                m.registry);
        }
    }
    fauna("Silverfin", {91, 158.5F, 108.5F}, {95, 158.F, 107.F}, fish, .06F);
    fauna("Silverfin", {244, 142.6F, 114.F}, {245, 142.4F, 112.F}, fish, .05F);
    fauna("Silverfin", {404, 93.3F, 180.F}, {401, 93.2F, 179.F}, fish, .09F);
    fauna("Silverfin", {409, 93.6F, 180.F}, {411, 93.3F, 179.F}, fish, .17F);
    fauna("Silverfin", {472, 23.4F, 244.F}, {475, 23.4F, 245.F}, fish, .11F);
    fauna("Silverfin", {475, 23.3F, 246.F}, {472, 23.4F, 245.F}, fish, .12F);
    fauna("Lantern moth", {245, 148.7F, 78}, {246, 149, 79}, moth, .43F);
    fauna("Lantern moth", {228, 146.6F, 132}, {227, 146, 133}, moth, .68F);
    fauna("Bone limpet", {269, 89, 212}, {271, 89, 211}, scavenger, .015F);
    fauna("Bone limpet", {267, 89, 210}, {268, 89, 210}, scavenger, .025F);
    fauna("Spring salamander", {398, 94, 181}, {398, 94, 183}, salamander, .02F);
    for (int i = 0; i < 7; ++i) {
        fauna("Silverfin", {427.F, 139.3F, 90.F + i * 1.3F}, {433.F, 139.3F, 90.F + i * 1.3F}, fish,
              .22F);
        const float perch = i % 2 == 0 ? 207.F + .42F * i : 214.F - .32F * i;
        fauna("Salt tern", {296.F - 2.F * i, 89.F, perch}, {295.F - 2.F * i, 89.F, perch - 1.6F},
              bird, 3.5F);
        life_.push_back({.name = "Rust shelf fungus",
                         .home = cell({444.F + .45F * i, 140.F, 106.F}),
                         .radius = .22F,
                         .height = .33F,
                         .model = bracket,
                         .plant = true});
    }
    fauna("Spring salamander", {416, 140, 101}, {418, 140, 101}, salamander, 0);
}

DistantSurface KnockwaterScene::floor(const Ray &c, int high, int low) const {
    for (int y = high; y >= low; --y) {
        if (!c[y] && !c[y + 4] && c[y - 1])
            return {y, m.registry[c[y - 1]].color};
    }
    return {};
}
std::shared_ptr<const KnockwaterScene> provider() {
    static const auto instance = std::make_shared<const KnockwaterScene>();
    return instance;
}
} // namespace

std::shared_ptr<const birch::WorldSceneProvider> scene() {
    return provider();
}

unsigned tier(Vec3 p) noexcept {
    return p.y >= 355.F / 3.F ? 0U : p.y >= 220.F / 3.F ? 1U : 2U;
}
birch::DistantSurface map_surface(unsigned layer, std::int64_t x, std::int64_t z) {
    return provider()->tier_surface(layer, x, z);
}

std::vector<birch::VoxelEdit> edits(const birch::WorldDefinition &world, unsigned index,
                                    bool open) {
    std::vector<birch::VoxelEdit> changes;
    if (index >= barriers.size())
        return changes;
    if (index == 1) {
        static_assert(spanWidth * spanLength <= birch::TerrainDeltaLimits{}.max_edit_cells);
        const auto bark = world.materials().find("kw:oak").value();
        const auto heartwood = world.materials().find("kw:timber").value();
        changes.reserve(spanWidth * spanLength);
        for (int z = 0; z < spanLength; ++z)
            for (int x = 0; x < spanWidth; ++x) {
                const CellCoord c{spanStart.x + x, spanStart.y, spanStart.z + z};
                const auto id = x == 1 || (z + x) % 11 == 0 ? heartwood : bark;
                changes.push_back({c, open ? id : birch::MaterialId{}, open ? birch::MaterialId{} : id});
            }
        return changes;
    }
    const auto p = barriers[index];
    changes.reserve(110);
    for (int z = -5; z < 5; ++z)
        for (int y = 0; y < 11; ++y) {
            const CellCoord c{3 * p.x, 3 * p.y + y, 3 * p.z + z};
            const auto id = world.material(c);
            changes.push_back(
                {c, open ? birch::MaterialId{} : id, open ? id : birch::MaterialId{}});
        }
    return changes;
}

std::optional<birch::LightingVolume> lighting(Vec3 eye, std::optional<birch::PointLight> cast) {
    using namespace birch;
    const auto blend = [](float x) {
        const auto t = std::clamp(x, 0.F, 1.F);
        return t * t * (3.F - 2.F * t);
    };
    // Blend in metres. The player's choice of level, the sun and the
    // lighting in other mounts are independent of this local exposure.
    const auto darkness = [&](Vec3 centre, Vec3 half) {
        const auto p = eye - centre;
        const auto edge = std::min({half.x - std::abs(p.x), half.y - std::abs(p.y),
                                    half.z - std::abs(p.z)});
        return blend(edge * .10F);
    };
    const float deep = std::max({darkness({133, 157, 104}, {30, 22, 34}),
                                 darkness({197, 82, 189}, {41, 19, 28}),
                                 darkness({144, 69, 273}, {109, 24, 55})});
    const float entrance = blend((64.F - eye.x) / 27.F) * blend((eye.y - 146.F) / 12.F);
    const float nave = darkness({412, 124, 157}, {61, 53, 55});
    LightingVolume v{{{0, 0, 0}, {512, 192, 384}},
                     std::lerp(.078F, .013F, deep) + .095F * entrance};
    v.hazeColor = lerp(Vec3{.045F, .075F, .103F}, Vec3{.12F, .205F, .26F}, nave) *
                  (1.F - .65F * deep);
    v.hazeDensity = .013F + .004F * nave;

    // Keep the second half of the local budget for remote lamps. Distant
    // landmarks can illuminate a pool even when the eye is outside the
    // source's radius. Fade against the next strongest light at handoff.
    const auto budget = cast ? 3U : 4U;
    std::array<float, 5> rank{};
    for (const auto &light : caveLights) {
        const float weight = 1.F - length(eye - light.origin) / (light.radius + 21.F);
        if (weight <= rank[budget])
            continue;
        unsigned slot = budget;
        while (slot && weight > rank[slot - 1]) {
            rank[slot] = rank[slot - 1];
            if (slot < budget)
                v.lights[slot] = v.lights[slot - 1];
            --slot;
        }
        rank[slot] = weight;
        if (slot < budget)
            v.lights[slot] = {light.origin, light.radius, light.power};
    }
    for (unsigned i = 0; i < budget; ++i)
        v.lights[i].color = v.lights[i].color * blend((rank[i] - rank[budget]) * 7.F);
    if (cast)
        v.lights[budget] = *cast;
    return v;
}

} // namespace dangerous_cavern::knockwater
