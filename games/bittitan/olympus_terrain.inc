namespace {
// Shared column boundaries give the pilot one-third metre voxels at the brink
// and keep every transition to a wider tread continuous across tile seams.
constexpr int olympusTile = 24;
constexpr std::array olympusRadii{
    0.F,    8.F,    32.F,   80.F,  176.F, 320.F, 512.F, 752.F, Arena::olympusExtent,
    2816.F, 4608.F, 6400.F, 8192.F};
constexpr int halfTiles = static_cast<int>(olympusRadii.size()) - 1;
constexpr int olympusWidth = 2 * halfTiles * olympusTile;
constexpr auto olympusAxis = [] {
    std::array<float, olympusWidth + 1> axis{};
    constexpr int middle = olympusWidth / 2;
    for (int i = 1; i <= middle; ++i) {
        const int tile = (i - 1) / olympusTile;
        const float t = static_cast<float>(i - tile * olympusTile) / olympusTile;
        axis[middle + i] = std::lerp(olympusRadii[tile], olympusRadii[tile + 1], t);
        axis[middle - i] = -axis[middle + i];
    }
    return axis;
}();
static_assert(olympusAxis[olympusWidth / 2 + 8 * olympusTile] == Arena::olympusExtent);
static_assert(olympusAxis.back() == 8192.F);

float basalt_noise(float x, float z, float period) {
    x /= period;
    z /= period;
    const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
    const auto sample = [](int a, int b) {
        const auto key =
            static_cast<unsigned>(a) * 73856093u ^ static_cast<unsigned>(b) * 19349663u;
        return (scramble(key + 7147u) & 65535u) / 32768.F - 1.F;
    };
    const float u = smooth(0, 1, x - static_cast<float>(ix));
    const float v = smooth(0, 1, z - static_cast<float>(iz));
    return std::lerp(std::lerp(sample(ix, iz), sample(ix + 1, iz), u),
                     std::lerp(sample(ix, iz + 1), sample(ix + 1, iz + 1), u), v);
}

float basalt_height(float x, float z) {
    const float distance = std::max(std::abs(x), std::abs(z));
    const float folds = basalt_noise(x, z, 226);
    const float seams = basalt_noise(x + 23, z, 63);
    const float fractures = basalt_noise(x, z + 91, 21);
    const float grain = basalt_noise(x + 61, z, 7);
    const float warp = 45 * folds + 18 * seams + 6 * fractures;
    const float u = x + warp, v = z + 38 * basalt_noise(x, z, 137) + 12 * seams;

    // The main gorge forks around a chain of eroded spires. Their narrow
    // upper faces sit above the lower dust layer, with a wide volcanic apron.
    const float ravine = u - 120 - .28F * v + 90 * std::sin(v * .006F);
    float floor = 135 + 380 * smooth(20, 530, std::abs(ravine)) + 90 * folds + 26 * seams;
    floor -= 145 * smooth(200, 0, std::abs(ravine)) * smooth(-150, -500, z);
    const auto spire = [&](float cx, float cz, float width, float depth, float summit, float tilt) {
        const float a = (u - cx) / width, b = (v - cz) / depth;
        const float r = std::hypot(a + tilt * b, b);
        const float shoulder = smooth(2.2F, .36F, r);
        const float cap = smooth(1.F, .12F, r + .10F * fractures + .14F * seams);
        const float peak = summit * (.51F * shoulder + .49F * cap) + 42 * seams + 24 * fractures;
        floor = std::max(floor, peak);
    };
    spire(340, -330, 89, 105, 815, .55F);
    spire(255, -410, 54, 52, 776, -.4F);
    spire(535, -590, 168, 94, 945, -.6F);
    spire(175, -760, 73, 144, 771, .65F);
    spire(-50, -682, 68, 108, 655, -.3F);
    spire(-460, -800, 245, 150, 724, .7F);
    spire(815, -890, 135, 155, 695, .3F);
    floor += 17 * fractures + 7 * grain;

    // The headland turns away on the left. On the right, successive faults
    // push out into the gorge, exposing the full thickness of the lava beds.
    const float retreat = smooth(0, 84, std::abs(x));
    const float buttress = smooth(-15, -320, x);
    const float fault = 40 * basalt_noise(x, 51, 82) + 13 * basalt_noise(x, 0, 19);
    const float lip = 1.35F + retreat * fault + buttress * (370 + 80 * std::sin(x * .015F)) -
                      255 * smooth(0, 385, x);
    const float drop = -z - lip;
    const float summit = 1110 + retreat * (35 * folds + 13 * seams + 6 * fractures) -
                         230 * buttress - 205 * smooth(150, 680, x) + 77 * smooth(120, 630, z);
    const float distanceToFoot = drop + 13 * fractures + 5 * grain;
    const float cliff = 1 - .24F * smooth(0, 36, drop) - .19F * smooth(30, 108, distanceToFoot) -
                        .34F * smooth(95, 211, drop) - .23F * smooth(195, 338, distanceToFoot);
    const float crest = std::lerp(floor, summit, cliff);
    // Offsets along the tilted lava beds leave broken ledges on the face.
    // Keep the brow of the cliff walkable, including the pilot's footing.
    const float bed = crest + .04F * x + .02F * z + 6 * seams;
    const float layered = crest + 7 * std::sin(.118F * bed) + .5F * std::sin(.32F * bed);
    const float wall = std::lerp(crest, layered, smooth(1, 40, drop) * smooth(0, .25F, cliff));
    // Cut a diagonal, narrow spur into the brow. The shelf projects farther
    // to the pilot's right, where thick slabs break off toward the gorge.
    const float r = std::hypot(x, z);
    const float edge = 1.16F - .76F * x + .32F * basalt_noise(x, z, 2.8F);
    const float plunge = std::max(0.F, -z - edge);
    const float spur = 1110 - 16 * plunge - 55 * smooth(0, 6, plunge);
    const float nearFace = std::lerp(wall, spur, smooth(14, 5, r));
    const float flake = basalt_noise(x + 16, z - 7, 1.2F);
    const float rubble = (.13F * flake + .28F * smooth(.44F, .90F, flake)) * smooth(.75F, 2, r);
    const float rock = nearFace + rubble * smooth(28, 10, r);
    const float local = std::clamp(rock, 0.F, 1200.F);

    // The outlying ridges fall away toward the apparent planetary horizon.
    // Their height here is relative to the gorge, not the Martian datum.
    const float distant = 500 + 255 * basalt_noise(x, z, 820) +
                          162 * basalt_noise(x + 420, z, 410) + 83 * folds + 25 * seams -
                          .15F * (distance - 1024);
    return std::lerp(local, distant, smooth(900, 2010, distance));
}

// Small basalt shelves use the same columns as the surrounding landscape.
// Scatter broken flows in groups, leaving the pilot's footing and path clear.
int rim_blocks(float x, float z, float ground) {
    if (ground < 1109.6F || std::hypot(x, z) < 1.F)
        return 0;
    struct Shelf {
        float x, z, width, depth;
        int rise;
    };
    constexpr std::array shelves{
        Shelf{-3.66F, -2.36F, 1.34F, .83F, 3}, Shelf{-2.6F, -2.15F, .68F, .68F, 2},
        Shelf{-1.61F, -1.66F, .66F, .46F, 1},  Shelf{-4.66F, -1.83F, 1.2F, 1.34F, 2},
        Shelf{-6.33F, -3.16F, 1.66F, .9F, 4},  Shelf{2.17F, 1.16F, .83F, .66F, 2}};
    int blocks = 0;
    for (auto s : shelves) {
        const float d = std::max(std::abs(x - s.x) / s.width, std::abs(z - s.z) / s.depth);
        if (d < 1.F)
            blocks = std::max(blocks, s.rise - static_cast<int>(d * 1.6F));
    }
    const float wear = basalt_noise(x, z, 1.3F);
    if (blocks == 0 && wear > .5F && std::abs(x) > .8F)
        return 1;
    return blocks;
}

struct OlympusColumn {
    bool basalt{};
    float tone{};
};

OlympusColumn surface_at(float x, float z, int rubble) {
    const float oxide = basalt_noise(x + 13, z, 24);
    const float crystals = basalt_noise(x, z, 2.7F);
    const float weathering = basalt_noise(x, z, 74);
    const float grain = basalt_noise(x + 11, z, .8F);
    const float outcrop = .52F * oxide + .38F * weathering + .1F * crystals;
    const bool rock = rubble > 0 || outcrop < -.35F;
    const float tint = .94F + .12F * oxide + .1F * crystals + .05F * grain;
    return {rock, tint};
}

float cell_middle(int i) {
    return .5F * (olympusAxis[i] + olympusAxis[i + 1]);
}
} // namespace

