#include "visuals.hpp"
#include <cstdio>

#include "arena.hpp"
#include "birch/particles.hpp"
#include "birch/ui_components.hpp"
#include "birch/ui_style.hpp"
#include "game.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace bittitan {
namespace {
using birch::DrawList;
using birch::DrawVertex;
using birch::kEmissiveWorldNormal;

constexpr Color iron{.19F, .23F, .25F, 1}, rubber{.085F, .11F, .12F, 1}, steel{.43F, .50F, .51F, 1};
constexpr Color bone{.57F, .56F, .50F, 1}, visor{.73F, .87F, .80F, 1};
constexpr Color paper = birch::ui::ValueStyle{}.value, muted = birch::ui::ValueStyle{}.label;
constexpr Color inset = birch::ui::panelInset;
constexpr std::array<Color, 3> paint{
    {{.24F, .32F, .32F, 1}, {.42F, .36F, .28F, 1}, {.32F, .33F, .32F, 1}}};
constexpr std::array<Color, 5> signal{{{.44F, .96F, .86F, 1},
                                       {1.F, .74F, .37F, 1},
                                       {.99F, .58F, .46F, 1},
                                       {.35F, .85F, 1, 1},
                                       {.86F, .96F, .42F, 1}}};
constexpr std::array<std::string_view, 5> weight{"Light", "Medium", "Heavy", "Fixed wing",
                                                 "Infantry"};
constexpr std::array<std::string_view, 4> keys{"LMB", "Q", "E", "F"};

std::size_t index(Chassis c) {
    return static_cast<std::size_t>(c);
}

Color shade(Color c, float gain) {
    return {c.r * gain, c.g * gain, c.b * gain, c.a};
}
Color blend(Color a, Color b, float t) {
    return {std::lerp(a.r, b.r, t), std::lerp(a.g, b.g, t), std::lerp(a.b, b.b, t),
            std::lerp(a.a, b.a, t)};
}
void brick(DrawList &draw, Vec3 center, Vec3 size, Color color, bool glowing = false) {
    const auto first = draw.vertices.size();
    draw.box(center - size * .5F, size, color);
    if (glowing) {
        for (auto i = first; i < draw.vertices.size(); ++i)
            draw.vertices[i].normal = kEmissiveWorldNormal;
    }
}

// A box can also run along a joint or a tracer. Its winding and normals follow the same basis.
void strut(DrawList &draw, Vec3 a, Vec3 b, float width, float thickness, Color color,
           bool lit = false) {
    const auto axis = b - a;
    const auto distance = birch::length(axis);
    if (distance < .001F)
        return;
    const auto z = axis / distance;
    const auto x =
        birch::normalized(std::abs(z.y) < .97F ? cross(Vec3{0, 1, 0}, z) : cross(Vec3{0, 0, 1}, z));
    const auto y = cross(z, x);
    const auto rotate = [&](Vec3 v) { return x * v.x + y * v.y + z * v.z; };
    const auto start = draw.vertices.size();
    brick(draw, {0, 0, 0}, {width, thickness, distance}, color);
    for (auto i = start; i < draw.vertices.size(); ++i) {
        auto &v = draw.vertices[i];
        v.position = (a + b) * .5F + rotate(v.position);
        v.normal = lit ? kEmissiveWorldNormal : rotate(v.normal);
    }
}

void transform(DrawList &draw, std::size_t start, Vec3 origin, float yaw, Vec3 scale) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    const auto turn = [=](Vec3 v) { return Vec3{v.x * c - v.z * s, v.y, v.x * s + v.z * c}; };
    for (auto i = start; i < draw.vertices.size(); ++i) {
        auto &v = draw.vertices[i];
        const auto p = v.position;
        v.position = origin + turn({p.x * scale.x, p.y * scale.y, p.z * scale.z});
        if (v.normal != kEmissiveWorldNormal)
            v.normal = turn(v.normal);
    }
}

void walker_leg(DrawList &d, Vec3 hip, Vec3 foot, float width, Color armor) {
    const Vec3 ankle = foot + Vec3{0, .28F, .10F};
    const Vec3 knee = lerp(hip, ankle, .52F) + Vec3{0, .09F, -.38F - std::max(0.F, foot.y) * .36F};
    strut(d, hip, knee, width * .81F, width * .78F, iron);
    strut(d, knee, ankle, width * .67F, width * .62F, steel);
    strut(d, hip + Vec3{0, -.03F, .14F}, ankle + Vec3{0, 0, .16F}, width * .23F, width * .23F,
          bone);
    brick(d, knee, {width * 1.1F, .37F, width}, armor);
    brick(d, foot + Vec3{0, .16F, -.10F}, {width, .27F, .9F}, armor);
    brick(d, foot + Vec3{0, .06F, -.15F}, {width * 1.12F, .12F, 1.F}, rubber);
}
void elevate_barrel(DrawList &d, std::size_t first, Vec3 mount, float pitch) {
    const float c = std::cos(pitch), s = std::sin(pitch);
    const auto rotate = [=](Vec3 v) { return Vec3{v.x, c * v.y - s * v.z, s * v.y + c * v.z}; };
    for (auto i = first; i < d.vertices.size(); ++i) {
        auto &v = d.vertices[i];
        v.position = mount + rotate(v.position - mount);
        v.normal = rotate(v.normal);
    }
}

