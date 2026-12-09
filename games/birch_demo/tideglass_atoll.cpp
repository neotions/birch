#include "tideglass_atoll.hpp"
#include "voxel_textures.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace birch_demo {
namespace {

using namespace birch;

constexpr int kWorldHeight = static_cast<int>(kTideglassBounds.max.y);
constexpr int kWaterY = kTideglassWaterLevel;
constexpr std::size_t kPlantCapacity = 160;

struct Palette {
    MaterialRegistry registry;
    MaterialId sand{};
    MaterialId wetSand{};
    MaterialId limestone{};
    MaterialId sandstone{};
    MaterialId basalt{};
    MaterialId coastalGrass{};
    MaterialId driftwood{};
    MaterialId whitePlaster{};
    MaterialId seaGlass{};
    MaterialId lagoonWater{};
    MaterialId pineBark{};
    MaterialId pineNeedles{};
    MaterialId seaOats{};
    MaterialId sunbloom{};
    MaterialId tideKelp{};
    MaterialId runeGlow{};
    MaterialId beaconStone{};

    Palette() {
        sand = registry.add({"tideglass:sand", {.89F, .83F, .67F, 1.F}});
        wetSand = registry.add({"tideglass:wet_sand", {.73F, .66F, .51F, 1.F}});
        limestone = registry.add({"tideglass:limestone", {.76F, .75F, .69F, 1.F}, true, true, false,
                                  VoxelTexture::stone});
        sandstone = registry.add({"tideglass:sandstone", {.82F, .71F, .54F, 1.F}, true, true, false,
                                  VoxelTexture::stone});
        basalt = registry.add({"tideglass:basalt", {.27F, .30F, .34F, 1.F}, true, true, false,
                               VoxelTexture::grotto});
        coastalGrass = registry.add({"tideglass:coastal_grass", {.36F, .59F, .34F, 1.F}});
        driftwood = registry.add({"tideglass:driftwood", {.60F, .49F, .36F, 1.F}, true, true, false,
                                  VoxelTexture::deck});
        whitePlaster = registry.add({"tideglass:plaster", {.93F, .92F, .88F, 1.F}});
        seaGlass = registry.add({"tideglass:sea_glass", {.55F, .87F, .89F, .42F}, true, true, false});
        lagoonWater =
            registry.add({"tideglass:lagoon_water", {.12F, .66F, .73F, .62F}, false, true, true});
        pineBark = registry.add({"tideglass:pine_bark", {.41F, .30F, .21F, 1.F}, true, true, false,
                                 VoxelTexture::bark});
        pineNeedles = registry.add({"tideglass:pine_needles", {.21F, .43F, .28F, 1.F}});
        seaOats = registry.add({"tideglass:sea_oats", {.83F, .76F, .44F, 1.F}, false, true, false});
        sunbloom = registry.add({"tideglass:sunbloom", {.95F, .53F, .32F, 1.F}, false, true, false});
        tideKelp = registry.add({"tideglass:tide_kelp", {.17F, .71F, .58F, 1.F}, false, true, false});
        runeGlow = registry.add({"tideglass:rune_glow", {.26F, .94F, .88F, 1.F}});
        beaconStone = registry.add({"tideglass:beacon_stone", {.48F, .46F, .43F, 1.F}, true, true,
                                    false, VoxelTexture::stone});
    }
};

constexpr float smoothstep(float edge0, float edge1, float x) noexcept {
    if (edge1 <= edge0)
        return x < edge0 ? 0.F : 1.F;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.F, 1.F);
    return t * t * (3.F - 2.F * t);
}

std::uint32_t hash2d(std::int64_t x, std::int64_t z) noexcept {
    auto h = static_cast<std::uint64_t>(x) * 0x9E3779B185EBCA87ULL ^
             static_cast<std::uint64_t>(z) * 0xC2B2AE3D27D4EB4FULL;
    h ^= h >> 33U;
    h *= 0xFF51AFD7ED558CCDULL;
    h ^= h >> 33U;
    return static_cast<std::uint32_t>(h);
}

float value_noise(float x, float z) noexcept {
    const auto ix = static_cast<std::int64_t>(std::floor(x));
    const auto iz = static_cast<std::int64_t>(std::floor(z));
    const float fx = x - static_cast<float>(ix);
    const float fz = z - static_cast<float>(iz);
    const float ux = fx * fx * (3.F - 2.F * fx);
    const float uz = fz * fz * (3.F - 2.F * fz);
    const auto sample = [](std::int64_t gx, std::int64_t gz) {
        return static_cast<float>(hash2d(gx, gz) & 0xFFFFU) / 65535.F;
    };
    const float a = std::lerp(sample(ix, iz), sample(ix + 1, iz), ux);
    const float b = std::lerp(sample(ix, iz + 1), sample(ix + 1, iz + 1), ux);
    return std::lerp(a, b, uz);
}

float island_bump(float x, float z, float cx, float cz, float innerRadius, float outerRadius,
                  float height) noexcept {
    const float d = std::hypot(x - cx, z - cz);
    return height * (1.F - smoothstep(innerRadius, outerRadius, d));
}

