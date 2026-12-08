#include "hazardous_realm.hpp"
#include "berry_objective.hpp"
#include "voxel_textures.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

namespace birch_demo {
namespace {

using namespace birch;
constexpr int kEdge = 1024;
constexpr int kHeight = 128;
constexpr int kWaterline = 30;
constexpr int kBinWidth = 16;
constexpr int kBinSide = kEdge / kBinWidth;
constexpr int kDensity = 36;
constexpr int kMaxRootIndex = (kEdge / kColumnWidth) * (kEdge / kColumnWidth) * kDensity;
static_assert(kMaxRootIndex < std::numeric_limits<std::uint16_t>::max());
constexpr WorldBounds kBounds{{0, 0, 0}, {kEdge, kHeight, kEdge}};

enum class Cover : std::uint8_t { litter, greenLitter, trail, clay, marsh, silt };

struct Profile {
    std::uint8_t ground; // first cell above the bed
    Cover cover;
    bool wet;
};

struct TrailPoint {
    int x, z, ground;
};

constexpr std::array kTrail{
    TrailPoint{488, 536, 50}, TrailPoint{488, 548, 50}, TrailPoint{488, 558, 50},
    TrailPoint{492, 573, 47}, TrailPoint{495, 588, 42}, TrailPoint{500, 603, 37},
    TrailPoint{505, 619, 34}, TrailPoint{505, 631, 33}, TrailPoint{508, 640, 31},
};
// This game's survey trail continues the existing route without widening the
// rest of the forest. It bends west of the oxbow so the original shore stays intact.
constexpr std::array kSurveyNorth{
    TrailPoint{static_cast<int>(kBerryPickupCell.x), static_cast<int>(kBerryPickupCell.z), 49},
    TrailPoint{472, 148, 48}, TrailPoint{450, 215, 45}, TrailPoint{462, 276, 48},
    TrailPoint{490, 348, 52}, TrailPoint{509, 414, 50}, TrailPoint{503, 478, 48},
    kTrail.front(),
};
constexpr std::array kSurveySouth{
    kTrail.back(), TrailPoint{484, 667, 37}, TrailPoint{471, 722, 45}, TrailPoint{481, 778, 48},
    TrailPoint{520, 844, 49}, TrailPoint{523, 882, 53},
    TrailPoint{static_cast<int>(kBerryFinishCell.x), static_cast<int>(kBerryFinishCell.z), 54},
};

constexpr std::array kStingRoots{CellCoord{509, 0, 604}, CellCoord{511, 0, 608},
                                 CellCoord{514, 0, 610}};
constexpr float kNightHour = 22.F;

constexpr std::size_t grid_index(int x, int z) noexcept {
    return static_cast<std::size_t>(z * kEdge + x);
}

constexpr std::size_t bin_index(int x, int z) noexcept {
    return static_cast<std::size_t>((z / kBinWidth) * kBinSide + x / kBinWidth);
}

constexpr std::uint32_t hash(int x, int z, std::uint32_t seed = 0x5b10e417U) noexcept {
    const auto bits = CellHash::mix(static_cast<std::uint64_t>(static_cast<unsigned>(x)) *
                                        0xc2b2ae35U ^
                                    static_cast<std::uint64_t>(static_cast<unsigned>(z)) *
                                        0x9e3779b9U ^ seed);
    return static_cast<std::uint32_t>(bits ^ (bits >> 32U));
}

float smooth(float x) noexcept {
    x = std::clamp(x, 0.F, 1.F);
    return x * x * (3.F - 2.F * x);
}

float noise(int x, int z, int spacing, std::uint32_t seed) noexcept {
    const auto sample = [seed](int a, int b) {
        return static_cast<float>(hash(a, b, seed) & 0xffffU) / 65535.F;
    };
    const int sx = x / spacing, sz = z / spacing;
    const float u = smooth(static_cast<float>(x % spacing) / static_cast<float>(spacing));
    const float v = smooth(static_cast<float>(z % spacing) / static_cast<float>(spacing));
    return std::lerp(std::lerp(sample(sx, sz), sample(sx + 1, sz), u),
                     std::lerp(sample(sx, sz + 1), sample(sx + 1, sz + 1), u), v);
}

struct TrailProfile {
    float ground{}, distance{999.F};
};

TrailProfile trail_at(int x, int z) noexcept {
    if (x < 467 || x > 526 || z < 526 || z > 647)
        return {};
    float center = static_cast<float>(kTrail.front().x);
    float ground = static_cast<float>(kTrail.front().ground);
    for (std::size_t i = 1; i < kTrail.size(); ++i) {
        const auto a = kTrail[i - 1], b = kTrail[i];
        const auto t = std::clamp(static_cast<float>(z - a.z) / static_cast<float>(b.z - a.z),
                                  0.F, 1.F);
        center = std::lerp(static_cast<float>(a.x), static_cast<float>(b.x), t);
        ground = std::lerp(static_cast<float>(a.ground), static_cast<float>(b.ground), t);
        if (z <= b.z)
            break;
    }
    const float fx = static_cast<float>(x);
    const int outsideZ = std::max({0, kTrail.front().z - z, z - kTrail.back().z});
    float distance = std::hypot(fx - center, static_cast<float>(outsideZ));
    // Two readable routes through the gap: main trail and a much narrower shortcut.
    if (z > 587 && z < 624) {
        const float t = static_cast<float>(z - 587) / 37.F;
        const float spur = 9.F * std::sin(t * std::numbers::pi_v<float>);
        distance = std::min(distance, std::abs(fx - center - spur) + 1.35F);
    }
    return {ground, distance};
}

TrailProfile survey_trail_at(int x, int z) noexcept {
    if (x < 426 || x > 548 || z < kSurveyNorth.front().z - 14 || z > kSurveySouth.back().z + 14)
        return {};
    const std::span<const TrailPoint> route = z < kTrail.front().z
        ? std::span<const TrailPoint>{kSurveyNorth}
        : z > kTrail.back().z ? std::span<const TrailPoint>{kSurveySouth}
                              : std::span<const TrailPoint>{};
    if (route.empty())
        return {};
    const auto outside = std::max({0, route.front().z - z, z - route.back().z});
    for (std::size_t i = 1; i < route.size(); ++i) {
        const auto a = route[i - 1], b = route[i];
        if (z > b.z && i + 1 < route.size())
            continue;
        const auto t = std::clamp(static_cast<float>(z - a.z) / static_cast<float>(b.z - a.z),
                                  0.F, 1.F);
        const float center = std::lerp(static_cast<float>(a.x), static_cast<float>(b.x), t);
        const float ground = std::lerp(static_cast<float>(a.ground), static_cast<float>(b.ground), t);
        const float dx = static_cast<float>(x) - center;
        const float dz = static_cast<float>(outside);
        return {ground, std::sqrt(dx * dx + dz * dz)};
    }
    return {};
}

float shore_distance(int x, int z) noexcept {
    if (x < 461 || x > 642 || z < 605 || z > 761)
        return -40.F;
    const float u = static_cast<float>(x - 553) / 65.F;
    const float v = static_cast<float>(z - 682) / 58.F;
    // A filled crescent instead of a rectangular pool. Pinch out the silted east
    // bend to leave a young palm stand in the older channel.
    const float crescent = 13.F - std::abs(std::sqrt(u * u + v * v) - .88F) * 58.F -
                           19.F * smooth((u - .07F) / .63F) *
                               (1.F - smooth((std::abs(v) - .25F) / .38F));
    const float feeder =
        2.5F - std::abs(static_cast<float>(x - 535) - .24F * static_cast<float>(z - 617)) -
        static_cast<float>(std::max({0, 617 - z, z - 639}));
    return std::max(crescent, feeder);
}

Profile terrain_at(int x, int z) noexcept {
    auto trail = trail_at(x, z);
    const auto survey = survey_trail_at(x, z);
    if (survey.distance < trail.distance)
        trail = survey;
    const float bank = shore_distance(x, z);
    const float land = 36.F + 14.F * noise(x, z, 112, 2703U) +
                       4.F * noise(x, z, 26, 9023U) + 2.F * noise(x, z, 11, 2077U);
    if (bank > 0.F && trail.distance > 2.F) {
        const auto bed = static_cast<int>(std::lround(29.F - std::min(9.F, .82F * bank)));
        return {static_cast<std::uint8_t>(std::min(kWaterline - 1, bed)), Cover::silt, true};
    }
    const float riparian = std::lerp(30.F + std::min(4.F, std::max(0.F, -bank) * .21F), land,
                                     smooth(-bank / 24.F));
    const float ground = std::lerp(trail.ground, riparian, smooth((trail.distance - 3.F) / 9.F));
    const auto h = static_cast<std::uint8_t>(std::clamp(
        static_cast<int>(std::lround(ground)), kWaterline, 61));
    Cover cover = hash(x / 4, z / 3, 919U) % 4U == 0U ? Cover::greenLitter : Cover::litter;
    if (trail.distance < 3.25F)
        cover = Cover::trail;
    else if (bank > -4.F)
        cover = hash(x / 3, z / 3, 707U) % 3U == 0U ? Cover::clay : Cover::marsh;
    else if (trail.distance < 4.8F && hash(x, z, 1189U) % 5U == 0U)
        cover = Cover::clay;
    return {h, cover, false};
}

Vec3 feet(int x, int z) noexcept {
    return {(static_cast<float>(x) + .5F) * kWorldVoxelSize,
            static_cast<float>(terrain_at(x, z).ground) * kWorldVoxelSize,
            (static_cast<float>(z) + .5F) * kWorldVoxelSize};
}

constexpr Color kFrogSkin{.53F, .65F, .22F, 1.F};
constexpr Color kFrogStripe{.30F, .35F, .16F, 1.F};
constexpr Color kFrogEye{.93F, .65F, .24F, 1.F};
constexpr std::array kFrogModel{
    SceneBox{{0.F, .13F, -.04F}, {.33F, .22F, .33F}, kFrogSkin},
    SceneBox{{0.F, .17F, .13F}, {.29F, .16F, .19F}, kFrogSkin},
    SceneBox{{0.F, .09F, .20F}, {.22F, .055F, .12F}, {.72F, .71F, .40F, 1.F}},
    SceneBox{{-.15F, .057F, -.10F}, {.13F, .10F, .23F}, kFrogStripe, 1},
    SceneBox{{.15F, .057F, -.10F}, {.13F, .10F, .23F}, kFrogStripe, -1},
    SceneBox{{-.083F, .09F, .16F}, {.044F, .069F, .16F}, kFrogSkin, -1},
    SceneBox{{.083F, .09F, .16F}, {.044F, .069F, .16F}, kFrogSkin, 1},
    SceneBox{{-.10F, .24F, .15F}, {.052F, .060F, .055F}, kFrogEye},
    SceneBox{{.10F, .24F, .15F}, {.052F, .060F, .055F}, kFrogEye},
    SceneBox{{-.10F, .243F, .18F}, {.021F, .042F, .013F}, {.13F, .105F, .08F, 1.F}},
    SceneBox{{.10F, .243F, .18F}, {.021F, .042F, .013F}, {.13F, .105F, .08F, 1.F}},
};

constexpr Color kBatSkin{.26F, .19F, .15F, 1.F};
constexpr Color kBatFur{.39F, .29F, .18F, 1.F};
constexpr std::array kBatModel{
    SceneBox{{0.F, .16F, .02F}, {.14F, .15F, .22F}, kBatFur},
    SceneBox{{0.F, .18F, .15F}, {.12F, .11F, .10F}, kBatFur},
    SceneBox{{-.04F, .26F, .14F}, {.032F, .085F, .036F}, kBatSkin},
    SceneBox{{.04F, .26F, .14F}, {.032F, .085F, .036F}, kBatSkin},
    SceneBox{{-.16F, .18F, .01F}, {.23F, .045F, .21F}, kBatSkin, 1},
    SceneBox{{.16F, .18F, .01F}, {.23F, .045F, .21F}, kBatSkin, 1},
    SceneBox{{-.30F, .18F, -.038F}, {.11F, .038F, .15F}, kBatSkin, -1},
    SceneBox{{.30F, .18F, -.038F}, {.11F, .038F, .15F}, kBatSkin, -1},
    SceneBox{{-.38F, .18F, -.075F}, {.07F, .027F, .082F}, kBatSkin, -1},
    SceneBox{{.38F, .18F, -.075F}, {.07F, .027F, .082F}, kBatSkin, -1},
};

enum class PlantKind : std::uint8_t { emergent, understory, palm, bamboo, fern, bromeliad, sting, berry };

struct Plant {
    ScenePlant entity;
};

struct Part {
    std::uint16_t x0, x1, z0, z1;
    std::uint8_t y0, y1;
    MaterialId material;
    std::uint16_t root; // one-based; zero is terrain or other unowned volume
    bool solid;
};

struct Site {
    int x, z;
    PlantKind kind;
    std::uint32_t order;
};

struct Palette {
    MaterialId stone{}, earth{}, water{};
    std::array<MaterialId, 6> surfaces{};
    MaterialId bark{}, barkLight{}, deepLeaf{}, leaf{}, brightLeaf{};
    MaterialId palmBark{}, palmRing{}, palmLeaf{}, palmFruit{};
    MaterialId bambooStem{}, bambooNode{}, bambooLeaf{};
    MaterialId fern{}, fernTip{}, bromeliad{}, flower{};
    MaterialId stingStem{}, stingLeaf{}, stingTip{}, berryLeaf{}, berryFruit{};
};

class HazardousRealm final : public WorldSceneProvider {
  public:
    explicit HazardousRealm(RainforestDensity density);