// Slender single-keel scout, asymmetric mill carrier and low bridge-frame siege walker.
void wisp(DrawList &d, float recoil, float pitch) {
    brick(d, {0, 1.77F, 0}, {.94F, .32F, .71F}, iron);
    strut(d, {0, 1.88F, .40F}, {0, 2.73F, -.53F}, .61F, .59F, paint[0]);
    brick(d, {.15F, 2.77F, -.50F}, {.48F, .29F, .67F}, iron);
    brick(d, {.15F, 2.77F, -.85F}, {.32F, .065F, .045F}, visor, true);
    for (float s : {-1.F, 1.F}) {
        strut(d, {s * .37F, 1.81F, .14F}, {s * .51F, 2.77F, .62F}, .15F, .23F, steel);
        brick(d, {s * .49F, 2.68F, .63F}, {.25F, .43F, .40F}, rubber);
        for (int j = 0; j < 3; ++j)
            brick(d, {s * .49F, 2.54F + .12F * j, .85F}, {.21F, .04F, .04F}, bone);
    }
    strut(d, {.44F, 2.65F, .56F}, {.59F, 3.35F, .76F}, .065F, .075F, iron);
    strut(d, {-.24F, 2.34F, -.02F}, {-.73F, 2.24F, -.15F}, .22F, .27F, steel);
    const auto i = d.vertices.size();
    brick(d, {-.73F, 2.24F, -.71F + recoil}, {.24F, .21F, 1.53F}, iron);
    brick(d, {-.73F, 2.39F, -.65F + recoil}, {.15F, .07F, .93F}, bone);
    elevate_barrel(d, i, {-.73F, 2.24F, 0}, pitch);
}
void rivet(DrawList &d, float recoil, float pitch) {
    brick(d, {0, 1.62F, 0}, {1.18F, .42F, .91F}, iron);
    brick(d, {.18F, 2.07F, .05F}, {1.28F, .75F, .93F}, paint[1]);
    strut(d, {.28F, 2.40F, .44F}, {.28F, 2.65F, -.67F}, .79F, .37F, steel);
    brick(d, {.27F, 2.61F, -.70F}, {.59F, .115F, .11F}, visor, true);
    brick(d, {-.78F, 2.60F, -.04F}, {.75F, .74F, 1.24F}, iron);
    for (int j = 0; j < 4; ++j)
        brick(d, {-.79F, 2.34F + j * .16F, .62F}, {.66F, .075F, .13F}, steel);
    for (float z : {-.35F, .39F}) {
        strut(d, {.85F, 2.3F, z}, {.54F, 3.11F, z + .19F}, .12F, .12F, bone);
        strut(d, {-.6F, 2.83F, z}, {.54F, 3.11F, z + .19F}, .12F, .12F, steel);
    }
    brick(d, {.87F, 2.38F, 0}, {.48F, .43F, .65F}, paint[1]);
    const auto i = d.vertices.size();
    brick(d, {-.91F, 2.15F, -.56F + recoil}, {.50F, .46F, 1.19F}, paint[1]);
    brick(d, {-.91F, 2.15F, -1.14F + recoil}, {.27F, .25F, .67F}, steel);
    elevate_barrel(d, i, {-.91F, 2.15F, 0}, pitch);
}
void bastion(DrawList &d, float recoil, float pitch) {
    brick(d, {0, 1.42F, 0}, {2.33F, .42F, 1.66F}, iron);
    for (float s : {-1.F, 1.F}) {
        brick(d, {s * 1.03F, 1.97F, .16F}, {.68F, .88F, 1.85F}, paint[2]);
        strut(d, {s * 1.03F, 1.77F, -1.16F}, {s * 1.03F, 2.45F, -.43F}, .72F, .20F, bone);
        for (int j = 0; j < 4; ++j)
            brick(d, {s * 1.03F, 1.69F + j * .155F, 1.11F}, {.49F, .068F, .07F}, steel);
    }
    brick(d, {0, 2.05F, -.25F}, {1.29F, .48F, 1.15F}, rubber);
    brick(d, {.24F, 2.14F, -.85F}, {.40F, .066F, .09F}, visor, true);
    strut(d, {-1, 2.39F, .67F}, {1, 2.39F, .67F}, .34F, .30F, iron);
    brick(d, {-.5F, 2.68F, .30F}, {.74F, .68F, .89F}, steel);
    const auto i = d.vertices.size();
    brick(d, {-.50F, 2.98F, -.31F + recoil}, {.66F, .46F, 1.52F}, paint[2]);
    brick(d, {-.50F, 2.98F, -1.15F + recoil}, {.38F, .34F, 1.F}, iron);
    for (float s : {-1.F, 1.F})
        brick(d, {-.50F + s * .25F, 2.98F, -1.36F + recoil}, {.11F, .28F, .53F}, steel);
    elevate_barrel(d, i, {-.50F, 2.98F, 0}, pitch);
}
void mech(DrawList &d, Chassis c, Vec3 feet, float yaw, const WalkerPose &pose, float recoil,
          float pitch = 0, float brace = 0, bool enemy = false, float turretYaw = 0,
          float guard = 0) {
    const auto i0 = d.vertices.size();
    const float scale = frame(c).height / 3.33F;
    if (c == Chassis::light)
        wisp(d, recoil, pitch);
    else if (c == Chassis::medium)
        rivet(d, recoil, pitch);
    else
        bastion(d, recoil, pitch);
    // Recessed service panel hardware and exposed bright edges follow the torso.
    for (float side : {-1.F, 1.F}) {
        const float x = side * (c == Chassis::heavy ? 1.03F : c == Chassis::light ? .49F : .38F);
        const float z = c == Chassis::heavy ? 1.175F : c == Chassis::light ? .875F : .78F;
        for (float dx : {-.12F, .12F})
            brick(d, {x + dx, 2.24F, z}, {.062F, .063F, .052F}, steel);
        brick(d, {x, 2.04F, z}, {.21F, .042F, .052F}, bone);
    }
    // The left hardpoint follows the aim axis; the free arm lags the planted hip.
    if (c != Chassis::heavy) {
        const float armX = c == Chassis::light ? .72F : .95F, lag = pose.shift / scale;
        const Vec3 shoulder{armX, 2.42F, .01F}, elbow{armX + .17F, 1.98F, .16F + lag * 1.9F},
            hand{armX + .09F, 1.68F, -.19F + lag * 2.5F};
        strut(d, shoulder, elbow, .29F, .27F, rubber);
        strut(d, elbow, hand, .26F, .24F, steel);
        brick(d, elbow, {.35F, .26F, .29F}, bone);
        brick(d, hand, {.32F, .30F, .33F}, paint[index(c)]);
        for (float x : {-.08F, .08F})
            brick(d, hand + Vec3{x, -.17F, -.055F}, {.095F, .15F, .18F}, iron);
    }
    for (float sign : {-1.F, 1.F}) {
        strut(d, {sign * .31F, 1.71F, .43F}, {sign * .62F, 2.02F, .59F}, .19F, .16F, steel);
        for (int n = 0; n < 3; ++n)
            brick(d, {sign * (.49F + n * .075F), 2.46F, .56F}, {.045F, .18F, .065F}, bone);
    }
    if (enemy) {
        for (float side : {-1.F, 1.F}) {
            const auto moving = d.vertices.size();
            brick(d, {side * .86F, 2.56F, -.31F}, {.50F, .73F, .33F}, bone);
            brick(d, {side * .86F, 2.60F, -.49F}, {.39F, .12F, .06F}, {1.F, .10F, .24F, 1}, true);
            elevate_barrel(d, moving, {side * .86F, 2.85F, -.26F},
                           brace * (c == Chassis::heavy ? 1.05F : .48F));
        }
        if (c == Chassis::heavy && guard > .01F) {
            // Two shutters swing out of their shoulder hinges, then meet across the cab.
            for (float side : {-1.F, 1.F}) {
                const Vec3 hinge{side * 1.07F, 2.29F, -.64F};
                const float angle = guard * 1.2F;
                const Vec3 edge =
                    hinge + Vec3{-side * .99F * std::sin(angle), -.06F, -.99F * std::cos(angle)};
                strut(d, hinge, edge, .16F, 1.16F, {.22F, .43F, .58F, 1});
                for (float y : {-.49F, -.29F, .46F})
                    strut(d, hinge + Vec3{0, y, -.10F}, edge + Vec3{0, y, -.10F}, .075F, .066F,
                          {.45F, .94F, 1, 1}, true);
            }
        }
        if (brace > .1F)
            brick(d, {-.71F, 2.29F, -1.38F}, {.39F, .32F, .34F},
                  blend(visor, {1, .12F, .26F, 1}, brace), true);
    }
    const float shift = pose.shift / scale, drop = pose.compression / scale + brace * .12F;
    for (auto i = i0; i < d.vertices.size(); ++i)
        d.vertices[i].position += Vec3{shift, -drop, recoil * .28F};
    if (std::abs(turretYaw) > .0001F)
        transform(d, i0, {}, turretYaw, {1, 1, 1});
    const bool four = c == Chassis::heavy;
    for (int i = 0; i < (four ? 4 : 2); ++i) {
        const float x = (i % 2 ? 1.F : -1.F) * (four ? .72F : .55F);
        const float z = four ? (i / 2 ? .48F : -.48F) : 0.F;
        Vec3 toe{x, 0, z};
        if (pose.initialized) {
            auto v = (pose.sole[i] - feet) / scale;
            toe = {v.x * std::cos(yaw) + v.z * std::sin(yaw), v.y,
                   -v.x * std::sin(yaw) + v.z * std::cos(yaw)};
        }
        walker_leg(d, {x + shift, (four ? 1.26F : 1.67F) - drop, z}, toe,
                   four ? .66F : (c == Chassis::light ? .44F : .58F), paint[index(c)]);
    }
    if (enemy)
        for (auto i = i0; i < d.vertices.size(); ++i) {
            auto &v = d.vertices[i];
            if (v.color == paint[index(c)])
                v.color =
                    c == Chassis::heavy ? Color{.44F, .28F, .25F, 1} : Color{.56F, .27F, .19F, 1};
            if (v.color == visor)
                v.color = {1, .32F, .1F, 1};
        }
    transform(d, i0, feet, yaw, {scale, scale, scale});
}
void soldier(DrawList &d, const Defender &u, bool friendly = false) {
    const auto i0 = d.vertices.size();
    const Color coat = friendly ? Color{.12F, .65F, .62F, 1} : Color{.53F, .28F, .22F, 1},
                scarf{.85F, .56F, .28F, 1};
    const float swing = std::sin(u.stride * 5.F) * std::min(1.F, length(u.velocity) * .4F),
                brace = u.brace.phase();
    for (float side : {-1.F, 1.F}) {
        const Vec3 hip{side * .12F, .81F, 0}, knee{side * .14F, .44F, -.10F + side * swing * .16F},
            boot{side * .15F, .12F, side * swing * .22F};
        strut(d, hip, knee, .19F, .24F, iron);
        strut(d, knee, boot, .15F, .18F, steel);
        brick(d, boot, {.21F, .20F, .34F}, rubber);
    }
    brick(d, {0, 1.06F, 0}, {.48F, .51F, .34F}, coat);
    brick(d, {0, 1.18F, -.17F}, {.36F, .25F, .09F}, bone);
    brick(d, {0, 1.37F, 0}, {.29F, .12F, .25F}, scarf);
    brick(d, {0, 1.55F, -.03F}, {.32F, .29F, .31F}, iron);
    brick(d, {0, 1.72F, -.04F}, {.37F, .11F, .37F}, coat);
    brick(d, {0, 1.58F, -.20F}, {.26F, .085F, .04F}, visor, true);
    brick(d, {0, 1.08F, .21F}, {.33F, .36F, .16F}, iron);
    for (float side : {-1.F, 1.F}) {
        const Vec3 hand{side * .10F - .10F, 1.15F + brace * .09F, side < 0 ? -.34F : -.49F};
        const Vec3 elbow{side * .32F, .99F, -.10F};
        strut(d, {side * .26F, 1.27F, 0}, elbow, .17F, .19F, coat);
        strut(d, elbow, hand, .13F, .13F, iron);
        brick(d, hand, {.13F, .13F, .15F}, scarf);
    }
    brick(d, {-.14F, 1.24F + brace * .09F, -.42F + u.recoil.phase() * .08F}, {.13F, .16F, .59F},
          steel);
    transform(d, i0, u.feet, u.yaw, {1, 1, 1});
}
void jump_kit(DrawList &d, const Player &p, int tick) {
    if (p.chassis == Chassis::aircraft)
        return;
    const bool pilot = p.chassis == Chassis::pilot;
    const float scale = frame(p.chassis).height / 3.33F;
    const auto start = d.vertices.size();
    const float z = pilot ? .45F : .96F, y = pilot ? 1.93F : 2.14F;
    brick(d, {0, y, z * .82F}, {pilot ? .72F : 1.25F, .46F, .37F}, iron);
    for (float side : {-1.F, 1.F}) {
        const float x = side * (pilot ? .32F : .62F);
        brick(d, {x, y, z}, {.38F, .77F, .46F}, steel);
        brick(d, {x, y + .15F, z + .19F}, {.42F, .29F, .18F}, paint[index(p.chassis)]);
        brick(d, {x, y - .39F, z}, {.35F, .21F, .37F}, rubber);
        brick(d, {x, y - .48F, z}, {.26F, .06F, .28F}, p.jetTicks ? signal[3] : visor, true);
        if (!p.jetTicks)
            continue;
        const float plume = 1.14F + .18F * std::sin(tick * 2.14F + side);
        const Vec3 nozzle{x, y - .50F, z},
            tip = nozzle + Vec3{side * .11F, -plume, pilot ? .76F : .38F};
        strut(d, nozzle, tip, .19F, .19F, {.12F, .65F, 1.F}, true);
        strut(d, nozzle, lerp(nozzle, tip, .57F), .24F, .24F, {.70F, 1.F, 1.F}, true);
    }
    transform(d, start, p.feet - Vec3{0, p.traversal.stance * .54F, 0}, p.yaw,
              {scale, scale, scale});
}
void friendly_pilot(DrawList &scene, const Player &p) {
    Defender ally;
    ally.feet = p.feet;
    ally.velocity = p.velocity;
    ally.yaw = p.yaw;
    ally.stride = p.stride;
    const auto begin = scene.vertices.size();
    soldier(scene, ally, true);
    for (auto i = begin; i < scene.vertices.size(); ++i) {
        auto &pos = scene.vertices[i].position;
        pos.y -= std::min(.64F, (pos.y - p.feet.y) * .63F) * p.traversal.stance;
    }
}
void airframe(DrawList &d, const birch::FlightState &flight, float power, int tick) {
    const auto first = d.vertices.size();
    const Color blue{.25F, .29F, .31F, 1}, tip{.52F, .43F, .28F, 1};
    const auto wing = [&](float x0, float z0, float w0, float x1, float z1, float w1, Color color) {
        const auto begin = d.vertices.size();
        brick(d, {0, 0, 0}, {1, 1, 1}, color);
        for (auto i = begin; i < d.vertices.size(); i += 3) {
            for (int j = 0; j < 3; ++j) {
                auto &p = d.vertices[i + j].position;
                float u = p.x + .5F;
                p = {std::lerp(x0, x1, u), p.y * .23F,
                     std::lerp(z0, z1, u) + p.z * std::lerp(w0, w1, u)};
            }
            const auto n = normalized(cross(d.vertices[i + 1].position - d.vertices[i].position,
                                            d.vertices[i + 2].position - d.vertices[i].position));
            for (int j = 0; j < 3; ++j)
                d.vertices[i + j].normal = n;
        }
    };
    strut(d, {0, 0, -3.78F}, {0, .06F, 2.70F}, 1.F, .66F, blue);
    strut(d, {0, -.02F, -4.18F}, {0, .08F, -2.4F}, .54F, .41F, bone);
    brick(d, {0, .44F, -1.18F}, {.76F, .43F, 1.70F}, iron);
    brick(d, {0, .65F, -1.1F}, {.61F, .15F, 1.26F}, visor, true);
    for (float side : {-1.F, 1.F}) {
        // Clipped delta silhouette with outrigged twin booms and a high tail bridge.
        if (side > 0)
            wing(.41F, -.12F, 4.45F, 4.75F, 2.05F, .82F, blue);
        else
            wing(-4.75F, 2.05F, .82F, -.41F, -.12F, 4.45F, blue);
        for (int i = 0; i < 3; ++i)
            brick(d, {side * (2.3F + .33F * i), .13F, .86F + .16F * i}, {.048F, .033F, .60F},
                  {.39F, .40F, .38F, 1});
        brick(d, {side * 1.65F, .03F, 2.19F}, {.48F, .53F, 3.65F}, iron);
        strut(d, {side * 1.65F, .1F, 3.14F}, {side * 1.65F, 1.22F, 3.86F}, .30F, .63F, blue);
        brick(d, {side * .83F, 1.16F, 3.85F}, {1.66F, .16F, .55F}, steel);
        strut(d, {side * .56F, .03F, -1.89F}, {side * 1.83F, .07F, -.84F}, .26F, .105F, tip);
        brick(d, {side * .59F, -.11F, 1.63F}, {.62F, .61F, 2.4F}, iron);
        brick(d, {side * .59F, -.11F, 2.82F}, {.46F, .43F, .24F}, bone);
        const auto flame = .16F + power * (.61F + .16F * std::sin(tick * .55F));
        strut(d, {side * .59F, -.11F, 2.91F}, {side * .59F, -.11F, 2.92F + flame}, .31F, .27F,
              visor, true);
    }
    const auto f = birch::flight_frame(flight);
    for (auto i = first; i < d.vertices.size(); ++i) {
        auto &v = d.vertices[i];
        auto rotate = [&](Vec3 p) { return f.right * p.x + f.up * p.y - f.forward * p.z; };
        v.position = flight.position + rotate(v.position);
        if (v.normal != kEmissiveWorldNormal)
            v.normal = rotate(v.normal);
    }
}
void projectile(DrawList &d, const Projectile &shot) {
    const auto axis = normalized(shot.velocity);
    const bool small = shot.kind == ProjectileKind::pulse;
    strut(d, shot.position - axis * (small ? 1.19F : 1.52F), shot.position, shot.size * .63F,
          shot.size * .63F, shot.color, true);
    brick(d, shot.position, {shot.size, shot.size, shot.size}, small ? paper : iron, small);
    brick(d, shot.position - axis * shot.size,
          {shot.size * .84F, shot.size * .84F, shot.size * .84F}, shot.color, true);
}
void soft_disc(DrawList &draw, Vec3 center, Vec3 x, Vec3 y, Color inner) {
    static const auto outline = [] {
        std::array<Vec3, 16> vertices{};
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const float a =
                2.F * std::numbers::pi_v<float> * static_cast<float>(i) / vertices.size();
            vertices[i] = {std::cos(a), std::sin(a), 0};
        }
        return vertices;
    }();
    auto clear = inner;
    clear.a = 0;
    const auto edge = [&](Vec3 p) {
        return DrawVertex{center + x * p.x + y * p.y, kEmissiveWorldNormal, clear};
    };
    for (std::size_t i = 0; i < outline.size(); ++i) {
        draw.vertices.push_back({center, kEmissiveWorldNormal, inner});
        draw.vertices.push_back(edge(outline[i]));
        draw.vertices.push_back(edge(outline[(i + 1) % outline.size()]));
    }
}