// Continuous coastal base terrain height (excluding structures, cave hollow, and arch).
int base_ground_height(std::int64_t x, std::int64_t z) noexcept {
    const float fx = static_cast<float>(x);
    const float fz = static_cast<float>(z);
    const float n1 = value_noise(fx * .035F, fz * .035F);
    const float n2 = value_noise(fx * .09F + 17.F, fz * .09F - 9.F);

    // Gentle sandy lagoon bed ranging from y=9 (deep center) to y=16 (shoals).
    float h = 10.5F + 3.2F * n1 + 1.1F * n2;

    // 1. South-West Harbor Cove island (gentle beach & coastal meadow).
    h = std::max(h, 12.F + island_bump(fx, fz, 76.F, 192.F, 10.F, 40.F, 14.5F) +
                        island_bump(fx, fz, 60.F, 206.F, 4.F, 20.F, 5.5F));

    // Shallow sandbar connecting Harbor Cove toward the Sea Arch west pillar.
    const float barDist = std::hypot((fx - 102.F) * .85F, (fz - 156.F) * .7F);
    h = std::max(h, 13.F + 10.8F * (1.F - smoothstep(4.F, 17.F, barDist)));

    // 2. Central-North Sea Arch twin island bases.
    h = std::max(h, 12.F + island_bump(fx, fz, 114.F, 126.F, 5.F, 18.F, 14.F));
    h = std::max(h, 12.F + island_bump(fx, fz, 150.F, 126.F, 5.F, 18.F, 14.F));

    // 3. North-East Spire Cliff & Lighthouse plateau (flat top at y=54).
    const float spireFlat = island_bump(fx, fz, 194.F, 76.F, 22.F, 48.F, 43.F);
    h = std::max(h, 11.F + spireFlat);
    // East cove landing beach at base of cliff stair.
    h = std::max(h, 12.F + island_bump(fx, fz, 172.F, 120.F, 5.F, 19.F, 13.F));

    // 4. North-West Sea Cave Grotto rocky dome island.
    h = std::max(h, 11.F + island_bump(fx, fz, 66.F, 72.F, 14.F, 34.F, 36.F));

    // 5. Outer atoll reef ring framing the far edges of the 256x256 lagoon.
    const float edgeDist = std::hypot(fx - 128.F, fz - 128.F);
    if (edgeDist > 96.F) {
        const float reef = smoothstep(96.F, 118.F, edgeDist) * (1.F - smoothstep(118.F, 132.F, edgeDist));
        h = std::max(h, 14.F + reef * (9.F + 5.F * n1));
    }

    // Smooth plateau clamping for Harbor Landing & Lighthouse Cliff.
    if (std::hypot(fx - 76.F, fz - 192.F) < 9.F)
        h = std::min(h, 24.4F);
    if (std::hypot(fx - 194.F, fz - 76.F) < 23.F)
        h = std::clamp(h, 54.F, 54.4F);

    return std::clamp(static_cast<int>(std::floor(h)), 6, 62);
}

// Keep structures, stairs, pier, launch ramp, beacons, and cave floor free of trees/plants.
bool is_plant_excluded(std::int64_t x, std::int64_t z) noexcept {
    if (x < 10 || x > 245 || z < 10 || z > 245)
        return true;
    // Harbor pier & spawn area.
    if (x >= 70 && x <= 94 && z >= 166 && z <= 200)
        return true;
    // Causeway & Sea Arch footprint + stairs.
    if (x >= 96 && x <= 162 && z >= 114 && z <= 168)
        return true;
    // Lighthouse tower + exterior stairs + glider deck + cliff stairs.
    if (x >= 162 && x <= 214 && z >= 56 && z <= 128)
        return true;
    // Sea Cave Grotto footprint.
    if (std::hypot(static_cast<float>(x - 66), static_cast<float>(z - 72)) <= 33.F)
        return true;
    return false;
}

enum class PlantKind : std::uint8_t { none, pine, seaOats, sunbloom, tideKelp };

struct PlantAt {
    PlantKind kind = PlantKind::none;
    CellCoord root{};
    int height{};
    std::string_view name{};
};

PlantAt rooted_plant(std::int64_t x, std::int64_t z) noexcept {
    if (is_plant_excluded(x, z))
        return {};
    const int ground = base_ground_height(x, z);
    const auto h = hash2d(x * 3 + 11, z * 5 - 7);

    // Coastal Pines on dry grassy bluffs (spaced cleanly on a 5x5 jitter grid).
    if (ground >= 26 && ground <= 55) {
        const auto gx = floorDiv(x, 7);
        const auto gz = floorDiv(z, 7);
        const auto gh = hash2d(gx * 97 + 13, gz * 131 + 29);
        const auto rx = gx * 7 + static_cast<std::int64_t>(gh % 5U) + 1;
        const auto rz = gz * 7 + static_cast<std::int64_t>((gh >> 4U) % 5U) + 1;
        if (x == rx && z == rz && ((gh >> 10U) % 100U) < 42U) {
            const int treeHeight = 7 + static_cast<int>((gh >> 16U) % 4U);
            return {PlantKind::pine, {x, ground, z}, treeHeight, "Coastal Pine"};
        }
    }

    // Sea Oats on sandy beaches just above the tide line.
    if (ground >= kWaterY && ground <= kWaterY + 3 && (h % 100U) < 6U) {
        return {PlantKind::seaOats, {x, ground, z}, 2, "Sea Oats"};
    }

    // Sunbloom wildflowers on island grass/sandstone terraces.
    if (ground >= kWaterY + 4 && ground <= 55 && (h % 100U) < 3U) {
        return {PlantKind::sunbloom, {x, ground, z}, 1, "Sunbloom"};
    }

    // Glowing Tide Kelp rooted on the submerged lagoon bed.
    if (ground >= 10 && ground <= kWaterY - 4 && (h % 100U) < 2U) {
        const int kelpH = std::min(kWaterY - ground - 1, 2 + static_cast<int>((h >> 8U) % 3U));
        if (kelpH >= 2)
            return {PlantKind::tideKelp, {x, ground, z}, kelpH, "Tide Kelp"};
    }

    return {};
}

