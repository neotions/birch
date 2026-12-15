#include "gullrock_light.hpp"
#include "gullrock_weather.hpp"

#include <algorithm>
#include <cmath>

namespace birch_demo {
namespace {
using namespace birch;
using namespace gullrock;

constexpr int worldHeight = 192;
constexpr int tide = static_cast<int>(seaLevel * 3);
constexpr int yard = 60;

unsigned scatter(int x, int z) noexcept {
    unsigned n = static_cast<unsigned>(x) * 0x9e3779b9U + static_cast<unsigned>(z) * 0x85ebca6bU;
    n = (n ^ (n >> 16U)) * 0x7feb352dU;
    return n ^ (n >> 15U);
}

// All landmarks and grades use metres. Round to the actual one-third-metre
// surface just once, so the causeway, grass bases and pack see the same steps.
struct Trail {
    float distance = 1.e5F;
    float grade{};
    void consider(float x, float z, Vec3 a, Vec3 b) noexcept {
        const auto d = b - a;
        const float u =
            std::clamp(((x - a.x) * d.x + (z - a.z) * d.z) / (d.x * d.x + d.z * d.z), 0.F, 1.F);
        const float dx = x - a.x - d.x * u, dz = z - a.z - d.z * u;
        if (dx * dx + dz * dz < distance * distance) {
            distance = std::sqrt(dx * dx + dz * dz);
            grade = std::lerp(a.y, b.y, u);
        }
    }
};

struct Ground {
    int cells;
    bool trail{}, turf{}, fence{};
};

// The two end posts of the rail and the single marker above the saddle.
constexpr std::array lanternPosts{CellCoord{528, 0, 483}, CellCoord{564, 0, 495},
                                  CellCoord{589, 0, 502}};

bool lantern_post(int x, int z) noexcept {
    return std::ranges::find(lanternPosts, CellCoord{x, 0, z}) != lanternPosts.end();
}

// Separate stacks frame the two bays. An apron of shallow rock links the
// feet of neighbouring pillars, leaving deep water on the horizon.
struct Stack {
    float x, z, width, depth, summit;
};
constexpr std::array stacks{
    Stack{135, 116, 10, 7, 26}, Stack{143, 122, 6, 5, 18}, Stack{128, 116, 6, 7, 21},
    Stack{115, 105, 8, 4, 14},  Stack{153, 122, 4, 3, 13}, Stack{108, 232, 13, 10, 29},
    Stack{116, 231, 10, 7, 23}, Stack{127, 234, 6, 4, 16}, Stack{138, 208, 8, 6, 17},
    Stack{145, 206, 6, 5, 14},  Stack{176, 204, 5, 4, 12}, Stack{167, 114, 7, 4, 13},
    Stack{92, 165, 8, 4, 14},   Stack{70, 147, 6, 3, 13},  Stack{246, 110, 14, 9, 20},
    Stack{259, 116, 8, 5, 16},  Stack{265, 211, 12, 7, 18}};

Ground landscape(int cx, int cz) noexcept {
    const float x = (static_cast<float>(cx) + .5F) * kWorldVoxelSize;
    const float z = (static_cast<float>(cz) + .5F) * kWorldVoxelSize;
    float elevation = 4;
    for (const auto &rock : stacks) {
        if (std::abs(x - rock.x) > rock.width + 4 || std::abs(z - rock.z) > rock.depth + 4)
            continue;
        const float u = (x - rock.x) / rock.width, v = (z - rock.z) / rock.depth;
        const float edge = std::sqrt(u * u + v * v) + .08F * std::sin(1.3F * x + z) +
                           .06F * std::sin(2.1F * z - .5F * x);
        const float crest = rock.summit - 3.F * edge + 1.6F * u;
        elevation = std::max(elevation, std::min(crest, 10.F + (1.F - edge) * 27.F));
    }
    if (x < 124 || x > 254 || z < 124 || z > 220)
        return {static_cast<int>(std::round(elevation * 3))};

    const auto oval = [x, z](float ox, float oz, float a, float b) {
        const float u = (x - ox) / a, v = (z - oz) / b;
        return (1.F - std::sqrt(u * u + v * v)) * std::min(a, b);
    };
    // A narrow saddle between two high points puts the ocean in view even
    // from the start of the footpath. The eastern trail runs down to a beach.
    const float inland = std::max({oval(157, 156, 19, 17), oval(165, 174, 19, 15),
                                   oval(211, 169, 15, 19), oval(217, 186, 17, 13)});
    const float shelf = 1.4F * std::sin(.37F * x + .16F * z) + std::sin(.66F * z) +
                        .46F * std::cos(.87F * x - .73F * z);
    const float dunes = .76F * std::sin(.31F * x + .18F * z) + .35F * std::cos(.46F * z);
    const float shore = 10 + 1.24F * (inland + shelf);
    elevation = std::max(elevation, std::min(shore, 20 + dunes));
    Trail path;
    for (std::size_t i = 1; i < approach.size(); ++i)
        path.consider(x, z, approach[i - 1], approach[i]);
    // Finish climbing before the flat porch foundation crosses the path.
    constexpr Vec3 landing{179, 20, 171.85F};
    path.consider(x, z, approach[1], landing);
    path.consider(x, z, landing, porchPoint);
    path.consider(x, z, approach.back(), {162, 20, 157});
    path.consider(x, z, spawnPoint, {213, 17, 179});
    path.consider(x, z, {213, 17, 179}, {232, 11, 193});
    path.consider(x, z, {232, 11, 193}, {238, 9, 195});
    const float shoulder = std::max(0.F, path.distance - 1.8F);
    const float ridge = path.grade + std::clamp(.24F * shoulder, 0.F, 1.F) * dunes;
    elevation = std::clamp(elevation, ridge - .24F * shoulder * shoulder, ridge + .38F * shoulder);
    // Keep both foundations on solid ground, including the outside of the porch.
    const bool lighthouse = std::hypot(x - beaconPoint.x, z - beaconPoint.z) < 6.3F;
    const bool cottage = x >= 163 && x < 178 && z >= 168 && z < 180;
    if (lighthouse || cottage)
        elevation = static_cast<float>(yard) * kWorldVoxelSize;
    const int ground = std::max(1, static_cast<int>(std::round(elevation * 3)));
    const bool track = path.distance < 1.1F + .07F * shelf;
    const bool fence =
        (cx >= 528 && cx <= 564 && cz == 483 + (cx - 528) / 3) || lantern_post(cx, cz);
    const bool bluff = shore < 18 && path.distance > 3.25F;
    return {ground, track, !track && !lighthouse && !cottage && !fence && !bluff && ground > 34,
            fence};
}

struct Column {
    std::span<MaterialId> cells;
    int top;
    void put(int y, MaterialId id) {
        cells[y] = id;
        top = std::max(top, y + 1);
    }
    void fill(int first, int last, MaterialId id) {
        std::fill(cells.begin() + first, cells.begin() + last, id);
        top = std::max(top, last);
    }
};

class Gullrock final : public WorldSceneProvider {
    MaterialRegistry palette;
    const MaterialId basalt = palette.add({"gullrock:basalt", {.26F, .29F, .35F}});
    const MaterialId shale = palette.add({"gullrock:shale", {.39F, .41F, .44F}});
    const MaterialId granite = palette.add({"gullrock:granite", {.53F, .54F, .55F}});
    const MaterialId earth = palette.add({"gullrock:peat", {.47F, .36F, .25F}});
    const MaterialId moss = palette.add({"gullrock:moss", {.48F, .62F, .28F}});
    const MaterialId turf = palette.add({"gullrock:turf", {.57F, .68F, .31F}});
    const MaterialId sand = palette.add({"gullrock:sand", {.93F, .80F, .55F}});
    const MaterialId gravel = palette.add({"gullrock:gravel", {.79F, .65F, .44F}});
    const MaterialId water = palette.add({"gullrock:sea", seaTint, false, true, true});
    const MaterialId lime = palette.add({"gullrock:limewash", {1.F, .977F, .88F}});
    const MaterialId chalk = palette.add({"gullrock:chalk", {.85F, .82F, .75F}});
    const MaterialId red = palette.add({"gullrock:vermilion", {.96F, .16F, .11F}});
    const MaterialId ochre = palette.add({"gullrock:brick", {.66F, .16F, .11F}});
    const MaterialId iron = palette.add({"gullrock:iron", {.115F, .15F, .195F}});
    const MaterialId teal = palette.add({"gullrock:shutters", {.12F, .36F, .37F}});
    const MaterialId light = palette.add({"gullrock:lantern", {1.F, .83F, .35F}});
    const MaterialId wood = palette.add({"gullrock:cedar", {.56F, .34F, .21F}});
    const MaterialId boards = palette.add({"gullrock:boards", {.75F, .52F, .33F}});
    const std::array<SoundSource, 3> sounds{
        SoundSource{7610, {190, 10, 157}, SoundCue::shore, .57F},
        SoundSource{7611, {185, 10, 183}, SoundCue::shore, .62F},
        SoundSource{7612, {237, 10, 195}, SoundCue::shore, .64F}};