float Arena::olympus_height(float x, float z) const {
    const auto locate = [](float p) {
        const auto it = std::upper_bound(olympusAxis.begin(), olympusAxis.end(), p);
        return std::clamp(static_cast<int>(it - olympusAxis.begin()) - 1, 0, olympusWidth - 1);
    };
    return heights_[locate(z) * olympusWidth + locate(x)];
}

void Arena::build_olympus() {
    const bool render = layout_ != Layout::olympusHost;
    constexpr int n = olympusTile;
    constexpr int size = olympusWidth * olympusWidth;
    heights_.resize(size);
    std::vector<OlympusColumn> surfaces(size);
    for (int j = 0; j < olympusWidth; ++j) {
        for (int i = 0; i < olympusWidth; ++i) {
            const float x = cell_middle(i), z = cell_middle(j);
            const float extentFromRim = std::max(std::abs(x), std::abs(z));
            const float base = basalt_height(x, z);
            const int rubble = extentFromRim < 8.F ? rim_blocks(x, z, base) : 0;
            const int k = j * olympusWidth + i;
            // Near the lip one step is within the pilot's stair height. Beyond
            // the playable area larger benches keep the distant ridges legible.
            const float step = extentFromRim < 32.F ? 1.F / 3 : extentFromRim < 320.F ? 1.F : 4.F;
            heights_[k] = step * std::round(base / step) + static_cast<float>(rubble) / 3;
            // Excavated space behind each team's protected cross-deck entrance.
            for (size_t lane = 0; lane < olympus::approaches.size(); ++lane) {
                const auto &a = olympus::approaches[lane];
                if (x >= a.west - 26 && x <= a.east + 26 && std::abs(z - a.lane) < 12)
                    heights_[k] = std::min(heights_[k], olympus::objectives[lane].y - 7.F);
            }
            if (render)
                surfaces[k] = surface_at(x, z, rubble);
        }
    }
    // Count exposed faces once. This avoids relocating the entire terrain when
    // the first uncovered side would otherwise grow the terrain vertex buffer.
    size_t faces = size;
    for (int j = 0; j < olympusWidth; ++j)
        for (int i = 0; i < olympusWidth; ++i) {
            const int k = j * olympusWidth + i;
            if (i && heights_[k] != heights_[k - 1])
                ++faces;
            if (j && heights_[k] != heights_[k - olympusWidth])
                ++faces;
        }
    if (render)
        geometry_.vertices.reserve(faces * 6);
    for (int iz = -halfTiles; iz < halfTiles; ++iz) {
        for (int ix = -halfTiles; ix < halfTiles; ++ix) {
            const int baseX = (ix + halfTiles) * n, baseZ = (iz + halfTiles) * n;
            const bool playable = ix >= -8 && ix < 8 && iz >= -8 && iz < 8;
            if (!render && !playable)
                continue;
            birch::SectionMesh tile{};
            tile.section = {ix, 0, iz};
            tile.revision = 1;
            const auto begin = geometry_.vertices.size();
            for (int j = baseZ; j < baseZ + n; ++j) {
                for (int i = baseX; i < baseX + n; ++i) {
                    const int index = j * olympusWidth + i;
                    const float y = heights_[index];
                    const auto surface = surfaces[index];
                    const float x0 = olympusAxis[i], x1 = olympusAxis[i + 1];
                    const float z0 = olympusAxis[j], z1 = olympusAxis[j + 1];
                    const bool textured =
                        std::max(std::abs(cell_middle(i)), std::abs(cell_middle(j))) < 250.F;
                    // A neighbor can shade this tread even when its column belongs
                    // to another tile. The height samples are shared at every seam.
                    const auto neighbor = [&](int x, int z) {
                        if (x < 0 || z < 0 || x >= olympusWidth || z >= olympusWidth)
                            return y;
                        return heights_[z * olympusWidth + x];
                    };
                    const float west = neighbor(i - 1, j), east = neighbor(i + 1, j);
                    const float north = neighbor(i, j - 1), south = neighbor(i, j + 1);
                    const auto shade = [&](float a, float b) {
                        const float scale = std::max(x1 - x0, z1 - z0);
                        return 1.F - .16F * smooth(0, scale, a - y) -
                               .16F * smooth(0, scale, b - y);
                    };
                    const auto face = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, bool rock,
                                          Color color, std::array<float, 4> shades) {
                        if (playable) {
                            const auto first = static_cast<unsigned>(tile.collisionVertices.size());
                            tile.collisionVertices.insert(tile.collisionVertices.end(),
                                                          {a, b, c, d});
                            tile.collisionIndices.insert(
                                tile.collisionIndices.end(),
                                {first, first + 1, first + 2, first, first + 2, first + 3});
                        }
                        if (!render)
                            return;
                        const std::array positions{a, b, c, d};
                        for (int corner : {0, 1, 2, 0, 2, 3}) {
                            const float occlusion = shades[corner];
                            const auto direction =
                                textured ? olympus::terrain_face(normal, rock, occlusion) : normal;
                            geometry_.vertices.push_back({positions[corner], direction,
                                                          tone(color, occlusion * surface.tone)});
                        }
                    };
                    const Color top =
                        surface.basalt ? Color{.42F, .25F, .23F} : Color{.77F, .39F, .25F};
                    face({x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}, {0, 1, 0},
                         surface.basalt, top,
                         {shade(west, north), shade(west, south), shade(east, south),
                          shade(east, north)});
                    const auto wall = [&](float low, Vec3 a, Vec3 b, Vec3 normal) {
                        if (low >= y)
                            return;
                        // The higher column exclusively owns the exposed side.
                        // Color changes follow a continuous tilted volcanic bed.
                        const float bed = y + .044F * a.x + .019F * a.z;
                        const float stripe = .5F + .5F * std::sin(bed * .15F);
                        const bool rock = y - low > .67F || surface.basalt;
                        const Color side =
                            rock ? mix_color({.34F, .19F, .17F}, {.52F, .285F, .24F}, stripe)
                                 : Color{.69F, .34F, .21F};
                        const float foot = .82F - .15F * smooth(0, 10, y - low);
                        face(a, b, {b.x, low, b.z}, {a.x, low, a.z}, normal, rock, side,
                             {1.F, 1.F, foot, foot});
                    };
                    wall(west, {x0, y, z1}, {x0, y, z0}, {-1, 0, 0});
                    wall(east, {x1, y, z0}, {x1, y, z1}, {1, 0, 0});
                    wall(north, {x0, y, z0}, {x1, y, z0}, {0, 0, -1});
                    wall(south, {x1, y, z1}, {x0, y, z1}, {0, 0, 1});
                }
            }
            if (playable && !physics_.set_section_mesh(tile))
                throw std::runtime_error("Olympus terrain collision failed");
            if (render)
                push_mountain_section(geometry_, sections_, begin);
        }
    }
}