// Check if cell (x, y, z) belongs to a nearby Coastal Pine canopy or trunk.
std::optional<PlantAt> covering_pine(std::int64_t x, int y, std::int64_t z, bool &isTrunk) noexcept {
    isTrunk = false;
    const auto baseGx = floorDiv(x, 7);
    const auto baseGz = floorDiv(z, 7);
    for (std::int64_t dz = -1; dz <= 1; ++dz) {
        for (std::int64_t dx = -1; dx <= 1; ++dx) {
            const auto gx = baseGx + dx;
            const auto gz = baseGz + dz;
            const auto gh = hash2d(gx * 97 + 13, gz * 131 + 29);
            if (((gh >> 10U) % 100U) >= 42U)
                continue;
            const auto rx = gx * 7 + static_cast<std::int64_t>(gh % 5U) + 1;
            const auto rz = gz * 7 + static_cast<std::int64_t>((gh >> 4U) % 5U) + 1;
            if (std::abs(x - rx) > 3 || std::abs(z - rz) > 3)
                continue;
            const auto plant = rooted_plant(rx, rz);
            if (plant.kind != PlantKind::pine)
                continue;
            const int ry = static_cast<int>(plant.root.y);
            const int topY = ry + plant.height;
            if (y < ry || y > topY + 2)
                continue;
            // Slight windward lean (+1 in X on upper trunk).
            const int lean = (y >= ry + 3) ? 1 : 0;
            if (x == rx + lean && z == rz && y < topY) {
                isTrunk = true;
                return plant;
            }
            if (y >= topY - 3 && y <= topY + 1) {
                const int cx = static_cast<int>(rx) + lean;
                const int cz = static_cast<int>(rz);
                const int layer = y - (topY - 3); // 0..4
                const int radius = layer == 0 ? 2 : layer <= 2 ? 3 : layer == 3 ? 2 : 1;
                const int d2 = static_cast<int>((x - cx) * (x - cx) + (z - cz) * (z - cz));
                if (d2 <= radius * radius)
                    return plant;
            }
        }
    }
    return {};
}

// Walkable 1-voxel-stepped stair helper along a straight segment from (x0,y0,z0) to (x1,y1,z1).
void apply_stair_segment(std::int64_t x, std::int64_t z, std::int64_t x0, int y0, std::int64_t z0,
                         std::int64_t x1, int y1, std::int64_t z1, int halfWidth, MaterialId mat,
                         std::span<MaterialId> cells) noexcept {
    const float dx = static_cast<float>(x1 - x0);
    const float dz = static_cast<float>(z1 - z0);
    const float len2 = dx * dx + dz * dz;
    if (len2 < 1.F)
        return;
    const float t = ((static_cast<float>(x - x0) * dx) + (static_cast<float>(z - z0) * dz)) / len2;
    if (t < -0.02F || t > 1.02F)
        return;
    const float clampedT = std::clamp(t, 0.F, 1.F);
    const float px = static_cast<float>(x0) + dx * clampedT;
    const float pz = static_cast<float>(z0) + dz * clampedT;
    const float perp = std::hypot(static_cast<float>(x) - px, static_cast<float>(z) - pz);
    if (perp > static_cast<float>(halfWidth) + .45F)
        return;
    const int stepY = static_cast<int>(std::round(std::lerp(static_cast<float>(y0),
                                                            static_cast<float>(y1), clampedT)));
    const int bottom = std::max(0, stepY - 3);
    for (int y = bottom; y < stepY && y < kWorldHeight; ++y)
        cells[static_cast<std::size_t>(y)] = mat;
    // Clear headroom above stair steps.
    for (int y = stepY; y < std::min(kWorldHeight, stepY + 9); ++y)
        if (cells[static_cast<std::size_t>(y)] != mat)
            cells[static_cast<std::size_t>(y)] = 0;
}

// Single authoritative ray evaluator: guarantees exact parity between material() and sample_column().
struct RayResult {
    int top{};
    int navigationHeight{};
    MaterialId navigationMaterial{};
    int exteriorHeight{};
    MaterialId exteriorMaterial{};
    std::optional<ScenePlant> plant{};
};

