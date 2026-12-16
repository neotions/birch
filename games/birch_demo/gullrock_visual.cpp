#include "gullrock_visual.hpp"
#include "gullrock_light.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace birch_demo::gullrock {
namespace {
using namespace birch;
using Mesh = std::vector<DrawVertex>;
constexpr Vec3 up{0, 1, 0};
constexpr float turn = 2.F * std::numbers::pi_v<float>;

void triangle(Mesh &out, Vec3 a, Vec3 b, Vec3 c, Vec3 normal, Color ca, Color cb, Color cc) {
    out.push_back({a, normal, ca});
    out.push_back({b, normal, cb});
    out.push_back({c, normal, cc});
}

void quad(Mesh &out, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, Color start, Color end) {
    triangle(out, a, b, c, normal, start, start, end);
    triangle(out, a, c, d, normal, start, end, end);
}

float unit(unsigned value) {
    return static_cast<float>(value & 255U) / 255.F;
}

// Sample the authored, immutable island once. Roots stay on the same voxel
// when the camera moves and no ground queries are needed while drawing.
std::vector<Tuft> meadow() {
    std::vector<Tuft> plants;
    for (unsigned i = 0; i < 224; ++i) {
        for (unsigned j = 0; j < 224; ++j) {
            const auto seed = static_cast<unsigned>(CellHash::mix(i * 224U + j));
            const float x = 92.F + (static_cast<float>(i) + unit(seed)) * .70F;
            const float z = 92.F + (static_cast<float>(j) + unit(seed >> 8)) * .70F;
            const float patch = .5F + .25F * (std::sin(x * .63F + z * .17F) + std::cos(z * .85F));
            if (unit(seed >> 16) > .34F + .64F * patch)
                continue;
            const float h = grass_height(x, z);
            if (h <= 0)
                continue;
            const float height = .36F + .54F * patch + .35F * unit(seed >> 24);
            plants.push_back({{x, h - .045F, z}, height, x * .64F + z * .83F, seed});
        }
    }
    return plants;
}

// A stalk is made of solid, overlapping voxel steps. Each step retains its
// square cross-section and world-space face normals as the wind shifts it.
void block(Mesh &out, Vec3 base, float width, float height, Color color,
           const Vec3 *eye = nullptr) {
    const Vec3 x{width * .5F, 0, 0}, z{0, 0, width * .5F}, y = up * height;
    const auto a = base - x - z, b = base + x - z, c = base + x + z, d = base - x + z;
    // Distant opaque blocks hide their own back faces. Skip those vertices
    // before upload. Keep all six faces up close where the camera can clip a stalk.
    if (!eye || eye->z < a.z)
        quad(out, a, b, b + y, a + y, {0, 0, -1}, color, color);
    if (!eye || eye->x > c.x)
        quad(out, b, c, c + y, b + y, {1, 0, 0}, color, color);
    if (!eye || eye->z > c.z)
        quad(out, c, d, d + y, c + y, {0, 0, 1}, color, color);
    if (!eye || eye->x < a.x)
        quad(out, d, a, a + y, d + y, {-1, 0, 0}, color, color);
    if (!eye || eye->y < base.y)
        quad(out, a, b, c, d, -up, color, color);
    if (!eye || eye->y > base.y + height)
        quad(out, a + y, d + y, c + y, b + y, up, color, color);
}

} // namespace