    // Radius and height here are in cells. The shell narrows beneath the
    // corbelled gallery, with inset windows on each of the cardinal faces.
    void tower(Column &ray, int cx, int cz) const {
        const float x = static_cast<float>(cx) + .5F - beaconPoint.x * 3;
        const float z = static_cast<float>(cz) + .5F - beaconPoint.z * 3;
        const float r = std::sqrt(x * x + z * z);
        if (r > 16)
            return;
        const float u = std::min(std::abs(x), std::abs(z));
        for (int y = 60; y < 124; ++y) {
            const float radius = y < 65 ? 16.F : 14.5F - .097F * static_cast<float>(y - 65);
            if (r > radius)
                continue;
            const bool stripe = (y >= 77 && y < 88) || (y >= 100 && y < 111);
            MaterialId id = y < 64 ? basalt : y == 64 ? granite : stripe ? red : lime;
            if (r > radius - 1.5F) {
                const int pane = (y - 67) % 12;
                if (u < 2 && y >= 67 && pane <= 5)
                    id = pane == 0 ? iron : pane == 5 ? chalk : u < 1 ? light : teal;
                if (x > 0 && std::abs(z) < 3 && y < 69)
                    id = y == 68 || u >= 2 ? iron : y == 66 ? light : red;
            }
            ray.put(y, id);
        }
        if (r <= 10)
            ray.put(124, chalk);
        if (r <= 11)
            ray.put(125, iron);
        if (r <= 13)
            ray.fill(126, 129, iron);
        if (r > 11.8F && r <= 13) {
            ray.put(132, iron);
            if (u < 1 || std::abs(u - 5.F) < 1 || std::abs(x * x - z * z) < 20)
                ray.fill(129, 132, iron);
        }
        if (r <= 8) {
            ray.fill(129, 131, red);
            ray.put(131, iron);
            if (r <= 4)
                ray.fill(132, 140, light);
            else if (r > 6.75F && (u < 1 || std::abs(std::abs(x) - std::abs(z)) < 1))
                ray.fill(132, 140, iron);
        }
        if (r <= 9) {
            ray.put(140, iron);
            for (int y = 141; y < 147; ++y)
                if (r <= 9.F - static_cast<float>(y - 141) * 1.5F)
                    ray.put(y, y <= 141 ? ochre : red);
        }
        if (r < 1)
            ray.fill(147, 151, iron);
    }