RayResult evaluate_ray(std::int64_t x, std::int64_t z, const Palette &p,
                       std::span<MaterialId> cells) noexcept {
    const int ground = base_ground_height(x, z);
    const float fx = static_cast<float>(x);
    const float fz = static_cast<float>(z);

    // 1. Base geology & lagoon water.
    for (int y = 0; y < ground; ++y) {
        MaterialId mat = p.limestone;
        if (y >= ground - 2) {
            if (ground <= kWaterY - 1)
                mat = p.wetSand;
            else if (ground <= kWaterY + 2)
                mat = p.sand;
            else if (ground >= 42)
                mat = (y == ground - 1 && ground >= 53) ? p.coastalGrass : p.sandstone;
            else
                mat = (y == ground - 1) ? p.coastalGrass : p.sandstone;
        }
        cells[static_cast<std::size_t>(y)] = mat;
    }
    if (ground < kWaterY) {
        for (int y = ground; y < kWaterY; ++y)
            cells[static_cast<std::size_t>(y)] = p.lagoonWater;
    }

    // 2. South-West Harbor Pier, Torch Pedestal, and Harbor Signpost.
    if (x >= 73 && x <= 83 && z >= 180 && z <= 195) {
        // Timber landing platform at y=24 (walkable surface y=25).
        for (int y = 22; y < 25; ++y)
            cells[static_cast<std::size_t>(y)] = p.driftwood;
        for (int y = 25; y < 34; ++y)
            cells[static_cast<std::size_t>(y)] = 0;
        // Support pilings down to seabed at corners.
        if ((x == 73 || x == 83) && (z == 180 || z == 187 || z == 195)) {
            for (int y = 10; y < 25; ++y)
                cells[static_cast<std::size_t>(y)] = p.pineBark;
            cells[25] = p.pineBark;
            cells[26] = p.pineBark;
        }
    }
    // Stone pedestal for the Sunstone Torch at (81, 24, 183).
    if (x == kTideglassTorchCell.x && z == kTideglassTorchCell.z) {
        cells[24] = p.beaconStone;
    }
    // Harbor trail signpost at (79, 25..28, 188).
    if (x == 79 && z == 188) {
        cells[25] = p.pineBark;
        cells[26] = p.pineBark;
        cells[27] = p.driftwood;
    }
    if ((x == 78 || x == 80) && z == 188)
        cells[27] = p.driftwood;

    // 3. Central-North Tideglass Sea Arch & Beacon #1 terrace.
    {
        const float dWest = std::hypot(fx - 114.F, fz - 126.F);
        const float dEast = std::hypot(fx - 150.F, fz - 126.F);
        // Twin tapered sandstone pillars.
        if (dWest < 9.5F) {
            const int pillarTop = 42 - static_cast<int>(std::max(0.F, dWest - 5.F) * 2.2F);
            for (int y = 12; y < pillarTop; ++y)
                cells[static_cast<std::size_t>(y)] = (y >= pillarTop - 2) ? p.sandstone : p.limestone;
        }
        if (dEast < 9.5F) {
            const int pillarTop = 42 - static_cast<int>(std::max(0.F, dEast - 5.F) * 2.2F);
            for (int y = 12; y < pillarTop; ++y)
                cells[static_cast<std::size_t>(y)] = (y >= pillarTop - 2) ? p.sandstone : p.limestone;
        }
        // Sweeping natural stone sea arch spanning x=114..150, z=121..131.
        if (x >= 112 && x <= 152 && z >= 121 && z <= 131) {
            const float normX = (fx - 132.F) / 18.F; // -1 at west pillar, +1 at east pillar
            const float zFade = std::abs(fz - 126.F) / 5.F;
            if (std::abs(normX) <= 1.05F && zFade <= 1.F) {
                const float archCurve = std::max(0.F, 1.F - normX * normX);
                const int archUnder = 28 + static_cast<int>(std::round(archCurve * 9.F));
                const int archTop = 42 - static_cast<int>(std::round(zFade * zFade * 1.5F));
                for (int y = archUnder; y < archTop; ++y)
                    cells[static_cast<std::size_t>(y)] = (y >= archTop - 2) ? p.sandstone : p.limestone;
            }
        }
        // Beacon #1 carved brazier base at (132, 42, 126).
        if (std::abs(x - kTideglassBeacons[0].cell.x) <= 1 &&
            std::abs(z - kTideglassBeacons[0].cell.z) <= 1) {
            cells[42] = p.beaconStone;
        }
    }

    // Walkable causeway from Harbor Pier (83, 25, 180) -> Sandbar (102, 24, 154) -> Arch West Stair (114, 42, 126).
    apply_stair_segment(x, z, 83, 25, 180, 102, 24, 154, 2, p.driftwood, cells);
    apply_stair_segment(x, z, 102, 24, 154, 114, 42, 126, 2, p.sandstone, cells);

    // Walkable bridge from Sea Arch East (150, 42, 126) -> Lighthouse Cliff Plateau (174, 54, 96).
    apply_stair_segment(x, z, 150, 42, 126, 174, 54, 96, 2, p.sandstone, cells);

    // Secondary beach stair from East Cove (172, 24, 122) -> Cliff Plateau (182, 54, 96).
    apply_stair_segment(x, z, 172, 24, 122, 182, 54, 96, 2, p.limestone, cells);

    // 4. North-East Cliffside Glider Launch Deck at (174, 54, 90) extending SW to (165, 54, 99).
    {
        const float dx = fx - 174.F;
        const float dz = fz - 90.F;
        // Rotated coordinates along SW launch axis (-0.707, +0.707).
        const float along = (-dx + dz) * .70710678F;
        const float across = (dx + dz) * .70710678F;
        if (along >= -5.F && along <= 13.F && std::abs(across) <= 5.F) {
            for (int y = 51; y < 55; ++y)
                cells[static_cast<std::size_t>(y)] = p.driftwood;
            for (int y = 55; y < 70; ++y)
                cells[static_cast<std::size_t>(y)] = 0;
        }
    }

    // 5. Coastal Lighthouse / Observatory at (196, 54..89, 72).
    {
        const float lx = fx - 196.F;
        const float lz = fz - 72.F;
        const float r = std::hypot(lx, lz);
        // Stone plinth & base clearing (y=54..74).
        if (r <= 11.5F) {
            for (int y = 50; y < 54; ++y)
                cells[static_cast<std::size_t>(y)] = p.sandstone;
            for (int y = 54; y < 92; ++y)
                cells[static_cast<std::size_t>(y)] = 0;
        }
        // Tapered whitewashed tower body (y=54..73).
        if (r <= 6.2F) {
            for (int y = 54; y < 74; ++y) {
                const bool stripe = (y == 60 || y == 61 || y == 67 || y == 68);
                cells[static_cast<std::size_t>(y)] = stripe ? p.sandstone : p.whitePlaster;
            }
        }
        // Exterior wraparound stone staircase around the tower (radius 7.5..10.4, open sky
        // headroom all the way from plateau y=54 to viewing gallery y=74).
        if (r >= 7.4F && r <= 10.4F) {
            // Angle starts at south (+Z, angle=0) and wraps clockwise 1 full turn up to y=74.
            float angle = std::atan2(-lx, lz); // 0 at south (+Z), increases clockwise
            if (angle < 0.F)
                angle += 6.2831853F;
            const float progress = angle / 6.2831853F; // 0..1
            const int stairTop = 54 + static_cast<int>(std::round(progress * 20.F));
            for (int y = std::max(54, stairTop - 2); y < stairTop; ++y)
                cells[static_cast<std::size_t>(y)] = p.sandstone;
        }
        // Viewing gallery deck at y=74 (radius 7.4) with landing connection on SE stair arrival.
        const bool landingBridge = (lz >= 5.F && lz <= 9.5F && lx >= 0.5F && lx <= 4.5F);
        if (r <= 7.4F || landingBridge) {
            cells[73] = p.sandstone;
            cells[74] = p.sandstone;
            // Open entrance gap on the south-east where the exterior stair arrives.
            const bool southGap = (lz > 3.5F && lx >= -1.5F && lx <= 4.5F);
            if (r >= 6.4F && r <= 7.4F && !southGap)
                cells[75] = p.whitePlaster;
        }
        // Lantern room: translucent sea-glass walls (radius 4.6..5.6, y=75..82) with doorway on south.
        if (r >= 4.4F && r <= 5.6F) {
            const bool doorway = (lz > 3.5F && std::abs(lx) <= 2.F);
            for (int y = 75; y < 82; ++y) {
                if (doorway && y < 80)
                    continue;
                const bool pillar = (std::abs(lx) < 1.1F || std::abs(lz) < 1.1F);
                cells[static_cast<std::size_t>(y)] = pillar ? p.whitePlaster : p.seaGlass;
            }
        }
        // Conical sandstone observatory cap (y=82..89).
        if (r <= 6.8F) {
            const int roofHeight = 82 + static_cast<int>(std::round(std::max(0.F, 6.8F - r)));
            for (int y = 82; y < roofHeight && y < kWorldHeight; ++y)
                cells[static_cast<std::size_t>(y)] = (y >= 87) ? p.runeGlow : p.sandstone;
        }
        // Beacon #2 brazier pedestal at lantern room center (196, 75, 72).
        if (std::abs(x - kTideglassBeacons[1].cell.x) <= 1 &&
            std::abs(z - kTideglassBeacons[1].cell.z) <= 1) {
            cells[74] = p.beaconStone;
        }
    }

    // 6. North-West Sunken Sea Cave Grotto, Beacon #3, and Ancient Rune Stone (GEMINI-4-NEON).
    bool insideGrotto = false;
    int grottoNavY = 0;
    MaterialId grottoNavMat = 0;
    {
        const float gx = fx - 66.F;
        const float gz = fz - 72.F;
        const float gr = std::hypot(gx, gz);
        if (gr <= 30.F) {
            // Build rugged basalt sea-cave dome shell.
            const float domeFactor = std::max(0.F, 1.F - (gr / 30.F) * (gr / 30.F));
            const int domeTop = std::max(ground, 18 + static_cast<int>(std::round(domeFactor * 30.F)));
            for (int y = 0; y < domeTop && y < kWorldHeight; ++y) {
                if (cells[static_cast<std::size_t>(y)] == 0 || cells[static_cast<std::size_t>(y)] == p.lagoonWater)
                    cells[static_cast<std::size_t>(y)] = (y >= domeTop - 2 && domeTop > 36)
                                                             ? p.coastalGrass
                                                             : p.basalt;
                else if (gr < 26.F && y >= 14)
                    cells[static_cast<std::size_t>(y)] = p.basalt;
            }

            // Carve hollow cavern chamber (radius < 20).
            if (gr < 20.F) {
                insideGrotto = true;
                const float vault = std::max(0.F, 1.F - (gr / 20.F) * (gr / 20.F));
                const int ceiling = 26 + static_cast<int>(std::round(vault * 14.F));
                // Inner dry shrine shelf on NW side (x=54..74, z=58..78), stepped smoothly from water.
                int floorY = 14;
                if (x >= 53 && x <= 75 && z >= 57 && z <= 79) {
                    floorY = 25;
                } else if (x >= 55 && x <= 77 && z >= 79 && z <= 84) {
                    // Walkable 1-voxel steps leading out of shallow water onto the shrine terrace.
                    floorY = 25 - static_cast<int>(z - 79);
                } else if (gr < 18.F) {
                    floorY = 14 + static_cast<int>(smoothstep(10.F, 18.F, gr) * 4.F);
                }
                for (int y = floorY; y < ceiling; ++y) {
                    cells[static_cast<std::size_t>(y)] = (y < kWaterY) ? p.lagoonWater : 0;
                }
                for (int y = std::max(0, floorY - 3); y < floorY; ++y)
                    cells[static_cast<std::size_t>(y)] = (floorY >= 24) ? p.basalt : p.wetSand;
                grottoNavY = std::max(floorY, kWaterY);
                grottoNavMat = floorY >= kWaterY ? p.basalt : p.lagoonWater;
            }

            // Wide sunlit south sea-mouth entrance (x=58..74, z=84..106) so players can swim or wade in.
            if (x >= 58 && x <= 74 && z >= 84 && z <= 106) {
                const float mx = std::abs(fx - 66.F) / 8.F;
                const int archCeiling = 33 - static_cast<int>(std::round(mx * mx * 8.F));
                for (int y = 16; y < archCeiling; ++y)
                    cells[static_cast<std::size_t>(y)] = (y < kWaterY) ? p.lagoonWater : 0;
                if (archCeiling > kWaterY) {
                    insideGrotto = true;
                    grottoNavY = kWaterY;
                    grottoNavMat = p.lagoonWater;
                }
            }

            // Submerged east dive tunnel (x=82..100, z=68..76, y=13..20 — completely below water!).
            if (x >= 82 && x <= 100 && z >= 68 && z <= 76) {
                for (int y = 13; y < 20; ++y)
                    cells[static_cast<std::size_t>(y)] = p.lagoonWater;
            }

            // Beacon #3 pedestal inside grotto at (70, 25, 74).
            if (std::abs(x - kTideglassBeacons[2].cell.x) <= 1 &&
                std::abs(z - kTideglassBeacons[2].cell.z) <= 1) {
                cells[25] = p.beaconStone;
            }

            // Easter Egg: Ancient Rune Stone monolith at (58..60, 26..32, 64..66) with glowing rune face!
            if (x >= kTideglassRuneCell.x - 1 && x <= kTideglassRuneCell.x + 1 &&
                z >= kTideglassRuneCell.z - 1 && z <= kTideglassRuneCell.z + 1) {
                for (int y = 25; y <= 32; ++y) {
                    const bool frontFace = (z == kTideglassRuneCell.z + 1);
                    const bool runePixel =
                        frontFace &&
                        ((y == 30 && x == kTideglassRuneCell.x) ||
                         (y == 29 && (x == kTideglassRuneCell.x - 1 || x == kTideglassRuneCell.x + 1)) ||
                         (y == 28 && x == kTideglassRuneCell.x) ||
                         (y == 27 && (x == kTideglassRuneCell.x - 1 || x == kTideglassRuneCell.x + 1)));
                    cells[static_cast<std::size_t>(y)] = runePixel ? p.runeGlow : p.basalt;
                }
                // Stepped stone altar base.
                cells[25] = p.beaconStone;
            }
        }
    }

    // 7. Entity-backed coastal flora (roots + overhanging Coastal Pine crowns).
    std::optional<ScenePlant> plantRoot;
    const auto localPlant = rooted_plant(x, z);
    if (localPlant.kind != PlantKind::none) {
        const int ry = static_cast<int>(localPlant.root.y);
        if (localPlant.kind == PlantKind::seaOats) {
            for (int y = ry; y < ry + localPlant.height && y < kWorldHeight; ++y)
                cells[static_cast<std::size_t>(y)] = p.seaOats;
            plantRoot = ScenePlant{localPlant.root, localPlant.name};
        } else if (localPlant.kind == PlantKind::sunbloom) {
            if (ry < kWorldHeight)
                cells[static_cast<std::size_t>(ry)] = p.sunbloom;
            plantRoot = ScenePlant{localPlant.root, localPlant.name};
        } else if (localPlant.kind == PlantKind::tideKelp) {
            for (int y = ry; y < ry + localPlant.height && y < kWaterY; ++y)
                cells[static_cast<std::size_t>(y)] = p.tideKelp;
            plantRoot = ScenePlant{localPlant.root, localPlant.name};
        } else if (localPlant.kind == PlantKind::pine) {
            plantRoot = ScenePlant{localPlant.root, localPlant.name};
        }
    }

    // Apply any Coastal Pine trunk/canopy intersecting this ray (including overhangs from neighbors).
    for (int y = kWaterY + 1; y < 72; ++y) {
        bool trunk = false;
        if (covering_pine(x, y, z, trunk)) {
            if (cells[static_cast<std::size_t>(y)] == 0)
                cells[static_cast<std::size_t>(y)] = trunk ? p.pineBark : p.pineNeedles;
        }
    }

    // Compute exact ray top and exterior/navigation surface summaries.
    int top = 0;
    for (int y = kWorldHeight - 1; y >= 0; --y) {
        if (cells[static_cast<std::size_t>(y)] != 0) {
            top = y + 1;
            break;
        }
    }
    const int extHeight = top;
    const MaterialId extMat = top > 0 ? cells[static_cast<std::size_t>(top - 1)] : p.lagoonWater;

    int navHeight = extHeight;
    MaterialId navMat = extMat;
    if (insideGrotto) {
        // Navigation view peers beneath the Sea Cave roof so the Map/Minimap shows
        // the hidden lagoon grotto & shrine rather than a solid roof cap.
        navHeight = grottoNavY;
        navMat = grottoNavMat;
    }

    return {top, navHeight, navMat, extHeight, extMat, plantRoot};
}