    [[nodiscard]] WorldBounds bounds() const noexcept override { return kBounds; }
    [[nodiscard]] SceneBiome biome() const noexcept override {
        return {"birch_demo:peruvian_lowland_rainforest", "Peruvian Amazon rainforest"};
    }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override { return materials_; }
    [[nodiscard]] Vec3 spawn() const noexcept override { return feet(488, 548); }
    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                  std::span<MaterialId> cells) const override;
    [[nodiscard]] MaterialId material(CellCoord cell) const override;
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override;
    [[nodiscard]] int ground_height(std::int64_t x, std::int64_t z) const override;
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept override { return kNightHour; }
    [[nodiscard]] AtmosphereLighting atmosphere_lighting() const noexcept override {
        return {.ambientGain = .42F, .keyGain = .62F, .skyGain = .59F};
    }
    [[nodiscard]] MaterialId deep_material() const noexcept override { return palette_.stone; }
    // The densest recipe admits at most kDensity roots in a streaming column.
    [[nodiscard]] std::size_t plant_capacity() const noexcept override { return kDensity; }
    [[nodiscard]] std::optional<CellCoord> plant_owner(CellCoord cell, MaterialId visible) const override;
    [[nodiscard]] SoundCue step_sound(MaterialId id) const noexcept override;
    [[nodiscard]] std::span<const SoundSource> shore_sounds() const noexcept override { return sounds_; }
    [[nodiscard]] std::span<const SceneResident> residents() const noexcept override { return residents_; }
    [[nodiscard]] std::span<const SceneLandmark> landmarks() const noexcept override { return landmarks_; }
    [[nodiscard]] std::span<const SceneItemPlacement> item_placements() const noexcept override {
        return items_;
    }

