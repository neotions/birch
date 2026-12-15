#include "rainwatch_bend.hpp"
#include "voxel_textures.hpp"

#include <algorithm>
#include <cmath>

namespace birch_demo {
namespace {
using namespace birch;
constexpr int waterTop = 30;
constexpr int height = 192;

unsigned scatter(int x, int z) {
    unsigned h = static_cast<unsigned>(x) * 0x9e3779b9U + static_cast<unsigned>(z) * 0x85ebca6bU;
    h = (h ^ (h >> 16U)) * 0x7feb352dU;
    return h ^ (h >> 15U);
}

// Project onto the surveyed walk in metres. Adjacent legs share their end
// height, including the two approaches to the low jetty.
struct TrailPoint {
    float distance, elevation;
};
TrailPoint trail(float x, float z) {
    float closest = 1.e6F, elevation = 0;
    for (std::size_t i = 1; i < rainwatchTrail.size(); ++i) {
        const auto a = rainwatchTrail[i - 1], d = rainwatchTrail[i] - a;
        const float u =
            std::clamp(((x - a.x) * d.x + (z - a.z) * d.z) / (d.x * d.x + d.z * d.z), 0.F, 1.F);
        const float dx = x - a.x - u * d.x, dz = z - a.z - u * d.z;
        if (dx * dx + dz * dz < closest) {
            closest = dx * dx + dz * dz;
            // Reach the shelter grade before crossing the outer board.
            elevation = a.y + (i == 12 ? std::min(1.F, u * 1.34F) : u) * d.y;
        }
    }
    return {std::sqrt(closest), elevation};
}

struct Ray {
    int ground, surface, top;
};
class Bend final : public WorldSceneProvider {
    MaterialRegistry palette;
    const MaterialId stone =
        palette.add({"bend:slate", {.38F, .40F, .39F, 1}, true, true, false, VoxelTexture::stone});
    const MaterialId earth = palette.add({"bend:earth", {.50F, .34F, .23F, 1}});
    const MaterialId clay = palette.add({"bend:clay", {.84F, .59F, .37F, 1}});
    const MaterialId sand = palette.add({"bend:sand", {.76F, .67F, .46F, 1}});
    const MaterialId moss = palette.add({"bend:moss", {.32F, .51F, .24F, 1}});
    const MaterialId water =
        palette.add({"bend:pool", {.13F, .51F, .53F, .67F}, false, true, true});
    const MaterialId plank = palette.add({"bend:plank", {.77F, .51F, .29F, 1}});
    const MaterialId beam = palette.add({"bend:teak", {.54F, .32F, .17F, 1}});
    const MaterialId grain = palette.add({"bend:cedar", {.70F, .44F, .245F, 1}});
    const MaterialId shingle = palette.add({"bend:tile", {.61F, .29F, .15F, 1}});
    const MaterialId leaf = palette.add({"bend:leaf", {.22F, .46F, .19F, 1}});
    const MaterialId lime = palette.add({"bend:frond", {.46F, .67F, .24F, 1}});
    const MaterialId shade = palette.add({"bend:jungle", {.11F, .32F, .22F, 1}});
    const MaterialId cane = palette.add({"bend:bamboo", {.64F, .72F, .29F, 1}});
    const MaterialId fern = palette.add({"bend:fern", {.54F, .70F, .26F, 1}, false, true, false});
    const MaterialId bloom = palette.add({"bend:flower", {1.F, .49F, .17F, 1}, false, true, false});
    const std::array<SoundSource, 2> sounds{
        SoundSource{7401, {216, 14, 222}, SoundCue::creek, .78F},
        SoundSource{7402, {191, 10, 165}, SoundCue::shore, .51F}};