void append_grass(Mesh &out, std::span<const Tuft> plants, const WeatherSample &weather, Vec3 eye,
                  Vec3 aim, float time, GrassView view) {
    for (const auto &plant : plants) {
        const auto offset = plant.root - eye;
        const float range2 = lengthSquared(offset);
        if (range2 > view.range * view.range)
            continue;
        const float range = std::sqrt(range2);
        if (dot(offset, aim) < .25F * range - 1.6F)
            continue;
        // Stagger the outer edge by plant so a whole row never switches at once.
        const float limit = view.range - 5.F + unit(plant.seed >> 8) * 5.F;
        if (range >= limit)
            continue;
        const float h = view.preserveHeight ? plant.height
                                            : plant.height * std::min(1.F, (limit - range) * .25F);
        if (h < .12F)
            continue;

        // Each shift is less than the width of adjoining blocks even in
        // the strongest gust. The rooted block never slides on the turf.
        const float ripple = .0065F + .00125F * std::sin(plant.phase + time * 3.4F);
        const auto step = weather.wind_at(plant.root) * ripple;
        const float bend = std::min(1.F, lengthSquared(step) * 50.F);
        const Color root = plant.woodland ? Color{.19F,.34F,.15F} : Color{.32F,.52F,.17F};
        const Color green = plant.woodland ? Color{.30F,.47F,.19F} : Color{.48F,.69F,.23F};
        const Color lime = plant.woodland ? Color{.41F,.58F,.24F} : Color{.62F,.76F,.28F};
        const auto tip = plant.woodland ? Color{.54F,.67F,.31F} :
                         (plant.seed & 4U) ? Color{.86F, .84F, .39F} : Color{.72F, .86F, .31F};
        const auto base = plant.root;
        const float lod = range - unit(plant.seed >> 16) * 4.F;
        const float top = h * (1.F - .19F * bend);
        const bool flower = (plant.seed & 3U) == 1U;
        // The outer band uses one solid stalk. Keep the seed head at the same
        // height across both transitions when the view calls for full silhouettes.
        if (lod > 14.F) {
            Vec3 lean{};
            if (lod > 31.F) {
                block(out, base, .24F, top, green, &eye);
            } else {
                lean = step * 1.45F;
                block(out, base, .28F, h * .40F, green, &eye);
                block(out, base + up * (.39F * h) + lean, .22F, top - .39F * h, lime, &eye);
            }
            if (flower && view.preserveHeight)
                block(out, base + up * top + lean, .135F, .22F * h, {1.F, .81F, .36F}, &eye);
            continue;
        }
        const float tier = top * .25F;
        block(out, base, .21F, .30F * h, root);
        block(out, base + up * tier + step * .65F, .19F, tier + .01F, green);
        block(out, base + up * (tier * 2) + step * 1.55F, .17F, tier + .01F, lime);
        const auto head = base + step * 2.55F;
        block(out, head + up * (tier * 3), .15F, tier, tip);
        if (flower)
            block(out, head + up * top, .135F, .22F * h, {1.F, .81F, .36F});
        if (lod > 8.F)
            continue;
        const Vec3 fork = (plant.seed & 8U) ? Vec3{.17F, 0, .07F} : Vec3{-.07F, 0, .17F};
        for (float sign : {-1.F, 1.F}) {
            const auto side = base + fork * sign;
            const float shoot = top * (.55F + .11F * sign);
            block(out, side, .165F, shoot * .55F, green);
            block(out, side + step * .84F + up * (shoot * .53F), .14F, shoot * .47F, lime);
        }
    }
}