void deck_contact(DrawList &draw, const Arena &arena, Vec3 feet, float radius) {
    const float h = arena.ground(feet.x, feet.z);
    const float strength = std::clamp(1.F - (feet.y - h - .12F) / .60F, 0.F, 1.F);
    if (strength <= 0)
        return;
    const float x = radius * 1.72F, z = radius * 1.53F;
    const float riseX = (arena.ground(feet.x + x, feet.z) - arena.ground(feet.x - x, feet.z)) * .5F;
    const float riseZ = (arena.ground(feet.x, feet.z + z) - arena.ground(feet.x, feet.z - z)) * .5F;
    soft_disc(draw, {feet.x, h + .097F, feet.z}, {x, riseX, 0}, {0, riseZ, z},
              {.035F, .045F, .054F, strength * .63F});
}

// A stepped incandescent core breaks into individual hot fragments as its light falls away.
void eruption(DrawList &d, DrawList &translucent, Vec3 eye, const Burst &burst) {
    constexpr std::array<Vec3, 12> spray{{{.91F, .28F, .24F},
                                          {-.83F, .37F, .39F},
                                          {.26F, .43F, -.83F},
                                          {-.39F, .68F, -.62F},
                                          {-.23F, .25F, .95F},
                                          {.48F, .82F, .22F},
                                          {.71F, .31F, -.61F},
                                          {-.62F, .72F, .27F},
                                          {.12F, .98F, -.12F},
                                          {.33F, .16F, .91F},
                                          {-.92F, .19F, -.28F},
                                          {.13F, .64F, .75F}}};
    const float remaining = static_cast<float>(burst.life) / static_cast<float>(burst.duration);
    const float t = 1.F - remaining;
    const float spread = std::min(3.9F, std::max(.28F, burst.radius * .72F));
    const float core =
        spread * remaining * (.38F + .47F * std::sin(std::min(1.F, t * 3.4F) * 1.5708F));
    const auto center = burst.position + Vec3{0, spread * .22F * t, 0};
    const Color hot = blend(burst.color, paper, .78F);
    brick(d, center, {core * 1.35F, core * .83F, core}, hot, true);
    brick(d, center, {core * .81F, core * 1.36F, core * .78F}, hot, true);
    for (std::size_t i = 0; i < spray.size(); ++i) {
        const auto dir = spray[i];
        const float factor = .74F + static_cast<float>(i % 4) * .095F;
        const auto offset =
            dir * (spread * factor * (.20F + 1.28F * t)) + Vec3{0, -spread * .30F * t * t, 0};
        const float size = spread * factor * (.27F - .19F * t) * std::sqrt(remaining);
        const auto tint = blend(burst.color, hot, static_cast<float>(i % 5) * .14F);
        brick(d, center + offset, {size, size * 1.26F, size}, tint, true);
    }
    const auto towards = birch::normalized(eye - center);
    auto right = birch::normalized(cross(Vec3{0, 1, 0}, towards));
    if (right == Vec3{})
        right = {1, 0, 0};
    const auto up = cross(towards, right);
    const float radius = spread * (.90F + .54F * t);
    const auto glow = blend(burst.color, hot, .16F);
    soft_disc(translucent, center + Vec3{0, spread * .10F, 0}, right * radius, up * radius,
              {glow.r, glow.g, glow.b, .71F * remaining});
}

// Each BitTitan model is assembled from six-faced bricks. Preserve each
// brick's shape, paint and location as it separates from the chassis.
void collapse(DrawList &scene, DrawList &alpha, const Arena &arena, const TitanDeath &death) {
    const auto begin = scene.vertices.size();
    const float seconds = death.age * stepSeconds;
    if (death.chassis == Chassis::aircraft) {
        birch::FlightState flight;
        flight.position = death.feet + Vec3{0, 1.1F, 0};
        flight.heading = death.yaw;
        airframe(scene, flight, 0, 0);
    } else {
        mech(scene, death.chassis, death.feet, death.yaw, {}, 0, 0, 0, death.hostile);
        if (!death.hostile) {
            Player p;
            p.feet = death.feet;
            p.yaw = death.yaw;
            p.chassis = death.chassis;
            jump_kit(scene, p, 0);
        }
    }
    constexpr size_t brickVertices = 6 * 2 * 3;
    unsigned rng = death.seed;
    auto unit = [&] {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) / 16777216.F;
    };
    for (size_t i = begin; i + brickVertices <= scene.vertices.size(); i += brickVertices) {
        auto part = std::span(scene.vertices).subspan(i, brickVertices);
        Vec3 center{};
        for (auto &v : part)
            center += v.position;
        center /= float(brickVertices);
        const float t = std::max(0.F, seconds - .17F * unit());
        const float angle = unit() * 6.283185F;
        const Vec3 scatter{std::sin(angle), 0, std::cos(angle)};
        const float travel = .56F + unit() * 3.85F;
        const float up = 1.2F + unit() * 3.7F;
        const float drop = std::max(0.F, center.y - arena.ground(center.x, center.z));
        const float contact = (up + std::sqrt(up * up + 58.F * drop)) / 29.F;
        const auto phase = birch::AnimationTrack<float>{0, 1, birch::AnimationCurve::smooth}.sample(
            t / (contact + .21F));
        auto pivot = center + scatter * (travel * phase);
        const float roll = (unit() - .5F) * 9.F * phase;
        const float c = std::cos(roll), s = std::sin(roll);
        auto spin = [&](Vec3 v) { return Vec3{v.x * c - v.y * s, v.y * c + v.x * s, v.z}; };
        const float shrink =
            birch::AnimationTrack<float>{1, 0, birch::AnimationCurve::smooth}.sample(
                (seconds - 2.53F - .57F * unit()) / .59F);
        float clearance = 0, footprint = 0;
        for (auto &v : part) {
            v.position = spin(v.position - center) * shrink;
            clearance = std::max(clearance, -v.position.y);
            footprint =
                std::max(footprint, std::max(std::abs(v.position.x), std::abs(v.position.z)));
            if (v.normal != kEmissiveWorldNormal)
                v.normal = spin(v.normal);
            v.color = shade(v.color, 1 - .41F * phase);
        }
        const float ground = arena.ground(pivot.x, pivot.z) + clearance + .09F;
        const float bounce = std::max(0.F, t - contact);
        pivot.y = std::max(center.y + up * t - 14.5F * t * t,
                           ground + std::max(0.F, bounce * (3.9F - 14.5F * bounce)));
        for (auto &v : part)
            v.position += pivot;
        if (footprint > .18F)
            deck_contact(alpha, arena, pivot - Vec3{0, clearance, 0}, footprint * .90F);
    }
}