    struct Land {
        TrailPoint path;
        int ground;
        bool channel;
    };
    static Land landscape(float x, float z) {
        const auto path = trail(x, z);
        const float creek = std::abs(x - 216 - 4.F * std::sin((z - 222) * .13F));
        const bool channel = z > 207 && z < 243 && creek < 3.2F;
        const float bend = (z - 165) / 74;
        const float bank =
            std::abs(x - 136 - 6 * std::sin((z - 165) * .063F)) - 64 + 43 * bend * bend;
        const float ridges = 2.1F * std::sin(x * .095F + z * .052F) + 1.6F * std::cos(z * .14F);
        float floor =
            10 + std::clamp(bank * .37F, -5.F, 28.F) + ridges * std::clamp(bank / 16, 0.F, 1.F);
        const float blend = std::clamp((path.distance - 2) / 16, 0.F, 1.F);
        floor = std::lerp(path.elevation, floor, blend * blend * (3 - 2 * blend));
        if (x < 249 && x > 200 && std::abs(z - 165) < 15) {
            const float edge = std::clamp((15 - std::abs(z - 165)) / 9, 0.F, 1.F) *
                               std::clamp((path.distance - 2) / 4, 0.F, 1.F);
            floor = std::lerp(floor, std::min(floor, 10.F + (x - 200) * .25F), edge);
        }
        if (x >= 249 && x < 269 && z >= 160 && z < 170)
            floor = 29;
        if (x < 202 && x > 180 && std::abs(z - 165) < 20)
            floor = std::min(floor, 8.F + .4F * std::max(0.F, x - 192));
        if (channel)
            floor = 11.F + .4F * creek;
        return {path, std::max(1, static_cast<int>(std::round(3 * floor))), channel};
    }

    Ray paint(int cx, int cz, std::span<MaterialId> out) const {
        const float x = (static_cast<float>(cx) + .5F) * kWorldVoxelSize;
        const float z = (static_cast<float>(cz) + .5F) * kWorldVoxelSize;
        const auto [path, ground, channel] = landscape(x, z);
        const bool deck = x >= 249 && x < 269 && z >= 160 && z < 170;
        const bool jetty = x >= 189 && x < 202 && std::abs(z - 165) < 2;
        const bool landing = x < 203 && path.distance < 1.65F;
        const bool bridge = channel && path.distance < 1.7F;
        const bool boards = deck || jetty || landing || bridge;
        const int pool = channel ? 39 : waterTop;
        const bool tread = path.distance < 1.55F;
        std::fill_n(out.begin(), std::max(0, ground - 4), stone);
        std::fill(out.begin() + std::max(0, ground - 4), out.begin() + ground, earth);
        out[ground - 1] = tread ? clay : ground <= pool + 2 ? sand : moss;
        if (ground < pool)
            std::fill(out.begin() + ground, out.begin() + pool, water);
        int top = std::max(ground, pool);
        const auto put = [&](int y, MaterialId id) {
            out[y] = id;
            top = std::max(top, y + 1);
        };
        if (boards) {
            const int level = deck               ? 90
                              : jetty || landing ? 36
                                                 : static_cast<int>(std::round(3 * path.elevation));
            if ((cx % 12 < 2 && cz % 9 < 2) || (deck && cx == 747))
                for (int y = ground; y < level - 1; ++y)
                    put(y, beam);
            put(level - 1, (cx + (cz / 12) * 3) % 8 == 0 ? grain : plank);
        }
        const int surface = top;
        if (deck) {
            const int side = std::abs(cz - 495);
            // Leave both paths open at the sides of the deck.
            if ((cx == 747 && side >= 6) || (cx < 751 && (cz == 480 || cz == 509))) {
                put(92, plank);
                if (cz % 7 == 0 || cz == 509 || side == 6) {
                    put(90, beam);
                    put(91, beam);
                    put(93, beam);
                }
            }
            if (cx >= 780 && cx < 804 && cz >= 486 && cz < 504) {
                const int roof = 104 - side / 2;
                if ((cx == 782 || cx == 801) && (cz == 488 || cz == 501))
                    for (int y = 90; y < roof; ++y)
                        put(y, beam);
                put(roof - 1, beam);
                put(roof, shingle);
            }
        } else if (!boards && ground > pool && path.distance > 2.F && !channel) {
            // A grove has a shared crown height, a solid trunk and buttress
            // roots. Keep the middle of the westward sightline open.
            const auto seed = scatter(cx / 21, cz / 21);
            const int u = cx % 21 - 8 - static_cast<int>(seed % 5);
            const int v = cz % 21 - 8 - static_cast<int>((seed >> 8) % 5);
            const int radius = u * u + v * v;
            const float rootX = x - static_cast<float>(u) * kWorldVoxelSize;
            const float rootZ = z - static_cast<float>(v) * kWorldVoxelSize;
            const auto root = landscape(rootX, rootZ);
            const bool palm = rootX < 74 && rootX > 60;
            const bool vista =
                rootX >= 199 && rootX < 252 && std::abs(rootZ - 165) < 8 + (250 - rootX) * .35F;
            const int crown = std::min(184, root.ground + 19 + static_cast<int>(seed % 19));
            if (std::abs(x - 222) < 10 && std::abs(z - 108) < 9 && path.distance < 7) {
                const int tip = ground + 11 + static_cast<int>(scatter(cx / 4, cz / 4) % 16);
                if (cx % 4 == 1 && cz % 4 == 1)
                    for (int y = ground; y < tip; ++y)
                        put(y, y % 5 ? cane : leaf);
                if (cx % 4 <= 2 && cz % 4 <= 2)
                    put(tip, lime);
            } else if (!vista && seed % 6 && radius <= 81 && root.path.distance > 4 &&
                       root.ground > waterTop && !root.channel && crown > ground + 7 &&
                       !(rootX >= 249 && rootX < 269 && rootZ >= 160 && rootZ < 170)) {
                if (radius <= (palm ? 1 : 3))
                    for (int y = ground; y <= crown; ++y)
                        put(y, beam);
                else if ((u == 0 || v == 0) && radius < 25)
                    for (int y = 0; y < 6 - std::abs(u + v); ++y)
                        put(ground + y, beam);
                if (palm) {
                    if (std::abs(u) <= 1 || std::abs(v) <= 1 ||
                        std::abs(std::abs(u) - std::abs(v)) <= 1)
                        put(crown + 1 - radius / 14, radius < 34 ? leaf : lime);
                } else {
                    const int rise = (81 - radius) / 16;
                    for (int y = -rise / 2; y <= rise; ++y)
                        put(crown + y, y <= 0 ? shade : seed % 3 ? leaf : lime);
                }
            }
            if (top == ground && scatter(cx, cz) % 19 == 1)
                put(ground, scatter(cz, cx) % 7 ? fern : bloom);
        }
        return {boards ? surface : ground, surface, top};
    }