namespace {
// Distinct flight paths keep the low flock over the cove and the high
// group out past the tower. The birds retain their own pace in fast weather.
struct Flight {
    Vec3 center;
    float rx, rz, angle, rate;
};
constexpr std::array flights{
    Flight{{177, 31, 193}, 17, 11, -1.55F, .34F}, Flight{{176, 34, 193}, 19, 12, -2.11F, .32F},
    Flight{{175, 30, 196}, 20, 10, -1.20F, .38F}, Flight{{169, 34, 199}, 26, 12, -2.42F, .27F},
    Flight{{157, 38, 133}, 24, 11, .27F, -.30F},  Flight{{151, 35, 132}, 25, 10, -.25F, -.28F},
    Flight{{154, 34, 133}, 22, 12, -.64F, -.33F}, Flight{{143, 54, 161}, 29, 25, .83F, .25F},
    Flight{{146, 57, 162}, 30, 23, 1.08F, .24F}};

void gulls(Mesh &out, float time, Vec3 offset = {}) {
    constexpr Color white{1.F, .98F, .91F}, pearl{.79F, .85F, .88F}, slate{.38F, .47F, .53F},
        tip{.08F, .105F, .15F}, bill{1.F, .59F, .08F};
    for (const auto &route : flights) {
        const float t = time * route.rate + route.angle;
        const Vec3 origin = route.center + offset + Vec3{route.rx * std::cos(t), 1.7F * std::sin(2.F * t),
                                                route.rz * std::sin(t)};
        const auto forward = normalized(
            Vec3{-route.rx * std::sin(t), 3.4F * std::cos(2.F * t), route.rz * std::cos(t)} *
            route.rate);
        const auto level = normalized(cross(forward, up));
        const auto side = normalized(level - cross(level, forward) * route.rate * .64F);
        const auto lift = cross(side, forward);
        const auto p = [&](float x, float y, float z) {
            return origin + forward * x + lift * y + side * z;
        };
        // Keel and back meet at the bill, tapering into a fanned tail.
        const auto head = p(.33F, .07F, 0), chest = p(.08F, -.13F, 0), back = p(.10F, .15F, 0);
        const auto tail = p(-.34F, 0, 0);
        const float effort = std::clamp(3.F * std::sin(3.6F * t), 0.F, 1.F);
        const float beat = 13.F * time + route.angle * 9.F;
        const float inner = .23F + effort * .60F * std::sin(beat);
        const float outer = -.34F + effort * .74F * std::sin(beat - .70F);
        for (float sign : {-1.F, 1.F}) {
            const auto flank = p(.07F, 0, sign * .125F);
            triangle(out, head, flank, chest, -lift, white, white, pearl);
            triangle(out, head, back, flank, lift, white, white, white);
            triangle(out, tail, chest, flank, -lift, slate, pearl, white);
            triangle(out, tail, flank, back, lift, slate, white, pearl);
            triangle(out, head, p(.29F, .013F, sign * .055F), p(.48F, .046F, 0), up, bill, bill,
                     bill);
            triangle(out, tail, flank, p(-.54F, .04F, sign * .20F), up, pearl, pearl, white);
            const auto elbow = p(.055F, .52F * std::sin(inner), .52F * std::cos(inner) * sign);
            const auto hand = elbow +
                              (side * (sign * std::cos(outer)) + lift * std::sin(outer)) * .45F -
                              forward * .17F;
            const auto end = hand + (hand - elbow) * .58F - forward * .065F;
            quad(out, flank - forward * .29F, flank + forward * .085F, elbow + forward * .10F,
                 elbow - forward * .26F, up, white, pearl);
            quad(out, elbow - forward * .26F, elbow + forward * .10F, hand + forward * .055F,
                 hand - forward * .17F, up, pearl, white);
            triangle(out, hand - forward * .17F, hand + forward * .055F, end, up, tip, tip, tip);
            triangle(out, hand - forward * .17F, end, end - forward * .095F - (hand - elbow) * .24F,
                     up, tip, tip, tip);
        }
    }
}

// Continue the water material beyond the playable square. A small number
// of strips keeps vertex fog close to the sampled distance on each shore.
void horizon(Mesh &out) {
    constexpr float edge = 1024.F / 3.F;
    constexpr Vec3 center{edge * .5F, seaLevel, edge * .5F};
    constexpr std::array directions{Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}};
    for (const auto d : directions) {
        const auto along = cross(up, d);
        const float low = edge * .5F;
        for (int i = -6; i < 6; ++i) {
            const auto a = d + along * (static_cast<float>(i) / 6.F);
            const auto b = d + along * (static_cast<float>(i + 1) / 6.F);
            quad(out, center + a * low, center + b * low, center + b * 345.F, center + a * 345.F,
                 up, seaTint, seaTint);
            quad(out, center + a * 345.F, center + b * 345.F, center + b * 1100.F,
                 center + a * 1100.F, up, seaTint, seaTint);
        }
    }
}