Vec3 reactor(const TitanDeath &death) {
    return death.feet + Vec3{0, frame(death.chassis).height * .56F, 0};
}
void detonate(DrawList &scene, DrawList &alpha, Vec3 eye, const TitanDeath &death) {
    using birch::AnimationCurve;
    using birch::AnimationTrack;
    const float t = death.age * stepSeconds;
    const auto origin = reactor(death);
    const float rise = AnimationTrack<float>{.35F, 1, AnimationCurve::smooth}.sample(t / .135F);
    const float heat =
        AnimationTrack<float>{1, 0, AnimationCurve::smooth}.sample((t - .10F) / .62F);
    const auto color =
        AnimationTrack<Vec3>{{1, 1, .87F}, {1, .22F, .015F}, AnimationCurve::smooth}.sample(t /
                                                                                            .39F);
    const auto center = origin + Vec3{0, 2.6F * t, 0};
    const float size = rise * heat * frame(death.chassis).radius * 3.65F;
    if (size > .01F) {
        brick(scene, center, Vec3{1.38F, .87F, 1.F} * size, {color.x, color.y, color.z}, true);
        brick(scene, center, Vec3{.92F, 1.46F, 1.12F} * size, {1.F, color.y * .86F, color.z * .77F},
              true);
        for (int i = 0; i < 11; ++i) {
            const float a = i * 2.40F;
            Vec3 dir{std::cos(a), std::sin(5 * a) * .85F, std::sin(a)};
            brick(scene, center + dir * (size * .66F), Vec3{.52F, .59F, .51F} * size,
                  {1, .25F + .50F * heat, .08F + .16F * heat}, true);
        }
        const auto axis = normalized(eye - center);
        auto right = normalized(cross(Vec3{0, 1, 0}, axis));
        if (right == Vec3{})
            right = {1, 0, 0};
        const auto up = cross(axis, right);
        soft_disc(alpha, center + axis * size * 1.02F, right * size * .98F, up * size * .98F,
                  {1, .97F, .76F, heat * .90F});
        soft_disc(alpha, center + axis * size * .7F, right * size * 2.25F, up * size * 2.25F,
                  {1, .67F, .16F, .35F * heat});
    }
    constexpr birch::ParticleBurst sparks{
        .count = 104,
        .lifetime = 1.41F,
        .minimumVelocity = {-14, -4, -14},
        .maximumVelocity = {14, 21, 14},
        .acceleration = {0, -34, 0},
        .size = {.18F, .022F},
        .tint = {{1, 1, .65F}, {1, .09F, .01F}, AnimationCurve::smooth}};
    std::array<birch::ParticleSample, sparks.count> particles;
    auto batch = birch::sample_burst(sparks, origin, death.seed, t, particles);
    for (size_t i = 0; i < batch.written; ++i) {
        const auto &p = particles[i];
        const float width = p.size * (i % 4 == 0 ? 1.38F : .69F);
        strut(scene, p.position, p.position - p.velocity * (.018F + .013F * (i % 3)), width, width,
              {p.tint.x, p.tint.y, p.tint.z}, true);
    }
}

void illumination(birch::CameraView &camera, const Game &game) {
    // The same moving-light slot as the Birch wand. Rank visible energy against distance;
    // several simultaneous impacts still cost one fragment-shader point-light evaluation.
    float strongest = 0;
    camera.movingLight.reset();
    for (const auto &d : game.deaths()) {
        if (!d.explosion)
            continue;
        const float fade =
            birch::AnimationTrack<float>{1, 0, birch::AnimationCurve::smooth}.sample(d.age / 37.F);
        const auto center = reactor(d);
        const float range = 23.F;
        const float strength = fade * range * range / (25.F + lengthSquared(camera.eye - center));
        if (strength > strongest) {
            strongest = strength;
            camera.movingLight = birch::PointLight{center, range, Vec3{17, 8, 2.5F} * fade};
        }
    }
    for (const auto &b : game.bursts()) {
        const float decay = static_cast<float>(b.life) / static_cast<float>(b.duration);
        const float rad = std::clamp(3.F + b.radius * 1.8F, 4.F, 16.F);
        const auto toEye = camera.eye - b.position;
        const float strength = decay * rad * rad / (25.F + birch::lengthSquared(toEye));
        if (strength <= strongest)
            continue;
        strongest = strength;
        const auto c = blend(b.color, {1.F, .85F, .58F, 1}, .24F);
        // Impacts lie on the struck face. Put the light on the exposed side of that face.
        camera.movingLight =
            birch::PointLight{b.position + Vec3{0, .55F, 0} + birch::normalized(toEye) * .44F, rad,
                              Vec3{c.r * c.r, c.g * c.g, c.b * c.b} * (8.F * decay)};
    }
}

void tri(DrawList &d, Vec3 a, Vec3 b, Vec3 c, Color color) {
    if (cross(b - a, c - a).z < 0)
        std::swap(b, c);
    for (auto p : {a, b, c})
        d.vertices.push_back({p, {0, 0, 1}, color});
}

template <class Depth, class Project>
DrawList flatten(const DrawList &model, Depth depth, Project project) {
    struct Face {
        std::size_t at;
        float depth, light;
    };
    std::vector<Face> faces;
    faces.reserve(model.vertices.size() / 12);
    for (std::size_t i = 0; i < model.vertices.size(); i += 6) {
        const auto &a = model.vertices[i], &b = model.vertices[i + 1], &c = model.vertices[i + 2];
        const auto n = birch::normalized(cross(b.position - a.position, c.position - a.position));
        const auto mid = (a.position + c.position) * .5F;
        const auto [facing, distance] = depth(mid, n);
        if (facing <= 0)
            continue;
        float gain = .60F + .40F * std::max(0.F, dot(n, Vec3{-.36F, .81F, -.44F}));
        if (a.normal == kEmissiveWorldNormal)
            gain = 1.F;
        faces.push_back({i, distance, gain});
    }
    std::stable_sort(faces.begin(), faces.end(),
                     [](const Face &a, const Face &b) { return a.depth > b.depth; });
    DrawList result;
    result.vertices.reserve(faces.size() * 6);
    for (const auto &face : faces) {
        for (auto i = face.at; i < face.at + 6; i += 3) {
            const auto &v = model.vertices[i];
            tri(result, project(v.position), project(model.vertices[i + 1].position),
                project(model.vertices[i + 2].position), shade(v.color, face.light));
        }
    }
    return result;
}

const DrawList &portrait(Chassis chassis) {
    static const auto portraits = [] {
        std::array<DrawList, 5> result;
        const Vec3 toEye = birch::normalized(Vec3{-.66F, .36F, -.73F});
        const auto right = birch::normalized(cross({0, 1, 0}, toEye)), up = cross(toEye, right);
        for (int i = 0; i < 5; ++i) {
            DrawList model;
            if (i == 3)
                airframe(model, {}, 0, 0);
            else if (i == 4)
                soldier(model, {});
            else
                mech(model, static_cast<Chassis>(i), {}, 0, {}, 0);
            result[i] = flatten(
                model, [=](Vec3 p, Vec3 n) { return std::pair{dot(n, toEye), -dot(p, toEye)}; },
                [=](Vec3 p) { return Vec3{dot(p, right), -dot(p, up), 0}; });
        }
        return result;
    }();
    return portraits[index(chassis)];
}