// Coastal wildlife voxel models (used by SceneResident).
constexpr std::array<SceneBox, 5> kTurtleModel{{
    {{0.F, .16F, 0.F}, {.46F, .18F, .56F}, {.21F, .45F, .31F, 1.F}, 0},       // Shell
    {{0.F, .14F, .36F}, {.16F, .14F, .20F}, {.34F, .56F, .38F, 1.F}, 0},      // Head
    {{-.30F, .11F, .16F}, {.22F, .07F, .16F}, {.31F, .52F, .36F, 1.F}, 1},    // Left flipper
    {{.30F, .11F, .16F}, {.22F, .07F, .16F}, {.31F, .52F, .36F, 1.F}, -1},    // Right flipper
    {{0.F, .12F, -.32F}, {.18F, .06F, .14F}, {.31F, .52F, .36F, 1.F}, 0},     // Tail
}};

constexpr std::array<SceneBox, 3> kParrotfishModel{{
    {{0.F, .14F, 0.F}, {.14F, .18F, .40F}, {.18F, .78F, .84F, 1.F}, 0},       // Turquoise body
    {{0.F, .16F, .18F}, {.12F, .14F, .12F}, {.95F, .62F, .28F, 1.F}, 0},      // Coral face
    {{0.F, .14F, -.26F}, {.06F, .20F, .14F}, {.95F, .79F, .30F, 1.F}, 1},     // Gold tail fin
}};