void breakers(Mesh &out, const WeatherSample &weather, Vec3 eye, Vec3 aim, float time,
              float night, float level = seaLevel, const ColumnRuntime *terrain = nullptr,
              float surfLimitX = 0) {
    // World-anchored crests cross their cells, fading before the phase wraps.
    // Change their height and brightness with each gust, keeping travel smooth.
    constexpr float spacing = 4.8F;
    const int x0 = static_cast<int>(std::floor(eye.x / spacing));
    const int z0 = static_cast<int>(std::floor(eye.z / spacing));
    for (int z = z0 - 21; z <= z0 + 21; ++z) {
        for (int x = x0 - 21; x <= x0 + 21; ++x) {
            const unsigned seed = static_cast<unsigned>(
                CellHash::mix(static_cast<unsigned>(x) * 13523U + static_cast<unsigned>(z)));
            const Vec3 anchor{(static_cast<float>(x) + unit(seed)) * spacing, level + .024F,
                              (static_cast<float>(z) + unit(seed >> 8)) * spacing};
            const auto offset = anchor - eye;
            const float range = std::sqrt(lengthSquared(offset));
            if (range > 98.F || dot(offset, aim) < .22F * range - 5.F)
                continue;
            if (terrain && anchor.x > surfLimitX) continue;
            const auto wind = weather.wind_at(anchor);
            const float speed = std::sqrt(lengthSquared(wind));
            if (speed < .1F)
                continue;
            const auto direction = wind / speed;
            const float storm = std::clamp((speed - 3.F) / 15.F, 0.F, 1.F);
            const float swell = .52F * weather.overcast + .48F * storm;
            const float sample = time * (.41F + .24F * unit(seed >> 24)) + unit(seed >> 16);
            const float phase = sample - std::floor(sample);
            const float weight = 4.F * phase * (1.F - phase);
            const float alpha = std::clamp((98.F - range) / 22.F, 0.F, 1.F) * weight *
                                (.26F + .72F * swell) * (1.F - .43F * night);
            const auto crest = anchor + direction * ((phase - .5F) * spacing);
            const auto across = cross(direction, up) + direction * (.8F * unit(seed) - .4F);
            const auto span = across * ((.65F + unit(seed >> 12)) * (1.F + 1.55F * swell));
            const auto lift = up * (.085F + 1.24F * swell) * weight;
            const auto lip = crest + lift;
            const auto trail = crest - direction * (.34F + 1.68F * swell);
            const auto front = crest + direction * (.16F + .59F * swell);
            const auto a = crest - span, b = crest + span;
            if (terrain) {
                const auto exposed = [terrain,level](Vec3 p) {
                    const auto surface = terrain->rain_surface(
                        static_cast<std::int64_t>(std::floor(p.x / kWorldVoxelSize)),
                        static_cast<std::int64_t>(std::floor(p.z / kWorldVoxelSize)));
                    return surface && surface->water && std::abs(surface->height-level)<.15F;
                };
                if (!exposed(crest) || !exposed(a) || !exposed(b) || !exposed(trail) || !exposed(front))
                    continue;
            }
            const auto curl = lip + direction * (.34F * swell) - lift * .12F;
            const Color foam{.93F, .97F, .96F, alpha}, clear{.46F, .81F, .85F, 0};
            const Color deep{.07F, .31F, .38F, alpha}, spray{.75F, .96F, 1.F, alpha * .67F};
            constexpr auto unlit = kEmissiveWorldNormal;
            triangle(out, a, trail, lip, unlit, clear, clear, spray);
            triangle(out, lip, trail, b, unlit, spray, clear, clear);
            triangle(out, a, lip, curl, unlit, clear, foam, foam);
            triangle(out, curl, lip, b, unlit, foam, foam, clear);
            triangle(out, a, curl, front, unlit, clear, foam, deep);
            triangle(out, front, curl, b, unlit, deep, foam, clear);
        }
    }
}

} // namespace

void append_coast(Mesh &scene, Mesh &out, const ColumnRuntime &terrain,
                  const WeatherSample &weather, Vec3 eye, Vec3 aim, float night, WestCoast shore) {
    const float time=static_cast<float>(weather.elapsedSeconds);
    const float w=shore.worldWidth;
    for (int i=-6;i<18;++i) {
        const float z=w*static_cast<float>(i)/12.F;
        const Vec3 edge{0,shore.level,z}, step{0,0,w/12.F}, sea{-1.5F*w,0,0};
        quad(out,edge,edge+step,edge+step+sea,edge+sea,up,seaTint,seaTint);
    }
    if (eye.x>shore.surfLimitX+105.F) return;
    gulls(scene,time,shore.flockOffset);
    if (eye.y>shore.level)
        breakers(out,weather,eye,aim,time,night,shore.level,&terrain,shore.surfLimitX);
}