    void furnishings(Column &ray, int x, int z) const {
        // The stove sits under the brick chimney. Leave the centre aisle free
        // all the way from the entrance to the west window.
        const int hearth = std::abs(z - 4);
        if (x >= -9 && x <= -4 && hearth <= 3) {
            ray.put(59, granite);
            if (x <= -5) {
                ray.fill(60, 65, basalt);
                ray.put(65, wood);
                if (x == -5 && hearth <= 1) {
                    ray.put(61, red);
                    ray.put(62, light);
                    ray.put(63, hearth ? iron : light);
                }
            }
            if (x >= -8 && x <= -6 && hearth <= 1)
                ray.fill(66, 76, ochre);
        }
        // Striped rug, a bunk under the north window and a writing desk.
        if (x >= -3 && x <= 6 && std::abs(z) <= 4)
            ray.put(59, std::abs(z) == 3 || x == -2 || x == 5 ? chalk : teal);
        if (x >= -9 && x <= -3 && z >= -12 && z <= -9) {
            ray.put(60, wood);
            ray.put(61, x < -7 ? lime : x == -4 ? chalk : red);
            if (x == -9)
                ray.put(62, boards);
        }
        if (x >= 2 && x <= 8 && z >= -13 && z <= -10) {
            if ((x == 2 || x == 8) && (z == -13 || z == -10))
                ray.fill(60, 62, wood);
            ray.put(62, boards);
            if (x == 7 && z == -12) {
                ray.put(63, light);
                ray.put(64, iron);
            }
        }
        if (x >= 3 && x <= 8 && z >= -8 && z <= -7)
            ray.fill(60, 62, wood);
    }