  private:
    [[nodiscard]] static std::string_view label(PlantKind kind) noexcept;
    [[nodiscard]] MaterialId surface(Profile profile) const noexcept {
        return palette_.surfaces[static_cast<std::size_t>(profile.cover)];
    }
    [[nodiscard]] const Profile &profile(int x, int z) const noexcept {
        return profiles_[grid_index(x, z)];
    }
    [[nodiscard]] const std::vector<std::uint32_t> &local_parts(int x, int z) const noexcept {
        return bins_[bin_index(x, z)];
    }
    [[nodiscard]] static bool covers(const Part &p, int x, int z) noexcept {
        return x >= p.x0 && x < p.x1 && z >= p.z0 && z < p.z1;
    }
    [[nodiscard]] const Part *part_at(int x, int y, int z) const noexcept;
    void add_plant(int x, int z, PlantKind kind);
    void add_part(std::uint16_t root, int x, int y, int z, int dx, int dy, int dz, MaterialId id);
    void plant_geometry(std::uint16_t root, int x, int y, int z, PlantKind kind);
    void generate_plants(int budget);
    void register_materials();
    void author_actors();

    MaterialRegistry materials_{MaterialRegistry::defaults()};
    Palette palette_{};
    std::vector<Profile> profiles_;
    std::vector<std::uint16_t> roots_;
    std::vector<Plant> plants_;
    std::vector<Part> parts_;
    std::vector<std::vector<std::uint32_t>> bins_{static_cast<std::size_t>(kBinSide * kBinSide)};
    std::vector<SceneResident> residents_;
    std::array<SceneLandmark, 3> landmarks_{};
    std::array<SceneItemPlacement, 2> items_{};
    std::array<SoundSource, 2> sounds_{};
};

HazardousRealm::HazardousRealm(RainforestDensity density)
    : profiles_(static_cast<std::size_t>(kEdge * kEdge)),
      roots_(static_cast<std::size_t>(kEdge * kEdge)) {
    register_materials();
    for (int z = 0; z < kEdge; ++z)
        for (int x = 0; x < kEdge; ++x)
            profiles_[grid_index(x, z)] = terrain_at(x, z);
    plants_.reserve(static_cast<std::size_t>(kMaxRootIndex));
    parts_.reserve(static_cast<std::size_t>(kMaxRootIndex * 30));
    generate_plants(std::clamp(static_cast<int>(density), 12, kDensity));
    author_actors();
}

void HazardousRealm::register_materials() {
    const auto solid = [this](std::string_view name, Color color) {
        return materials_.add({std::string(name), color});
    };
    const auto soft = [this](std::string_view name, Color color) {
        return materials_.add({std::string(name), color, false});
    };
    auto &p = palette_;
    p.stone = *materials_.find("birch:stone");
    p.earth = solid("hazardous:terrace_soil", {.47F, .32F, .24F, 1.F});
    materials_.set_texture(p.stone, VoxelTexture::stone);
    p.water = materials_.add({"hazardous:oxbow_water", {.22F, .44F, .42F, .68F}, false, true, true});
    p.surfaces = {
        solid("hazardous:leaf_litter", {.43F, .35F, .23F, 1.F}),
        solid("hazardous:shade_litter", {.35F, .40F, .26F, 1.F}),
        solid("hazardous:dry_trail", {.67F, .48F, .29F, 1.F}),
        solid("hazardous:bank_clay", {.46F, .38F, .31F, 1.F}),
        solid("hazardous:marsh", {.37F, .45F, .31F, 1.F}),
        solid("hazardous:oxbow_silt", {.34F, .36F, .28F, 1.F}),
    };
    p.bark = solid("hazardous:buttress_bark", {.39F, .29F, .20F, 1.F});
    p.barkLight = solid("hazardous:ridges_bark", {.54F, .42F, .31F, 1.F});
    materials_.set_texture(p.surfaces[2], VoxelTexture::dirt);
    materials_.set_texture(p.bark, VoxelTexture::bark);
    p.deepLeaf = soft("hazardous:canopy_shadow", {.22F, .37F, .25F, 1.F});
    p.leaf = soft("hazardous:canopy", {.29F, .48F, .27F, 1.F});
    p.brightLeaf = soft("hazardous:new_canopy", {.37F, .54F, .27F, 1.F});
    p.palmBark = solid("hazardous:aguaje_bark", {.50F, .40F, .32F, 1.F});
    p.palmRing = solid("hazardous:aguaje_rings", {.66F, .53F, .41F, 1.F});
    p.palmLeaf = soft("hazardous:aguaje_frond", {.34F, .54F, .32F, 1.F});
    p.palmFruit = soft("hazardous:aguaje_fruit", {.48F, .28F, .36F, 1.F});
    p.bambooStem = solid("hazardous:bamboo_culm", {.46F, .54F, .26F, 1.F});
    p.bambooNode = solid("hazardous:bamboo_node", {.60F, .59F, .33F, 1.F});
    p.bambooLeaf = soft("hazardous:bamboo_leaf", {.36F, .54F, .27F, 1.F});
    p.fern = soft("hazardous:fern_frond", {.33F, .57F, .31F, 1.F});
    p.fernTip = soft("hazardous:fern_tip", {.44F, .65F, .37F, 1.F});
    p.bromeliad = soft("hazardous:bromeliad_rosette", {.34F, .48F, .34F, 1.F});
    p.flower = soft("hazardous:bromeliad_bract", {.69F, .37F, .26F, 1.F});
    p.stingStem = soft("hazardous:stingleaf_stem", {.54F, .31F, .20F, 1.F});
    p.stingLeaf = soft("hazardous:stingleaf_blade", {.56F, .62F, .25F, 1.F});
    p.stingTip = soft("hazardous:stingleaf_banded_tip", {.90F, .56F, .29F, 1.F});
    p.berryLeaf = soft("hazardous:moonberry_leaf", {.34F, .57F, .39F, 1.F});
    p.berryFruit = soft("hazardous:moonberry_cluster", {.84F, .76F, .56F, 1.F});
}

std::string_view HazardousRealm::label(PlantKind kind) noexcept {
    switch (kind) {
    case PlantKind::emergent: return "Buttress tree";
    case PlantKind::understory: return "Understory tree";
    case PlantKind::palm: return "Aguaje palm";
    case PlantKind::bamboo: return "Bamboo clump";
    case PlantKind::fern: return "Shade fern";
    case PlantKind::bromeliad: return "Bromeliad";
    case PlantKind::sting: return "Stingleaf";
    case PlantKind::berry: return "Moonberry shrub";
    }
    return {};
}

void HazardousRealm::add_part(std::uint16_t root, int x, int y, int z, int dx, int dy,
                             int dz, MaterialId id) {
    const int x0 = std::max(0, x), x1 = std::min(kEdge, x + dx);
    const int y0 = std::max(0, y), y1 = std::min(kHeight, y + dy);
    const int z0 = std::max(0, z), z1 = std::min(kEdge, z + dz);
    if (x0 >= x1 || y0 >= y1 || z0 >= z1)
        return;
    const auto part = static_cast<std::uint32_t>(parts_.size());
    parts_.push_back({static_cast<std::uint16_t>(x0), static_cast<std::uint16_t>(x1),
                      static_cast<std::uint16_t>(z0), static_cast<std::uint16_t>(z1),
                      static_cast<std::uint8_t>(y0), static_cast<std::uint8_t>(y1), id, root,
                      materials_[id].solid});
    // A leaf across a column boundary appears in both samples' halos, but can
    // only resolve to the one root indexed at the trunk's own coordinates.
    for (int bz = z0; bz / kBinWidth <= (z1 - 1) / kBinWidth; bz += kBinWidth)
        for (int bx = x0; bx / kBinWidth <= (x1 - 1) / kBinWidth; bx += kBinWidth)
            bins_[bin_index(bx, bz)].push_back(part);
}

void HazardousRealm::add_plant(int x, int z, PlantKind kind) {
    auto &index = roots_[grid_index(x, z)];
    if (index || profile(x, z).wet)
        return;
    if (plants_.size() >= static_cast<std::size_t>(kMaxRootIndex))
        throw std::logic_error("Hazardous Realm exceeded its authored root budget");
    const int y = profile(x, z).ground;
    plants_.push_back({{{x, y, z}, label(kind)}});
    index = static_cast<std::uint16_t>(plants_.size());
    plant_geometry(index, x, y, z, kind);
}

void HazardousRealm::plant_geometry(std::uint16_t root, int x, int y, int z, PlantKind kind) {
    const auto mark = hash(x, z);
    const auto &p = palette_;
    const auto box = [&](int dx, int dy, int dz, int w, int h, int d, MaterialId id) {
        add_part(root, x + dx, y + dy, z + dz, w, h, d, id);
    };
    // Contiguous quantized lobes, not independent leaves. The second cap has
    // a different footprint so a crown is readable from outside and beneath.
    const auto lobe = [&](int a, int b, int c, int r) {
        box(a - r + 1, b - 3, c - r + 1, 2 * r - 2, 3, 2 * r - 2, p.deepLeaf);
        box(a - r, b, c - r, 2 * r, 3, 2 * r, p.leaf);
        box(a - r + 2, b + 3, c - r + 2, 2 * r - 3, 2, 2 * r - 3, p.brightLeaf);
    };
    constexpr std::array<std::array<int, 2>, 8> spokes{{
        {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1},
    }};
    switch (kind) {
    case PlantKind::emergent: {
        const int h = 30 + static_cast<int>(mark % 18U);
        box(-1, 0, -1, 3, h, 3, p.bark);
        box(-1, 0, -2, 1, h - 3, 1, p.barkLight);
        const int orientation = static_cast<int>((mark >> 6U) % 4U);
        for (int j = 0; j < 4; ++j) {
            const auto [a, b] = spokes[static_cast<std::size_t>((j * 2 + orientation) % 8)];
            // Keep each buttress out of the trail and within a few trunk cells.
            for (int s = 2; s <= 4; ++s) {
                const int foot = static_cast<int>(profile(std::clamp(x + a * s, 0, kEdge - 1),
                                                         std::clamp(z + b * s, 0, kEdge - 1)).ground) - y;
                box(a * s, std::min(0, foot), b * s, 1, 6 - s - std::min(0, foot), 1, p.bark);
            }
            for (int s = 1; s <= 5; ++s) {
                const int tier = h - 9 + (s + j) / 2;
                box(a * s - 1, tier, b * s - 1, 2, 2, 2, p.bark);
            }
            // Overlap the lobes to keep the broad silhouette while dramatically
            // reducing exposed voxel area and avoiding isolated green cubes.
            lobe(a * 4, h - 5 + (j % 2) * 2, b * 4, 4 + ((h + j) % 2));
        }
        lobe(1, h - 1, 0, 5);
        break;
    }
    case PlantKind::understory: {
        const int h = 12 + static_cast<int>(mark % 10U);
        box(0, 0, 0, 1, h + 1, 1, p.barkLight);
        const int side = (mark & 16U) ? 1 : -1;
        box(side, h - 5, 0, 1, 5, 1, p.bark);
        lobe(side * 2, h - 1, 1, 3);
        lobe(-side * 2, h + 1, -1, 3);
        break;
    }
    case PlantKind::palm: {
        const int h = 22 + static_cast<int>(mark % 13U);
        for (int s = 0; s < h; ++s)
            box(0, s, 0, 1, 1, 1, s % 5 == 1 ? p.palmRing : p.palmBark);
        box(-1, h - 2, -1, 3, 3, 3, p.palmFruit);
        for (std::size_t j = 0; j < spokes.size(); ++j) {
            const auto [a, b] = spokes[j];
            const int extent = j % 2 == 0 ? 8 : 6;
            for (int s = 0; s <= extent; ++s) {
                const int tier = h + 2 - std::abs(s - 2) / 2 - std::max(0, s - 4);
                box(a * s - (s < extent - 1 ? 1 : 0), tier, b * s, s < extent - 1 ? 2 : 1,
                    1 + (s < 3 ? 1 : 0), 1, p.palmLeaf);
                if (s > 1 && s < extent - 1)
                    box(a * s, tier - 1, b * s + (a == 0 ? 0 : 1), 1, 1, 1, p.leaf);
            }
        }
        break;
    }
    case PlantKind::bamboo: {
        for (int stem = 0; stem < 4; ++stem) {
            const int a = (stem & 1) * 2 - 1, b = (stem >> 1) * 2 - 1;
            const int h = 12 + static_cast<int>((mark >> (stem * 5)) % 10U);
            box(a, 0, b, 1, h, 1, p.bambooStem);
            for (int s = 3; s + 1 < h; s += 4)
                box(a, s, b, 1, 1, 1, p.bambooNode);
            for (int s = 1; s <= 4; ++s) {
                box(a * (1 + s), h - (s / 2), b, 1, 1, 2, p.bambooLeaf);
                box(a, h - 4 - (s / 2), b * (1 + s), 2, 1, 1, p.bambooLeaf);
            }
        }
        // One stem lies directly above the root for identity and silhouette.
        box(0, 0, 0, 1, 11, 1, p.bambooStem);
        break;
    }
    case PlantKind::fern:
    case PlantKind::bromeliad:
    case PlantKind::sting: {
        const bool sting = kind == PlantKind::sting;
        const bool flower = kind == PlantKind::bromeliad;
        const auto stem = sting ? p.stingStem : flower ? p.bromeliad : p.fern;
        const auto blade = sting ? p.stingLeaf : stem;
        const auto edge = sting ? p.stingTip : flower ? p.bromeliad : p.fernTip;
        const int base = sting ? 4 : 2 + static_cast<int>(mark % 2U);
        box(0, 0, 0, 1, base, 1, stem);
        const int first = static_cast<int>((mark >> 12U) % 8U);
        for (int j = 0; j < (sting ? 7 : 5); ++j) {
            const auto [a, b] = spokes[static_cast<std::size_t>((j * 3 + first) % 8)];
            const int end = flower ? 2 : (3 + ((first + j) % 2));
            for (int s = 1; s <= end; ++s) {
                const int tier = base - 1 + (sting ? (s == 2 ? 1 : 0) : -s / 3);
                box(a * s, tier, b * s, 1, 1, 1, s == end ? edge : blade);
                if (s == 2 || (sting && s <= end - 1))
                    box(a * s + (b != 0 ? 1 : 0), tier + (sting ? (s % 2) : 0),
                        b * s - (b == 0 ? 1 : 0), 1, 1, 1, s == 2 ? edge : blade);
            }
        }
        if (flower)
            box(0, base, 0, 1, 2, 1, p.flower);
        break;
    }
    case PlantKind::berry:
        box(0, 0, 0, 1, 3, 1, p.berryLeaf);
        box(-1, 1, -1, 3, 1, 3, p.berryLeaf);
        box(-1, 2, 0, 3, 1, 1, p.berryLeaf);
        box(-1, 2, -1, 1, 1, 1, p.berryFruit);
        box(1, 2, 1, 1, 1, 1, p.berryFruit);
        box(0, 3, 0, 1, 1, 1, p.berryFruit);
        break;
    }
}

void HazardousRealm::generate_plants(int budget) {
    // Required sting roots are inserted before the per-column admission check.
    static_assert(kStingRoots.size() <= static_cast<std::size_t>(RainforestDensity::light));
    constexpr std::array anchors{
        Site{478, 550, PlantKind::emergent, 0}, Site{498, 559, PlantKind::emergent, 0},
        Site{477, 570, PlantKind::emergent, 0}, Site{503, 575, PlantKind::understory, 0},
        Site{482, 578, PlantKind::bamboo, 0}, Site{488, 582, PlantKind::bamboo, 0},
        Site{502, 582, PlantKind::bamboo, 0}, Site{505, 587, PlantKind::bamboo, 0},
        Site{488, 590, PlantKind::bamboo, 0}, Site{486, 595, PlantKind::bamboo, 0},
        Site{514, 596, PlantKind::bamboo, 0}, Site{490, 605, PlantKind::bamboo, 0},
        Site{479, 555, PlantKind::fern, 0}, Site{493, 552, PlantKind::fern, 0},
        Site{482, 565, PlantKind::fern, 0}, Site{497, 570, PlantKind::fern, 0},
        Site{488, 577, PlantKind::bromeliad, 0}, Site{499, 596, PlantKind::fern, 0},
        Site{500, 621, PlantKind::berry, 0}, Site{501, 627, PlantKind::berry, 0},
        Site{514, 627, PlantKind::palm, 0}, Site{520, 624, PlantKind::palm, 0},
        Site{532, 624, PlantKind::palm, 0}, Site{497, 640, PlantKind::palm, 0},
        Site{520, 648, PlantKind::palm, 0}, Site{519, 653, PlantKind::palm, 0},
    };
    for (int oz = 0; oz < kEdge; oz += kColumnWidth)
        for (int ox = 0; ox < kEdge; ox += kColumnWidth) {
            const std::size_t firstRoot = plants_.size();
            const auto local = [ox, oz](int x, int z) {
                return x >= ox && x < ox + kColumnWidth && z >= oz && z < oz + kColumnWidth;
            };
            for (const auto root : kStingRoots)
                if (local(static_cast<int>(root.x), static_cast<int>(root.z)))
                    add_plant(static_cast<int>(root.x), static_cast<int>(root.z), PlantKind::sting);
            for (const auto site : anchors)
                if (local(site.x, site.z) &&
                    (plants_.size() - firstRoot < static_cast<std::size_t>(budget)))
                    add_plant(site.x, site.z, site.kind);

            std::array<Site, 64> candidates{};
            std::size_t count = 0;
            for (int j = 0; j < 8; ++j)
                for (int i = 0; i < 8; ++i) {
                    const auto h = hash(ox + i, oz + j, 3557U);
                    const int x = ox + i * 8 + 4 + static_cast<int>(h % 5U) - 2;
                    const int z = oz + j * 8 + 4 + static_cast<int>((h >> 6U) % 5U) - 2;
                    const auto cell = profile(x, z);
                    if (cell.wet || roots_[grid_index(x, z)])
                        continue;
                    const auto trail = trail_at(x, z);
                    // Protect walkthrough and berries even at the highest density.
                    const bool atPool = x >= 498 && x <= 526 && z >= 618 && z <= 642;
                    const bool atShortcut = x >= 500 && x <= 520 && z >= 594 && z <= 617;
                    // Keep roots and wide buttresses out of the survey path, but retain
                    // its canopy. Do not thin the biome outside the narrow corridor.
                    if (trail.distance < 4.75F || atShortcut || atPool ||
                        survey_trail_at(x, z).distance < 8.5F)
                        continue;
                    const float bank = shore_distance(x, z);
                    const bool highCrown = (i & 1) == 0 && (j & 1) == 0 && (i + j) % 4 == 0;
                    const bool palmZone = bank > -17.F && bank <= 0.F;
                    const float cluster = noise(x, z, 31, 1009U);
                    const bool bambooZone = (x > 466 && x < 535 && z > 573 && z < 601) ||
                                            (cluster > .76F && bank < -18.F);
                    auto kind = PlantKind::fern;
                    std::uint32_t tier = 2U;
                    if (trail.distance > 8.F && highCrown) {
                        kind = palmZone ? PlantKind::palm : bambooZone ? PlantKind::bamboo
                                                                      : PlantKind::emergent;
                        tier = 0U;
                    } else if (trail.distance > 5.F && (h % 5U == 0U || (palmZone && h % 4U == 0U))) {
                        kind = palmZone ? PlantKind::palm : bambooZone ? PlantKind::bamboo
                                                                      : PlantKind::understory;
                        tier = 1U;
                    } else if (cluster < .46F || h % 9U == 0U) {
                        kind = PlantKind::bromeliad;
                    }
                    // Same deterministic population prefix across the density ladder; patch
                    // priority is spatially coherent rather than a white-noise scattering.
                    const auto patch = static_cast<std::uint32_t>(std::abs(cluster - .6F) * 3072.F);
                    candidates[count++] = {x, z, kind, tier * (1U << 24U) + patch * 1024U + h % 1024U};
                }
            auto active = std::span<Site>{candidates}.first(count);
            std::ranges::sort(active, [](const Site &a, const Site &b) {
                if (a.order != b.order) return a.order < b.order;
                if (a.x != b.x) return a.x < b.x;
                return a.z < b.z;
            });
            for (const auto &site : active) {
                if (plants_.size() - firstRoot >= static_cast<std::size_t>(budget))
                    break;
                add_plant(site.x, site.z, site.kind);
            }
        }
}

void HazardousRealm::author_actors() {
    const auto cell = [this](int x, int z) -> CellCoord { return {x, profile(x, z).ground, z}; };
    const auto frog = [&](std::string_view name, int x, int z, int dx, int dz, unsigned pause) {
        const auto home = cell(x, z), destination = cell(x + dx, z + dz);
        if (columnOf(home) != columnOf(destination) || profile(x, z).wet ||
            profile(x + dx, z + dz).wet || std::abs(home.y - destination.y) > 2)
            return;
        residents_.push_back(SceneResident{.name = name,
                                           .home = home,
                                           .destination = destination,
                                           .radius = .24F,
                                           .height = .30F,
                                           .model = kFrogModel,
                                           .travelTicks = 34,
                                           .pauseTicks = pause,
                                           .hopHeight = .38F,
                                           .strideTicks = 20});
    };
    frog("Leaf-litter frog", 503, 632, 2, 3, 120);
    frog("Oxbow tree frog", 504, 637, 3, -1, 155);
    for (int z = 624; z < 737; z += 5)
        for (int x = 494; x < 614; x += 5) {
            const auto rng = hash(x, z, 1999U);
            const float bank = shore_distance(x, z);
            if (bank < -8.F || bank > -1.F || rng % 3U == 0U)
                continue;
            frog((rng & 1U) == 0U ? "Leaf-litter frog" : "Oxbow tree frog", x, z,
                 (rng & 2U) == 0U ? 2 : -2, (rng & 4U) == 0U ? 1 : -1, 95U + rng % 173U);
        }

    const auto bat = [this](CellCoord home, CellCoord destination, unsigned pause) {
        if (columnOf(home) != columnOf(destination))
            throw std::logic_error("Rainforest bat route crosses a residency boundary");
        residents_.push_back(SceneResident{.name = "Fruit bat",
                                           .home = home,
                                           .destination = destination,
                                           .radius = .43F,
                                           .height = .34F,
                                           .model = kBatModel,
                                           .travelTicks = 146,
                                           .pauseTicks = pause,
                                           .hopHeight = .45F,
                                           .strideTicks = 12});
    };
    bat({520, 49, 655}, {552, 47, 651}, 36);
    bat({532, 53, 668}, {555, 49, 650}, 106);

    const auto biomeName = biome().name;
    landmarks_ = {SceneLandmark{biomeName, "Terra Firme Landing", feet(488, 548), hazardous_trail()},
                  SceneLandmark{biomeName, "Bamboo Gap", feet(495, 588), {}},
                  SceneLandmark{biomeName, "Oxbow Bank", feet(505, 631), {}}};
    items_ = {SceneItemPlacement{kMoonberryItemId, feet(504, 620)},
              SceneItemPlacement{kMoonberryItemId, feet(505, 627)}};

    // Reuse the repository's small-running-water sound. The oxbow itself is
    // still. Keep the stock emitter at the narrow feeder, not across the lake.
    const auto feeder = [](int x, int z) {
        auto place = feet(x, z);
        place.y = static_cast<float>(kWaterline) * kWorldVoxelSize;
        return place;
    };
    sounds_ = {SoundSource{0x5241494e0001ULL, feeder(535, 620), SoundCue::creek, .40F},
               SoundSource{0x5241494e0002ULL, feeder(538, 631), SoundCue::creek, .25F}};
}

SceneColumnSample HazardousRealm::sample_column(std::int64_t worldX, std::int64_t worldZ,
                                                 std::span<MaterialId> cells) const {
    if (!kBounds.contains({worldX, 0, worldZ}))
        return {};
    const int x = static_cast<int>(worldX), z = static_cast<int>(worldZ);
    const int capacity = static_cast<int>(std::min(cells.size(), static_cast<std::size_t>(kHeight)));
    const auto &terrain = profile(x, z);
    const int ground = terrain.ground;
    const int base = std::min(ground, capacity);
    int top = base;
    std::fill(cells.begin(), cells.begin() + std::min(base, ground - 3), palette_.stone);
    std::fill(cells.begin() + std::min(base, ground - 3),
              cells.begin() + std::min(base, ground - 1), palette_.earth);
    if (base == ground)
        cells[static_cast<std::size_t>(ground - 1)] = surface(terrain);
    if (terrain.wet) {
        top = std::min(kWaterline, capacity);
        std::fill(cells.begin() + base, cells.begin() + top, palette_.water);
    }
    for (const auto index : local_parts(x, z)) {
        const auto &part = parts_[index];
        if (!covers(part, x, z))
            continue;
        const int end = std::min<int>(part.y1, capacity);
        const int start = std::max<int>(ground, part.y0);
        if (start >= end)
            continue;
        for (int y = start; y < end; ++y) {
            auto &materialId = cells[static_cast<std::size_t>(y)];
            if (part.solid || materialId == 0 || !materials_[materialId].solid)
                materialId = part.material;
        }
        top = std::max(top, end);
    }
    const auto root = roots_[grid_index(x, z)];
    return {top, root ? std::optional{plants_[root - 1U].entity} : std::nullopt};
}

const Part *HazardousRealm::part_at(int x, int y, int z) const noexcept {
    const auto &local = local_parts(x, z);
    const Part *latestSoft = nullptr;
    for (auto it = local.rbegin(); it != local.rend(); ++it) {
        const auto &part = parts_[*it];
        if (y < part.y0 || y >= part.y1 || !covers(part, x, z))
            continue;
        if (part.solid)
            return &part;
        if (!latestSoft)
            latestSoft = &part;
    }
    return latestSoft;
}

MaterialId HazardousRealm::material(CellCoord cell) const {
    if (!kBounds.contains(cell))
        return 0;
    const int x = static_cast<int>(cell.x), y = static_cast<int>(cell.y), z = static_cast<int>(cell.z);
    const auto &terrain = profile(x, z);
    if (y < terrain.ground - 3)
        return palette_.stone;
    if (y < terrain.ground - 1)
        return palette_.earth;
    if (y == terrain.ground - 1)
        return surface(terrain);
    if (const auto *part = part_at(x, y, z))
        return part->material;
    return terrain.wet && y < kWaterline ? palette_.water : 0;
}

std::optional<CellCoord> HazardousRealm::plant_owner(CellCoord cell, MaterialId visible) const {
    if (!kBounds.contains(cell))
        return {};
    const int x = static_cast<int>(cell.x), y = static_cast<int>(cell.y), z = static_cast<int>(cell.z);
    if (y < profile(x, z).ground)
        return {};
    const auto *part = part_at(x, y, z);
    // A terrain edit may leave a new material at an old plant coordinate.
    if (!part || part->material != visible)
        return {};
    return plants_[part->root - 1U].entity.root;
}

int HazardousRealm::ground_height(std::int64_t x, std::int64_t z) const {
    return kBounds.contains({x, 0, z}) ? profile(static_cast<int>(x), static_cast<int>(z)).ground : 0;
}

DistantSurface HazardousRealm::navigation_surface(std::int64_t x, std::int64_t z) const {
    if (!kBounds.contains({x, 0, z}))
        return {0, {}};
    const auto terrain = profile(static_cast<int>(x), static_cast<int>(z));
    if (terrain.wet)
        return {kWaterline, {.23F, .44F, .41F, 1.F}};
    return {terrain.ground, materials_[surface(terrain)].color};
}

SoundCue HazardousRealm::step_sound(MaterialId id) const noexcept {
    const auto &p = palette_;
    if (id == p.water || id == surface({0, Cover::marsh, false}) ||
        id == surface({0, Cover::silt, false}))
        return SoundCue::wet;
    if (id == p.bark || id == p.barkLight || id == p.palmBark || id == p.palmRing)
        return SoundCue::wood;
    if (id == p.stone)
        return SoundCue::gravel;
    return id == 0 ? SoundCue::none : SoundCue::dirt;
}

} // namespace