constexpr std::array<SceneBox, 5> kPuffinModel{{
    {{0.F, .24F, 0.F}, {.22F, .28F, .24F}, {.15F, .16F, .19F, 1.F}, 0},       // Dark back
    {{0.F, .22F, .08F}, {.18F, .22F, .12F}, {.94F, .94F, .92F, 1.F}, 0},      // White chest
    {{0.F, .42F, .05F}, {.16F, .15F, .16F}, {.15F, .16F, .19F, 1.F}, 0},      // Head
    {{0.F, .41F, .17F}, {.08F, .09F, .12F}, {.95F, .47F, .16F, 1.F}, 0},      // Bright orange beak
    {{0.F, .06F, 0.F}, {.16F, .10F, .10F}, {.92F, .48F, .18F, 1.F}, 1},       // Webbed feet
}};

class TideglassAtollProvider final : public WorldSceneProvider {
  public:
    TideglassAtollProvider() {
        const auto cell_box = [](CellCoord lo, CellCoord hi) {
            return Aabb{
                Vec3{static_cast<float>(lo.x), static_cast<float>(lo.y), static_cast<float>(lo.z)} *
                    kWorldVoxelSize,
                Vec3{static_cast<float>(hi.x), static_cast<float>(hi.y), static_cast<float>(hi.z)} *
                    kWorldVoxelSize};
        };

        // Inspectable signs (including the GEMINI-4-NEON Ancient Rune Stone easter egg!).
        signs_.push_back({{"Harbor Sign", cell_box({78, 25, 188}, {81, 29, 189})},
                          "3 Beacons: Arch, Lighthouse, Sea Cave  |  Glider on NE Cliff"});
        signs_.push_back({{kTideglassRuneName,
                           cell_box({kTideglassRuneCell.x - 1, 25, kTideglassRuneCell.z - 1},
                                    {kTideglassRuneCell.x + 2, 33, kTideglassRuneCell.z + 2})},
                          kTideglassRuneInscription});

        // Inspectable beacon pedestals.
        for (const auto &beacon : kTideglassBeacons) {
            objects_.push_back(
                {beacon.name, cell_box({beacon.cell.x - 1, beacon.cell.y - 1, beacon.cell.z - 1},
                                       {beacon.cell.x + 2, beacon.cell.y + 3, beacon.cell.z + 2})});
        }

        // Landmarks for Map & Minimap.
        landmarks_ = {
            {"Tideglass Atoll", "Harbor Cove", kTideglassSpawn, {}},
            {"Tideglass Atoll", "Sea Arch", kTideglassBeacons[0].world_position(), {}},
            {"Tideglass Atoll", "Lighthouse", kTideglassBeacons[1].world_position(), {}},
            {"Tideglass Atoll", "Sea Cave", kTideglassBeacons[2].world_position(), {}},
            {"Tideglass Atoll",
             "Glider Ramp",
             Vec3{static_cast<float>(kTideglassGliderCell.x),
                  static_cast<float>(kTideglassGliderCell.y),
                  static_cast<float>(kTideglassGliderCell.z)} *
                 kWorldVoxelSize,
             {}},
        };

        // Resident coastal wildlife with entity identity.
        residents_ = {
            {"Lagoon Turtle", {128, kWaterY - 2, 140}, {136, kWaterY - 2, 114}, .32F, .26F,
             kTurtleModel, false, 720, 120, 0.F, .55F, 180, 260, 48, false},
            {"Lagoon Turtle", {104, kWaterY - 2, 122}, {122, kWaterY - 2, 102}, .32F, .26F,
             kTurtleModel, false, 680, 100, 0.F, .45F, 140, 220, 48, false},
            {"Reef Parrotfish", {86, kWaterY - 3, 102}, {74, kWaterY - 3, 94}, .22F, .24F,
             kParrotfishModel, false, 440, 60, 0.F, 0.F, 0, 0, 32, false},
            {"Reef Parrotfish", {142, kWaterY - 3, 142}, {154, kWaterY - 3, 134}, .22F, .24F,
             kParrotfishModel, false, 420, 60, 0.F, 0.F, 0, 0, 32, false},
            {"Atoll Puffin", {74, 25, 194}, {82, 25, 190}, .20F, .48F, kPuffinModel, false, 360,
             140, .14F, 0.F, 0, 0, 26, false},
            {"Atoll Puffin", {186, 54, 84}, {198, 54, 86}, .20F, .48F, kPuffinModel, false, 380,
             160, .14F, 0.F, 0, 0, 26, false},
        };

        // Ambient coastal surf sound sources around the cove and sea arch.
        shoreSounds_ = {
            SoundSource{9101U,
                        {88.F * kWorldVoxelSize, 22.F * kWorldVoxelSize, 174.F * kWorldVoxelSize},
                        SoundCue::shore, .70F},
            SoundSource{9102U,
                        {132.F * kWorldVoxelSize, 22.F * kWorldVoxelSize, 126.F * kWorldVoxelSize},
                        SoundCue::shore, .85F},
            SoundSource{9103U,
                        {66.F * kWorldVoxelSize, 22.F * kWorldVoxelSize, 96.F * kWorldVoxelSize},
                        SoundCue::shore, .65F},
        };
    }