void cockpit(DrawList &foreground, const Game &game, float recoil, float walk, float width,
             float height, float fov) {
    // Project a cabin-mounted primary into Birch's depth-independent foreground pass.
    // Three distinct assemblies share a mount so their axes converge toward the same reticle.
    // Hold the foreground rig at a comfortable eye distance through a deep pilot zoom.
    const float itemFov = std::max(fov, 60.F);
    const float focal = height * .5F / std::tan(itemFov * std::numbers::pi_v<float> / 360.F);
    const auto &p = game.player();
    const auto chassis = p.chassis;
    const auto shell = signal[index(chassis)];
    DrawList model;
    const float bob = .008F * walk - p.impact.phase() * .046F;
    const auto part = [&](float x, float y, float z, Vec3 size, Color color) {
        brick(model,
              {x, y + (chassis == Chassis::pilot ? 0.F : bob),
               z - (chassis == Chassis::pilot ? 0.F : recoil * .7F)},
              size, color);
    };
    const float reloadPhase =
        p.reloadTicks ? 1.F - static_cast<float>(p.reloadTicks) / game.reload_duration() : 0.F;
    const auto ease = [](float t) {
        return birch::AnimationTrack<float>{0, 1, birch::AnimationCurve::smooth}.sample(t);
    };
    const float reloadArc = ease(reloadPhase * 5.F) * ease((1.F - reloadPhase) * 3.4F);
    if (chassis == Chassis::pilot) {
        const float equipPhase =
            1.F - static_cast<float>(p.equipTicks) / pilot_gun(p.selected).equip;
        const int slot = p.equipTicks && equipPhase < .43F ? p.previousWeapon : p.selected;
        const auto &gun = pilot_gun(slot);
        constexpr std::array<float, 6> lengthBySlot{.90F, .52F, 1.64F, 1.23F, 1.26F, .86F};
        const float tube = lengthBySlot[slot],
                    thick = slot == 5 ? .29F : (slot == 3 ? .18F : .105F);
        const float removal =
            ease((reloadPhase - .10F) * 4.F) * (1.F - ease((reloadPhase - .53F) * 4.8F));
        const auto tint = blend(iron, gun.shot.color, .18F);
        part(.36F, -.34F, .71F, {.18F, .22F, .48F}, iron);
        part(.36F, -.29F, 1.01F, {thick + .09F, thick + .055F, .49F}, tint);
        part(.36F, -.28F, 1.3F + tube * .5F, {thick, thick, tube}, steel);
        part(.36F, -.28F, 1.31F + tube, {thick * 1.5F, thick * 1.45F, .11F}, rubber);
        // A scope bridge, belt box, top rail and cutaway receiver create different profiles in
        // hand.
        const Color ceramic{.56F, .56F, .50F, 1}, anodized{.24F, .32F, .38F, 1};
        part(.36F, -.21F, .94F, {.195F, .045F, .36F}, ceramic);
        part(.253F, -.276F, 1.02F, {.028F, .072F, .29F}, anodized);
        for (int n = 0; n < (slot == 1 ? 2 : 4); ++n)
            part(.242F, -.268F, .90F + n * .063F, {.022F, .051F, .034F}, rubber);
        if (slot == 0) {
            for (int n = 0; n < 4; ++n)
                part(.36F, -.205F, 1.33F + n * .086F, {.17F, .04F, .039F}, iron);
            strut(model, {.31F, -.38F, .80F}, {.31F, -.47F, .97F}, .045F, .05F, ceramic);
        } else if (slot == 1) {
            strut(model, {.36F, -.30F, .57F}, {.36F, -.43F, .74F}, .077F, .049F, steel);
            part(.36F, -.19F, .9F, {.20F, .075F, .31F}, anodized);
            part(.36F, -.135F, .80F, {.115F, .035F, .10F}, tint);
        } else if (slot == 3) {
            part(.175F, -.36F, .88F, {.22F, .23F, .29F}, anodized);
            part(.175F, -.239F, .88F, {.237F, .035F, .31F}, ceramic);
            for (int n = 0; n < 5; ++n)
                part(.115F + n * .034F, -.207F, .99F, {.025F, .04F, .10F}, tint);
            for (float x : {.25F, .47F})
                strut(model, {x, -.20F, 1.45F}, {x, -.07F, 1.33F}, .035F, .05F, iron);
            part(.36F, -.07F, 1.33F, {.26F, .041F, .061F}, ceramic);
        } else if (slot == 5) {
            for (float z : {.65F, 1.12F, 1.46F})
                part(.36F, -.29F, z, {.35F, .32F, .061F}, anodized);
            for (float x : {.20F, .52F})
                part(x, -.29F, .97F, {.049F, .12F, .60F}, ceramic);
            part(.18F, -.17F, 1.25F, {.17F, .10F, .10F}, iron);
        }
        if (slot == 2 || slot == 4) {
            float size = slot == 2 ? .15F : .10F;
            part(.36F, -.10F, 1.12F, {size, size, slot == 2 ? .51F : .23F}, iron);
            part(.36F, -.10F, slot == 2 ? .855F : .99F, {size * .70F, size * .68F, .023F},
                 anodized);
            part(.36F, -.10F, slot == 2 ? .84F : .975F, {size * .41F, size * .41F, .014F}, visor);
            if (slot == 2)
                part(.36F, -.007F, 1.05F, {.078F, .066F, .09F}, ceramic);
            else
                for (float x : {.32F, .40F})
                    part(x, -.21F, 1.37F, {.027F, .063F, .24F}, ceramic);
        } else if (slot == 0 || slot == 1)
            part(.36F, -.16F, 1.15F, {.09F, .08F, .075F}, bone);
        if (slot == 3)
            for (float z : {1.44F, 1.58F, 1.72F, 1.86F})
                part(.36F, -.28F, z, {.24F, .22F, .05F}, rubber);
        if (p.cooldown[0] > gun.shot.cooldownTicks - 3 && !p.equipTicks) {
            float flash = slot == 2 ? .29F : slot == 3 ? .22F : .14F;
            part(.36F, -.28F, 1.46F + tube, {flash, flash, .16F}, tint);
            part(.36F, -.28F, 1.58F + tube, {flash * .5F, flash * .5F, .17F}, paper);
        }
        // Serrations and the inspection stripe are part of the held mesh, following recoil and ADS.
        for (int j = 0; j < 5; ++j) {
            part(.36F - thick * .5F - .008F, -.28F, 1.51F + j * .071F, {.020F, .062F, .021F},
                 anodized);
        }
        part(.36F, -.28F + thick * .5F + .009F, 1.50F, {thick * .58F, .018F, .12F}, ceramic);
        for (int j = 0; j < 3; ++j) {
            part(.296F, -.261F, 1.43F + j * .093F, {.022F, .027F, .041F}, steel);
            part(.356F, -.184F, .84F + j * .07F, {.119F, .012F, .019F}, anodized);
        }
        const float magY = -.47F - removal * .31F, magX = .36F - removal * .11F;
        if (slot == 5) {
            part(.36F, -.30F - removal * .13F, .67F - removal * .35F, {.23F, .22F, .45F}, tint);
        } else
            part(magX, magY, slot == 1 ? .80F : 1.02F,
                 {slot == 3 ? .32F : .12F, slot == 1 ? .32F : .23F, slot == 3 ? .27F : .17F},
                 slot == 3 ? iron : bone);
        // Grip positions are in the visible weapon's local space (including the
        // old weapon during stow). The palm meets the *outside* of each lug.
        struct Grips {
            float rearX, rearZ, frontZ, frontY;
        };
        constexpr std::array<Grips, 6> grips{{{.413F, .70F, 1.48F, -.39F},
                                              {.414F, .64F, 1.37F, -.39F},
                                              {.414F, .72F, 1.72F, -.39F},
                                              {.424F, .68F, 1.64F, -.45F},
                                              {.414F, .71F, 1.55F, -.39F},
                                              {.49F, .79F, 1.52F, -.49F}}};
        const auto grip = grips[slot];
        const Vec3 rearLug{grip.rearX, -.48F, grip.rearZ};
        const Vec3 foreLug{.32F, grip.frontY, grip.frontZ};
        brick(model, rearLug, {.084F, .14F, .13F}, iron);
        brick(model, foreLug, {.084F, .13F, .17F}, iron);
        const auto hand = [&](Vec3 palm, Vec3 elbow, float side) {
            const Vec3 wrist = palm + Vec3{side * .060F, -.071F, -.077F};
            const Vec3 seam = lerp(elbow, wrist, .62F);
            strut(model, elbow, seam, .125F, .126F, {.22F, .25F, .23F, 1});
            strut(model, seam, wrist, .104F, .102F, {.27F, .30F, .26F, 1});
            brick(model, wrist, {.096F, .092F, .103F}, iron);
            brick(model, palm, {.108F, .105F, .127F}, rubber);
            for (int k = 0; k < 3; ++k)
                brick(model, palm + Vec3{side * .030F, .054F, -.040F + k * .040F},
                      {.046F, .016F, .026F}, {.32F, .32F, .28F, 1});
            brick(model, palm + Vec3{side * .059F, -.004F, -.012F}, {.016F, .066F, .072F}, steel);
        };
        hand(rearLug + Vec3{.096F, -.017F, 0}, {.69F, -.67F, .45F}, 1);
        const Vec3 rest = foreLug + Vec3{-.096F, -.017F, 0};
        const Vec3 loader =
            slot == 5 ? Vec3{.36F - .115F - .054F, -.40F - removal * .13F, .67F - removal * .35F}
                      : Vec3{magX - (slot == 3 ? .16F : .06F) - .054F, magY - .045F,
                             slot == 1 ? .80F : 1.02F};
        const float reach =
            ease((reloadPhase - .015F) * 6.F) * (1.F - ease((reloadPhase - .80F) * 5.F));
        Vec3 palm = lerp(rest, loader, reach);
        palm.y -= .18F * 4.F * reach * (1.F - reach);
        palm.x -= .08F * 4.F * reach * (1.F - reach);
        hand(palm, {-.10F, -.72F, .49F}, -1);
        // Angle the held assembly across the screen and leave the reticle clear.
        for (auto &v : model.vertices) {
            v.position.y += bob;
            v.position.z -= recoil * .7F;
            const auto off = v.position.z - .75F;
            v.position.x += .09F - .105F * off;
            v.position.y -= .018F;
        }
        const float equip =
            equipPhase < .43F ? ease(equipPhase / .43F) : 1.F - ease((equipPhase - .43F) / .57F);
        const float focus = p.focus.phase(), kick = p.kick.phase() * (slot == 2   ? .17F
                                                                      : slot == 4 ? .12F
                                                                      : slot == 1 ? .041F
                                                                                  : .078F);
        // Bring the sight toward the same reticle the camera traces. The shot
        // kick drives the shoulder, separate from the extracted magazine.
        for (auto &v : model.vertices) {
            v.position.x -= focus * .31F;
            v.position.y += focus * .105F + kick * (v.position.z - .65F);
            v.position.z -= kick;
        }
        for (auto &v : model.vertices) {
            auto q = v.position - Vec3{.36F, -.40F, .72F};
            float angle = reloadArc * .64F;
            v.position = {.36F + q.x * std::cos(angle) - q.y * std::sin(angle) - reloadArc * .12F,
                          -.40F + q.y * std::cos(angle) + q.x * std::sin(angle) - equip * .42F +
                              reloadArc * .06F,
                          q.z + .72F + equip * .18F};
        }
    } else if (chassis == Chassis::aircraft) {
        for (float side : {-1.F, 1.F}) {
            strut(model, {side * .51F, -.57F, .56F}, {side * 1.29F, .83F, 1.51F}, .065F, .065F,
                  iron);
            part(side * .38F, -.50F, .88F, {.28F, .15F, .17F}, rubber);
            part(side * .38F, -.413F, .88F, {.22F, .019F, .12F}, visor);
        }
    } else {
        part(.62F, -.54F, .93F, {.36F, .34F, .38F}, rubber);
        part(.60F, -.45F, 1.28F, {.38F, .34F, .55F}, shell);
        part(.59F, -.45F, 1.65F, {.30F, .27F, .31F}, iron);
        switch (chassis) {
        case Chassis::light:
            part(.56F, -.40F, 1.95F, {.16F, .19F, .70F}, steel);
            part(.56F, -.36F, 2.42F, {.11F, .11F, .46F}, iron);
            part(.56F, -.34F, 2.58F, {.19F, .16F, .18F}, bone);
            part(.62F, -.265F, 1.26F, {.13F, .04F, .33F}, visor);
            break;
        case Chassis::medium:
            for (const float sign : {-1.F, 1.F}) {
                part(.58F + .09F * sign, -.41F, 2.03F, {.12F, .15F, .77F}, steel);
                part(.58F + .09F * sign, -.41F, 2.40F, {.17F, .18F, .19F}, shell);
            }
            part(.58F, -.25F, 1.34F, {.22F, .065F, .32F}, bone);
            break;
        case Chassis::heavy:
            part(.57F, -.37F, 1.82F, {.37F, .32F, .52F}, shell);
            part(.57F, -.36F, 2.22F, {.23F, .23F, .48F}, steel);
            part(.57F, -.36F, 2.52F, {.34F, .30F, .23F}, iron);
            part(.57F, -.21F, 1.70F, {.19F, .045F, .26F}, bone);
            break;
        default:
            break;
        }
        for (int i = 0; i < 3; ++i)
            part(.405F, -.45F, 1.16F + i * .112F, {.032F, .17F, .048F}, steel);
        for (auto &v : model.vertices)
            v.position.y -= reloadArc * .09F;
    }
    const auto flat = flatten(
        model, [](Vec3 p, Vec3 n) { return std::pair{-dot(n, p), p.z}; },
        [=](Vec3 p) {
            return Vec3{width * .5F + focal * p.x / p.z, height * .5F - focal * p.y / p.z, 0};
        });
    foreground.vertices.insert(foreground.vertices.end(), flat.vertices.begin(),
                               flat.vertices.end());
}