std::shared_ptr<const birch::WorldSceneProvider> hazardous_realm(RainforestDensity density) {
    return std::make_shared<HazardousRealm>(density);
}

std::span<const birch::Aabb> hazardous_exposures() {
    static const auto zones = [] {
        std::array<birch::Aabb, kStingRoots.size()> result{};
        for (std::size_t i = 0; i < kStingRoots.size(); ++i) {
            const auto root = kStingRoots[i];
            const auto at = feet(static_cast<int>(root.x), static_cast<int>(root.z));
            result[i] = {at - birch::Vec3{.57F, .34F, .55F}, at + birch::Vec3{.57F, 1.30F, .55F}};
        }
        return result;
    }();
    return zones;
}

std::span<const birch::CellCoord> hazardous_berry_route() noexcept {
    static const auto route = [] {
        std::array<birch::CellCoord, kSurveyNorth.size() + kTrail.size() + kSurveySouth.size() - 2>
            result{};
        std::size_t i = 0;
        const auto append = [&](TrailPoint point) {
            result[i++] = {point.x, terrain_at(point.x, point.z).ground, point.z};
        };
        for (const auto point : std::span{kSurveyNorth}.first(kSurveyNorth.size() - 1))
            append(point);
        for (const auto point : kTrail)
            append(point);
        for (const auto point : std::span{kSurveySouth}.subspan(1))
            append(point);
        return result;
    }();
    return route;
}

std::span<const birch::CellCoord> hazardous_trail() noexcept {
    static const auto route = [] {
        std::array<birch::CellCoord, kTrail.size()> result{};
        for (std::size_t i = 0; i < kTrail.size(); ++i) {
            const auto point = kTrail[i];
            result[i] = {point.x, terrain_at(point.x, point.z).ground, point.z};
        }
        return result;
    }();
    return route;
}

} // namespace birch_demo