    [[nodiscard]] WorldBounds bounds() const noexcept override { return kTideglassBounds; }
    [[nodiscard]] SceneBiome biome() const noexcept override {
        return {"tideglass-atoll", "Tideglass Atoll"};
    }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override {
        return palette_.registry;
    }
    [[nodiscard]] Vec3 spawn() const noexcept override { return kTideglassSpawn; }
    [[nodiscard]] bool includes_exterior_shell() const noexcept override { return true; }
    [[nodiscard]] std::size_t plant_capacity() const noexcept override { return kPlantCapacity; }
    [[nodiscard]] MaterialId deep_material() const noexcept override { return palette_.limestone; }
    [[nodiscard]] TerrainPresentation terrain_presentation() const noexcept override {
        return {256, true};
    }
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept override {
        // Warm golden afternoon coastal sunlight over turquoise water.
        return 16.4F;
    }
    [[nodiscard]] AtmosphereLighting atmosphere_lighting() const noexcept override {
        return {.ambientGain = 1.05F, .keyGain = 1.14F, .skyGain = 1.08F};
    }

    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                  std::span<MaterialId> cells) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        const auto ray = evaluate_ray(x, z, palette_, cells);
        return {ray.top, ray.plant};
    }

    [[nodiscard]] MaterialId material(CellCoord cell) const override {
        if (!bounds().contains(cell))
            return 0;
        std::array<MaterialId, kWorldHeight> ray{};
        (void)evaluate_ray(cell.x, cell.z, palette_, ray);
        return ray[static_cast<std::size_t>(cell.y)];
    }

    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x,
                                                    std::int64_t z) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        std::array<MaterialId, kWorldHeight> ray{};
        const auto res = evaluate_ray(x, z, palette_, ray);
        return {res.navigationHeight, palette_.registry[res.navigationMaterial].color};
    }

    [[nodiscard]] DistantSurface exterior_surface(std::int64_t x,
                                                  std::int64_t z) const override {
        if (!bounds().contains({x, 0, z}))
            return {};
        std::array<MaterialId, kWorldHeight> ray{};
        const auto res = evaluate_ray(x, z, palette_, ray);
        return {res.exteriorHeight, palette_.registry[res.exteriorMaterial].color};
    }

    [[nodiscard]] int ground_height(std::int64_t x, std::int64_t z) const override {
        return navigation_surface(x, z).height;
    }

    [[nodiscard]] std::optional<CellCoord> plant_owner(CellCoord cell,
                                                       MaterialId id) const override {
        if (!bounds().contains(cell))
            return {};
        if (id == palette_.seaOats || id == palette_.sunbloom || id == palette_.tideKelp) {
            const auto plant = rooted_plant(cell.x, cell.z);
            if (plant.kind != PlantKind::none)
                return plant.root;
            return {};
        }
        if (id == palette_.pineBark || id == palette_.pineNeedles) {
            bool trunk = false;
            if (const auto pine = covering_pine(cell.x, static_cast<int>(cell.y), cell.z, trunk))
                return pine->root;
        }
        return {};
    }

    [[nodiscard]] SoundCue step_sound(MaterialId id) const noexcept override {
        if (id == palette_.driftwood || id == palette_.pineBark)
            return SoundCue::wood;
        if (id == palette_.sand || id == palette_.wetSand)
            return SoundCue::dirt;
        if (id == palette_.coastalGrass)
            return SoundCue::grass;
        if (id == palette_.lagoonWater)
            return SoundCue::wet;
        return SoundCue::gravel;
    }

    [[nodiscard]] std::span<const SoundSource> shore_sounds() const noexcept override {
        return shoreSounds_;
    }
    [[nodiscard]] std::span<const SceneObject> objects() const noexcept override {
        return objects_;
    }
    [[nodiscard]] std::span<const SceneSign> signs() const noexcept override { return signs_; }
    [[nodiscard]] std::span<const SceneResident> residents() const noexcept override {
        return residents_;
    }
    [[nodiscard]] std::span<const SceneLandmark> landmarks() const noexcept override {
        return landmarks_;
    }

  private:
    Palette palette_;
    std::vector<SceneObject> objects_;
    std::vector<SceneSign> signs_;
    std::vector<SceneResident> residents_;
    std::vector<SceneLandmark> landmarks_;
    std::vector<SoundSource> shoreSounds_;
};

} // namespace