void caption(DrawList &d, float x, float y, std::string_view value, float scale,
             Color color = paper) {
    d.text(x, y, std::string(value), scale, color);
}
void centered(DrawList &d, float x, float y, std::string_view value, float scale,
              Color color = paper) {
    caption(d, x - d.text_width(value, scale) * .5F, y, value, scale, color);
}
void keycap(DrawList &d, float x, float y, float width, std::string_view key) {
    birch::ui::hud_rounded_fill(d, x, y, width, 17, 3, inset);
    centered(d, x + width * .5F, y + 1, key, 1.55F);
}

std::string decimal_tenth(int ticks) {
    const int tenths = (ticks + 5) / 6;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + "s";
}

std::string elapsed(int tick) {
    const int sec = tick / 60;
    return std::to_string(sec / 60) + (sec % 60 < 10 ? ":0" : ":") + std::to_string(sec % 60);
}

void selection(DrawList &d, float w, float h, const Player &p, bool online) {
    const float card = (w - 86.F) / 5.F, x = 27.F, y = (h - 290.F) * .5F;
    d.rect(0, 0, w, h, {.035F, .05F, .057F, .78F});
    caption(d, x, y - 42, online ? "Deploy to Cinder Basin" : "Deploy to Sunspire", 3.1F);
    for (int i = 0; i < 5; ++i) {
        const auto c = static_cast<Chassis>(i);
        const float left = x + i * (card + 8.F);
        birch::ui::hud_card(d, left, y, card, 282);
        if (c == p.chassis)
            birch::ui::hud_rounded_fill(d, left + 3, y + 3, card - 6, 3, 1, birch::ui::panelAction);
        keycap(d, left + 10, y + 12, 22, std::to_string(i + 1));
        caption(d, left + 41, y + 13, weight[i], 1.60F, muted);
        caption(d, left + 11, y + 36, frame(c).name, 2.86F);
        const float scale = i == 4 ? 39.F : (i == 3 ? 13.F : 11.F);
        for (const auto &v : portrait(c).vertices)
            d.vertices.push_back(
                {v.position * scale + Vec3{left + card * .54F, y + (i == 3 ? 108.F : 145.F), 0},
                 v.normal, v.color});
        caption(d, left + 11, y + 160, std::to_string(static_cast<int>(frame(c).armor)) + " armor",
                1.77F);
        if (i == 4) {
            caption(d, left + 11, y + 186, "1 AR      2 SMG", 1.55F);
            caption(d, left + 11, y + 207, "3 Sniper    4 LMG", 1.55F);
            caption(d, left + 11, y + 228, "5 DMR", 1.55F);
            caption(d, left + 11, y + 249, "6  Rocket Launcher", 1.65F);
        } else
            for (int j = 0; j < 4; ++j)
                caption(d, left + 11, y + 186.F + j * 21.F,
                        std::string(keys[j]) + "  " + std::string(frame(c).weapons[j].name), 1.52F);
    }
    caption(d, x, y + 298,
            online ? "1-5   Redeploy at the strip       Tab   Resume       Esc   Menu"
                   : "1-5   Deploy and restart       Tab   Resume       Esc   Pause",
            1.77F);
}
std::string clock_time(int ticks) {
    char value[32];
    std::snprintf(value, sizeof(value), "%.2f", ticks / 60.0);
    return value;
}
void result(DrawList &d, float w, float h, const Game &g) {
    if (g.gauntlet()) {
        const auto &s = g.score();
        birch::ui::hud_card(d, w * .5F - 208, h * .5F - 83, 416, 166);
        centered(d, w * .5F, h * .5F - 66,
                 g.phase() == Phase::victory ? "Timing gate cleared" : "Course missed", 3.3F);
        if (g.phase() == Phase::victory) {
            centered(d, w * .5F, h * .5F - 20,
                     "Raw " + clock_time(s.raw) + "    +" +
                         std::to_string((course::count - s.hits) * 2) + " s    " +
                         std::to_string(s.hits) + "/15",
                     1.95F);
            centered(d, w * .5F, h * .5F + 10,
                     "Adjusted " + clock_time(s.adjusted()) + "     Best " + clock_time(s.best),
                     2.F);
        }
        centered(d, w * .5F, h * .5F + 49, "G   Retry       Esc   Menu", 1.8F, muted);
        return;
    }
    if (g.phase() == Phase::defeat && g.player().chassis != Chassis::pilot &&
        std::ranges::any_of(g.deaths(), [&](const TitanDeath &d) {
            return !d.hostile && d.age < 90 && d.feet == g.player().feet;
        })) {
        centered(d, w * .5F, h - 65, "Deployment lost    /    R   Redeploy", 1.9F, muted);
        return;
    }
    const bool won = g.phase() == Phase::victory;
    const float x = w * .5F - 167, y = h * .5F - 70;
    d.rect(0, 0, w, h, {.035F, .05F, .057F, .52F});
    birch::ui::hud_card(d, x, y, 334, 140);
    d.rect(x, y, 334, 3, won ? signal[0] : signal[2]);
    centered(d, w * .5F, y + 20, won ? "Relay secured" : "Deployment lost", 3.7F);
    centered(d, w * .5F, y + 66, std::to_string(g.kills()) + " kills     " + elapsed(g.tick()), 2.F,
             muted);
    centered(d, w * .5F, y + 102,
             g.basin() ? "R   Redeploy     Tab   Chassis" : "R   Restart      Tab   Chassis", 1.9F);
}