    // Keeper's quarters, east-facing gable and open porch. Keep the doorway
    // and the space below the roof clear for shelter and collision queries.
    void keeper(Column &ray, int cx, int cz) const {
        const int x = cx - 507, z = cz - 522;
        const int side = std::abs(z);
        if (x < -14 || x > 23 || side > 16)
            return;
        if (x >= -12 && x <= 22 && side <= 14)
            ray.put(59, cx % 4 == 0 ? wood : boards);
        if (std::abs(x) < 12 && side < 14)
            furnishings(ray, x, z);
        if (x <= 14) {
            const int roof = 80 - side / 2;
            if ((std::abs(x) == 12 && side <= 14) || (side == 14 && std::abs(x) <= 12)) {
                for (int y = 60; y < roof; ++y) {
                    if (x == 12 && side <= 2 && y < 68)
                        continue;
                    MaterialId id = y == 60 ? basalt : y % 4 == 0 ? chalk : lime;
                    const int pane = std::abs(std::abs(x) == 12 ? side - 8 : std::abs(x) - 6);
                    if (pane <= 3 && y >= 63 && y <= 68)
                        id = pane == 3 ? teal : pane == 0 || y == 65 || y == 63 ? iron : light;
                    if (std::abs(x) == 12 && side == 14)
                        id = ochre;
                    if (std::abs(x) == 12 && side <= 2 && y >= 73 && y <= 77)
                        id = side == 2 || y == 73 || y == 77 ? teal : light;
                    ray.put(y, id);
                }
            }
            ray.put(roof, iron);
            ray.put(roof + 1, side == 0 ? ochre : red);
            if (x >= -8 && x < -5 && z >= 3 && z <= 5) {
                ray.fill(76, 83, ochre);
                ray.put(83, iron);
            }
        }
        if (x >= 13 && side <= 15) {
            if (x == 21 && (side == 13 || side == 5))
                ray.fill(60, 70, wood);
            if (x < 22 && side == 13)
                ray.put(62, boards);
            const int roof = 71 - (x - 13) / 5;
            ray.put(roof - 1, wood);
            ray.put(roof, teal);
        }
    }

    ScenePackRay paint(int cx, int cz, std::span<MaterialId> cells) const {
        const auto [ground, path, meadow, fence] = landscape(cx, cz);
        const unsigned seed = scatter(cx, cz);
        Column ray{cells, 0};
        const int band = static_cast<int>(scatter(cx / 5, cz / 5) % 3);
        const int base = std::max(1, ground - 10 - band);
        ray.fill(0, base, basalt);
        ray.fill(base, ground, meadow || path ? earth : band ? shale : granite);
        if (ground >= tide - 4 && ground <= tide + 3)
            ray.put(ground - 1, seed % 6 ? sand : gravel);
        else if (path)
            ray.put(ground - 1, seed % 5 ? gravel : sand);
        else if (meadow)
            ray.put(ground - 1, scatter(cx / 4, cz / 4) % 4 ? moss : turf);
        if (ground < tide)
            ray.fill(ground, tide, water);
        const int walk = ray.top;
        if (fence) {
            ray.put(ground + 2, boards);
            if (lantern_post(cx, cz)) {
                ray.fill(ground, ground + 4, wood);
                ray.put(ground + 4, light);
                ray.put(ground + 5, iron);
            } else if (cx % 9 == 6)
                ray.fill(ground, ground + 4, wood);
        }
        tower(ray, cx, cz);
        keeper(ray, cx, cz);
        return {ray.top,
                ground,
                {walk, palette[cells[walk - 1]].color},
                {ray.top, palette[cells[ray.top - 1]].color}};
    }

    ScenePackRay views_at(std::int64_t x, std::int64_t z) const {
        std::array<MaterialId, worldHeight> cells{};
        if (!bounds().contains({x, 0, z}))
            return {};
        return paint(static_cast<int>(x), static_cast<int>(z), cells);
    }