std::shared_ptr<const birch::WorldSceneProvider> tideglass_atoll() {
    static const auto instance = std::make_shared<TideglassAtollProvider>();
    return instance;
}

birch::LightingVolume tideglass_lighting(birch::Vec3 eye,
                                         std::array<bool, 3> beaconsLit) noexcept {
    using namespace birch;
    // Slot 0: Luminous cyan-gold glow radiating from the Ancient Rune Stone inside the Sea Cave.
    const Vec3 runePos =
        Vec3{static_cast<float>(kTideglassRuneCell.x) + .5F,
             static_cast<float>(kTideglassRuneCell.y) + 3.5F,
             static_cast<float>(kTideglassRuneCell.z) + 1.4F} *
        kWorldVoxelSize;
    const PointLight runeLight{runePos, 11.5F, {.35F, 1.35F, 1.25F}};

    // Slot 1: Warm amber glow from the nearest ignited Signal Beacon (or dim ember on Grotto beacon).
    PointLight beaconLight{kTideglassBeacons[2].world_position() + Vec3{0.F, .9F, 0.F}, 6.5F,
                           {.45F, .30F, .14F}};
    float bestDistance2 = 1.e12F;
    for (std::size_t i = 0; i < kTideglassBeacons.size(); ++i) {
        if (!beaconsLit[i])
            continue;
        const Vec3 pos = kTideglassBeacons[i].world_position() + Vec3{0.F, 1.15F, 0.F};
        const float d2 = lengthSquared(eye - pos);
        if (d2 < bestDistance2) {
            bestDistance2 = d2;
            beaconLight = {pos, 18.F, {2.10F, 1.32F, .52F}};
        }
    }

    return {
        .bounds = {Vec3{0.F, 0.F, 0.F},
                   Vec3{256.F, 128.F, 256.F} * kWorldVoxelSize},
        .ambient = 1.F,
        .lights = {runeLight, beaconLight},
    };
}

} // namespace birch_demo