void append_beacon(Mesh &scene, Mesh &out, Vec3 lens, Vec3 eye, float clouds, float time, float night) {
    constexpr auto unlit = kEmissiveWorldNormal;
    constexpr Color gold{1.F, .73F, .23F}, lamp{1.F, .99F, .80F};
    // A luminous Fresnel lens sits inside the open lantern room. Keep its
    // geometry depth-tested so the gallery and mullions can eclipse it.
    // The inscribed radius also clears the corners of the voxel core.
    constexpr float radius = 1.57F;
    Vec3 last{radius, 0, 0};
    for (int i = 1; i <= 16; ++i) {
        const float angle = turn * (static_cast<float>(i) / 16.F);
        const Vec3 next{std::cos(angle) * radius, 0, std::sin(angle) * radius};
        const auto a = lens + last + up * .32F, b = lens + next + up * .32F;
        quad(scene, a - up * 1.29F, b - up * 1.29F, b, a, unlit, gold, lamp);
        quad(scene, a, b, b + up * 1.29F, a + up * 1.29F, unlit, lamp, gold);
        last = next;
    }

    // The cone is thickest on its axis and fades into the sea air.
    const float spin = time * (turn / 12.F) - 1.73F;
    const Vec3 axis{std::cos(spin), -.045F, std::sin(spin)};
    const auto across = normalized(cross(axis, eye - lens));
    const auto start = lens + axis * radius + up * .32F;
    const auto end = lens + axis * (71.F + 16.F * clouds + 44.F * night);
    const float power = std::clamp(.33F + clouds * .40F + night * .52F, 0.F, .95F);
    const Color bright{1.F, .94F, .69F, power}, edge{1.F, .76F, .35F, 0};
    for (float sign : {-1.F, 1.F}) {
        const auto side = across * sign;
        const auto outer = end + side * (7.F + night * 4.F);
        const auto mid = lerp(start, end, .38F);
        const auto rim = mid + side * (3.F + night * 1.5F);
        const Color glow{1.F, .87F, .46F, bright.a * .5F};
        triangle(out, start, mid, rim, unlit, bright, glow, edge);
        triangle(out, start, rim, start + side * .74F, unlit, bright, edge, edge);
        triangle(out, mid, outer, rim, unlit, glow, edge, edge);
        triangle(out, mid, end, outer, unlit, glow, edge, edge);
    }

    // Light scattered by sea mist intensifies as the rotating lamp faces us.
    const auto towards = normalized(eye - lens);
    const auto right = normalized(cross(towards, up));
    const auto vertical = cross(right, towards);
    const float sweep = std::pow(std::max(0.F, dot(axis, towards)), 9.F);
    const float spread = 2.1F + 2.F * night + sweep * 2.5F;
    const Color halo{1.F, .82F, .34F, .11F + .33F * night + .42F * sweep};
    const auto center = lens + up * .42F + towards * 2.75F;
    auto previous = center + right * spread;
    for (int i = 1; i <= 24; ++i) {
        const float angle = turn * (static_cast<float>(i) / 24.F);
        const auto next = center + (right * std::cos(angle) + vertical * std::sin(angle)) * spread;
        triangle(out, center, previous, next, unlit, halo, edge, edge);
        previous = next;
    }
}

void append(Mesh &scene, Mesh &translucent, const WeatherSample &weather, Vec3 eye, Vec3 aim,
            double playSeconds, float night) {
    const float time = static_cast<float>(playSeconds);
    static const auto plants = meadow();
    append_grass(scene, plants, weather, eye, aim, time);
    gulls(scene, time);
    horizon(translucent);
    if (eye.y > seaLevel)
        breakers(translucent, weather, eye, aim, time, night);
    append_beacon(scene, translucent, beaconPoint, eye, weather.overcast, time, night);
}
} // namespace birch_demo::gullrock