void hud(DrawList &d, float w, float h, const Game &g) {
    const auto &p = g.player();
    const auto &spec = frame(p.chassis);
    const auto accent = signal[index(p.chassis)];
    constexpr float margin = 14.F;
    birch::ui::hud_card(d, margin, 44.F, 207, 50);

    if (g.basin()) {
        caption(d, margin + 13, 51, "Cinder Basin", 2.15F);
        caption(d, margin + 13, 73,
                std::to_string(g.allies().size() + 1) + "/5   " + std::to_string(g.kills()) +
                    (g.kills() == 1 ? " squad kill" : " squad kills"),
                1.65F, muted);
        constexpr Color cyan{.21F, .98F, .88F, 1};
        const Vec3 right{-std::cos(p.yaw), 0, -std::sin(p.yaw)};
        const Vec3 forward{std::sin(p.yaw), 0, -std::cos(p.yaw)};
        birch::ui::hud_card(d, margin, 100, 154, 154);
        const Color grid{.65F, .85F, .89F, .16F};
        for (float offset : {37.F, 77.F, 117.F}) {
            d.rect(margin + offset, 105, 1, 144, grid);
            d.rect(margin + 5, 100 + offset, 144, 1, grid);
        }

        const auto dot_at = [&](Vec3 pos, Color c, float size, bool clamp) {
            auto delta = pos - p.feet;
            auto x = dot(delta, right) * .40F, y = -dot(delta, forward) * .40F;
            float limit = std::max(std::abs(x), std::abs(y)) / 68.F;
            if (limit > 1 && !clamp)
                return;
            d.rect(margin + 77 + x / std::max(1.F, limit) - size * .5F,
                   177 + y / std::max(1.F, limit) - size * .5F, size, size, c);
        };
        for (const auto &u : g.defenders())
            dot_at(u.feet, u.unit == Unit::rifleman ? paper : Color{1, .52F, .12F, 1},
                   u.unit == Unit::rifleman ? 3.F : 6.F, false);
        for (const auto &[id, other] : g.allies()) {
            if (other.armor <= 0)
                continue;
            dot_at(other.feet, cyan, 6, true);
            auto at = other.feet + Vec3{0, frame(other.chassis).height + 1.F, 0};
            if (auto xy = birch::ui::project_world_anchor(g.camera(), {w, h}, at)) {
                const auto tag = "Pilot " + std::to_string(id);
                const auto width = d.text_width(tag, 1.5F) + 12;
                birch::ui::hud_card(d, xy->x - width * .5F, xy->y - 4, width, 21);
                centered(d, xy->x, xy->y, tag, 1.5F, cyan);
            }
        }
        dot_at(p.feet, cyan, 8, true);
        d.rect(margin + 76, 167, 2, 7, cyan);
    } else if (g.gauntlet()) {
        const auto &s = g.score();
        caption(d, margin + 13, 51.F,
                s.started < 0 ? "Skyhook / staging"
                              : clock_time(s.raw) + " s     " + std::to_string(s.hits) + "/15",
                2.1F);
        caption(d, margin + 13, 73.F, s.best ? "Best " + clock_time(s.best) : "Pilot's Gauntlet",
                1.6F, muted);
    } else {
        caption(d, margin + 13, 51.F, Arena::sectors[g.sector()], 2.15F);
        caption(d, margin + 13, 73.F,
                g.defenders().empty() ? "Advance to marker"
                                      : std::to_string(g.defenders().size()) + " defenders",
                1.69F, muted);
        if (g.defenders().empty()) {
            Vec3 target{Arena::gateX[g.sector()], 3.5F, Arena::checkpoints[g.sector()]};
            if (auto xy = birch::ui::project_world_anchor(g.camera(), {w, h}, target)) {
                if (xy->y > 80 && xy->y < h - 90) {
                    constexpr Color lamp{.50F, 1, .73F, 1};
                    float px = xy->x, py = xy->y;
                    d.rect(px - 10, py, 6, 2, lamp);
                    d.rect(px + 4, py, 6, 2, lamp);
                    d.rect(px - 1, py - 10, 2, 6, lamp);
                }
            }
        }
    }
    const std::string status = g.gauntlet()                  ? "G   Retry     Esc   Menu"
                               : p.chassis == Chassis::pilot ? "V   Camera    RMB   Zoom"
                               : p.chassis == Chassis::aircraft
                                   ? "A/D   Bank    Space/Ctrl   Altitude"
                                   : "V   Camera    RMB   Zoom";
    const float sw = d.text_width(status, 1.52F) + 20.F;
    birch::ui::hud_card(d, w - margin - sw, 44, sw, 25);
    caption(d, w - margin - sw + 10, 50, status, 1.52F, muted);
    const float foot = h - margin - 64;
    birch::ui::hud_card(d, margin, foot, 197, 64);
    birch::ui::draw_icon(d, birch::ui::UiIcon::shield, margin + 9, foot + 6, 16);
    caption(d, margin + 31, foot + 7, spec.name, 1.85F);
    birch::ui::draw_value_bar(d, margin + 11, foot + 29, 175, "Armor",
                              std::to_string(static_cast<int>(std::ceil(p.armor))) + "/" +
                                  std::to_string(static_cast<int>(spec.armor)),
                              p.armor, spec.armor,
                              p.armor < spec.armor * .24F ? signal[2] : accent);
    const bool pilot = p.chassis == Chassis::pilot;
    if (p.chassis != Chassis::aircraft && !g.gauntlet()) {
        birch::ui::hud_card(d, margin, foot - 38, 197, 35);
        birch::ui::draw_value_bar(
            d, margin + 11, foot - 35, 175, pilot ? "Jump kit" : "Jets",
            pilot ? (p.jetFuel ? "Ready" : "Spent")
                  : std::to_string(100 * p.jetFuel / Player::jetCapacity) + "%",
            float(p.jetFuel), float(Player::jetCapacity), p.jetTicks ? signal[3] : accent);
    }
    if (pilot) {
        const auto &hook = p.hook;
        const float top = foot - (g.gauntlet() ? 38.F : 76.F);
        birch::ui::hud_card(d, margin, top, 197, 35);
        birch::ui::draw_value_bar(d, margin + 11, top + 3, 175, "R   Grapple",
                                  hook.active     ? "Release"
                                  : hook.cooldown ? decimal_tenth(hook.cooldown)
                                                  : "Ready",
                                  float(Hook::recharge - hook.cooldown), float(Hook::recharge),
                                  signal[0]);
    }
    const size_t count = pilot ? pilotSlots : 4;
    birch::ui::ActionBar bar(count);
    std::array<birch::ui::ActionSlotView, pilotSlots> slots{};
    constexpr std::array<std::string_view, pilotSlots> digits{"1", "2", "3", "4", "5", "6"};
    for (size_t i = 0; i < count; ++i) {
        auto &slot = slots[i];
        slot.keyLabel = pilot ? digits[i] : keys[i];
        slot.name = pilot ? pilot_gun(static_cast<int>(i)).shot.name : spec.weapons[i].name;
        // Use both stock text rows for the full secondary label at small resolutions.
        if (pilot && i == 5) {
            slot.keyLabel = "6  Rocket";
            slot.name = "Launcher";
        }
        slot.action = birch::ui::ActionId{static_cast<unsigned>(i + 1)};
        if (!pilot && i && p.cooldown[i])
            slot.cooldownRemaining =
                static_cast<float>(p.cooldown[i]) / spec.weapons[i].cooldownTicks;
    }
    if (pilot)
        bar.move_selection(p.selected);
    bar.draw(d, {w, h}, {slots.data(), count}, margin);
    const float ammoX = w - margin - 214;
    birch::ui::hud_card(d, ammoX, foot, 214, 64);
    caption(d, ammoX + 11, foot + 7, pilot ? pilot_gun(p.selected).shot.name : spec.weapons[0].name,
            1.85F);
    if (p.reloadTicks) {
        const float duration = static_cast<float>(g.reload_duration());
        birch::ui::draw_value_bar(d, ammoX + 11, foot + 29, 192, "Reload",
                                  decimal_tenth(p.reloadTicks), duration - p.reloadTicks, duration,
                                  accent);
    } else {
        birch::ui::draw_value_bar(
            d, ammoX + 11, foot + 29, 192, pilot ? "X   Reload" : "R   Reload",
            std::to_string(p.ammo) + "/" + std::to_string(g.magazine()), static_cast<float>(p.ammo),
            static_cast<float>(g.magazine()), accent);
    }
    const float cx = w * .5F, cy = h * .5F;
    const auto mark = [&](float x, float y, float width, float height) {
        d.rect(x - 1, y - 1, width + 2, height + 2, {.045F, .06F, .06F, .88F});
        d.rect(x, y, width, height, paper);
    };
    if (pilot && p.focus.phase() >= .50F) {
        // The HUD uses the optical center in drawable pixels, independent of
        // recoil animation, camera roll, and the offset first-person model.
        d.rect(cx - 2.5F, cy - 2.5F, 5, 5, {.06F, .014F, .012F, 1.F});
        d.rect(cx - 1.5F, cy - 1.5F, 3, 3, {.99F, .18F, .13F, 1.F});
    } else {
        mark(cx - 13, cy - .6F, 6, 1.2F);
        mark(cx + 7, cy - .6F, 6, 1.2F);
        mark(cx - .6F, cy + 7, 1.2F, 5);
        mark(cx - 1, cy - 1, 2, 2);
    }
    if (pilot && p.traversal.wallSide) {
        // A short turquoise bracket hugs the contact side of the sight.
        const float side = static_cast<float>(p.traversal.wallSide);
        const float x = cx + side * 31.F;
        const auto stroke = [&](float dx, float dy, float width, float height, Color color) {
            d.rect(x + side * dx - width * .5F, cy + dy - height * .5F, width, height, color);
        };
        for (bool outline : {true, false}) {
            const float pad = outline ? 2.F : 0.F;
            const Color color = outline ? Color{.02F, .06F, .07F, .88F} : signal[0];
            stroke(0, 0, 2.5F + pad, 22 + pad, color);
            for (float y : {-10.F, 10.F})
                stroke(-2.5F, y, 7.5F + pad, 2 + pad, color);
        }
    }
    if (!g.gauntlet()) {
        const auto score = "Score   " + std::to_string(p.points);
        const float scoreW = d.text_width(score, 1.75F) + 20;
        birch::ui::hud_card(d, w - margin - scoreW, 73, scoreW, 26);
        caption(d, w - margin - scoreW + 10, 78, score, 1.75F, paper);
        float y = cy - 37.F;
        for (const auto &a : p.awards) {
            const int age = g.tick() - a.tick;
            if (!a.points || age < 0 || age >= 68)
                continue;
            const float alpha = std::min(1.F, (68 - age) / 20.F);
            const float pop = std::max(0.F, 1.F - age / 12.F);
            const float scale = 2.85F + 1.25F * pop * pop;
            const float t = age / 68.F;
            const float top = y - 18.F * t * (2.F - t);
            const auto value = "+" + std::to_string(a.points);
            const Color shadow{.045F, .031F, .012F, alpha};
            caption(d, cx + 52, top + 2, value, scale, shadow);
            caption(d, cx + 50, top, value, scale,
                    {1.F, .84F + .16F * pop, .14F + .68F * pop, alpha});
            const float label = cx + 60 + d.text_width(value, scale);
            const auto name = a.points == 10 ? "TITAN" : a.points == 5 ? "PLAYER" : "INFANTRY";
            caption(d, label + 1, top + 7, name, 1.58F, shadow);
            caption(d, label, top + 6, name, 1.58F, {1.F, .93F, .64F, alpha});
            y -= 34.F;
        }
    }
    int lastPulse = 0, sameTick = 0;
    for (auto i = p.hits.ticks.rbegin(); i != p.hits.ticks.rend(); ++i) {
        const int age = g.tick() - *i;
        if (!*i || age < 0 || age >= HitPulses::lifetime)
            continue;
        const auto start = d.vertices.size();
        birch::ui::HitMarker{}.draw(d, {w, h}, HitPulses::opacity(age));
        const Vec3 center{cx, cy, 0.F};
        sameTick = *i == lastPulse ? sameTick + 1 : 0;
        lastPulse = *i;
        const float expansion = 1.F + .10F * age + .17F * sameTick;
        for (auto n = start; n < d.vertices.size(); ++n)
            d.vertices[n].position = center + (d.vertices[n].position - center) * expansion;
    }
    if (p.damageFlash > 0) {
        const Color danger{1.F, .30F, .20F, static_cast<float>(p.damageFlash) / 14.F};
        d.rect(0, 0, w, 4, danger);
        d.rect(0, h - 4, w, 4, danger);
        d.rect(0, 0, 4, h, danger);
        d.rect(w - 4, 0, 4, h, danger);
    }
}
} // namespace

void basin_sky(birch::CameraView &camera, float haze, int tick, bool cycle) {
    const float w = Arena::wetness(camera.eye.x, camera.eye.z);
    const float hour = cycle ? std::fmod(14.F + tick / 2100.F, 24.F) : 14.F;
    auto &sky = camera.atmosphere;
    sky = birch::sample_atmosphere(hour, 1.F,
                                   {std::lerp(1.02F, .83F, w), std::lerp(1.29F, .24F, w), 1.F});
    // Scattered light under cloud cover. Keep the night sky dark during the cycle.
    const float day = sky.ambient[3];
    for (int i = 0; i < 3; ++i) {
        constexpr std::array<float, 3> cloud{.42F, .53F, .56F}, sand{.85F, .75F, .58F};
        sky.horizon[i] =
            std::lerp(sky.horizon[i], std::lerp(sand[i], cloud[i], w), day * (.54F + .46F * w));
        sky.zenith[i] = std::lerp(sky.zenith[i], cloud[i] * .72F, day * w);
    }
    sky.key[3] *= 1 - w;
    const float gust = .11F * std::sin(tick * .005F + camera.eye.z * .018F);
    const float veil = 1.F - std::clamp((camera.eye.y - 45.F) / 130.F, 0.F, .80F);
    camera.haze_scale = haze * (.30F + veil * w * w * (1.42F + gust));
}