  public:
    WorldBounds bounds() const noexcept override {
        return {{0, 0, 0}, {1024, worldHeight, 1024}};
    }
    SceneBiome biome() const noexcept override {
        return {"gullrock-light", "Gullrock Light"};
    }
    const MaterialRegistry &materials() const noexcept override {
        return palette;
    }
    Vec3 spawn() const noexcept override {
        return spawnPoint;
    }
    MaterialId deep_material() const noexcept override {
        return basalt;
    }
    TerrainPresentation terrain_presentation() const noexcept override {
        return {1024, true};
    }
    bool includes_exterior_shell() const noexcept override {
        return true;
    }
    AtmosphereLighting atmosphere_lighting() const noexcept override {
        return {1.17F, 1, 1};
    }
    std::optional<WeatherProfile> weather_profile() const noexcept override {
        return gullrockWeather;
    }
    std::size_t plant_capacity() const noexcept override {
        return 0;
    }
    std::span<const SoundSource> shore_sounds() const noexcept override {
        return sounds;
    }
    SoundCue step_sound(MaterialId id) const noexcept override {
        if (id == boards || id == wood)
            return SoundCue::wood;
        return id == moss || id == turf ? SoundCue::grass : SoundCue::gravel;
    }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        return {paint(static_cast<int>(x), static_cast<int>(z), cells).top, {}};
    }
    MaterialId material(CellCoord c) const override {
        if (!bounds().contains(c))
            return {};
        std::array<MaterialId, worldHeight> cells{};
        paint(static_cast<int>(c.x), static_cast<int>(c.z), cells);
        return cells[static_cast<std::size_t>(c.y)];
    }
    ScenePackRay pack_ray(std::int64_t x, std::int64_t z, std::span<MaterialId> cells,
                          std::vector<ScenePlant> &, bool) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        return paint(static_cast<int>(x), static_cast<int>(z), cells);
    }
    int ground_height(std::int64_t x, std::int64_t z) const override {
        return views_at(x, z).ground;
    }
    DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override {
        return views_at(x, z).navigation;
    }
    DistantSurface exterior_surface(std::int64_t x, std::int64_t z) const override {
        return views_at(x, z).exterior;
    }
};
} // namespace

float gullrock::grass_height(float x, float z) noexcept {
    if (!(x >= 124 && x < 254 && z >= 124 && z < 220))
        return 0;
    const auto ground = landscape(static_cast<int>(x * 3), static_cast<int>(z * 3));
    return ground.turf ? static_cast<float>(ground.cells) * birch::kWorldVoxelSize : 0.F;
}

std::optional<birch::LightingVolume> gullrock::lighting(float night) noexcept {
    if (!(night > 0))
        return {};
    night = std::min(night, 1.F);
    // Keep the volume inside the solid tower footing. Its lamps illuminate
    // the outdoors without replacing the island's evolving sky illumination.
    LightingVolume volume{Aabb{{157, 21, 156}, {159, 22, 158}}};
    const auto lamp = [night](Vec3 position, float radius, float intensity) {
        return PointLight{position, radius, Vec3{1.F, .54F, .21F} * (night * intensity), true};
    };
    volume.lights[0] = lamp({175.5F, 22.5F, 174}, 9.F, 1.62F); // Porch and front windows
    volume.lights[1] = lamp({168.8F, 22.F, 174}, 6.F, .94F);   // Keeper's hearth
    volume.lights[2] = lamp({165.F, 23.8F, 158}, 12.F, 1.5F);  // Tower entrance
    volume.lights[3] = lamp(beaconPoint + Vec3{4, -.7F, 1}, 11.F, 2.3F);
    static const auto posts = [] {
        std::array<Vec3, lanternPosts.size()> origins{};
        for (std::size_t i = 0; i < origins.size(); ++i) {
            const auto p = lanternPosts[i];
            const int grade = landscape(static_cast<int>(p.x), static_cast<int>(p.z)).cells;
            // Offset just beyond the glass onto the trail side of each post.
            origins[i] = Vec3{static_cast<float>(p.x) + 1.5F, static_cast<float>(grade) + 4.5F,
                              static_cast<float>(p.z) + 1.5F} *
                         kWorldVoxelSize;
        }
        return origins;
    }();
    for (std::size_t i = 0; i < posts.size(); ++i)
        volume.lights[4 + i] = lamp(posts[i], 7.2F, 1.46F);
    return volume;
}

std::shared_ptr<const birch::WorldSceneProvider> gullrock_light() {
    static const auto island = std::make_shared<Gullrock>();
    return island;
}

} // namespace birch_demo