  public:
    WorldBounds bounds() const noexcept override {
        return {{0, 0, 0}, {1024, height, 1024}};
    }
    SceneBiome biome() const noexcept override {
        return {"rainwatch-bend", "Rainwatch Bend"};
    }
    const MaterialRegistry &materials() const noexcept override {
        return palette;
    }
    Vec3 spawn() const noexcept override {
        return {252, 30.05F, 165};
    }
    MaterialId deep_material() const noexcept override {
        return stone;
    }
    TerrainPresentation terrain_presentation() const noexcept override {
        return {1024, true};
    }
    bool includes_exterior_shell() const noexcept override {
        return true;
    }
    std::optional<float> fixed_solar_hour() const noexcept override {
        return 16.75F;
    }
    std::optional<WeatherProfile> weather_profile() const noexcept override {
        return rainwatchWeather;
    }
    std::size_t plant_capacity() const noexcept override {
        return 0;
    }
    std::span<const SoundSource> shore_sounds() const noexcept override {
        return sounds;
    }
    SoundCue step_sound(MaterialId id) const noexcept override {
        if (id == plank || id == beam)
            return SoundCue::wood;
        return id == moss ? SoundCue::grass : SoundCue::dirt;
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
        std::array<MaterialId, height> cells{};
        paint(static_cast<int>(c.x), static_cast<int>(c.z), cells);
        return cells[static_cast<std::size_t>(c.y)];
    }
    ScenePackRay pack_ray(std::int64_t x, std::int64_t z, std::span<MaterialId> cells,
                          std::vector<ScenePlant> &, bool views) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        const auto ray = paint(static_cast<int>(x), static_cast<int>(z), cells);
        ScenePackRay result{ray.top, ray.ground};
        if (views) {
            result.navigation = {ray.surface, palette[cells[ray.surface - 1]].color};
            result.exterior = {ray.top, palette[cells[ray.top - 1]].color};
        }
        return result;
    }
    ScenePackRay views_at(std::int64_t x, std::int64_t z) const {
        std::array<MaterialId, height> cells{};
        std::vector<ScenePlant> roots;
        return pack_ray(x, z, cells, roots, true);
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

std::shared_ptr<const birch::WorldSceneProvider> rainwatch_bend() {
    static const auto bend = std::make_shared<Bend>();
    return bend;
}
} // namespace birch_demo