birch::ShadowCasterRange draw_game(const Game &game, birch::CameraView &camera, DrawList &scene,
                                   DrawList &translucent, DrawList &ui, DrawList &foreground,
                                   int width, int height, bool selecting) {
    if (game.basin())
        basin_sky(camera, game.haze, game.tick(), game.cycleDay);
    else {
        // Dusk leaves enough ambient fill to distinguish both sides of steelwork while
        // the industrial horizon and local impacts supply the warm light.
        camera.atmosphere = birch::sample_atmosphere(
            game.cycleDay ? std::fmod(15.5F + game.tick() / 2100.F, 24.F) : 15.5F, 1.F,
            {.94F, .94F, .90F});
        for (auto *sky : {&camera.atmosphere.horizon, &camera.atmosphere.zenith}) {
            const float grey = .30F * (*sky)[0] + .55F * (*sky)[1] + .15F * (*sky)[2];
            (*sky)[0] = std::lerp((*sky)[0], grey * 1.02F, .66F);
            (*sky)[1] = std::lerp((*sky)[1], grey, .66F);
            (*sky)[2] = std::lerp((*sky)[2], grey * .94F, .66F);
        }
        camera.haze_scale = game.haze;
    }
    illumination(camera, game);
    const auto firstCaster = scene.vertices.size();
    const auto &p = game.player();
    const auto &spec = frame(p.chassis);
    const float gait = std::sin(p.stride * 1.74F) *
                       std::clamp(std::hypot(p.velocity.x, p.velocity.z) * .55F, 0.F, 1.F);
    const float recoil = p.kick.phase() * .29F + p.aimKick * 3.25F;
    if (!game.gauntlet() && !game.basin())
        game.mission().draw_gates(scene);
    if (game.gauntlet())
        for (size_t i = 0; i < course::plates.size(); ++i) {
            if (game.score().down[i])
                continue;
            const auto at = course::plates[i];
            const Color lamp = i == course::count ? visor : Color{.99F, .43F, .15F};
            brick(scene, at + Vec3{0, .43F, 0}, {.13F, .86F, .13F}, iron);
            brick(scene, at + Vec3{0, 1.03F, 0}, {.66F, .80F, .19F}, rubber);
            brick(scene, at + Vec3{0, 1.54F, 0}, {.37F, .37F, .21F}, steel);
            for (float s : {-1.F, 1.F})
                strut(scene, at + Vec3{s * .4F, .93F, 0}, at + Vec3{s * .34F, 1.31F, 0}, .12F, .12F,
                      bone);
            brick(scene, at + Vec3{0, 1.19F, .113F}, {.42F, .24F, .04F}, lamp, true);
            brick(scene, at + Vec3{0, 1.55F, .124F}, {.26F, .075F, .04F}, lamp, true);
        }
    const auto delta = camera.eye - p.feet;
    if (p.chassis != Chassis::aircraft || p.flight.grounded)
        deck_contact(translucent, game.mission(), p.feet, spec.radius);
    if (p.armor > 0 && !p.firstPerson && std::hypot(delta.x, delta.z) > spec.radius + 1.F) {
        jump_kit(scene, p, game.tick());
        if (p.chassis == Chassis::pilot)
            friendly_pilot(scene, p);
        else if (p.chassis == Chassis::aircraft)
            airframe(scene, p.flight, p.thrust.phase(), game.tick());
        else
            mech(scene, p.chassis, p.feet, p.hullYaw, p.gait, recoil, p.pitch + p.aimKick,
                 p.jumpPrep ? .7F : 0.F, false, p.yaw - p.hullYaw);
    }
    if (p.armor > 0 && p.firstPerson && !selecting)
        cockpit(foreground, game, recoil, gait, static_cast<float>(width),
                static_cast<float>(height), camera.fov_deg);
    for (const auto &[id, other] : game.allies()) {
        if (other.armor <= 0 ||
            lengthSquared(other.feet - p.feet) > game.drawDistance * game.drawDistance)
            continue;
        jump_kit(scene, other, game.tick());
        if (other.chassis == Chassis::pilot)
            friendly_pilot(scene, other);
        else if (other.chassis == Chassis::aircraft)
            airframe(scene, other.flight, other.thrust.phase(), game.tick());
        else
            mech(scene, other.chassis, other.feet, other.hullYaw, other.gait, 0, other.pitch, 0,
                 false, other.yaw - other.hullYaw);
    }
    for (const auto &u : game.defenders()) {
        deck_contact(translucent, game.mission(), u.feet, u.radius);
        if (u.unit == Unit::rifleman)
            soldier(scene, u);
        else
            mech(scene, u.unit == Unit::lancer ? Chassis::light : Chassis::heavy, u.feet, u.yaw,
                 u.gait, u.recoil.phase() * .41F, 0, u.brace.phase(), true, 0, u.guard.phase());
    }
    const birch::ShadowCasterRange casters{firstCaster, scene.vertices.size() - firstCaster};
    auto tether = [&](const Player &pilot, bool firstPerson) {
        if (!pilot.hook.active || pilot.armor <= 0)
            return;
        const auto end = pilot.hook.anchor;
        const Vec3 left{std::cos(pilot.yaw), 0, std::sin(pilot.yaw)};
        const auto forward = normalized(camera.target - camera.eye);
        auto start = firstPerson ? camera.eye + forward * .43F + left * .33F + Vec3{0, -.24F, 0}
                                 : pilot.feet + left * .31F + Vec3{0, 1.22F, 0};
        const float near = dot(start - camera.eye, forward);
        const float far = dot(end - camera.eye, forward);
        if (std::max(near, far) < .17F)
            return;
        if (near < .17F)
            start = lerp(start, end, (.17F - near) / (far - near));
        const auto to = far < .17F ? lerp(start, end, (near - .17F) / (near - far)) : end;
        if (lengthSquared(start - to) < .001F)
            return;
        strut(scene, start, to, .015F, .015F, signal[0], true);
        const auto axis = normalized(to - start);
        for (float offset = float(game.tick() % 8) * .15F; offset < length(to - start) - .15F;
             offset += 1.2F)
            strut(scene, start + axis * offset, start + axis * (offset + .14F), .027F, .027F, paper,
                  true);
        if (far > .38F) {
            brick(scene, end, {.26F, .26F, .26F}, iron);
            brick(scene, end - axis * .14F, {.18F, .18F, .18F}, signal[0], true);
        }
    };
    tether(p, p.firstPerson);
    for (const auto &[id, other] : game.allies())
        tether(other, false);
    for (const auto &shot : game.projectiles())
        projectile(scene, shot);
    for (const auto &t : game.tracers()) {
        auto [a, b] = t.segment();
        auto dir = normalized(camera.target - camera.eye);
        float near = dot(a - camera.eye, dir), far = dot(b - camera.eye, dir);
        if (std::max(near, far) < .16F || lengthSquared(b - a) < .0001F)
            continue;
        if (near < .16F)
            a = lerp(a, b, (.16F - near) / (far - near));
        else if (far < .16F)
            b = lerp(a, b, (near - .16F) / (near - far));
        strut(scene, a, b, t.width, t.width, blend(t.color, paper, .56F), true);
        const auto mid = (a + b) * .5F;
        const auto axis = normalized(b - a), eye = normalized(camera.eye - mid);
        auto across = normalized(cross(axis, eye));
        if (lengthSquared(across) < .001F)
            across = normalized(cross(dir, Vec3{0, 1, 0}));
        // The glow surrounds just the moving slug, even on its first visible tick.
        soft_disc(translucent, mid, across * t.width * 2.F,
                  (b - a) * .57F + cross(eye, across) * t.width * .75F,
                  {t.color.r, t.color.g, t.color.b, .30F});
    }
    for (const auto &d : game.deaths()) {
        if (lengthSquared(d.feet - camera.eye) > 240.F * 240.F)
            continue;
        if (d.explosion)
            detonate(scene, translucent, camera.eye, d);
        else
            collapse(scene, translucent, game.mission(), d);
    }
    for (const auto &b : game.bursts())
        eruption(scene, translucent, camera.eye, b);

    if (width <= 0 || height <= 0)
        return casters;
    const auto begin = ui.vertices.size();
    const auto oldFace = ui.text_style;
    ui.text_style = DrawList::TextStyle::modern;
    const float scale =
        std::min(static_cast<float>(width) / 1080.F, static_cast<float>(height) / 640.F);
    const float w = static_cast<float>(width) / scale, h = static_cast<float>(height) / scale;
    if (selecting)
        selection(ui, w, h, p, game.basin());
    else if (game.phase() != Phase::active)
        result(ui, w, h, game);
    else
        hud(ui, w, h, game);
    for (auto i = begin; i < ui.vertices.size(); ++i)
        ui.vertices[i].position *= scale;
    ui.text_style = oldFace;
    return casters;
}

void present(birch::Renderer &renderer, const Game &game, birch::CameraView camera,
             birch::DrawList &scene, birch::DrawList &alpha, const birch::DrawList &ui,
             birch::DrawList &foreground, bool reverseTerrain, birch::ShadowCasterRange actorCasters) {
    std::array casters{actorCasters, birch::ShadowCasterRange{}};
    const float roll = game.player().traversal.lean;
    renderer.set_terrain_layer(game.basin()      ? 5
                               : game.gauntlet() ? (reverseTerrain ? 4 : 3)
                                                 : (reverseTerrain ? 2 : 0));
    if (roll != 0.F) {
        // CameraView has a fixed up axis. For the short wall-run bank, draw the
        // arena through the same eye-space rotation as actors, normals and lights.
        const auto axis = normalized(camera.target - camera.eye);
        const float c = std::cos(roll), s = std::sin(roll);
        const auto rotate = [&](Vec3 v) {
            return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.F - c));
        };
        const auto &terrain = game.mission().geometry(game.gauntlet()).vertices;
        const auto firstTerrainCaster = scene.vertices.size();
        if (game.basin()) {
            // Bound the dynamic wall-bank batch to the local yards.
            for (const auto &section : game.mission().sections()) {
                if (lengthSquared(section.center - camera.eye) > 420.F * 420.F)
                    continue;
                auto begin = terrain.begin() + section.begin;
                scene.vertices.insert(scene.vertices.end(), begin, begin + section.count);
            }
        } else if (reverseTerrain) {
            for (size_t i = terrain.size(); i > 0; i -= 3)
                scene.vertices.insert(scene.vertices.end(), terrain.begin() + i - 3,
                                      terrain.begin() + i);
        } else
            scene.vertices.insert(scene.vertices.end(), terrain.begin(), terrain.end());
        // While banked, the arena is appended to the rotated dynamic scene
        // instead of coming from the renderer's static terrain layer.
        casters[1] = {firstTerrainCaster, scene.vertices.size() - firstTerrainCaster};
        for (auto *batch : {&scene, &alpha})
            for (auto &v : batch->vertices) {
                v.position = camera.eye + rotate(v.position - camera.eye);
                if (v.normal != birch::kEmissiveWorldNormal)
                    v.normal = rotate(normalized(v.normal));
            }
        if (camera.movingLight)
            camera.movingLight->position =
                camera.eye + rotate(camera.movingLight->position - camera.eye);
        auto &sun = camera.atmosphere.sun;
        auto dir = rotate({sun[0], sun[1], sun[2]});
        sun[0] = dir.x;
        sun[1] = dir.y;
        sun[2] = dir.z;
        renderer.set_terrain_layer(1);
    }
    if (camera.graphics.shadows > 0.F)
        camera.shadowCasters = casters;
    renderer.draw(camera, scene, ui, alpha.vertices, {}, foreground.vertices);
    if (roll != 0.F || game.basin() || game.gauntlet() || reverseTerrain)
        renderer.set_terrain_layer(0);
}
} // namespace bittitan
