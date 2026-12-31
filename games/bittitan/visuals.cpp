#include "visuals.hpp"
#include "round_view.hpp"
#include <cstdio>

#include "arena.hpp"
#include "birch/particles.hpp"
#include "birch/ui_components.hpp"
#include "birch/ui_style.hpp"
#include "birch/vision.hpp"
#include "birch/world_glow.hpp"
#include "flag_navigation.hpp"
#include "first_light_orbit.hpp"
#include "game.hpp"
#include "harbor_flight.hpp"
#include "olympus_weather.hpp"
#include "olympus_depot.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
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
constexpr Color xmPolymer{.57F, .49F, .36F, 1}, xmAmber{1.F, .60F, .12F, 1};
constexpr Color pumpCopper{.76F, .29F, .095F, 1}, pumpTrim{1.F, .62F, .16F, 1};
constexpr Color m6Ivory{.82F, .81F, .73F, 1}, m6Copper{.90F, .39F, .12F, 1};
constexpr Color m6Amber{1.F, .61F, .16F, 1};
constexpr Color famasSlate{.26F, .29F, .30F, 1}, famasTrim{.53F, .56F, .54F, 1};
constexpr Color paper = birch::ui::ValueStyle{}.value, muted = birch::ui::ValueStyle{}.label;
constexpr Color inset = birch::ui::panelInset;
constexpr Color healthInk{.81F, .38F, .32F, 1.F}, shieldInk{.23F, .84F, 1.F, 1.F};
constexpr std::array<Color, deploymentCount> paint{{{.24F, .32F, .32F, 1},
                                                    {.42F, .36F, .28F, 1},
                                                    {.32F, .33F, .32F, 1},
                                                    iron,
                                                    iron,
                                                    iron,
                                                    {.33F, .27F, .43F, 1},
                                                    {.51F, .18F, .115F, 1},
                                                    {.56F, .60F, .64F, 1},
                                                    {.12F, .31F, .28F, 1}}};
constexpr std::array<Color, deploymentCount> signal{{{.44F, .96F, .86F, 1},
                                                     {1.F, .74F, .37F, 1},
                                                     {.99F, .58F, .46F, 1},
                                                     {.35F, .85F, 1, 1},
                                                     {.86F, .96F, .42F, 1},
                                                     {1, .71F, .29F, 1},
                                                     {.76F, .55F, 1, 1},
                                                     {1.F, .68F, .14F, 1},
                                                     {.20F, .68F, 1.F, 1},
                                                     {.76F, 1.F, .24F, 1}}};
constexpr std::array<std::string_view, deploymentCount> weight{
    "Light", "Medium", "Heavy", "Flight", "Infantry", "Flight", "Light", "Heavy", "Medium", "Medium"};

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

void pitch_parts(DrawList &d, std::size_t first, Vec3 mount, float pitch) {
    if (std::abs(pitch) < .0001F)
        return;
    const float c = std::cos(pitch), s = std::sin(pitch);
    const auto rotate = [=](Vec3 v) { return Vec3{v.x, c * v.y - s * v.z, s * v.y + c * v.z}; };
    for (auto i = first; i < d.vertices.size(); ++i) {
        auto &v = d.vertices[i];
        v.position = mount + rotate(v.position - mount);
        if (v.normal != kEmissiveWorldNormal)
            v.normal = rotate(v.normal);
    }
}

void walker_leg(DrawList &d, Vec3 hip, Vec3 foot, float width, Color armor, float pitch) {
    const Vec3 ankle = foot + Vec3{0, .28F, .10F};
    const Vec3 knee = lerp(hip, ankle, .52F) + Vec3{0, .09F, -.38F - std::max(0.F, foot.y) * .36F};
    strut(d, hip, knee, width * .81F, width * .78F, iron);
    strut(d, knee, ankle, width * .67F, width * .62F, steel);
    strut(d, hip + Vec3{0, -.03F, .14F}, ankle + Vec3{0, 0, .16F}, width * .23F, width * .23F,
          bone);
    brick(d, knee, {width * 1.1F, .37F, width}, armor);
    const auto shoe = d.vertices.size();
    brick(d, foot + Vec3{0, .16F, -.10F}, {width, .27F, .9F}, armor);
    brick(d, foot + Vec3{0, .06F, -.15F}, {width * 1.12F, .12F, 1.F}, rubber);
    pitch_parts(d, shoe, ankle, pitch);
}

// Slender single-keel scout, asymmetric mill carrier and low bridge-frame siege walker.
void vector_body(DrawList &d, float recoil, float pitch, bool twin, bool leftBarrel) {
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
    for (float side : {-1.F, 1.F}) {
        if (!twin && side > 0)
            continue;
        const auto kick = !twin || leftBarrel == (side > 0) ? recoil : 0.F;
        const float x = .73F * side;
        strut(d, {side * .24F, 2.34F, -.02F}, {x, 2.24F, -.15F}, .22F, .27F, steel);
        const auto i = d.vertices.size();
        brick(d, {x, 2.24F, -.71F + kick}, {.24F, .21F, 1.53F}, iron);
        brick(d, {x, 2.39F, -.65F + kick}, {.15F, .07F, .93F}, bone);
        pitch_parts(d, i, {x, 2.24F, 0}, pitch);
    }
}
void viper_body(DrawList &d, float recoil, float pitch, bool left, bool scanning, int tick) {
    const auto hull = paint[index(Chassis::viper)], lime = signal[index(Chassis::viper)];
    brick(d, {0, 1.74F, 0}, {1.22F, .40F, .96F}, iron);
    brick(d, {0, 2.2F, .07F}, {1.25F, .84F, 1.13F}, hull);
    strut(d, {0, 2.19F, -.62F}, {0, 2.74F, -.32F}, .84F, .51F, steel);
    brick(d, {0, 2.39F, -.86F}, {.73F, .11F, .08F}, rubber);
    brick(d, {0, 2.39F, -.91F}, {.62F, .054F, .03F}, lime, true);
    // A rotating slotted array sits clear of the elevated gun cradles.
    brick(d, {0, 3.30F, .14F}, {.22F, .32F, .24F}, iron);
    const auto radar = d.vertices.size();
    brick(d, {}, {1.40F, .30F, .14F}, steel);
    for (int i = -4; i <= 4; ++i)
        brick(d, {.13F * i, 0, -.081F}, {.085F, .24F, .04F}, scanning ? lime : iron);
    transform(d, radar, {0, 3.48F, .14F}, scanning ? .08F * tick : .23F, {1, 1, 1});
    for (float s : {-1.F, 1.F}) {
        const float x = s * .94F;
        brick(d, {s * .72F, 2.29F, .04F}, {.53F, .51F, .57F}, iron);
        brick(d, {s * .94F, 2.68F, .47F}, {.42F, .64F, .56F}, steel);
        brick(d, {s * 1.14F, 3.04F, .25F}, {.72F, .69F, .92F}, hull);
        brick(d, {s * 1.14F, 3.04F, -.22F}, {.62F, .59F, .07F}, iron);
        for (float a : {-.13F, .13F})
            for (float b : {-.13F, .13F}) {
                brick(d, {s * 1.14F + a, 3.04F + b, -.27F}, {.21F, .21F, .055F}, rubber);
                brick(d, {s * 1.14F + a, 3.04F + b, -.302F}, {.10F, .10F, .044F}, bone);
            }
        const auto start = d.vertices.size();
        const float kick = left == (s > 0) ? recoil : 0.F;
        brick(d, {x, 2.24F, -.37F}, {.41F, .43F, .98F}, hull);
        brick(d, {x, 2.24F, -.77F}, {.43F, .45F, .09F}, lime);
        brick(d, {x, 2.24F, -1.28F + kick}, {.19F, .19F, 1.13F}, steel);
        for (float z : {-.95F, -1.11F, -1.27F, -1.74F})
            brick(d, {x, 2.24F, z + kick}, {.27F, .26F, .11F}, iron);
        pitch_parts(d, start, {x, 2.24F, 0}, pitch);
    }
}
void orion_body(DrawList &d, float recoil, float pitch) {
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
    pitch_parts(d, i, {-.91F, 2.15F, 0}, pitch);
}
void sledge_body(DrawList &d, float recoil, float pitch) {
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
    pitch_parts(d, i, {-.50F, 2.98F, 0}, pitch);
}
void lynx_body(DrawList &d, float recoil, float pitch) {
    const auto hull = paint[index(Chassis::lynx)], stripe = signal[index(Chassis::lynx)];
    brick(d, {0, 1.68F, 0}, {1.15F, .42F, .89F}, iron);
    strut(d, {0, 1.74F, .21F}, {0, 2.79F, -.25F}, .79F, .77F, hull);
    brick(d, {0, 2.5F, 0}, {2.05F, .34F, .58F}, iron);
    brick(d, {0, 2.97F, -.37F}, {.51F, .39F, .78F}, rubber);
    brick(d, {0, 2.96F, -.78F}, {.18F, .18F, .09F}, stripe, true);
    for (float side : {-1.F, 1.F}) {
        strut(d, {side * .23F, 3.F, -.21F}, {side * .36F, 3.34F, -.08F}, .10F, .18F, steel);
        brick(d, {side * .67F, 2.61F, 0}, {.44F, .46F, .83F}, hull);
    }
    const auto first = d.vertices.size();
    brick(d, {-.82F, 2.84F, -.32F + recoil}, {.43F, .51F, 1.42F}, hull);
    for (float side : {-1.F, 1.F})
        brick(d, {-.82F + side * .12F, 2.84F, -1.87F + recoil}, {.115F, .21F, 2.24F}, steel);
    brick(d, {-.82F, 2.84F, -1.87F + recoil}, {.09F, .085F, 2.25F}, stripe, true);
    pitch_parts(d, first, {-.82F, 2.84F, 0}, pitch);
}
float rotor_angle(const Player *pilot, int tick) {
    if (!pilot || (!pilot->spin && !pilot->muzzleFlash))
        return 0;
    return float(tick % 60) * (pilot->infinite_belt() ? .418879F : .20944F);
}

void ares_body(DrawList &d, float pitch, const Player *pilot, int tick) {
    const Color hull = paint[index(Chassis::ares)], trim = signal[index(Chassis::ares)];
    const Color light = pilot && pilot->ares.overshield > 0 ? shieldInk : trim;
    brick(d, {0, 1.83F, 0}, {1.34F, .66F, 1.15F}, iron);
    brick(d, {0, 2.44F, 0}, {1.57F, 1.12F, 1.51F}, hull);
    brick(d, {0, 2.87F, -.29F}, {1.04F, .72F, 1.19F}, rubber);
    brick(d, {0, 2.92F, -.90F}, {.88F, .17F, .08F}, light, true);
    brick(d, {0, 3.21F, -.27F}, {1.23F, .21F, 1.46F}, hull);
    for (float s : {-1.F, 1.F}) {
        brick(d, {s * .91F, 2.84F, .07F}, {.71F, .84F, 1.37F}, hull);
        brick(d, {s * .94F, 3.25F, .12F}, {.75F, .13F, 1.41F}, steel);
        brick(d, {s * .93F, 2.76F, -.65F}, {.61F, .15F, .08F}, light, true);
        brick(d, {s * .53F, 2.24F, -.81F}, {.42F, .56F, .18F}, iron);
        for (int i = 0; i < 3; ++i)
            brick(d, {s * .52F, 2.11F + i * .14F, -.92F}, {.31F, .06F, .06F}, steel);
        brick(d, {s * .48F, 2.45F, .9F}, {.64F, 1.26F, .48F}, iron);
        for (int i = 0; i < 5; ++i)
            brick(d, {s * .48F, 2.08F + .19F * i, 1.15F}, {.48F, .08F, .06F}, light, true);
    }
    // Feed box, linked brass belt and a six-barrel rotor on the right arm.
    const auto first = d.vertices.size();
    brick(d, {-1.06F, 2.2F, -.13F}, {.85F, .74F, 1.34F}, iron);
    brick(d, {-1.46F, 2.2F, .17F}, {.42F, .84F, .86F}, hull);
    for (int i = 0; i < 6; ++i)
        brick(d, {-1.56F + .085F * i, 2.46F, -.29F}, {.068F, .25F, .13F}, trim);
    for (int i = 0; i < 6; ++i) {
        const float angle = rotor_angle(pilot, tick) + i * 1.047198F;
        const float x = -1.06F + .245F * std::cos(angle), y = 2.20F + .245F * std::sin(angle);
        brick(d, {x, y, -1.65F}, {.15F, .15F, 1.91F}, steel);
        brick(d, {x, y, -2.61F}, {.10F, .10F, .03F}, rubber);
    }
    for (float v : {-.85F, -1.43F, -2.38F})
        brick(d, {-1.06F, 2.2F, v}, {.73F, .73F, .15F}, v == -1.43F ? hull : iron);
    pitch_parts(d, first, {-1.06F, 2.2F, 0}, pitch);
}

void ion_body(DrawList &d, float recoil, float pitch, const Player *pilot, int tick) {
    const Color hull = paint[index(Chassis::ion)], energy = signal[index(Chassis::ion)];
    const bool coreOn = pilot && pilot->ion_core_active();
    const bool vortexOn = pilot && pilot->ion.vortex;
    const Color eye = coreOn ? Color{.84F, .96F, 1.F, 1} : energy;
    const float pulse = coreOn ? .5F + .5F * std::sin(tick * .45F) : 0.F;
    brick(d, {0, 1.66F, 0}, {1.16F, .44F, .92F}, iron);
    brick(d, {0, 2.26F, .06F}, {1.38F, .98F, 1.08F}, hull);
    // Iconic central chest optic / Laser Core reactor lens with recessed bezel.
    brick(d, {0, 2.34F, -.52F}, {.76F, .68F, .16F}, rubber);
    brick(d, {0, 2.34F, -.60F}, {.54F, .48F, .10F}, steel);
    brick(d, {0, 2.34F, -.66F}, {.34F + pulse * .08F, .30F + pulse * .08F, .08F}, eye, true);
    // Sleek Atlas cowl and angled shoulder plates.
    brick(d, {0, 2.86F, -.12F}, {.98F, .24F, 1.06F}, hull);
    brick(d, {0, 2.82F, -.67F}, {.64F, .08F, .07F}, energy, true);
    for (float s : {-1.F, 1.F}) {
        brick(d, {s * .84F, 2.66F, .02F}, {.48F, .66F, 1.04F}, hull);
        brick(d, {s * .88F, 2.96F, .02F}, {.52F, .12F, 1.08F}, steel);
        brick(d, {s * .48F, 2.28F, .66F}, {.44F, .94F, .38F}, iron);
        for (int i = 0; i < 4; ++i)
            brick(d, {s * .48F, 1.98F + .20F * i, .86F}, {.32F, .07F, .06F}, energy, true);
    }
    // Right-shoulder Laser Shot emitter pod.
    brick(d, {-.88F, 3.16F, -.18F}, {.40F, .36F, .88F}, iron);
    brick(d, {-.88F, 3.16F, -.64F}, {.22F, .22F, .08F}, {.24F, .76F, 1.F, 1}, true);
    // Left-arm Vortex projector glow when catching incoming fire.
    if (vortexOn)
        brick(d, {.98F, 2.08F, -.64F}, {.38F, .38F, .22F}, {.18F, .84F, 1.F, 1}, true);
    // Right-arm Splitter Rifle with triple horizontal plasma rails.
    const auto first = d.vertices.size();
    brick(d, {-.96F, 2.26F, -.46F + recoil}, {.48F, .44F, 1.18F}, hull);
    brick(d, {-.96F, 2.26F, -1.28F + recoil}, {.58F, .24F, .94F}, iron);
    for (float side : {-1.F, 0.F, 1.F})
        brick(d, {-.96F + side * .22F, 2.26F, -1.36F + recoil}, {.09F, .12F, 1.12F}, energy, true);
    pitch_parts(d, first, {-.96F, 2.26F, 0}, pitch);
}

float strike_extension(int ticks) {
    const float t = 1.F - float(ticks) / 22.F;
    return std::sin(std::clamp(t, 0.F, 1.F) * std::numbers::pi_v<float>);
}
void mech(DrawList &d, Chassis c, Vec3 feet, float yaw, const WalkerPose &pose, float recoil,
          float pitch = 0, float brace = 0, bool enemy = false, float turretYaw = 0,
          float guard = 0, bool leftBarrel = false, bool defender = false,
          const Player *pilot = nullptr, int tick = 0) {
    const auto i0 = d.vertices.size();
    const float scale = frame(c).height / 3.33F;
    const float lean = pose.lean * std::max(0.F, std::cos(turretYaw));
    pitch -= lean;
    if (c == Chassis::viper)
        viper_body(d, recoil, pitch, leftBarrel, pilot && pilot->scanTicks, tick);
    else if (c == Chassis::ares)
        ares_body(d, pitch, pilot, tick);
    else if (c == Chassis::ion)
        ion_body(d, recoil, pitch, pilot, tick);
    else if (c == Chassis::light)
        vector_body(d, recoil, pitch, !defender, leftBarrel);
    else if (c == Chassis::medium)
        orion_body(d, recoil, pitch);
    else if (c == Chassis::lynx)
        lynx_body(d, recoil, pitch);
    else
        sledge_body(d, recoil, pitch);
    // Recessed service panel hardware and exposed bright edges follow the torso.
    for (float side : {-1.F, 1.F}) {
        const float x = side * (c == Chassis::heavy ? 1.03F : c == Chassis::light ? .49F : .38F);
        const float z = c == Chassis::heavy ? 1.175F : c == Chassis::light ? .875F : .78F;
        for (float dx : {-.12F, .12F})
            brick(d, {x + dx, 2.24F, z}, {.062F, .063F, .052F}, steel);
        brick(d, {x, 2.04F, z}, {.21F, .042F, .052F}, bone);
    }
    // The left hardpoint follows the aim axis; the free arm lags the planted hip.
    if (pilot && pilot->meleePose) {
        const float drive = strike_extension(pilot->meleePose);
        Vec3 shoulder{.88F, 2.42F, 0}, elbow{1.19F, 1.87F + .48F * drive, -.10F - .77F * drive};
        Vec3 fist{.92F - .42F * drive, 1.68F + .75F * drive, -.2F - 1.64F * drive};
        strut(d, shoulder, elbow, .32F, .33F, rubber);
        strut(d, elbow, fist, .37F, .35F, steel);
        brick(d, fist, {.49F, .48F, .54F}, paint[index(c)]);
        brick(d, fist - Vec3{0, 0, .25F}, {.45F, .32F, .10F}, iron);
    } else if (c != Chassis::heavy && c != Chassis::viper && (c != Chassis::light || defender)) {
        const float armX = c == Chassis::light ? .72F : .95F, lag = pose.shift / scale;
        const Vec3 shoulder{armX, 2.42F, .01F}, elbow{armX + .17F, 1.98F, .16F + lag * 1.9F},
            hand{armX + .09F, 1.68F, -.19F + lag * 2.5F};
        strut(d, shoulder, elbow, .29F, .27F, rubber);
        strut(d, elbow, hand, .26F, .24F, steel);
        // Keep the guard wider than the upper arm's .396 diagonal as it swings.
        brick(d, elbow, {.40F, .26F, .29F}, bone);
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
            pitch_parts(d, moving, {side * .86F, 2.85F, -.26F},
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
    pitch_parts(d, i0, {0, 1.5F, 0}, lean);
    for (auto i = i0; i < d.vertices.size(); ++i)
        d.vertices[i].position += Vec3{shift, -drop, recoil * .28F};
    // Keep the armored cab and its illuminated windows on the same axis as
    // the damage volume, independent of gait compression and weapon recoil.
    const auto cab = weak_point(c, frame(c).radius, frame(c).height);
    const Vec3 center = (cab.max + cab.min) * (.5F / scale);
    const Vec3 size = (cab.max - cab.min) / scale;
    brick(d, center, size, iron);
    for (float side : {-1.F, 1.F}) {
        const Vec3 face = center + Vec3{0, 0, side * size.z * .5F};
        brick(d, face, {size.x * .94F, size.y * .64F, .04F}, rubber);
        brick(d, face + Vec3{0, 0, side * .025F}, {size.x * .82F, size.y * .43F, .024F},
              {1.F, .61F, .035F, 1}, true);
        brick(d, face + Vec3{0, 0, side * .04F}, {size.x * .48F, size.y * .16F, .012F},
              {1.F, .98F, .59F, 1}, true);
    }
    if (std::abs(turretYaw) > .0001F)
        transform(d, i0, {}, turretYaw, {1, 1, 1});
    const bool four = c == Chassis::heavy;
    if (c == Chassis::ares && pilot && (pilot->ares.deployed || pilot->ares.transition)) {
        const float t = float(pilot->ares.transition) / AresKit::transitionDuration;
        const float extension = pilot->ares.deployed ? 1.F - t : t;
        for (float side : {-1.F, 1.F}) {
            for (float end : {-1.F, 1.F}) {
                const Vec3 shoe{side * (.52F + extension * .44F), 1.27F - extension * 1.17F,
                                end * (.35F + .59F * extension)};
                strut(d, {side * .47F, 1.64F, end * .26F}, shoe, .21F, .24F, steel);
                brick(d, shoe, {.48F, .20F, .63F}, rubber);
                brick(d, shoe + Vec3{0, .13F, 0}, {.44F, .11F, .51F}, signal[index(c)]);
            }
        }
    }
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
                   four ? .66F : (c == Chassis::light ? .44F : .58F), paint[index(c)],
                   pose.solePitch[i]);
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
enum class InfantryRole { grunt, pilot };

void grenade_model(DrawList &d, Vec3 center, int ordnance = Loadout::fragSlot, bool lit = true);

struct ThrowPose {
    float lift, swing, recover;
    explicit ThrowPose(int ticks) {
        constexpr birch::AnimationTrack<float> smooth{0, 1, birch::AnimationCurve::smooth};
        lift = smooth.sample(float(throwDuration - ticks) / (throwDuration - throwReady));
        swing = smooth.sample(float(throwReady - ticks) / (throwReady - throwRelease));
        recover = smooth.sample(float(throwRelease - ticks) / throwRelease);
    }
};

void soldier(DrawList &d, const Defender &u, InfantryRole role, bool friendly,
             const Player *attacker = nullptr) {
    float strike = attacker ? strike_extension(attacker->meleePose) : 0.F;
    const bool bootStrike = attacker && attacker->meleeKick;
    const auto i0 = d.vertices.size();
    const bool pilot = role == InfantryRole::pilot;
    const Color shell = friendly ? Color{.10F, .60F, .61F, 1} : Color{.74F, .28F, .16F, 1};
    const Color lens = friendly ? Color{.35F, .96F, 1, 1} : Color{1, .56F, .16F, 1};
    constexpr Color ceramic{.82F, .84F, .78F, 1};
    // Feet follow travel while the torso keeps facing the threat. The stride
    // comes from distance covered on the host, including lateral movement.
    const Vec3 travel{u.velocity.x, 0, u.velocity.z};
    const float pace = std::min(1.F, length(travel) * .4F);
    const float phase = u.stride * 2.8F;
    const float swing = std::sin(phase) * pace, lift = std::cos(phase) * pace;
    const float c = std::cos(u.yaw), s = std::sin(u.yaw);
    const auto direction = normalized(travel);
    const float across = direction.x * c + direction.z * s;
    const float along = direction.z * c - direction.x * s;
    const Vec3 sway{-.035F * lift, -.045F * swing * swing, -.06F * pace};
    for (float side : {-1.F, 1.F}) {
        const float step = side * swing, up = std::max(0.F, side * lift);
        const Vec3 hip = Vec3{side * .12F, .81F, 0} + sway;
        Vec3 boot{side * .16F + step * across * .11F, .12F + up * .14F,
                  step * along * .29F + side * std::abs(across) * .1F * pace};
        if (bootStrike && side > 0)
            boot += Vec3{-.09F, .92F, -.95F} * strike;
        const auto knee = lerp(hip, boot, .5F) + Vec3{0, 0, -.1F - up * .12F};
        strut(d, hip, knee, pilot ? .17F : .20F, .22F, iron);
        strut(d, knee, boot, .15F, .18F, rubber);
        brick(d, knee + Vec3{0, -.04F, -.07F}, {.18F, .17F, .12F}, pilot ? ceramic : shell);
        brick(d, boot, {.21F, .20F, .34F}, rubber);
    }
    const auto torso = d.vertices.size();
    brick(d, {0, 1.06F, 0}, {.40F, .51F, .30F}, rubber);
    brick(d, {0, .89F, 0}, {.45F, .095F, .36F}, iron);
    brick(d, {0, 1.22F, 0}, {.48F, .24F, .36F}, shell);
    brick(d, {0, 1.37F, 0}, {.30F, .12F, .28F}, iron);
    brick(d, {0, 1.56F, -.03F}, {.31F, .29F, .31F}, rubber);
    if (pilot) {
        // The jump kit supplies the rear silhouette. Wrap the flight glass around
        // the temples so a pilot stays identifiable from a side street.
        brick(d, {0, 1.17F, -.17F}, {.29F, .18F, .075F}, ceramic);
        brick(d, {0, 1.08F, -.16F}, {.19F, .10F, .07F}, shell);
        brick(d, {0, 1.71F, -.025F}, {.32F, .13F, .34F}, ceramic);
        brick(d, {0, 1.765F, .01F}, {.13F, .055F, .25F}, shell);
        brick(d, {0, 1.59F, -.13F}, {.35F, .135F, .17F}, iron);
        brick(d, {0, 1.61F, -.14F}, {.36F, .058F, .18F}, lens, true);
        brick(d, {0, 1.56F, -.218F}, {.15F, .05F, .03F}, lens, true);
        brick(d, {0, 1.47F, -.16F}, {.16F, .095F, .10F}, shell);
        for (float side : {-1.F, 1.F})
            brick(d, {side * .165F, 1.56F, .035F}, {.065F, .18F, .14F}, shell);
    } else {
        // A low brow, respirator and squared load carrier for line infantry.
        brick(d, {0, 1.14F, -.175F}, {.40F, .21F, .09F}, iron);
        for (int i = -1; i <= 1; ++i)
            brick(d, {i * .13F, 1.04F, -.19F}, {.106F, .14F, .10F}, bone);
        brick(d, {0, 1.69F, -.02F}, {.38F, .16F, .36F}, shell);
        brick(d, {0, 1.635F, -.18F}, {.40F, .06F, .13F}, iron);
        brick(d, {0, 1.57F, -.19F}, {.23F, .044F, .035F}, lens, true);
        brick(d, {0, 1.48F, -.175F}, {.20F, .115F, .105F}, steel);
        brick(d, {0, 1.47F, -.23F}, {.13F, .055F, .025F}, rubber);
        brick(d, {0, 1.13F, .22F}, {.36F, .41F, .17F}, iron);
        brick(d, {0, 1.22F, .30F}, {.32F, .15F, .075F}, shell);
    }
    const float brace = u.brace.phase();
    const float kick =
        std::max(u.recoil.phase(), u.muzzleFlash / 6.F) * .08F - (bootStrike ? 0.F : .46F * strike);
    for (float side : {-1.F, 1.F}) {
        Vec3 hand{side * .10F - .10F, 1.15F + brace * .09F,
                        (side < 0 ? -.34F : -.49F) + kick};
        Vec3 elbow{side * .32F, .99F, -.10F};
        if (side > 0 && pilot && attacker && attacker->throwTicks) {
            const ThrowPose pose(attacker->throwTicks);
            const float throwBlend = pose.lift * (1 - pose.recover);
            const float arc = std::sin(pose.swing * std::numbers::pi_v<float>);
            elbow = lerp(elbow, lerp(Vec3{.54F, 1.39F, .18F}, {.27F, 1.46F, -.32F},
                                     pose.swing), throwBlend);
            hand = lerp(hand, lerp(Vec3{.39F, 1.68F, .09F}, {.16F, 1.53F, -.64F},
                                   pose.swing) + Vec3{0, .22F * arc, 0}, throwBlend);
            if (attacker->throwTicks > throwRelease)
                grenade_model(d, hand + Vec3{0, .10F, 0}, attacker->throwSlot);
        }
        strut(d, {side * .26F, 1.27F, 0}, elbow, .16F, .18F, iron);
        brick(d, {side * .29F, 1.26F, 0}, {.20F, pilot ? .14F : .22F, .25F}, shell);
        strut(d, elbow, hand, .13F, .13F, iron);
        brick(d, hand, {.13F, .13F, .15F}, rubber);
    }
    const Vec3 receiver{-.14F, 1.24F + brace * .09F, -.42F + kick};
    if (pilot && attacker && attacker->selected == railDmrSlot) {
        brick(d, receiver, {.17F, .18F, .46F}, iron);
        brick(d, receiver + Vec3{0, .116F, 0}, {.095F, .09F, .24F}, steel);
        for (float side : {-1.F, 1.F}) {
            const auto rail = receiver + Vec3{side * .062F, 0, -.40F};
            brick(d, rail, {.06F, .106F, .56F}, ceramic);
            brick(d, rail + Vec3{side * .032F, 0, 0}, {.012F, .027F, .48F},
                  pilot_gun(railDmrSlot).shot.color, true);
        }
    } else if (pilot && attacker && attacker->selected == magnumSlot) {
        brick(d, receiver, {.116F, .113F, .188F}, iron);
        brick(d, receiver + Vec3{0, 0, -.055F}, {.146F, .139F, .102F}, m6Copper);
        brick(d, receiver + Vec3{0, 0, -.055F}, {.15F, .146F, .073F}, iron);
        brick(d, receiver + Vec3{0, .023F, -.19F}, {.097F, .088F, .175F}, m6Ivory);
        brick(d, receiver + Vec3{0, -.024F, -.19F}, {.069F, .046F, .175F}, iron);
        brick(d, receiver + Vec3{0, .023F, -.293F}, {.107F, .099F, .05F}, rubber);
        strut(d, receiver + Vec3{0, 0, .06F}, receiver + Vec3{0, -.159F, .134F}, .084F, .085F, rubber);
    } else if (pilot && attacker && attacker->selected == model2097Slot) {
        brick(d, receiver, {.132F, .15F, .40F}, iron);
        brick(d, receiver + Vec3{0, .03F, -.395F}, {.081F, .081F, .55F}, rubber);
        brick(d, receiver + Vec3{0, -.044F, -.345F}, {.064F, .064F, .37F}, steel);
        brick(d, receiver + Vec3{0, -.046F, -.28F}, {.12F, .102F, .21F}, pumpCopper);
        brick(d, receiver + Vec3{0, -.124F, -.075F}, {.091F, .18F, .118F}, rubber);
        brick(d, receiver + Vec3{0, .03F, -.59F}, {.087F, .087F, .025F}, pumpTrim);
    } else if (pilot && attacker && attacker->selected == xm64Slot) {
        brick(d, receiver, {.105F, .104F, .45F}, xmPolymer);
        brick(d, receiver + Vec3{0, 0, -.25F}, {.065F, .065F, .10F}, rubber);
        brick(d, receiver + Vec3{0, -.09F, -.014F}, {.064F, .15F, .08F}, iron);
        brick(d, receiver + Vec3{0, .081F, .068F}, {.095F, .071F, .12F}, rubber);
        strut(d, receiver + Vec3{0, .1F, .03F}, receiver + Vec3{0, .042F, -.16F},
              .064F, .024F, xmPolymer);
        for (float z : {.14F, .17F})
            brick(d, receiver + Vec3{0, 0, z}, {.109F, .062F, .012F}, xmAmber);
    } else if (pilot && attacker && attacker->selected == f303bSlot) {
        // Bullpup FAMAS profile: rear magazine behind the grip, tall arched carry handle,
        // and twin protruding electromagnetic rails with glowing cyan channels.
        brick(d, receiver + Vec3{0, 0, .04F}, {.128F, .148F, .46F}, famasSlate);
        brick(d, receiver + Vec3{0, -.12F, .16F}, {.074F, .165F, .092F}, rubber);
        brick(d, receiver + Vec3{0, .112F, -.01F}, {.086F, .030F, .44F}, famasSlate);
        strut(d, receiver + Vec3{0, .055F, .19F}, receiver + Vec3{0, .112F, .14F}, .082F, .038F,
              famasSlate);
        strut(d, receiver + Vec3{0, .055F, -.21F}, receiver + Vec3{0, .112F, -.16F}, .082F, .038F,
              famasSlate);
        for (float side : {-1.F, 1.F}) {
            const auto rail = receiver + Vec3{side * .044F, .005F, -.36F};
            brick(d, rail, {.042F, .078F, .40F}, famasTrim);
            brick(d, rail + Vec3{side * .022F, 0, 0}, {.010F, .022F, .34F},
                  pilot_gun(f303bSlot).shot.color, true);
        }
    } else if (pilot && attacker && attacker->selected == sideWinderSlot) {
        // Preserve the broad shroud, offset magazine and safety bands at street distance.
        brick(d, receiver, {.18F, .17F, .47F}, iron);
        brick(d, receiver + Vec3{0, 0, -.20F}, {.20F, .22F, .26F}, rubber);
        brick(d, receiver + Vec3{0, 0, -.28F}, {.204F, .224F, .033F}, {1.F, .68F, .07F, 1.F});
        brick(d, receiver + Vec3{.115F, -.06F, 0}, {.11F, .22F, .17F}, steel);
        brick(d, receiver + Vec3{-.094F, .02F, .038F}, {.012F, .03F, .105F}, visor, true);
        strut(d, receiver + Vec3{0, .074F, .14F}, receiver + Vec3{0, .14F, -.055F}, .044F, .048F,
              steel);
    } else
        brick(d, receiver, {.13F, .16F, .59F}, steel);
    for (auto i = torso; i < d.vertices.size(); ++i)
        d.vertices[i].position += sway;
    transform(d, i0, u.feet, u.yaw, {1, 1, 1});
}
void jump_kit(DrawList &d, const Player &p, int tick) {
    if (is_aircraft(p.chassis) || p.cloakTicks)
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
    if (!pilot) {
        pitch_parts(d, start, {0, 1.5F, 0},
                    p.gait.lean * std::max(0.F, std::cos(p.yaw - p.hullYaw)));
        for (auto i = start; i < d.vertices.size(); ++i)
            d.vertices[i].position += Vec3{p.gait.shift, -p.gait.compression, 0} / scale;
    }
    transform(d, start, p.feet - Vec3{0, p.traversal.stance * .54F, 0}, p.yaw,
              {scale, scale, scale});
    if (p.lurch.active) {
        const Vec3 back = normalized(Vec3{-p.velocity.x, 0, -p.velocity.z});
        const Vec3 side = cross(back, Vec3{0, 1, 0});
        for (float s : {-1.F, 1.F}) {
            const auto vent = p.feet + (side * (s * .49F) + back * .6F + Vec3{0, 1.54F, 0}) * scale;
            const auto trail = back * (3.8F * p.lurch.active / Lurch::dashTicks);
            strut(d, vent, vent + trail, .19F, .24F, {.09F, .68F, 1}, true);
            strut(d, vent, vent + trail * .55F, .28F, .31F, {.73F, 1, 1}, true);
        }
    }
}
void draw_infantry(DrawList &scene, const Player &p, InfantryRole role, bool friendly) {
    Defender ally;
    ally.feet = p.feet;
    ally.velocity = p.velocity;
    ally.yaw = p.yaw;
    ally.stride = p.stride;
    ally.muzzleFlash = p.muzzleFlash;
    const auto begin = scene.vertices.size();
    soldier(scene, ally, role, friendly, &p);
    for (auto i = begin; i < scene.vertices.size(); ++i) {
        auto &pos = scene.vertices[i].position;
        pos.y -= std::min(.64F, (pos.y - p.feet.y) * .63F) * p.traversal.stance;
    }
}
// Each column cycles through twelve rising cubes. Use simulation time so a
// late join sees the same smoke and pausing freezes the plume.
void smoke_column(DrawList &alpha, Vec3 source, Vec3 drift, int tick, int count, float scale,
                  Color tint, bool burning = false, float spread = 1.F) {
    for (int k = 0; k < count; ++k) {
        const float t = float((tick + k * 7) % 84) / 84.F;
        const auto pos = source + drift * t +
                         Vec3{std::sin(13.F * t) * t, 4.F * t * t, std::cos(17.F * t) * t} * spread;
        const float r = (.47F + 1.82F * t) * scale;
        auto color = tint;
        color.a *= 1.F - t;
        if (burning && t < .19F)
            color = {1, .34F, .05F, .86F};
        brick(alpha, pos, {r, r, r}, color, true);
    }
}
#include "air_models.inc"

void airframe(DrawList &d, const birch::FlightState &flight) {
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
        brick(d, {side * .59F, -.11F, 2.96F}, {.39F, .36F, .09F}, iron);
    }
    orient_airframe(d, first, flight);
}
// A minimum screen radius keeps distant rounds readable. The upper bound keeps a
// just-fired round from filling a zoomed sight. Neither affects the host sweep.
void shot_glow(DrawList &scene, DrawList &alpha, const birch::CameraView &camera, Vec3 at,
               Color tint, float size, float minHeight) {
    const float radius = birch::glow_radius(camera, at, size * 4.F, minHeight, .05F);
    if (radius > 0.F)
        birch::draw_world_glow(scene, alpha, at, tint, camera.eye,
                               {std::min(size, radius * .36F), radius, 1.8F});
}

void grenade_model(DrawList &d, Vec3 center, int ordnance, bool lit) {
    if (ordnance == Loadout::stickySlot) {
        constexpr Color olive{.34F, .38F, .19F, 1}, brass{.83F, .61F, .24F, 1};
        const auto lamp = lit ? stickyGrenade.color : Color{.32F, .035F, .015F, 1};
        // Individually raised pads leave dark grooves around the adhesive shell.
        brick(d, center, {.135F, .15F, .135F}, rubber);
        for (int i = 0; i < 8; ++i) {
            const float angle = i * std::numbers::pi_v<float> / 4.F;
            const Vec3 out{std::cos(angle), 0, std::sin(angle)};
            const Vec3 edge = center + out * .093F;
            const Vec3 side = Vec3{-out.z, 0, out.x} * .036F;
            strut(d, edge - side, edge + side, .026F, .085F, i % 2 ? iron : rubber);
            for (float sign : {-1.F, 1.F})
                strut(d, edge + Vec3{0, .04F * sign, 0},
                      center + out * .055F + Vec3{0, .087F * sign, 0}, .055F, .02F, olive);
            strut(d, edge - side + out * .014F, edge + side + out * .014F, .005F, .014F, lamp, lit);
        }
        brick(d, center - Vec3{0, .088F, 0}, {.104F, .024F, .104F}, rubber);
        brick(d, center + Vec3{0, .09F, 0}, {.116F, .025F, .116F}, iron);
        brick(d, center + Vec3{0, .11F, 0}, {.084F, .018F, .084F}, brass);
        brick(d, center + Vec3{0, .133F, 0}, {.075F, .034F, .075F}, rubber);
        brick(d, center + Vec3{0, .16F, 0}, {.047F, .022F, .047F}, lamp, lit);
        for (float sign : {-1.F, 1.F})
            brick(d, center + Vec3{0, .148F, sign * .036F}, {.067F, .054F, .012F}, steel);
        return;
    }
    if (ordnance == Loadout::empSlot) {
        brick(d, center, {.16F, .24F, .16F}, iron);
        for (int i = -1; i <= 1; ++i)
            brick(d, center + Vec3{0, i * .064F, 0}, {.18F, .026F, .18F}, empGrenade.color, true);
        brick(d, center + Vec3{0, .14F, 0}, {.1F, .04F, .1F}, steel);
        return;
    }
    if (ordnance == Loadout::smokeSlot) {
        brick(d, center, {.16F, .27F, .16F}, steel);
        brick(d, center, {.17F, .095F, .17F}, {.65F, .86F, .94F}, true);
        brick(d, center + Vec3{0, .16F, 0}, {.09F, .05F, .09F}, rubber);
        return;
    }
    brick(d, center, {.16F, .20F, .16F}, iron);
    brick(d, center, {.18F, .13F, .18F}, steel);
    for (int i = -1; i <= 1; ++i)
        brick(d, center + Vec3{0, 0, i * .056F}, {.19F, .12F, .041F}, iron);
    brick(d, center + Vec3{0, .08F, 0}, {.17F, .03F, .17F}, pilotGrenade.color, true);
    brick(d, center + Vec3{0, .12F, 0}, {.09F, .045F, .09F}, rubber);
    brick(d, center + Vec3{0, .15F, .035F}, {.06F, .02F, .16F}, steel);
    brick(d, center + Vec3{0, .083F, .11F}, {.06F, .15F, .016F}, steel);
}

void projectile(DrawList &d, DrawList &alpha, const birch::CameraView &camera,
                const Projectile &shot) {
    if (shot.effect == ShotKind::interceptor) {
        const Vec3 at = shot.position;
        const Vec3 forward = normalized(shot.velocity);
        const auto wing = normalized(cross(forward, std::abs(forward.y) < .98F
                                                       ? Vec3{0, 1, 0} : Vec3{0, 0, 1}));
        const auto up = cross(wing, forward);
        const auto hull = paint[index(Chassis::viper)];
        const auto aft = at - forward * .72F;
        strut(d, aft, at + forward * .84F, .53F, .34F, hull);
        strut(d, at + forward * .58F, at + forward * 1.04F, .24F, .21F, iron);
        strut(d, at + forward * .31F + up * .19F, at + up * .19F, .32F, .08F, shot.color, true);
        for (float s : {-1.F, 1.F}) {
            const auto tip = aft + wing * (s * 1.25F);
            strut(d, at + forward * .38F, tip, .42F, .14F, steel);
            strut(d, tip, tip + forward * .64F + up * .28F, .16F, .12F, hull);
            strut(d, tip, tip + forward * .25F, .18F, .14F, shot.color, true);
            const auto port = aft + wing * (s * .46F);
            strut(d, port, port + forward * .92F, .27F, .24F, iron);
            strut(d, port, port - forward * .44F, .12F, .12F, paper, true);
            strut(alpha, port, port - forward * 2.2F, .09F, .08F, {.29F, 1.F, .6F, .54F}, true);
        }
        shot_glow(d, alpha, camera, aft, shot.color, .35F, .007F);
        return;
    }
    if (shot.effect == ShotKind::sticky) {
        const int period = shot.life > 60 ? 24 : shot.life > 24 ? 12 : 6;
        const bool lit = shot.life % period < period / 2;
        grenade_model(d, shot.position, Loadout::stickySlot, lit);
        if (lit)
            shot_glow(d, alpha, camera, shot.position + Vec3{0, .16F, 0}, shot.color, .16F, .024F);
        return;
    }
    if (shot.effect == ShotKind::smoke) {
        grenade_model(d, shot.position, Loadout::smokeSlot);
        return;
    }
    if (shot.effect == ShotKind::pilotEmp) {
        grenade_model(d, shot.position, Loadout::empSlot);
        return;
    }
    if (shot.effect == ShotKind::frag) {
        grenade_model(d, shot.position);
        shot_glow(d, alpha, camera, shot.position, shot.color, .44F, .044F);
        return;
    }
    const auto axis = normalized(shot.velocity);
    const bool small = shot.kind == ProjectileKind::pulse;
    if (shot.effect == ShotKind::colossus) {
        // A narrow hot streak, even when the camera is looking straight down
        // its path. Tighter far-distance halo keeps distant shots lance-like.
        strut(d, shot.position - axis * 7.F, shot.position, .14F, .14F, shot.color, true);
        strut(d, shot.position - axis * 2.6F, shot.position, .24F, .24F, paper, true);
        shot_glow(d, alpha, camera, shot.position, shot.color, .72F, .014F);
        return;
    }
    if (shot.effect == ShotKind::hammer) {
        constexpr float size = .55F;
        strut(d, shot.position - axis * (size * 6.F), shot.position, size * .64F, size * .64F,
              shot.color, true);
        shot_glow(d, alpha, camera, shot.position, shot.color, size, .019F);
        return;
    }
    if (shot.effect == ShotKind::napalm) {
        const auto tail = shot.position - axis * 1.25F;
        strut(d, shot.position, tail, .52F, .52F, iron);
        strut(d, shot.position - axis * .21F, shot.position - axis * .36F, .54F, .54F, shot.color,
              true);
        strut(d, tail, tail + axis * .42F, .08F, .92F, steel);
        strut(d, tail, tail + axis * .42F, .92F, .08F, steel);
        return;
    }
    if (shot.kind == ProjectileKind::rocket || shot.kind == ProjectileKind::heavyRound) {
        const auto exhaust = shot.position - axis * shot.size;
        brick(d, shot.position, {shot.size, shot.size, shot.size}, iron);
        strut(d, exhaust - axis * (shot.size * 4.F), shot.position, shot.size * .46F,
              shot.size * .46F, shot.color, true);
        shot_glow(d, alpha, camera, exhaust, shot.color, shot.size, .021F);
        return;
    }
    // Velocity-clamped tracer streak with a warm-desaturated hot inner core and
    // tight far-distance halo so gunfire reads as coherent night tracer arcs.
    const float speed = birch::length(shot.velocity);
    const float streak =
        std::clamp(speed * (1.F / 60.F) * .9F, small ? 1.6F : 2.1F, 5.5F);
    const Color outer = shot.color;
    const Color hotCore = blend(outer, paper, .70F);
    strut(d, shot.position - axis * streak, shot.position, shot.size * .68F, shot.size * .68F,
          outer, true);
    strut(d, shot.position - axis * (streak * .45F), shot.position, shot.size * .42F,
          shot.size * .42F, hotCore, true);
    brick(d, shot.position, {shot.size, shot.size, shot.size}, small ? paper : hotCore, true);
    shot_glow(d, alpha, camera, shot.position, outer, shot.size * .85F, .0032F);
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

// Approximate a squared fade for luminous discs. Keep the linear profile
// above for contact shadows, smoke and the tiny reflex sight.
void light_disc(DrawList &draw, Vec3 center, Vec3 x, Vec3 y, Color inner) {
    constexpr float d = .70710678F;
    const std::array axes{x, (x + y) * d, y, (y - x) * d, -x, (x + y) * -d, -y, (x - y) * d};
    auto faint = inner, clear = inner;
    faint.a *= .12F;
    clear.a = 0.F;
    const DrawVertex core{center, kEmissiveWorldNormal, inner};
    auto a = axes.back();
    for (auto b : axes) {
        const DrawVertex i{center + a * .62F, kEmissiveWorldNormal, faint};
        const DrawVertex j{center + b * .62F, kEmissiveWorldNormal, faint};
        const DrawVertex u{center + a, kEmissiveWorldNormal, clear};
        const DrawVertex v{center + b, kEmissiveWorldNormal, clear};
        draw.vertices.insert(draw.vertices.end(), {core, i, j, i, u, v, i, v, j});
        a = b;
    }
}

// A fading wave perpendicular to the flight path. Keep the middle clear so
// the engines remain visible as the ring expands around the wings.
void sonic_wave(DrawList &alpha, const Player &p, const birch::FlightFrame &axes) {
    const float t = 1.F - float(p.lurch.active) / Lurch::boomTicks;
    if (t >= .72F)
        return;
    const auto center = p.flight.position - axes.forward * (1.F + 6.F * t);
    const float radius = 1.3F + 12.F * t, width = .32F + 1.6F * t;
    const Color rim{.81F, .98F, 1, .76F * (1.F - t / .72F)}, clear{.24F, .72F, 1, 0};
    const auto edge = [&](int i, float offset, Color c) {
        const float a = i * std::numbers::pi_v<float> / 24.F;
        const auto radial = axes.right * std::cos(a) + axes.up * std::sin(a);
        return DrawVertex{center + radial * (radius + offset), kEmissiveWorldNormal, c};
    };
    for (int i = 0; i < 48; ++i) {
        const auto a = edge(i, 0, rim), b = edge(i + 1, 0, rim);
        for (float offset : {-width, width * .35F}) {
            const auto c = edge(i, offset, clear), d = edge(i + 1, offset, clear);
            alpha.vertices.insert(alpha.vertices.end(), {a, b, c, c, b, d});
        }
    }
}

#include "transport_models.inc"
#include "convoy_models.inc"

void flying_aircraft(DrawList &scene, DrawList &alpha, const Player &p,
                     const birch::CameraView &camera, int tick) {
    aircraft_damage(alpha, p, tick);
    if (p.chassis == Chassis::goliath) {
        gunship(scene, p.flight, tick, p.hull_fraction());
        gunship_effects(scene, alpha, p, tick);
        return;
    }
    airframe(scene, p.flight);
    const auto axes = birch::flight_frame(p.flight);
    const auto view = normalized(camera.target - camera.eye);
    const auto right = normalized(cross(view, Vec3{0, 1, 0})), up = cross(right, view);
    const float boost = float(p.lurch.active) / Lurch::boomTicks;
    const float power = p.thrust.phase() + boost * 1.8F;
    if (p.lurch.active)
        sonic_wave(alpha, p, axes);
    for (float s : {-1.F, 1.F}) {
        if (std::abs(p.flight.bank) > .42F || p.lurch.active) {
            const Vec3 wing = p.flight.position + axes.transform({s * 4.7F, .12F, -2.F});
            strut(alpha, wing, wing - axes.forward * (3.F + boost * 7.F), .08F, .08F,
                  {.85F, .95F, 1, .27F}, true);
        }
        const auto vent = p.flight.position + axes.transform({s * .59F, -.11F, -3.F});
        const float flicker = .95F + .05F * std::sin(tick * .65F + s);
        const auto flame = -axes.forward * ((.55F + 1.18F * power) * flicker);
        const auto tip = vent + flame;
        const float size = .31F + boost * .12F;
        // Taper the emissive core, then put the glow just beyond its bright end
        // so world depth hides both the flame and its halo behind solid cover.
        const auto start = scene.vertices.size();
        strut(scene, vent, tip, size, size, {.89F, 1, 1}, true);
        for (auto i = start; i < scene.vertices.size(); ++i) {
            auto &v = scene.vertices[i];
            if (dot(v.position - vent, flame) > .5F * lengthSquared(flame)) {
                v.position = lerp(tip, v.position, .25F);
                v.color = {.12F, .67F, 1};
            }
        }
        const float glow = (.74F + .25F * power) * flicker;
        light_disc(alpha, vent + flame * .23F - view * .22F, right * glow, up * glow,
                  {.12F, .74F, 1, .76F});
        light_disc(alpha, tip - view * .08F, right * glow, up * glow, {.03F, .54F, 1, .56F});
        light_disc(alpha, tip - view * .09F, right * size, up * size, {.73F, 1, 1, .85F});
        const auto across = normalized(cross(view, axes.forward));
        light_disc(alpha, vent + flame * .56F, across * size * 1.9F, flame * .88F,
                  {.18F, .84F, 1, .76F});
        if (p.flareTicks) {
            const float t = 1.F - float(p.flareTicks) / Player::flareDuration;
            for (int i = 0; i < 3; ++i) {
                const auto spread = axes.transform({s * (3.F + i * 2.F), 3.F - i * 1.8F, -3.F});
                const auto spark =
                    vent + axes.right * s * 1.6F + spread * t - Vec3{0, 3 * t * t, 0};
                const float r = 1.2F * (1.F - t);
                strut(scene, spark, spark - spread * (.17F * r), .1F * r, .1F * r, {1, .91F, .54F},
                      true);
                light_disc(alpha, spark, right * r, up * r, {1, .42F, .09F, .9F});
            }
        }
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

struct WalkerKick {
    float slide{}, mount{}, flash{};
};

float muzzle_gain(int ticks) {
    constexpr std::array gains{0.F, .26F, .55F, .78F, .92F, 1.F, 1.F};
    return gains[std::clamp(ticks, 0, 6)];
}
// Recover the stroke from the accepted shot on both the host and the client.
// The SMG has a shorter cycle but still starts with a full-strength flash.
float pilot_stroke(const Player &p) {
    if (!p.muzzleFlash || p.equipTicks || p.armor <= 0)
        return 0.F;
    // Match Game::fire even when a fractional cadence alternates between ticks.
    const int ticks = std::clamp(pilot_gun(p.selected).cooldown_after(p.ammo) - 1, 2, 6);
    const float t = std::clamp(float(p.muzzleFlash) / ticks, 0.F, 1.F);
    return t * t;
}
Color muzzle_tint(Chassis chassis) {
    return chassis == Chassis::lynx ? Color{.67F, .34F, 1.F, 1.F}
           : chassis == Chassis::ion ? Color{.22F, .72F, 1.F, 1.F}
                                     : Color{1.F, .41F, .06F, 1.F};
}

Color pilot_flash_tint(int slot, Color fallback) {
    const auto &shot = pilot_gun(slot).shot;
    // The blue discharge is separate from the carbine's cyan coils and trim.
    if (shot.id == WeaponId::magnum)
        return shot.color;
    if (shot.id == WeaponId::lightAr)
        return {.13F, .55F, 1.F, 1.F};
    if (shot.id == WeaponId::smg || shot.id == WeaponId::dmr || shot.id == WeaponId::f303b ||
        shot.id == WeaponId::chargeRifle)
        return shot.color;
    return fallback;
}

// Follow the rendered barrel. The simulation can shorten a shot's starting
// offset against cover, which should never move the flash inside the chassis.
void world_barrel(DrawList &scene, DrawList &alpha, const birch::CameraView &camera,
                  Chassis chassis, int ticks, Vec3 feet, float yaw, float pitch, float recoil,
                  const Player *player = nullptr) {
    const float charging = player ? float(player->beamCharge) / chargeTicks : 0.F;
    if (!ticks && !charging)
        return;
    const float gain = muzzle_gain(ticks);
    const Vec3 right{-std::cos(yaw), 0, -std::sin(yaw)};
    Vec3 direction{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                   -std::cos(yaw) * std::cos(pitch)};
    Vec3 port;
    float size = 1.F;
    if (chassis == Chassis::pilot) {
        const auto y = player ? 1.24F - player->traversal.stance * .64F : 1.33F;
        port = feet + Vec3{0, y, 0} + right * .14F + cross(Vec3{0, 1, 0}, right) * -.74F;
        size = .39F;
    } else if (player && is_aircraft(chassis)) {
        if (player->orbit)
            port = flight::side_mount(*player);
        else {
            direction = birch::flight_frame(player->flight).forward;
            port = player->flight.position + direction * (chassis == Chassis::goliath ? 9.3F : 4.F);
        }
    } else {
        const auto scale = frame(chassis).height / 3.33F;
        const float vectorX = player && player->leftBarrel ? -.73F : .73F;
        const Vec3 mount = chassis == Chassis::heavy   ? Vec3{.5F, 2.98F, 1.65F}
                           : chassis == Chassis::ares  ? Vec3{1.06F, 2.2F, 2.62F}
                           : chassis == Chassis::ion   ? Vec3{.96F, 2.26F, 1.92F}
                           : chassis == Chassis::lynx  ? Vec3{.82F, 2.84F, 3.F}
                           : chassis == Chassis::viper ? Vec3{vectorX < 0 ? -.94F : .94F, 2.24F, 1.85F}
                           : chassis == Chassis::light ? Vec3{vectorX, 2.24F, 1.475F}
                                                       : Vec3{.91F, 2.15F, 1.475F};
        port = feet +
               (right * mount.x + Vec3{0, mount.y, 0} + direction * (mount.z - 1.28F * recoil)) *
                   scale;
        if (player)
            port = port - right * player->gait.shift - Vec3{0, player->gait.compression, 0};
        size = chassis == Chassis::light ? .78F : 1.22F;
    }
    const auto radius = birch::glow_radius(camera, port, size * 2.2F, .015F, .115F);
    if (radius <= 0)
        return;
    if (charging) {
        birch::draw_world_glow(scene, alpha, port, pilot_gun(chargeRifleSlot).shot.color, camera.eye,
                               {.065F, radius * .82F, 2.2F}, .2F + .8F * charging);
        return;
    }
    const auto tip = port + direction * (size * gain);
    strut(scene, port, tip, size * gain * .23F, size * gain * .23F, paper, true);
    const auto tint = player && chassis == Chassis::pilot
                          ? pilot_flash_tint(player->selected, muzzle_tint(chassis))
                          : muzzle_tint(chassis);
    birch::draw_world_glow(scene, alpha, lerp(port, tip, .37F), tint, camera.eye,
                           {0.F, radius, 2.35F}, gain);
}

WalkerKick walker_kick(const Player &p) {
    const int age = p.walker_shot_age();
    if (age < 0)
        return {};
    const bool lynx = p.chassis == Chassis::lynx;
    const bool heavy = p.chassis == Chassis::heavy;
    const bool light = p.chassis == Chassis::light;
    const bool flak = p.chassis == Chassis::viper;
    const float stroke = titanRecoilScale * (p.chassis == Chassis::ares ? .034F
                                             : flak ? .54F
                                             : p.chassis == Chassis::ion ? .16F
                                             : lynx ? .49F : heavy ? .37F : light ? .12F : .23F);
    const float duration = flak ? 6.F : lynx ? 19.F : heavy ? 13.F : light ? 5.F :
                           p.chassis == Chassis::ion ? 7.F : 8.F;
    const float t = static_cast<float>(age) / duration;
    if (t >= 1.F)
        return {};
    // The carriage snaps back first. The heavier cradle follows, then
    // settles while the carriage runs forward into the return contact.
    const float slide = 1.F - t * t * (3.F - 2.F * t);
    const float lag = std::min(1.F, t * 5.F) * (1.F - t) * (1.F - t);
    return {stroke * slide, stroke * lag, muzzle_gain(p.muzzleFlash)};
}

void contact_debris(DrawList &d, DrawList &alpha, Vec3 eye, const Burst &b) {
    const bool rail = b.contact == Contact::fracture || b.contact == Contact::spall;
    const bool sparks = b.contact == Contact::sparks || b.contact == Contact::spall;
    const float t = 1.F - float(b.life) / float(b.duration);
    const auto normal = normalized(eye - b.position);
    auto right = normalized(cross(Vec3{0, 1, 0}, normal));
    if (right == Vec3{})
        right = {1, 0, 0};
    const auto up = cross(normal, right);
    const float r = b.radius;
    const auto glow = blend(b.color, paper, .75F);
    const float heat = std::max(0.F, 1.F - 4.F * t);
    if (heat > 0) {
        const float span = r * heat * (rail ? 1.62F : .65F);
        light_disc(alpha, b.position, right * span, up * (.26F * span),
                  {glow.r, glow.g, glow.b, heat});
        brick(d, b.position, Vec3{.32F, .32F, .32F} * span, glow, true);
    }
    // A compact radial shower with a gravity arc and slower dust underneath.
    const float seed = b.position.x * 3.8F + b.position.z * 1.7F;
    for (int i = 0; i < (rail ? 14 : 7); ++i) {
        const float angle = seed + float(i) * 2.4F;
        const auto dir = right * std::cos(angle) + up * std::sin(angle);
        const float speed = .71F + .18F * float(i % 5);
        const auto fragment = b.position + dir * (r * speed * (.07F + 1.7F * t)) +
                              Vec3{0, r * t * (.47F - 1.08F * t), 0};
        const float size = r * (1.F - t);
        if (sparks || (rail && i % 2)) {
            strut(d, fragment, fragment - dir * (size * .42F), size * .035F, size * .035F,
                  blend({1.F, .36F, .06F, 1}, paper, 1.F - t), true);
        } else {
            brick(d, fragment, Vec3{.13F, .083F, .085F} * size, iron);
            const auto dust = lerp(b.position, fragment, .43F) + Vec3{0, r * t * .75F, 0};
            const float puff = r * (.24F + t * .53F);
            soft_disc(alpha, dust, right * puff, up * puff, {.49F, .44F, .38F, .36F * (1.F - t)});
        }
    }
}

// The shell starts closed. Each face peels away from its neighbours, tumbles
// around a tangent and falls. All clients sample the same committed burst age.
void shatter_shield(DrawList &d, DrawList &alpha, Vec3 eye, const Burst &b) {
    const float r = b.radius;
    if (lengthSquared(eye - b.position) < r * r * 1.1F)
        return; // Inside the shell, use the cockpit fracture instead.
    const float fade = float(b.life) / b.duration, t = 1.F - fade;
    const float flash = std::max(0.F, 1.F - 5.F * t);
    const auto ring = [](int i, int row) {
        const float angle = (i + (row ? .5F : 0.F)) * std::numbers::pi_v<float> * .25F;
        const float width = row ? .74F : 1.F;
        return Vec3{width * std::cos(angle), row * .67F, width * std::sin(angle)};
    };
    int index = 0;
    const auto shard = [&](Vec3 a, Vec3 b1, Vec3 c) {
        const int seed = (++index * 17) % 47;
        const auto center = (a + b1 + c) / 3.F;
        const auto normal = normalized(center);
        const auto axis = normalized(b1 - a);
        const float angle = t * (.14F * seed - 3.F);
        const float sine = std::sin(angle), cosine = std::cos(angle);
        const auto offset =
            center + normal * (t * (.57F + seed * .018F)) + Vec3{0, .28F * t - .83F * t * t, 0};
        const auto rotate = [&](Vec3 corner) {
            const auto v = (corner - center) * (fade * (.98F - .54F * t));
            const auto turn =
                v * cosine + cross(axis, v) * sine + axis * (dot(axis, v) * (1.F - cosine));
            return b.position + (offset + turn) * r;
        };
        const auto x = rotate(a), y = rotate(b1), z = rotate(c);
        const Color glass{.06F + flash, .61F + flash, 1.4F, fade * (.14F + .23F * flash)};
        const Color seam{.33F + flash, 1.42F, 1.85F, fade * .88F};
        const auto mid = (x + y + z) / 3.F;
        for (auto point : {x, y, z})
            alpha.vertices.push_back({point, kEmissiveWorldNormal, glass});
        for (const auto &[from, to] :
             std::array{std::pair{x, y}, std::pair{y, z}, std::pair{z, x}}) {
            const auto u = lerp(from, mid, .065F), v = lerp(to, mid, .065F);
            for (auto point : {from, to, u, u, to, v})
                alpha.vertices.push_back({point, kEmissiveWorldNormal, seam});
        }
        if (seed % 4 == 0)
            birch::draw_world_glow(d, alpha, x, b.color, eye, {0, r * .33F, 1.55F}, fade);
    };
    for (int side : {-1, 1})
        for (int i = 0; i < 8; ++i) {
            auto a = ring(i, 0), next = ring(i + 1, 0);
            auto upper = ring(i, side), following = ring(i + 1, side);
            shard(a, next, upper);
            shard(upper, next, following);
            shard(upper, following, {0, float(side), 0});
        }
}

// A stepped incandescent core breaks into individual hot fragments as its light falls away.
void eruption(DrawList &d, DrawList &translucent, Vec3 eye, const Burst &burst) {
    if (burst.contact == Contact::shieldBreak) {
        shatter_shield(d, translucent, eye, burst);
        return;
    }
    if (burst.contact != Contact::standard) {
        contact_debris(d, translucent, eye, burst);
        return;
    }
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
    const float spread = std::clamp(burst.radius * .72F, .28F, 9.7F * burst.scale);
    if (burst.radius >= 12) {
        // Throw a single broken pressure ring out along the street, with
        // darker fragments lagging behind the initial flash.
        const float radius = burst.radius * (.12F + t * (2.F - t));
        for (int i = 0; i < 32; ++i) {
            const float angle = i * std::numbers::pi_v<float> / 16.F;
            const Vec3 radial{std::cos(angle), 0, std::sin(angle)};
            const Vec3 tangent{-radial.z, 0, radial.x};
            const auto edge = burst.position + radial * radius + Vec3{0, .38F, 0};
            const auto span = tangent * (radius * (.065F + .011F * (i % 4)));
            strut(translucent, edge - span, edge + span, .36F * burst.scale, .26F * burst.scale,
                  {1.F, .84F, .57F, .78F * remaining * remaining}, true);
            if (i % 2 == 0) {
                const float size = (.4F + 3.8F * t) * (1.F + .11F * (i % 5)) * burst.scale;
                const auto dust = burst.position + radial * (radius * .72F) +
                                  Vec3{0, size * (.5F + .25F * (i % 3)), 0};
                brick(translucent, dust, {size, size, size},
                      {.28F, .23F, .19F, .61F * remaining});
            }
        }
    }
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
        // Layer 3: non-emissive dark metallic/charcoal voxel debris catching local explosion light.
        if (i % 2 == 0) {
            const auto debrisOffset =
                dir * (spread * factor * (.35F + 1.65F * t)) + Vec3{0, -spread * .55F * t * t, 0};
            const float debrisSize = spread * factor * (.22F - .12F * t) * remaining;
            if (debrisSize > .03F)
                brick(d, center + debrisOffset, {debrisSize, debrisSize * .82F, debrisSize * 1.15F},
                      i % 4 == 0 ? iron : rubber, false);
        }
    }
    const auto towards = birch::normalized(eye - center);
    auto right = birch::normalized(cross(Vec3{0, 1, 0}, towards));
    if (right == Vec3{})
        right = {1, 0, 0};
    const auto up = cross(towards, right);
    const float radius = spread * (.90F + .54F * t);
    const auto glow = blend(burst.color, hot, .16F);
    light_disc(translucent, center + Vec3{0, spread * .10F, 0}, right * radius, up * radius,
              {glow.r, glow.g, glow.b, .71F * remaining});
    if (t < .45F) {
        const float flashGain = std::pow(1.F - t / .45F, 1.8F);
        birch::draw_world_glow(d, translucent, center, glow, eye,
                               {0.F, std::max(.65F, spread * 1.35F), 1.35F}, flashGain);
    }
}

// Each BitTitan model is assembled from six-faced bricks. Preserve each
// brick's shape, paint and location as it separates from the chassis.
void collapse(DrawList &scene, DrawList &alpha, const Arena &arena, const TitanDeath &death) {
    const auto begin = scene.vertices.size();
    const float seconds = death.age * stepSeconds;
    if (is_aircraft(death.chassis)) {
        birch::FlightState flight;
        flight.position = death.feet + Vec3{0, 1.1F, 0};
        flight.heading = death.yaw;
        if (death.chassis == Chassis::goliath)
            gunship(scene, flight, 0);
        else
            airframe(scene, flight);
    } else {
        mech(scene, death.chassis, death.feet, death.yaw, {}, 0, 0, 0, death.hostile, 0, 0, false,
             death.hostile && !arena.first_light());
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
        light_disc(alpha, center + axis * size * 1.02F, right * size * .98F, up * size * .98F,
                  {1, .97F, .76F, heat * .90F});
        light_disc(alpha, center + axis * size * .7F, right * size * 2.25F, up * size * 2.25F,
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

void illumination(birch::CameraView &camera, const Game &game, CombatLighting &view) {
    const int tick = game.tick();
    if (view.owner != &game || tick < view.tick || tick - view.tick > 30)
        view = {};
    const int deltaTicks = view.tick < 0 ? 1 : tick - view.tick;
    view.owner = &game;
    view.tick = tick;
    auto &smoothedMuzzle = view.muzzle;
    birch::LightSelection candidates(view.history, .35F * float(deltaTicks));
    const auto pushCandidate = [&](std::uint64_t id, float score, const birch::PointLight &light) {
        candidates.offer(id, score, light);
    };

    const auto engineLight = [&](std::uint64_t id, const Player &jet) {
        if (jet.chassis != Chassis::aircraft || jet.armor <= 0 || jet.cloakTicks)
            return;
        const auto axes = birch::flight_frame(jet.flight);
        const auto center = jet.flight.position - axes.forward * 3.65F;
        const float power =
            .6F + .4F * jet.thrust.phase() + float(jet.lurch.active) / Lurch::boomTicks;
        const float strength = power * 9.F / (25.F + lengthSquared(camera.eye - center));
        pushCandidate(id, strength,
                      birch::PointLight{center, 4.8F, Vec3{.14F, 3.1F, 8.F} * power});
    };

    const auto &p = game.player();
    const float chargeLight = .18F * float(p.beamCharge) / chargeTicks;
    const float rawFlash = p.chassis == Chassis::pilot ? std::max(pilot_stroke(p), chargeLight)
                                                       : muzzle_gain(p.muzzleFlash);
    // The flash follows the barrel. A short tail keeps automatic fire distinct
    // without turning the space around the pilot into a continuous light.
    camera.spotlight.reset();
    const float decayStep = deltaTicks > 0 ? std::pow(.54F, float(deltaTicks)) : 1.F;
    smoothedMuzzle = std::max(rawFlash, smoothedMuzzle * decayStep);
    if (smoothedMuzzle < .02F)
        smoothedMuzzle = 0.F;
    if (smoothedMuzzle > 0.F && p.armor > 0.F && !p.cloakTicks && !is_aircraft(p.chassis)) {
        const Vec3 center = game.muzzle();
        const bool rail = p.chassis == Chassis::lynx;
        const float range = rail || p.chassis == Chassis::heavy ? 16.F
                            : p.chassis == Chassis::pilot       ? 10.F
                                                                : 12.F;
        const bool laser = p.chassis == Chassis::pilot && p.selected == chargeRifleSlot;
        const Vec3 tint =
            p.chassis == Chassis::pilot && p.selected == lightARSlot ? Vec3{1.6F, 5.6F, 11.F}
            : p.chassis == Chassis::pilot && (p.selected == railDmrSlot || p.selected == f303bSlot)
                ? Vec3{1.8F, 13.F, 19.F}
            : p.chassis == Chassis::pilot && p.selected == magnumSlot ? Vec3{17.F, 8.F, 2.4F}
            : laser                                                   ? Vec3{16.F, 5.2F, 1.4F}
            : rail                                                    ? Vec3{6.F, 4.F, 14.F}
                                                                      : Vec3{10.F, 5.4F, 1.9F};
        // Converge on the sight line ahead of the offset barrel, never on
        // the ground under the player. A chase camera is not the barrel axis.
        const float yaw = p.yaw + p.aimDrift, pitch = p.pitch + p.aimKick;
        const auto direction = p.firstPerson
                                   ? normalized(camera.eye + camera.axes().forward * range - center)
                                   : Vec3{std::sin(yaw) * std::cos(pitch), std::sin(pitch),
                                          -std::cos(yaw) * std::cos(pitch)};
        camera.spotlight = birch::SpotLight{
            {center, range, tint * (.42F * smoothedMuzzle)}, direction, .91F, .978F};
    }
    engineLight(2ULL, p);
    for (const auto &[id, other] : game.allies())
        engineLight((1ULL << 60) | static_cast<std::uint32_t>(id), other);
    for (const auto &field : game.effects()) {
        const auto age = game.tick() - field.start;
        const bool blast = field.kind == FieldKind::fallout && age >= 480 && age < 570;
        if (!blast && field.kind != FieldKind::napalm)
            continue;
        const auto at = field.point + Vec3{0, blast ? 18.F : 2.F, 0};
        const float range = blast ? 155.F : 23.F;
        const float gain = blast ? (570.F - age) / 90.F : .7F + .17F * std::sin(age * .25F);
        const float power = gain * range * range / (25.F + lengthSquared(camera.eye - at));
        const auto identity =
            field.entity == birch::EntityHandle{}
                ? (std::uint64_t(field.seed) << 28) | (field.start & 0xfffffff)
                : (std::uint64_t(field.entity.generation & 0xfffffff) << 32) | field.entity.index;
        pushCandidate((2ULL << 60) | identity, power,
                      birch::PointLight{at, range, Vec3{13, 5, 1.2F} * gain});
    }
    for (const auto &d : game.deaths()) {
        if (!d.explosion)
            continue;
        const float fade =
            birch::AnimationTrack<float>{1, 0, birch::AnimationCurve::smooth}.sample(d.age / 37.F);
        const auto center = reactor(d);
        const float range = 23.F;
        const float strength = fade * range * range / (25.F + lengthSquared(camera.eye - center));
        pushCandidate((3ULL << 60) | static_cast<unsigned>(d.seed), strength,
                      birch::PointLight{center, range, Vec3{17, 8, 2.5F} * fade});
    }
    for (const auto &b : game.bursts()) {
        const float remaining = static_cast<float>(b.life) / static_cast<float>(b.duration);
        const float decay = b.contact == Contact::standard ? std::pow(remaining, 1.8F)
                                                           : std::max(0.F, 4.F * remaining - 3.F);
        const float rad = std::clamp(3.F + b.radius * 1.8F, 4.F, 16.F * b.scale);
        const auto toEye = camera.eye - b.position;
        const float strength = decay * rad * rad / (25.F + birch::lengthSquared(toEye));
        const auto c = blend(b.color, {1.F, .85F, .58F, 1}, .28F);
        const std::uint64_t posHash =
            static_cast<std::uint64_t>(std::llround(b.position.x * 2.F) & 0xFFFF) |
            (static_cast<std::uint64_t>(std::llround(b.position.z * 2.F) & 0xFFFF) << 16);
        // Impacts lie on the struck face. Put the light on the exposed side of that face.
        pushCandidate(
            (4ULL << 60) | (std::uint64_t((tick - b.duration + b.life) & 0xfffffff) << 32) |
                posHash,
            strength,
            birch::PointLight{b.position + Vec3{0, .55F, 0} + birch::normalized(toEye) * .48F, rad,
                              Vec3{c.r * c.r, c.g * c.g, c.b * c.b} * (8.F * decay)});
    }

    camera.dynamicLights = {};
    camera.movingLight.reset();
    camera.selectedCount = candidates.publish(view.history, camera.selectedLights);
    if (camera.selectedCount)
        camera.movingLight = camera.selectedLights[0];
}

void tri(DrawList &d, Vec3 a, Vec3 b, Vec3 c, Color color, Vec3 normal = {0, 0, 1}) {
    if (cross(b - a, c - a).z < 0)
        std::swap(b, c);
    for (auto p : {a, b, c})
        d.vertices.push_back({p, normal, color});
}

template <class Depth, class Project>
DrawList flatten(const DrawList &model, Depth depth, Project project,
                 const birch::CameraAxes *foregroundAxes = nullptr) {
    struct Face {
        std::size_t at;
        float depth, light;
        Vec3 normal;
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
        const bool emissive = a.normal == kEmissiveWorldNormal;
        const float gain = emissive ? 1.F : .60F + .40F * std::max(0.F, dot(n, Vec3{-.36F, .81F, -.44F}));
        Vec3 outNormal{0, 0, 1};
        if (foregroundAxes && !emissive) {
            const Vec3 worldN =
                foregroundAxes->right * n.x + foregroundAxes->up * n.y + foregroundAxes->forward * n.z;
            outNormal = birch::encode_foreground_normal(worldN);
        }
        faces.push_back({i, distance, gain, outNormal});
    }
    std::stable_sort(faces.begin(), faces.end(),
                     [](const Face &a, const Face &b) { return a.depth > b.depth; });
    DrawList result;
    result.vertices.reserve(faces.size() * 6);
    for (const auto &face : faces) {
        for (auto i = face.at; i < face.at + 6; i += 3) {
            const auto &v = model.vertices[i];
            tri(result, project(v.position), project(model.vertices[i + 1].position),
                project(model.vertices[i + 2].position), shade(v.color, face.light), face.normal);
        }
    }
    return result;
}

const DrawList &portrait(Chassis chassis) {
    static const auto portraits = [] {
        std::array<DrawList, deploymentCount> result;
        const Vec3 toEye = birch::normalized(Vec3{-.66F, .36F, -.73F});
        const auto right = birch::normalized(cross({0, 1, 0}, toEye)), up = cross(toEye, right);
        for (int i = 0; i < deploymentCount; ++i) {
            DrawList model;
            if (i == 3)
                airframe(model, {});
            else if (i == 4)
                soldier(model, {}, InfantryRole::pilot, true);
            else if (i == static_cast<int>(Chassis::goliath))
                gunship(model, {}, 0);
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

// The open sights are actual parts of the held mesh. In the raised pose this
// local axis projects to the center of the gameplay camera at every depth.
constexpr float railX = .36F;
constexpr float postY = -.078F;
constexpr float lensY = -.035F;
constexpr float seated = .91F;
float sight_opacity(float ads) {
    return std::clamp((ads - seated) / (1.F - seated), 0.F, 1.F);
}
void open_sight(DrawList &model, PilotSight sight) {
    constexpr Color enamel{.90F, 1.F, .81F, 1}, amber{1.F, .62F, .12F, 1};
    const auto block = [&](float x, float y, float z, Vec3 size, Color color, bool lit = false) {
        brick(model, {railX + x, y, z}, size, color, lit);
    };
    if (sight == PilotSight::irons) {
        // Two level inlays frame the front post. Its tip lies on the camera axis.
        block(0, -.139F, .787F, {.204F, .042F, .084F}, rubber);
        block(0, -.175F, 1.48F, {.161F, .063F, .088F}, iron);
        block(0, postY - .04F, 1.48F, {.024F, .08F, .04F}, rubber);
        block(0, postY - .011F, 1.455F, {.013F, .021F, .008F}, amber, true);
        for (float s : {-1.F, 1.F}) {
            block(s * .058F, postY - .024F, .787F, {.059F, .048F, .075F}, rubber);
            block(s * .043F, postY - .010F, .747F, {.015F, .009F, .006F}, enamel, true);
            block(s * .078F, -.109F, .746F, {.012F, .040F, .008F}, iron);
            strut(model, {railX + s * .066F, -.15F, 1.48F}, {railX + s * .099F, -.068F, 1.48F},
                  .036F, .018F, iron);
        }
    } else if (sight == PilotSight::reflex) {
        block(0, -.166F, .88F, {.216F, .036F, .18F}, rubber);
        block(0, -.148F, .87F, {.232F, .014F, .105F}, iron);
        block(0, -.162F, .792F, {.088F, .018F, .018F}, iron);
        block(0, -.162F, .781F, {.042F, .004F, .004F}, amber, true);
        // Slim open-window reflex frame with a thin front lip so ADS stays unobstructed.
        for (bool lip : {false, true}) {
            const float z = lip ? .892F : .858F, x = lip ? .122F : .128F;
            const float t = lip ? .005F : .010F, depth = lip ? .012F : .056F;
            const auto color = lip ? iron : rubber;
            const float top = lensY + (lip ? .086F : .092F);
            block(0, top, z, {.196F, t, depth}, color);
            for (float s : {-1.F, 1.F}) {
                block(s * x, (top - .155F) * .5F, z, {t, top + .125F, depth}, color);
                strut(model, {railX + s * x, top - .030F, z}, {railX + s * .094F, top, z}, depth, t,
                      color);
                if (!lip) {
                    block(s * .126F, -.126F, z, {.015F, .036F, .062F}, iron);
                    block(s * .126F, -.129F, .826F, {.009F, .009F, .006F}, rubber);
                }
            }
        }
    }
}

constexpr float scopeY = .005F;
constexpr Color graphite{.22F, .285F, .345F, 1};
void sniper_scope(DrawList &model, Color accent, float ads) {
    constexpr float front = 1.20F;
    constexpr float bore = .107F;
    const auto block = [&](float x, float y, float z, Vec3 size, Color c, bool lit = false) {
        brick(model, {railX + x, scopeY + y, z}, size, c, lit);
    };
    // Open tube with a stepped aperture. Both collars, the saddle and
    // adjustment wheels travel with the receiver during cycling and stow.
    const auto collar = [&](float z, float depth, float wall, Color c) {
        for (float side : {-1.F, 1.F}) {
            const float edge = side * (bore + wall * .5F);
            block(0, edge, z, {2.F * bore, wall, depth}, c);
            block(edge, 0, z, {wall, 2.F * bore, depth}, c);
            for (float other : {-1.F, 1.F}) {
                const float corner = bore - .012F;
                block(side * corner, other * corner, z, {.024F, .024F, depth}, c);
            }
        }
    };
    collar((.84F + front) * .5F, front - .84F, .017F, graphite);
    collar(.81F, .06F, .032F, rubber);
    collar(.773F, .014F, .026F, iron);
    collar(front + .025F, .05F, .026F, iron);
    for (float z : {.89F, front - .07F}) {
        block(0, -.146F, z, {.156F, .072F, .074F}, iron);
        block(0, -.177F, z, {.204F, .027F, .09F}, rubber);
        for (float side : {-1.F, 1.F})
            block(side * .089F, -.152F, z, {.025F, .027F, .032F}, steel);
    }
    for (float side : {-1.F, 1.F}) {
        block(side * (bore + .012F), 0, .763F, {.008F, .042F, .006F}, accent, true);
        block(side * .075F, -bore - .013F, .763F, {.013F, .013F, .006F}, rubber);
    }

    block(0, .143F, 1.04F, {.073F, .048F, .083F}, rubber);
    block(0, .17F, 1.04F, {.089F, .014F, .098F}, steel);
    block(.144F, 0, 1.04F, {.048F, .073F, .083F}, rubber);
    block(.17F, 0, 1.04F, {.014F, .089F, .098F}, steel);
    for (int i = -2; i <= 2; ++i)
        block(i * .016F, .17F, .989F, {.006F, .014F, .005F}, graphite);
    // Etch the reticle on the objective plane, inside the open bore.
    const float opacity = sight_opacity(ads);
    if (!opacity)
        return;
    const Color ink{.015F, .023F, .027F, opacity};
    const float z = front + .049F;
    constexpr float line = .0011F;
    for (float side : {-1.F, 1.F}) {
        const float half = (bore - .006F) * .5F;
        block(side * (half + .006F), 0, z, {2 * half, line, .001F}, ink);
        block(0, side * (half + .006F), z, {line, 2 * half, .001F}, ink);
        for (int i = 1; i <= 4; ++i)
            block(side * i * .018F, 0, z, {line, i % 2 ? .005F : .009F, .001F}, ink);
    }
    for (int i = 1; i <= 4; ++i)
        block(0, -i * .018F, z, {.005F * i, line, .001F}, ink);
    constexpr float dot = .002F;
    block(0, 0, z, {dot, dot, .001F}, {1.F, .29F, .12F, opacity}, true);
}

void rail_sight(DrawList &model, Color accent, float ads) {
    // Shallow, wide bridge with an open sky above the point of aim.
    const auto block = [&](float x, float y, float z, Vec3 size, Color c, bool lit = false) {
        brick(model, {railX + x, lensY + y, z}, size, c, lit);
    };
    block(0, -.131F, .95F, {.176F, .032F, .18F}, rubber);
    block(0, -.095F, .95F, {.115F, .042F, .11F}, iron);
    for (float side : {-1.F, 1.F}) {
        block(0, side * .077F, .95F, {.216F, .009F, .078F}, rubber);
        block(side * .118F, 0, .95F, {.01F, .123F, .078F}, rubber);
        for (float end : {-1.F, 1.F})
            block(side * .11F, end * .067F, .95F, {.016F, .016F, .078F}, iron);
        block(side * .119F, -.055F, .95F, {.02F, .051F, .102F}, iron);
        block(side * .119F, -.051F, .896F, {.006F, .022F, .005F}, accent, true);
    }
    const float opacity = sight_opacity(ads);
    if (!opacity)
        return;
    const Color ink{.015F, .023F, .027F, opacity};
    for (float side : {-1.F, 1.F}) {
        block(side * .058F, 0, .985F, {.09F, .0015F, .001F}, ink);
        for (int i = 1; i <= 3; ++i)
            block(side * i * .022F, 0, .985F, {.0014F, .006F, .001F}, ink);
    }
    for (int i = 1; i <= 3; ++i)
        block(0, -i * .014F, .985F, {.005F * i, .0014F, .001F}, ink);
}

// The window, bridge and shell share the held mesh with the loadout preview.
void xm64_model(DrawList &model, Vec3 mag, float stroke) {
    const auto block = [&](float x, float y, float z, Vec3 size, Color color) {
        brick(model, {railX + x, y, z}, size, color);
    };
    const auto face = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Color color) {
        const auto n = normalized(cross(b - a, c - a));
        for (auto p : {a, b, c, a, c, d})
            model.vertices.push_back({p, n, color});
    };
    // Sweep a chamfered section from the cheek pad to the tucked-in muzzle.
    struct Section {
        float z, halfWidth, top, bottom;
        Color finish;
    };
    constexpr Section shell[]{
        {.44F, .068F, -.256F, -.42F, rubber},      {.49F, .075F, -.246F, -.42F, iron},
        {.65F, .083F, -.219F, -.374F, xmPolymer},  {.81F, .100F, -.187F, -.388F, xmPolymer},
        {1.19F, .100F, -.187F, -.388F, rubber},    {1.21F, .100F, -.187F, -.388F, xmPolymer},
        {1.55F, .093F, -.199F, -.378F, xmPolymer}, {1.72F, .074F, -.222F, -.346F, iron},
        {1.76F, .072F, -.228F, -.34F, rubber}};
    const auto rim = [](Section s) {
        const float x = s.halfWidth, t = s.top, b = s.bottom, z = s.z;
        return std::array<Vec3, 8>{{{railX + x, t - .04F, z},
                                    {railX + x * .58F, t, z},
                                    {railX - x * .58F, t, z},
                                    {railX - x, t - .04F, z},
                                    {railX - x, b + .03F, z},
                                    {railX - x * .64F, b, z},
                                    {railX + x * .64F, b, z},
                                    {railX + x, b + .03F, z}}};
    };
    auto a = rim(shell[0]);
    for (size_t k = 1; k < std::size(shell); ++k) {
        const auto b = rim(shell[k]);
        for (size_t i = 0; i < a.size(); ++i) {
            const auto j = (i + 1) % a.size();
            face(a[i], a[j], b[j], b[i], i == 5 ? rubber : shell[k - 1].finish);
        }
        a = b;
    }
    const auto back = rim(shell[0]);
    for (int i = 1; i <= 5; i += 2) {
        face(back[0], back[i + 2], back[i + 1], back[i], rubber);
        face(a[0], a[i], a[i + 1], a[i + 2], iron);
    }
    block(0, -.28F, 1.82F, {.081F, .081F, .15F}, rubber);
    block(0, -.28F, 1.86F, {.104F, .104F, .066F}, iron);
    block(0, -.28F, 1.896F, {.062F, .062F, .008F}, rubber);

    // A floating spine leaves daylight between the optic and handguard.
    strut(model, {railX, -.225F, .67F}, {railX, -.13F, .845F}, .145F, .062F, xmPolymer);
    block(0, -.159F, .912F, {.18F, .084F, .247F}, iron);
    block(0, -.159F, .783F, {.109F, .033F, .027F}, rubber);
    block(0, -.159F, .767F, {.058F, .006F, .006F}, xmAmber);
    block(0, -.124F, 1.079F, {.127F, .037F, .499F}, xmPolymer);
    strut(model, {railX, -.124F, 1.32F}, {railX, -.221F, 1.59F}, .127F, .037F, xmPolymer);
    block(0, -.198F, 1.135F - .127F * stroke, {.187F, .031F, .066F}, rubber);
    block(0, -.376F, 1.418F, {.156F, .069F, .274F}, rubber);
    for (float side : {-1.F, 1.F}) {
        for (float z : {.829F, .983F}) {
            block(side * .092F, -.16F, z, {.012F, .028F, .028F}, rubber);
            block(side * .099F, -.16F, z, {.004F, .013F, .013F}, steel);
        }
        block(side * .087F, -.291F, .715F, {.016F, .042F, .042F}, iron);
        block(side * .098F, -.291F, .715F, {.008F, .021F, .021F}, rubber);
        block(side * .099F, -.275F, .99F, {.013F, .061F, .296F}, iron);
        block(side * .107F, -.275F, .988F, {.008F, .028F, .22F}, rubber);
        block(side * .113F, -.275F, 1.071F - .127F * stroke, {.009F, .026F, .049F}, steel);
        for (float z : {.868F, .906F})
            block(side * .109F, -.276F, z, {.009F, .064F, .015F}, xmAmber);
        for (int i = 0; i < 4; ++i) {
            const float x = railX + side * (.098F - .0015F * i), z = 1.263F + .076F * i;
            strut(model, {x, -.308F, z}, {x, -.241F, z + .038F}, .013F, .033F, rubber);
        }
    }
    // Flare the far end of the hood so it stays clear at full aim.
    constexpr int sides = 16;
    const auto hood = [](int i, float z, float r) {
        const float angle = (i + .5F) * (2.F * std::numbers::pi_v<float> / sides);
        return Vec3{railX + 1.14F * r * std::cos(angle), lensY + r * std::sin(angle), z};
    };
    for (int i = 0; i < sides; ++i) {
        const int j = (i + 1) % sides;
        const auto band = [&](float z, float r, float end, float outer, Color color) {
            face(hood(i, z, r), hood(j, z, r), hood(j, end, outer), hood(i, end, outer), color);
        };
        band(.805F, .103F, .834F, .108F, rubber);
        band(.834F, .108F, .844F, .108F, xmAmber);
        band(.844F, .108F, .979F, .12F, xmPolymer);
        band(.979F, .12F, 1.01F, .119F, iron);
        face(hood(i, .805F, .091F), hood(i, 1.01F, .107F), hood(j, 1.01F, .107F),
             hood(j, .805F, .091F), rubber);
        face(hood(i, .805F, .103F), hood(i, .805F, .091F), hood(j, .805F, .091F),
             hood(j, .805F, .103F), iron);
        face(hood(i, 1.01F, .119F), hood(j, 1.01F, .119F), hood(j, 1.01F, .107F),
             hood(i, 1.01F, .107F), rubber);
    }
    // Slanted grip, loop guard and a two-piece, forward-curving magazine.
    strut(model, {railX, -.35F, .837F}, {railX, -.603F, .727F}, .106F, .118F, rubber);
    strut(model, {railX, -.573F, .76F}, {railX, -.391F, 1.041F}, .052F, .034F, iron);
    strut(model, {railX, -.367F, .955F}, {railX, -.449F, .919F}, .028F, .023F, rubber);
    block(0, -.382F, 1.131F, {.15F, .091F, .208F}, iron);
    brick(model, mag, {.116F, .184F, .174F}, rubber);
    strut(model, mag + Vec3{0, -.063F, 0}, mag + Vec3{0, -.194F, .05F}, .116F, .174F, iron);
    brick(model, mag + Vec3{0, -.194F, .052F}, {.129F, .033F, .191F}, rubber);
    for (int i = 0; i < 3; ++i)
        brick(model, mag + Vec3{0, -.02F - .03F * i, .035F}, {.119F, .012F, .032F}, xmAmber);
}

// The slide, bolt and support hand follow one stroke, including on owner snapshots.
Vec3 model2097_mesh(DrawList &model, Vec3 mag, float phase) {
    const auto block = [&](float x, float y, float z, Vec3 size, Color color, bool lit = false) {
        brick(model, {railX + x, y, z}, size, color, lit);
    };
    constexpr birch::AnimationTrack<float> ease{0, 1, birch::AnimationCurve::smooth};
    const float pull = ease.sample((phase - .21F) / .23F) - ease.sample((phase - .54F) / .235F);
    const float pumpZ = 1.91F - .32F * pull;
    // Stepped receiver, rear pad, grip, trigger guard and six-shell box.
    block(0, -.32F, .61F, {.182F, .212F, .36F}, rubber);
    block(0, -.305F, .982F, {.218F, .21F, .76F}, iron);
    block(0, -.202F, 1.01F, {.165F, .054F, .69F}, steel);
    block(0, -.179F, 1.04F, {.105F, .029F, .66F}, rubber);
    strut(model, {railX, -.37F, .80F}, {railX, -.62F, .69F}, .123F, .14F, rubber);
    block(0, -.49F, .902F, {.078F, .03F, .24F}, iron);
    block(0, -.44F, 1.008F, {.078F, .115F, .032F}, iron);
    strut(model, {railX, -.39F, .88F}, {railX, -.46F, .846F}, .025F, .022F, steel);
    brick(model, mag, {.154F, .32F, .235F}, rubber);
    brick(model, mag + Vec3{0, -.142F, 0}, {.166F, .045F, .25F}, pumpCopper);
    for (float s : {-1.F, 1.F}) {
        block(s * .109F, -.315F, .782F, {.018F, .134F, .26F}, steel);
        for (int i = 0; i < 3; ++i)
            block(s * .12F, -.315F, .71F + .046F * i, {.008F, .092F, .019F}, rubber);
        block(s * .119F, -.315F, .866F, {.009F, .134F, .028F}, pumpTrim);
        brick(model, mag + Vec3{s * .078F, -.029F, 0}, {.009F, .156F, .068F}, iron);
    }
    // The bolt retracts into the receiver and throws the hull clear of the port.
    block(-.111F, -.278F, 1.14F, {.012F, .105F, .34F}, rubber);
    block(-.12F, -.278F, 1.14F - pull * .23F, {.014F, .081F, .30F}, steel);
    if (phase > .39F && phase < .84F) {
        const float t = (phase - .39F) / .45F;
        const Vec3 hull{railX - .14F - .73F * t, -.273F + .61F * t - 1.05F * t * t,
                        1.115F - .28F * t};
        const Vec3 axis{std::sin(11 * t), .25F, std::cos(11 * t)};
        strut(model, hull - axis * .065F, hull + axis * .065F, .046F, .046F, {.82F, .09F, .04F, 1});
        strut(model, hull - axis * .09F, hull - axis * .065F, .049F, .049F, pumpTrim);
    }
    // Long vented rib over the barrel and a fluted sliding fore-end on twin rails.
    block(0, -.28F, 1.925F, {.133F, .132F, 1.25F}, iron);
    block(0, -.389F, 1.81F, {.089F, .093F, .981F}, steel);
    block(0, -.174F, 1.88F, {.069F, .026F, 1.18F}, rubber);
    for (int i = 0; i < 7; ++i)
        block(0, -.199F, 1.43F + i * .16F, {.05F, .051F, .057F}, steel);
    block(0, -.28F, 2.50F, {.155F, .155F, .135F}, rubber);
    block(0, -.28F, 2.442F, {.158F, .158F, .024F}, pumpTrim);
    block(0, -.332F, 2.263F, {.154F, .24F, .064F}, rubber);
    for (float s : {-1.F, 1.F})
        block(s * .079F, -.356F, 1.623F - pull * .16F, {.021F, .035F, .63F}, steel);
    block(0, -.385F, pumpZ, {.19F, .167F, .47F}, rubber);
    for (int i = -4; i <= 4; ++i)
        block(0, -.384F, pumpZ + .05F * i, {.212F, .184F, .037F}, pumpCopper);
    block(0, -.384F, pumpZ + .225F, {.219F, .19F, .027F}, pumpTrim);
    block(0, -.157F, .84F, {.168F, .044F, .104F}, rubber);
    for (float s : {-1.F, 1.F}) {
        block(s * .055F, postY - .031F, .84F, {.051F, .062F, .077F}, iron);
        block(s * .039F, postY - .012F, .798F, {.012F, .011F, .008F}, visor, true);
    }
    block(0, postY - .052F, 2.32F, {.032F, .104F, .052F}, rubber);
    block(0, postY - .012F, 2.29F, {.021F, .024F, .009F}, pumpTrim, true);
    return {railX - .139F, -.42F, pumpZ};
}

// M6. A rigid bridge keeps the irons on axis while the drum turns beneath it.
// The support hand follows a removable six-round cassette through the left side.
Vec3 magnum_model(DrawList &model, float cycle, float reload, float snap) {
    constexpr birch::AnimationTrack<float> ease{0, 1, birch::AnimationCurve::smooth};
    const auto block = [&](float x, float y, float z, Vec3 size, Color color, bool lit = false) {
        brick(model, {railX + x, y, z}, size, color, lit);
    };
    const float index = ease.sample((cycle - 4.F) / 9.F);
    // Raked grip, flared heel and a cut-back knuckle guard.
    strut(model, {railX, -.272F, .902F}, {railX, -.603F, .738F}, .112F, .175F, rubber);
    block(0, -.594F, .742F, {.135F, .055F, .196F}, iron);
    block(0, -.621F, .739F, {.119F, .015F, .177F}, m6Copper);
    block(0, -.333F, 1.037F, {.101F, .052F, .402F}, iron);
    block(0, -.453F, .987F, {.058F, .028F, .245F}, iron);
    strut(model, {railX, -.453F, 1.098F}, {railX, -.349F, 1.164F}, .058F, .031F, iron);
    strut(model, {railX, -.347F, 1.022F}, {railX, -.418F, .981F}, .028F, .029F, m6Copper);
    block(0, -.224F, .862F, {.144F, .197F, .169F}, iron);
    block(0, -.209F, .786F, {.115F, .136F, .055F}, rubber);
    strut(model, {railX, -.209F, .776F}, {railX, -.148F - .043F * snap, .719F - .028F * snap},
          .037F, .039F, steel);
    block(0, -.121F, 1.239F, {.092F, .033F, .89F}, iron);
    block(0, -.113F, 1.242F, {.047F, .019F, .77F}, rubber);

    // Split ceramic shroud, exposed lower counterweight and recessed muzzle.
    block(0, -.213F, 1.444F, {.132F, .152F, .49F}, iron);
    block(0, -.297F, 1.405F, {.102F, .064F, .403F}, rubber);
    block(0, -.188F, 1.696F, {.152F, .151F, .104F}, rubber);
    block(0, -.188F, 1.748F, {.116F, .116F, .024F}, steel);
    block(0, -.188F, 1.764F, {.084F, .084F, .016F}, rubber);
    block(0, -.188F, 1.773F, {.055F, .055F, .005F}, {.025F, .025F, .029F, 1});
    for (float s : {-1.F, 1.F}) {
        strut(model, {railX + s * .058F, -.362F, .862F},
              {railX + s * .058F, -.56F, .766F}, .014F, .121F, iron);
        block(.075F * s, -.226F, .864F, {.014F, .121F, .108F}, m6Ivory);
        block(.084F * s, -.222F, .864F, {.008F, .043F, .043F}, rubber);
        block(.09F * s, -.222F, .864F, {.005F, .021F, .021F}, m6Copper);
        block(.068F * s, -.184F, 1.424F, {.026F, .109F, .418F}, m6Ivory);
        block(.067F * s, -.251F, 1.366F, {.023F, .033F, .297F}, m6Ivory);
        block(.083F * s, -.193F, 1.257F, {.007F, .128F, .035F}, m6Copper);
        block(.079F * s, -.188F, 1.681F, {.011F, .145F, .026F}, m6Copper);
        for (int j = 0; j < 3; ++j) {
            const float z = 1.448F + j * .058F;
            strut(model, {railX + s * .082F, -.151F, z},
                  {railX + s * .082F, -.215F, z + .035F}, .009F, .028F, rubber);
        }
        block(.055F * s, -.294F, 1.419F, {.012F, .013F, .289F}, m6Amber, true);
        block(.041F * s, postY - .019F, .834F, {.036F, .038F, .067F}, rubber);
        block(.033F * s, postY - .011F, .799F, {.013F, .008F, .006F}, visor, true);
    }
    block(0, postY - .02F, 1.671F, {.023F, .04F, .041F}, rubber);
    block(0, postY - .009F, 1.649F, {.015F, .018F, .006F}, m6Amber, true);

    const float out = ease.sample((reload - .14F) / .16F) - ease.sample((reload - .68F) / .14F);
    const float down = ease.sample((reload - .30F) / .17F) - ease.sample((reload - .51F) / .17F);
    const Vec3 drum{railX - .235F * out - .09F * down, -.231F - .38F * down, 1.072F - .12F * down};
    brick(model, drum, {.145F, .145F, .242F}, rubber);
    for (int i = 0; i < 6; ++i) {
        const float angle = (i + index) * std::numbers::pi_v<float> / 3.F;
        const float c = std::cos(angle), s = std::sin(angle);
        const auto turn = [=](Vec3 p) { return Vec3{p.x * c - p.y * s, p.y * c + p.x * s, p.z}; };
        const auto start = model.vertices.size();
        brick(model, {0, .073F, 0}, {.103F, .055F, .235F}, steel);
        brick(model, {0, .102F, 0}, {.067F, .009F, .16F}, rubber);
        brick(model, {0, .108F, -.027F}, {.019F, .006F, .081F}, m6Amber, true);
        for (float end : {-1.F, 1.F})
            brick(model, {0, .076F, end * .099F}, {.115F, .059F, .027F}, m6Copper);
        brick(model, {0, .066F, -.121F}, {.048F, .048F, .011F}, m6Copper);
        brick(model, {0, .066F, -.128F}, {.021F, .021F, .005F}, m6Ivory);
        for (auto j = start; j < model.vertices.size(); ++j) {
            auto &v = model.vertices[j];
            v.position = drum + turn(v.position);
            if (v.normal != kEmissiveWorldNormal)
                v.normal = turn(v.normal);
        }
    }
    return drum + Vec3{-.105F, -.064F, -.033F};
}

// MW2 FAMAS-inspired bullpup 3-round burst railgun: tall full-length carry handle with
// reciprocating charging handle underneath, rear bullpup capacitor magazine, oversized
// angular trigger guard, folded side bipod struts, and twin electromagnetic rails.
Vec3 f303b_model(DrawList &model, Vec3 mag, float stroke, float energy, Color railColor) {
    const auto block = [&](float x, float y, float z, Vec3 size, Color color, bool lit = false) {
        brick(model, {railX + x, y, z}, size, color, lit);
    };
    const auto ease = [](float t) {
        return birch::AnimationTrack<float>{0, 1, birch::AnimationCurve::smooth}.sample(t);
    };
    const auto glow = blend(railColor, paper, .72F * stroke);
    const float railKick = .065F * stroke;
    const float emitter = 2.302F - railKick;

    // Compact bullpup buttstock, ribbed buttpad, and angled cheekpiece behind the grip.
    block(0, -.325F, .38F, {.162F, .225F, .055F}, rubber);
    for (int i = -2; i <= 2; ++i)
        block(0, -.325F + i * .038F, .350F, {.142F, .014F, .012F}, iron);
    block(0, -.320F, .655F, {.176F, .210F, .51F}, famasSlate);
    block(0, -.220F, .635F, {.142F, .036F, .42F}, rubber);
    // Cheek ejection port and brass/heat deflector on the right side of the rear action.
    block(.090F, -.285F, .635F, {.012F, .062F, .165F}, rubber);
    block(.096F, -.285F, .640F - stroke * .06F, {.010F, .042F, .11F}, steel);
    block(.094F, -.285F, .535F, {.022F, .058F, .036F}, iron);

    // Rear bullpup magazine well & straight rail-cell box magazine behind the pistol grip.
    block(0, -.420F, .625F, {.146F, .055F, .205F}, iron);
    brick(model, mag, {.106F, .265F, .162F}, rubber);
    brick(model, mag + Vec3{0, -.126F, 0}, {.120F, .034F, .180F}, famasTrim);
    for (float side : {-1.F, 1.F}) {
        brick(model, mag + Vec3{side * .055F, .01F, 0}, {.008F, .185F, .042F}, iron);
        for (int i = 0; i < 3; ++i)
            brick(model, mag + Vec3{side * .056F, -.068F + i * .048F, -.042F},
                  {.008F, .016F, .034F}, glow, true);
    }

    // Forward receiver & ribbed FAMAS polymer handguard.
    block(0, -.308F, 1.245F, {.170F, .164F, .69F}, famasSlate);
    block(0, -.236F, 1.235F, {.136F, .028F, .66F}, iron);
    block(0, -.382F, 1.355F, {.148F, .042F, .42F}, rubber);
    block(0, -.300F, 1.595F, {.176F, .172F, .086F}, iron);
    for (float side : {-1.F, 1.F}) {
        // Side receiver seam, takedown pins, and six classic FAMAS horizontal forend ribs.
        block(side * .089F, -.308F, .78F, {.012F, .115F, .24F}, iron);
        for (float z : {.48F, .82F, 1.06F})
            block(side * .093F, -.350F, z, {.010F, .022F, .022F}, steel);
        for (int i = 0; i < 6; ++i)
            block(side * .089F, -.328F, 1.07F + i * .078F, {.014F, .092F, .034F}, rubber);
        // Folded FAMAS side bipod struts tucked cleanly along both upper flanks.
        strut(model, {railX + side * .096F, -.265F, 1.59F}, {railX + side * .096F, -.278F, 1.04F},
              .024F, .026F, steel);
        block(side * .100F, -.280F, 1.045F, {.034F, .046F, .076F}, rubber);
        block(side * .098F, -.265F, 1.585F, {.032F, .042F, .054F}, iron);
    }

    // Slanted pistol grip and iconic oversized angular FAMAS winter trigger guard.
    strut(model, {railX, -.365F, .975F}, {railX, -.615F, .875F}, .104F, .126F, rubber);
    for (float side : {-1.F, 1.F})
        strut(model, {railX + side * .053F, -.405F, .958F}, {railX + side * .053F, -.575F, .890F},
              .010F, .086F, famasSlate);
    block(0, -.618F, .872F, {.110F, .026F, .134F}, iron);
    strut(model, {railX, -.592F, .910F}, {railX, -.545F, 1.135F}, .058F, .030F, famasSlate);
    strut(model, {railX, -.545F, 1.135F}, {railX, -.382F, 1.245F}, .062F, .034F, famasSlate);
    strut(model, {railX, -.382F, 1.045F}, {railX, -.462F, 1.015F}, .024F, .020F, steel);

    // Tall full-length MW2 FAMAS carry handle arch with open daylight tunnel underneath.
    block(0, -.178F, 1.155F, {.116F, .028F, 1.06F}, famasSlate);
    block(0, -.163F, 1.155F, {.094F, .012F, 1.02F}, rubber);
    for (int i = 0; i < 12; ++i)
        block(0, -.156F, .69F + i * .082F, {.086F, .007F, .032F}, iron);
    strut(model, {railX, -.245F, .55F}, {railX, -.178F, .66F}, .114F, .062F, famasSlate);
    strut(model, {railX, -.255F, 1.66F}, {railX, -.178F, 1.56F}, .112F, .058F, famasSlate);
    block(0, -.212F, 1.14F, {.068F, .054F, .042F}, iron);
    // Protective FAMAS front sight ears at the nose of the carry handle (clear of lensY).
    for (float side : {-1.F, 1.F}) {
        block(side * .058F, -.136F, 1.66F, {.018F, .068F, .052F}, iron);
        block(side * .058F, -.108F, 1.66F, {.014F, .016F, .034F}, famasTrim);
    }
    // Iconic central FAMAS charging handle reciprocating inside the carry handle tunnel.
    const float chargeZ = 1.38F - .115F * stroke;
    block(0, -.220F, chargeZ, {.024F, .036F, .052F}, steel);
    block(0, -.206F, chargeZ, {.076F, .016F, .036F}, iron);

    // Twin parallel electromagnetic accelerator rails with three burst-capacitor coil pairs.
    block(0, -.348F, 1.88F, {.092F, .038F, .54F}, rubber);
    for (float side : {-1.F, 1.F}) {
        const float x = side * .064F;
        block(x, -.278F, 1.94F - railKick, {.050F, .092F, .70F}, iron);
        block(x + side * .006F, -.278F, 1.88F - railKick, {.058F, .106F, .52F}, famasTrim);
        block(x - side * .028F, -.278F, 1.96F - railKick, {.014F, .028F, .64F}, glow, true);
        // Three paired accelerator coils light sequentially during the post-burst recharge.
        for (int i = 0; i < 3; ++i) {
            const float z = 1.70F + i * .185F;
            const auto cell = blend(iron, glow, ease(3.F * energy - i));
            block(x + side * .005F, -.278F, z, {.074F, .126F, .068F}, famasSlate);
            block(x + side * .005F, -.212F, z, {.046F, .012F, .038F}, cell, true);
            block(x + side * .045F, -.278F, z, {.008F, .048F, .032F}, cell, true);
        }
        // Twin-pronged rail muzzle compensator and glowing emitter tips.
        block(x, -.278F, 2.255F - railKick, {.062F, .110F, .095F}, rubber);
        block(x, -.278F, emitter, {.034F, .052F, .016F}, glow, true);
    }
    return {railX, -.278F, emitter + .008F};
}

// A band of the eyepiece in the foreground pass. The inner and outer edges
// can fade independently so the lens stays clear at the center.
void lens_band(DrawList &d, Vec3 at, float inner, float outer, Color a, Color b) {
    static const auto circle = [] {
        std::array<Vec3, 96> rim{};
        for (size_t i = 0; i < rim.size(); ++i) {
            float angle = 2.F * std::numbers::pi_v<float> * i / rim.size();
            rim[i] = {std::cos(angle), std::sin(angle), 0};
        }
        return rim;
    }();
    const auto vertex = [&](Vec3 dir, float radius, Color color) {
        return DrawVertex{at + dir * radius, {0, 0, 1}, color};
    };
    const size_t step = outer < 16.F ? 6 : 1;
    for (size_t i = 0; i < circle.size(); i += step) {
        const auto u = circle[i], v = circle[(i + step) % circle.size()];
        const auto p = vertex(u, inner, a), q = vertex(v, outer, b);
        d.vertices.insert(d.vertices.end(), {p, vertex(u, outer, b), q});
        if (inner > 0)
            d.vertices.insert(d.vertices.end(), {p, q, vertex(v, inner, a)});
    }
}

void prism_lens(DrawList &d, Vec3 at, float r, float ads, float roll, float height) {
    constexpr Color dark{.032F, .041F, .045F, 1}, rim{.17F, .21F, .23F, 1};
    const float unit = std::max(1.F, height / 720.F);
    const float aligned = sight_opacity(ads);
    const auto bar = [&](float x, float y, float w, float h, Color c) {
        d.rect(at.x + x - w * .5F, at.y + y - h * .5F, w, h, c);
    };
    {
        // Stepped adjustment caps and a ribbed mounting shoe.
        const auto start = d.vertices.size();
        bar(0, r * 1.15F, r * 1.22F, r * .49F, rubber);
        bar(0, r * 1.34F, r * 1.45F, r * .08F, iron);
        for (float s : {-1.F, 1.F}) {
            bar(s * r * .50F, r * 1.19F, r * .092F, r * .092F, rim);
            bar(s * r * .50F, r * 1.19F, r * .056F, r * .023F, dark);
        }
        bar(0, r * 1.25F, r * .15F, r * .023F, {.89F, .52F, .18F, 1});
        bar(0, -r * 1.23F, r * .46F, r * .26F, dark);
        bar(0, -r * 1.34F, r * .51F, r * .095F, rim);
        bar(1.23F * r, 0, r * .26F, r * .46F, dark);
        bar(1.34F * r, 0, r * .095F, r * .51F, rim);
        for (int i = -2; i <= 2; ++i) {
            bar(i * r * .084F, -1.34F * r, .024F * r, .078F * r, rubber);
            bar(1.34F * r, i * r * .084F, .078F * r, .024F * r, rubber);
        }
        if (roll != 0.F) {
            const float c = std::cos(roll), s = std::sin(roll);
            for (auto i = start; i < d.vertices.size(); ++i) {
                const Vec3 v = d.vertices[i].position - at;
                d.vertices[i].position = at + Vec3{v.x * c + v.y * s, v.y * c - v.x * s, 0};
            }
        }
    }
    const float edge = std::lerp(1.24F, 1.20F, aligned);
    lens_band(d, at, r, r * edge, dark, dark);
    lens_band(d, at, r * 1.013F, r * 1.03F, rim, dark);
    lens_band(d, at, r * (edge - .061F), r * (edge - .022F), rim, rubber);
    lens_band(d, at, r * (edge - .022F), r * (edge - .016F), steel, rim);
    const float clear = std::clamp(2.F * ads - 1.F, 0.F, 1.F);
    lens_band(d, at, 0, r, {.18F, .35F, .38F, .96F * (1 - clear)},
              {.06F, .15F, .18F, 1 - .94F * clear});
    lens_band(d, at, .79F * r, r, {0, 0, 0, 0}, {.015F, .035F, .045F, .64F});
    if (aligned <= 0)
        return;
    const Color ink{.016F, .021F, .024F, aligned};
    for (float s : {-1.F, 1.F}) {
        bar(s * .76F * r, 0, r * .48F, 4 * unit, ink);
        for (int i = 1; i <= 6; ++i) {
            const float pos = i * r * .078F, tick = (i % 2 ? .035F : .06F) * r;
            bar(s * pos, 0, 1.5F * unit, tick, ink);
        }
        bar(s * .31F * r, 0, .46F * r, 1.6F * unit, ink);
    }

    bar(0, .47F * r, 1.6F * unit, .72F * r, ink);
    for (int j = 0; j < 4; ++j)
        bar(0, (.19F + .12F * j) * r, (.22F - j * .04F) * r, 1.8F * unit, ink);
}

void barrel_flare(DrawList &layer, Vec3 port, const Player &p, float height) {
    const bool pilot = p.chassis == Chassis::pilot;
    const float gain = pilot ? pilot_stroke(p) * std::max(0.F, 1.F - p.pilot_ads() / .70F)
                             : muzzle_gain(p.muzzleFlash);
    if (!gain)
        return;
    const float size = pilot ? std::min(.11F, .078F + .42F * pilot_gun(p.selected).recoil.setback)
                             : p.chassis == Chassis::heavy ? .13F : .12F;
    const float radius = height * size;
    auto tint = muzzle_tint(p.chassis);
    if (pilot)
        tint = pilot_flash_tint(p.selected, tint);
    // Keep red muzzle flares below XAG 118's R/(R+G+B) >= 0.8 saturated-red threshold.
    const float rgbSum = tint.r + tint.g + tint.b;
    if (rgbSum > .001F && tint.r / rgbSum >= .78F)
        tint = blend(tint, {1.F, .62F, .22F, 1.F}, .35F);
    birch::draw_projected_glow(layer, port, tint, radius * .74F, 1.55F, gain);
    // Mirror a fixed grid per shot so the steps stay square throughout recoil.
    const float cell = radius * gain / 9.F;
    const float flip = (p.ammo & 1) ? -1.F : 1.F;
    struct Block {
        float x, y, w, h, heat;
    };
    const Block blocks[] = {
        {0, 0, 3, 3, .94F},    {-.5F, -2, 2, 1, .76F}, {-1, -3, 1, 1, .56F},
        {2.5F, -.5F, 2, 2, .76F}, {4, -1, 1, 1, .56F}, {-2.5F, 1, 2, 1, .76F},
        {1, 2.5F, 1, 2, .76F}, {-4, -2, 1, 1, .56F},
        {2, (p.ammo & 2) ? -5.F : -4.F, 1, 1, .76F}, {5, 2, 1, 1, .56F},
    };
    const auto center = [&](const Block &b) {
        return port + Vec3{flip * b.x * cell, b.y * cell, 0};
    };
    // One projected halo covers the stepped core. Ten overlapping halos
    // here would also seed ten hot spots in the emission bloom pyramid.
    for (const auto &b : blocks) {
        const auto at = center(b);
        const float dx = .5F * b.w * cell, dy = .5F * b.h * cell;
        const Vec3 corners[] = {{at.x - dx, at.y - dy, at.z}, {at.x + dx, at.y - dy, at.z},
                                {at.x + dx, at.y + dy, at.z}, {at.x - dx, at.y + dy, at.z}};
        auto color = blend(tint, {1.F, 1.F, 1.F, 1.F}, b.heat * gain);
        color.a = gain;
        for (int i : {0, 1, 2, 0, 2, 3})
            layer.vertices.push_back({corners[i], {0, 0, 1}, color});
    }
}

#include "hero_visuals.inc"

#include "range_controller.inc"

void cockpit(DrawList &foreground, const Game &game, float recoil, float walk, float bobScale,
             float width, float height, float fov, Vec3 &socket, Vec3 &pilotTip,
             const Player *display = nullptr, const birch::CameraAxes *axes = nullptr) {
    // Hold the foreground rig at a comfortable eye distance through a deep pilot zoom.
    const float itemFov = std::max(fov, 60.F);
    float focal = height * .5F / std::tan(itemFov * std::numbers::pi_v<float> / 360.F);
    const auto &p = display ? *display : game.player();
    const auto chassis = p.chassis;
    const auto shell = signal[index(chassis)];
    DrawList model;
    Vec3 eyepiece{}, barrelTip{};
    float lensRadius = 0.F;
    const auto project = [&](Vec3 v) {
        return Vec3{width * .5F + focal * v.x / v.z, height * .5F - focal * v.y / v.z, 0};
    };
    const float ads = p.pilot_ads();
    const float raise = std::min(ads / seated, 1.F);
    PilotSight sight{};
    const PilotGun *displayedGun = nullptr;
    const float bob =
        .008F * walk * bobScale - p.impact.phase() * .046F * (p.damageFlash ? 1.F : bobScale);
    const auto stroke = walker_kick(p);
    const auto part = [&](float x, float y, float z, Vec3 size, Color color, float lip = 0.F) {
        const Vec3 center{x, y + (chassis == Chassis::pilot ? 0.F : bob),
                          z - (chassis == Chassis::pilot ? 0.F
                               : is_aircraft(chassis)    ? recoil * .7F
                                                         : stroke.mount * .32F)};
        // Step the upper plate inward without changing the weapon's overall height.
        if (lip > 0.F)
            brick(model, center + Vec3{0, (size.y - lip) * .5F, 0},
                  {size.x - 2.F * lip, lip, size.z}, color);
        brick(model, center - Vec3{0, lip * .5F, 0}, {size.x, size.y - lip, size.z}, color);
    };
    // Side Winder's raised strip, mounted in local weapon space. Short magazines
    // can give each round its own window in the same dark bezel.
    const auto ammo_meter = [&](Vec3 at, float scale, float fill, int windows = 1) {
        part(at.x, at.y, at.z, Vec3{.22F, .033F, .10F} * scale, rubber);
        const float pitch = .18F * scale / windows;
        const float width = pitch - (windows > 1 ? .006F * scale : 0.F);
        const float depth = (windows > 1 ? .038F : .064F) * scale;
        for (int i = 0; i < windows; ++i) {
            const float lit = std::clamp(fill * windows - i, 0.F, 1.F);
            if (!lit)
                break;
            part(at.x + (i - .5F * (windows - 1)) * pitch, at.y + .021F * scale, at.z,
                 {width * lit, .016F * scale, depth}, {.1F, .95F, 1.F, 1.F});
        }
    };
    float reloadPhase =
        p.reloadTicks ? 1.F - static_cast<float>(p.reloadTicks) / game.reload_duration() : 0.F;
    // Finish cycling the last shell before the support hand leaves the slide.
    if (chassis == Chassis::pilot && p.selected == model2097Slot && p.reloadTicks) {
        const auto &gun = pilot_gun(p.selected);
        const float cycle = float(gun.shot.cooldownTicks) / gun.reload;
        reloadPhase = std::max(0.F, (reloadPhase - cycle) / (1.F - cycle));
    }
    const auto ease = [](float t) {
        return birch::AnimationTrack<float>{0, 1, birch::AnimationCurve::smooth}.sample(t);
    };
    const float reloadArc = ease(reloadPhase * 5.F) * ease((1.F - reloadPhase) * 3.4F);
    const float tilt = reloadArc * (1.F - raise);
    const float freeHand = (1.F - raise) * (1.F - reloadArc) * (p.equipTicks ? 0.F : 1.F);
    const float slide = ease(p.traversal.slidePose) * freeHand;
    const float motion = std::clamp(bobScale, 0.F, 1.F);
    const float roll = tilt * .64F + slide * (.10F + .16F * motion);
    const auto controller =
        !display && chassis == Chassis::pilot ? controller_pose(game) : ControllerPose{};
    const int controllerLift = controller.lift;
    if (controllerLift > 5) {
        focal = height * .68F;
        demolition_controller(model, controller, bob);
    } else if (chassis == Chassis::pilot) {
        // Sample only the draw half of the existing equip animation. No slot or ammo changes.
        const float equipPhase =
            !display && game.domination() && game.match().opening()
                ? .43F + .57F * std::clamp((180 - game.match().remaining) / 60.F, 0.F, 1.F)
                : 1.F - static_cast<float>(p.equipTicks) / pilot_gun(p.selected).equip;
        const int slot = p.equipTicks && equipPhase < .43F ? p.previousWeapon : p.selected;
        const auto &gun = pilot_gun(slot);
        // Selection changes before the outgoing weapon leaves the screen.
        const float loaded = slot == p.selected ? float(p.ammo) / p.magazine()
                                                : float(p.clips[slot]) / gun.magazine;
        sight = gun.sight;
        displayedGun = &gun;
        const float snap = pilot_stroke(p);
        constexpr std::array<float, pilotSlots> lengthBySlot{.90F, .52F,  1.64F, 1.23F, 1.26F,
                                                             .86F, 1.15F, 1.18F, 1.52F, .34F,
                                                             .76F, .66F,  .535F, 1.20F, .915F, .41F};
        const bool launcher = sight == PilotSight::launcher;
        const bool pistol = slot == pistolSlot;
        const bool sniper = slot == 2;
        const bool railDmr = slot == railDmrSlot;
        const float tube = lengthBySlot[slot];
        Vec3 muzzleLocal = pistol ? Vec3{railX, -.162F, 1.50F}
                                  : Vec3{railX, -.28F, 1.365F + tube};
        const float thick = launcher                              ? .29F
                            : slot == heavyARSlot                 ? .15F
                            : slot == lightARSlot                 ? .115F
                            : slot == 3 || slot == chargeRifleSlot ? .18F
                                                                  : .105F;
        const float removal =
            sniper ? ease((reloadPhase - .22F) * 5.F) * (1.F - ease((reloadPhase - .56F) * 5.5F))
                   : ease((reloadPhase - .10F) * 4.F) * (1.F - ease((reloadPhase - .53F) * 4.8F));
        const Color ceramic{.79F, .82F, .81F, 1};
        const Color anodized{.29F, .39F, .47F, 1};
        const auto tint = blend(graphite, gun.shot.color, .16F);
        const auto trim = blend(gun.shot.color, ceramic, .18F);
        const Color brass{.89F, .72F, .24F, 1};

        // Sniper bolt-action cycle (between shots and during reload).
        float boltHand = 0.F, boltLift = 0.F, boltPull = 0.F, boltCant = 0.F;
        Vec3 boltKnob{railX + .17F, -.28F, .94F};
        if (sniper && !p.equipTicks) {
            if (p.reloadTicks > 0) {
                boltHand =
                    std::clamp(ease((reloadPhase - .02F) / .10F) *
                                       (1.F - ease((reloadPhase - .25F) / .09F)) +
                                   ease((reloadPhase - .62F) / .09F) *
                                       (1.F - ease((reloadPhase - .88F) / .10F)),
                               0.F, 1.F);
                boltLift =
                    ease((reloadPhase - .06F) / .08F) * (1.F - ease((reloadPhase - .80F) / .08F));
                boltPull =
                    ease((reloadPhase - .13F) / .10F) * (1.F - ease((reloadPhase - .68F) / .12F));
                boltCant =
                    ease((reloadPhase - .04F) / .12F) * (1.F - ease((reloadPhase - .84F) / .12F));
            } else if (p.cooldown[0] > 0 && gun.shot.cooldownTicks > 0) {
                const float phase =
                    1.F - static_cast<float>(p.cooldown[0]) / float(gun.shot.cooldownTicks);
                boltHand = ease((phase - .12F) / .12F) * (1.F - ease((phase - .82F) / .12F));
                boltLift = ease((phase - .22F) / .12F) * (1.F - ease((phase - .74F) / .12F));
                boltPull = ease((phase - .34F) / .18F) * (1.F - ease((phase - .56F) / .18F));
                boltCant = ease((phase - .14F) / .14F) * (1.F - ease((phase - .80F) / .14F));
                // Eject a spinning brass casing out of the open breech on the rearward stroke.
                if (phase > .42F && phase < .82F) {
                    const float et = (phase - .42F) / .40F;
                    const Vec3 shellPos{railX + .13F + et * .52F,
                                        -.23F + et * .34F - et * et * .58F,
                                        1.01F - et * .22F};
                    const float spin = et * 14.F;
                    const Vec3 axis{std::cos(spin), std::sin(spin), .25F};
                    strut(model, shellPos - axis * .038F, shellPos + axis * .038F, .022F, .022F,
                          brass);
                }
            }
        }

        const bool scoped = sight == PilotSight::scope || sight == PilotSight::marksman;
        float magY = -.47F - removal * .31F, magX = .36F - removal * .11F;
        Vec3 rearLug{};
        Vec3 foreLug{};
        Vec3 rest{};
        Vec3 loader{};
        if (pistol) {
            // Dedicated USP-45 handgun: polymer frame, squared trigger guard, HK rail,
            // stainless barrel + blowback slide, exposed hammer, and 3-dot iron sights.
            const float slideBack = snap * .14F;
            const Color polymer{.12F, .13F, .14F, 1}, slideSteel{.21F, .23F, .26F, 1};
            const Color enamel{.90F, 1.F, .81F, 1};
            // Polymer lower frame and dust cover with HK under-barrel rail.
            part(railX, -.222F, 1.13F, {.094F, .052F, .64F}, polymer);
            part(railX, -.255F, 1.32F, {.076F, .022F, .26F}, iron);
            for (int i = 0; i < 3; ++i)
                part(railX, -.267F, 1.24F + i * .072F, {.062F, .009F, .024F}, rubber);
            // Iconic USP-45 oversized squared trigger guard and curved trigger.
            part(railX, -.296F, 1.155F, {.056F, .102F, .020F}, polymer);
            part(railX, -.340F, 1.035F, {.056F, .020F, .248F}, polymer);
            strut(model, {railX, -.245F, 1.035F}, {railX, -.315F, 1.005F}, .018F, .024F, steel);
            // Ambidextrous paddle mag release, left-side slide stop and safety/decocker lever.
            part(railX, -.342F, .912F, {.068F, .022F, .036F}, iron);
            part(railX - .051F, -.212F, 1.06F, {.012F, .022F, .125F}, iron);
            part(railX - .052F, -.215F, .845F, {.014F, .034F, .058F}, iron);
            // Angled USP-45 polymer grip with stippled side panels.
            strut(model, {railX, -.235F, .865F}, {railX, -.525F, .745F}, .088F, .148F, polymer);
            for (float side : {-1.F, 1.F})
                strut(model, {railX + side * .045F, -.275F, .848F},
                      {railX + side * .045F, -.485F, .762F}, .010F, .105F, rubber);
            // Magazine inside the angled grip, sliding straight down the grip axis on reload.
            const Vec3 magOffset{0.F, -removal * .34F, -removal * .14F};
            strut(model, Vec3{railX, -.28F, .845F} + magOffset,
                  Vec3{railX, -.535F, .740F} + magOffset, .064F, .108F, steel);
            part(railX + magOffset.x, -.545F + magOffset.y, .736F + magOffset.z,
                 {.086F, .028F, .138F}, rubber);
            // Fixed stainless steel barrel, chamber hood, and recoil guide rod.
            part(railX, -.162F, 1.24F, {.052F, .052F, .49F}, steel);
            part(railX, -.162F, 1.485F, {.056F, .056F, .022F}, iron);
            part(railX, -.208F, 1.36F, {.024F, .024F, .22F}, ceramic);
            // Exposed rear hammer (cocked back during blowback).
            const Vec3 hammer{railX, -.175F - slideBack * .18F, .752F - slideBack * .35F};
            strut(model, {railX, -.222F, .83F}, hammer, .028F, .024F, iron);
            part(hammer.x, hammer.y, hammer.z, {.028F, .054F, .042F}, iron);
            // Keep the vented side plate and meter on the reciprocating slide.
            const float sz = 1.13F - slideBack;
            part(railX, -.156F, sz, {.098F, .084F, .69F}, slideSteel, .012F);
            part(railX, -.114F, sz, {.078F, .016F, .685F}, anodized, .006F);
            part(.309F, -.155F, sz + .057F, {.011F, .051F, .30F}, ceramic);
            part(.302F, -.155F, sz - .065F, {.005F, .051F, .019F}, trim);
            for (int i = 0; i < 3; ++i)
                part(.302F, -.157F, sz + .095F + i * .032F, {.006F, .021F, .014F}, rubber);
            ammo_meter({railX, -.132F, .777F - slideBack}, .37F, loaded);
            // Ejection port cutout showing the stainless barrel hood.
            part(railX + .032F, -.150F, 1.10F - slideBack, {.042F, .048F, .145F}, steel);
            for (int s = 0; s < 6; ++s) {
                const float grooveZ = .82F + s * .026F - slideBack;
                for (float side : {-1.F, 1.F})
                    part(railX + side * .050F, -.158F, grooveZ, {.007F, .062F, .010F}, rubber);
            }
            // Crisp 3-dot USP-45 iron sights aligned dead-center on postY.
            for (float side : {-1.F, 1.F}) {
                part(railX + side * .026F, postY - .015F, .815F - slideBack, {.020F, .030F, .036F},
                     rubber);
                brick(model, {railX + side * .024F, postY - .007F, .796F - slideBack},
                      {.010F, .010F, .005F}, enamel, true);
            }
            part(railX, postY - .016F, 1.445F - slideBack, {.014F, .032F, .034F}, rubber);
            brick(model, {railX, postY - .006F, 1.427F - slideBack}, {.009F, .011F, .005F}, enamel,
                  true);
            // Two-handed isosceles pistol grip.
            rearLug = {railX + .022F, -.40F, .805F};
            rest = {railX - .068F, -.405F, .845F};
            loader = Vec3{railX - .052F, -.545F, .736F} + magOffset;
        } else if (slot == magnumSlot) {
            const float age = p.equipTicks ? 0.F : float(gun.shot.cooldownTicks - p.cooldown[0]);
            loader = magnum_model(model, age, reloadPhase, snap);
            ammo_meter({railX, -.143F, .773F}, .58F, loaded, gun.magazine);
            muzzleLocal = {railX, -.188F, 1.776F};
            rearLug = {railX + .022F, -.443F, .819F};
            rest = {railX - .087F, -.44F, .884F};
        } else if (slot == model2097Slot) {
            const float phase = p.equipTicks || p.ammo == gun.magazine
                                    ? 0.F
                                    : 1.F - float(p.cooldown[0]) / gun.shot.cooldownTicks;
            const Vec3 mag{magX, magY - .032F, 1.17F};
            rest = model2097_mesh(model, mag, phase);
            ammo_meter({railX, -.202F, .624F}, .71F, loaded, gun.magazine);
            rearLug = {railX + .02F, -.48F, .75F};
            loader = mag + Vec3{-.115F, -.05F, 0};
        } else if (slot == xm64Slot) {
            const Vec3 mag{magX, magY, 1.13F + .06F * removal};
            xm64_model(model, mag, snap);
            ammo_meter({railX, -.186F, .675F}, .53F, loaded, 3);
            rearLug = {railX + .011F, -.48F, .78F};
            rest = {railX - .113F, -.39F, 1.43F};
            loader = mag + Vec3{-.112F, -.067F, .01F};
        } else if (slot == f303bSlot) {
            const Vec3 mag{magX, magY - .08F, .625F - .07F * removal};
            const int cycle = gun.cooldown_after(p.ammo);
            const float energy =
                p.reloadTicks ? 0.F
                : cycle == gun.burstCooldown
                    ? std::clamp(1.F - float(p.cooldown[0]) / float(gun.burstCooldown), 0.F, 1.F)
                    : 1.F;
            muzzleLocal = f303b_model(model, mag, snap, energy, gun.shot.color);
            open_sight(model, PilotSight::reflex);
            ammo_meter({railX, -.162F, .625F}, .44F, loaded, 3);
            rearLug = {railX + .012F, -.48F, .92F};
            rest = {railX - .108F, -.39F, 1.38F};
            loader = mag + Vec3{-.095F, -.06F, .02F};
        } else {
            part(.36F, -.34F, .71F, {.18F, .22F, .48F}, graphite, .018F);
            part(.36F, -.29F, 1.01F, {thick + .09F, thick + .055F, .49F}, tint, .026F);
            if (!railDmr) {
                // Overlap the receiver and barrel without moving the muzzle.
                part(.36F, -.28F, 1.28F, {thick + .035F, thick + .035F, .10F}, graphite, .012F);
                part(.36F, -.28F, 1.3F + tube * .5F, {thick, thick, tube}, steel, .014F);
                part(.36F, -.28F, 1.31F + tube, {thick * 1.5F, thick * 1.45F, .11F}, graphite, .024F);
            }
            if (slot == 0 || slot == 1 || slot == lightARSlot) {
                part(.265F, -.298F, .706F, {.021F, .088F, .204F}, ceramic);
                part(.252F, -.298F, .632F, {.007F, .088F, .016F}, trim);
                if (slot == 1)
                    for (int j = 0; j < 3; ++j)
                        part(.252F, -.298F, .693F + .032F * j, {.008F, .04F, .014F}, rubber);
            } else if (sniper || railDmr) {
                part(.267F, -.279F, .704F, {.012F, .033F, .194F}, anodized);
                part(.259F, -.279F, .648F, {.006F, .033F, .018F}, trim);
            }
            // Rear plate and fasteners become visible as the stock moves under the eye.
            part(.36F, -.303F, .465F, {.151F, .105F, .017F}, rubber);
            part(.36F, -.314F, .453F, {.119F, .05F, .012F}, iron);
            for (float x : {.305F, .415F})
                part(x, -.269F, .452F, {.012F, .012F, .013F}, steel);
            for (float s : {-1.F, 1.F}) {
                part(railX + s * .072F, -.23F, .601F, {.015F, .012F, .23F}, iron);
                for (int i = 0; i < 4; ++i)
                    part(railX + s * .072F, -.223F, .523F + .042F * i, {.016F, .005F, .012F},
                         rubber);
            }
            part(.36F, -.21F, .94F, {.195F, .045F, .36F}, ceramic, .014F);
            part(.253F, -.276F, 1.02F, {.028F, .072F, .29F}, anodized);
            for (int n = 0; n < (slot == 1 ? 2 : 4); ++n)
                part(.242F, -.268F, .90F + n * .063F, {.022F, .051F, .034F}, rubber);
            if (slot == 0) {
                ammo_meter({railX, -.222F, .69F}, .55F, loaded);
                for (int n = 0; n < 4; ++n)
                    part(.36F, -.205F, 1.33F + n * .086F, {.17F, .04F, .039F},
                         n == 3 ? trim : graphite, .013F);
                strut(model, {.31F, -.38F, .80F}, {.31F, -.47F, .97F}, .045F, .05F, ceramic);
            } else if (slot == 1) {
                ammo_meter({railX, -.224F, .682F}, .46F, loaded, 2);
                strut(model, {.36F, -.30F, .57F}, {.36F, -.43F, .74F}, .077F, .049F, steel);
                part(.36F, -.19F, .9F, {.20F, .075F, .31F}, anodized, .022F);
            } else if (sniper) {
                ammo_meter({railX, -.222F, .69F}, .57F, loaded, gun.magazine);
                // Sniper ejection port, chrome bolt cylinder, and rotating tactical bolt handle.
                part(railX + .095F, -.272F, 1.02F, {.024F, .068F, .26F}, rubber);
                const float boltZ = .97F - boltPull * .24F;
                part(railX + .078F, -.272F, boltZ, {.046F, .052F, .24F}, steel);
                const float angle = -.32F + boltLift * 1.24F;
                const Vec3 boltPivot{railX + .095F, -.272F, boltZ - .06F};
                boltKnob = boltPivot + Vec3{std::cos(angle) * .115F, std::sin(angle) * .115F, -.035F};
                strut(model, boltPivot, boltKnob, .022F, .022F, steel);
                brick(model, boltKnob, {.046F, .046F, .046F}, rubber);
                // Fluted heavy barrel shroud and muzzle brake.
                for (int i = 0; i < 4; ++i)
                    part(railX, -.28F, 1.48F + i * .28F, {.152F, .148F, .052F},
                         i == 3 ? trim : anodized, .024F);
                part(railX, -.28F, 1.31F + tube, {.195F, .155F, .18F}, graphite, .034F);
            } else if (slot == 3) {
                part(.175F, -.36F, .88F, {.22F, .23F, .29F}, anodized, .024F);
                part(.175F, -.239F, .88F, {.237F, .035F, .31F}, ceramic, .012F);
                part(.12F, -.324F, .731F, {.087F, .014F, .012F}, trim);
                ammo_meter({.122F, -.213F, .81F}, .58F, loaded, 6);
                for (int n = 0; n < 5; ++n)
                    part(.115F + n * .034F, -.207F, .99F, {.025F, .04F, .10F}, tint);
            } else if (railDmr) {
                // The two rails recoil inside fixed ceramic railside housings.
                // Six capacitor pairs refill from breech to muzzle on the shot clock.
                const float energy = p.reloadTicks ? 0.F :
                    std::clamp(1.F - float(p.cooldown[0]) / gun.shot.cooldownTicks, 0.F, 1.F);
                const float slideZ = .105F * (1.F - ease(energy * 1.6F));
                const float railEnd = 2.47F - slideZ;
                muzzleLocal = {railX, -.28F, railEnd + .145F};
                const auto glow = blend(gun.shot.color, paper, .74F * snap);
                part(.36F, -.31F, 1.18F, {.30F, .195F, .50F}, graphite, .036F);
                part(.36F, -.405F, 1.55F, {.174F, .056F, .57F}, rubber, .014F);
                for (float side : {-1.F, 1.F}) {
                    const float x = railX + side * .094F;
                    part(x, -.28F, 1.83F - slideZ, {.101F, .135F, 1.51F}, iron, .017F);
                    part(x, -.28F, railEnd, {.129F, .16F, .29F}, ceramic, .025F);
                    brick(model, {x - side * .051F, -.24F, 1.99F - slideZ},
                          {.014F, .033F, 1.22F}, glow, true);
                    part(x + side * .03F, -.285F, 1.F, {.115F, .164F, .53F}, ceramic, .024F);
                    part(x + side * .09F, -.263F, 1.F, {.011F, .081F, .38F}, rubber);
                    for (int i = 0; i < 6; ++i) {
                        const float z = 1.32F + .173F * i;
                        const auto cell = blend(iron, glow, ease(6.F * energy - i));
                        part(x, -.273F, z, {.156F, .19F, .103F}, anodized, .021F);
                        brick(model, {x, -.175F, z}, {.091F, .014F, .048F}, cell, true);
                        brick(model, {x + side * .098F, -.263F, .85F + i * .059F},
                              {.009F, .05F, .033F}, cell, true);
                    }
                }
                ammo_meter({railX, -.223F, .69F}, .52F, loaded, 3);
            } else if (slot == heavyARSlot) {
                ammo_meter({railX, -.221F, .698F}, .59F, loaded, 4);
                constexpr Color copper{.81F, .34F, .11F, 1};
                part(.36F, -.28F, 1.68F, {.23F, .192F, .86F}, graphite, .03F);
                for (int i = 0; i < 6; ++i) {
                    const float z = 1.35F + i * .132F;
                    part(.36F, -.28F, z, {.246F, .211F, .057F}, i == 5 ? copper : anodized, .034F);
                    part(.234F, -.276F, z, {.013F, .064F, .043F}, rubber);
                }
                part(.222F, -.262F, 1.03F, {.022F, .046F, .32F}, copper);
                for (int i = 0; i < 3; ++i)
                    part(.36F, -.28F, 2.29F + i * .083F, {.226F, .21F, .049F}, i ? iron : copper);
            } else if (slot == lightARSlot) {
                ammo_meter({railX, -.223F, .665F}, .50F, loaded, 3);
                // Volt-inspired energy carbine: shrouded ceramic chassis, glowing cyan plasma
                // accelerator coils along both flanks, and a squared vented muzzle diffuser.
                const auto plasma = gun.shot.color;
                part(.36F, -.27F, 1.50F, {.205F, .165F, .64F}, ceramic, .022F);
                part(.36F, -.215F, 1.48F, {.168F, .048F, .58F}, anodized);
                for (float side : {-1.F, 1.F}) {
                    const float x = .36F + side * .106F;
                    brick(model, {x, -.268F, 1.52F}, {.018F, .036F, .54F}, plasma, true);
                    for (int i = 0; i < 4; ++i)
                        part(x + side * .006F, -.268F, 1.32F + i * .125F, {.014F, .082F, .034F},
                             iron);
                    part(.36F + side * .072F, -.275F, 2.02F, {.038F, .092F, .24F}, anodized);
                    brick(model, {.36F + side * .072F, -.275F, 2.13F}, {.026F, .042F, .032F},
                          plasma, true);
                }
                brick(model, {.36F, -.198F, 1.02F}, {.082F, .022F, .18F}, plasma, true);
            } else if (slot == chargeRifleSlot) {
                ammo_meter({railX, -.175F, .74F}, .63F, loaded, gun.magazine);
                const auto plasma = gun.shot.color;
                part(.36F, -.297F, 1.01F, {.345F, .226F, .61F}, anodized, .032F);
                part(.36F, -.292F, 1.32F, {.376F, .24F, .084F}, rubber);
                part(.36F, -.274F, 2.55F, {.29F, .213F, .39F}, iron);
                for (float side : {-1.F, 1.F}) {
                    const float x = .36F + side * .132F;
                    part(x, -.28F, 1.93F, {.102F, .181F, 1.89F}, anodized, .02F);
                    part(x, -.248F, .918F, {.133F, .153F, .316F}, ceramic, .021F);
                    part(x, -.248F, .752F, {.083F, .058F, .016F}, plasma);
                    part(x, -.22F, 2.35F, {.091F, .074F, .77F}, ceramic);
                    part(x, -.238F, 2.82F, {.092F, .026F, .143F}, plasma);
                    for (int i = 0; i < 6; ++i) {
                        const float z = 1.13F + .147F * i;
                        part(x, -.267F, z, {.119F, .22F, .109F}, iron);
                        part(x, -.194F, z, {.124F, .042F, .067F},
                             p.beamCharge * 6 > i * chargeTicks ? plasma : tint);
                    }
                }
            } else if (slot == sideWinderSlot) {
                const Color safety{1.F, .68F, .07F, 1};
                part(.36F, -.29F, 1.55F, {.34F, .32F, .85F}, graphite, .047F);
                part(.36F, -.29F, 1.99F, {.24F, .23F, .04F}, rubber);
                for (float x : {.18F, .54F}) {
                    for (int i = 0; i < 4; ++i) {
                        const float z = 1.32F + .16F * i;
                        const float sign = x < .36F ? -1.F : 1.F;
                        if (!display) {
                            for (const auto &tip : {Vec3{x, -.299F, z - .061F * sign},
                                                    Vec3{x, -.192F, z + .048F * sign},
                                                    Vec3{x, -.299F, z + .048F * sign}})
                                model.vertices.push_back({tip, {sign, 0, 0}, rubber});
                        }
                        part(x, -.34F, 1.32F + .16F * i, {.026F, .022F, .077F}, safety);
                    }
                    part(x, -.28F, .65F, {.04F, .05F, .67F}, anodized);
                }
                for (int i = 0; i < 7; ++i)
                    part(.36F, -.116F, 1.28F + i * .09F, {.22F, .032F, .045F}, anodized);
                const float boxX = .12F - removal * .17F, boxY = -.34F - removal * .27F;
                part(boxX, boxY, .97F, {.26F, .42F, .37F}, graphite, .029F);
                part(boxX, boxY, .783F, {.228F, .36F, .015F}, graphite, .024F);
                part(boxX, boxY + .112F, .772F, {.165F, .013F, .01F}, safety);
                part(boxX, boxY - .07F, .771F, {.24F, .04F, .019F}, safety);
                for (float x : {boxX - .095F, boxX + .095F})
                    for (float y : {boxY - .15F, boxY + .15F})
                        part(x, y, .77F, {.016F, .016F, .016F}, steel);
                for (int i = 0; i < 4; ++i)
                    part(boxX - .084F + i * .037F, boxY - .065F, .759F, {.009F, .015F, .007F},
                         iron);
                // Angled front grip and a continuous lower frame.
                strut(model, {.36F, -.4F, 1.49F}, {.36F, -.63F, 1.37F}, .093F, .087F, rubber);
                strut(model, {.36F, -.63F, 1.37F}, {.41F, -.61F, .66F}, .052F, .05F, anodized);
                part(.36F, -.36F, .42F, {.29F, .29F, .12F}, graphite, .038F);
                for (int i = 0; i < 6; ++i)
                    part(.239F, -.26F + i * .016F, .78F + i * .035F, {.07F, .056F, .07F}, anodized);
                ammo_meter({.34F, -.133F, .79F}, 1.F, loaded);
                strut(model, {.48F, -.12F, .81F}, {.53F, -.04F, 1.18F}, .054F, .054F, iron);
                strut(model, {.53F, -.04F, 1.18F}, {.48F, -.19F, 1.18F}, .048F, .043F, steel);
            } else if (launcher) {
                for (float z : {.65F, 1.12F, 1.46F})
                    part(.36F, -.29F, z, {.35F, .32F, .061F}, anodized, .046F);
                for (float s : {-1.F, 1.F}) {
                    part(railX + s * .105F, -.165F, .615F, {.03F, .046F, .016F}, ceramic);
                    part(railX + s * .105F, -.20F, .615F, {.03F, .012F, .016F}, trim);
                }
                ammo_meter({slot == 6 ? .46F : railX, -.124F, .65F}, slot == 6 ? .38F : .56F,
                           loaded);
                for (float x : {.20F, .52F})
                    part(x, -.29F, .97F, {.049F, .12F, .60F}, ceramic);
                part(.18F, -.17F, 1.25F, {.17F, .10F, .10F}, iron);
                if (slot == 6) {
                    part(.31F, -.13F, .96F, {.33F, .11F, .33F}, rubber);
                    part(.31F, -.13F, .79F, {.25F, .072F, .013F},
                         p.lockTicks ? signal[5] : signal[0]);
                    for (int i = 0; i < 3; ++i)
                        part(.36F, -.28F, 1.63F + i * .14F, {.305F, .305F, .047F}, signal[5]);
                }
            }
            if (sniper) {
                sniper_scope(model, gun.shot.color, ads);
            } else if (sight == PilotSight::marksman) {
                rail_sight(model, gun.shot.color, ads);
            } else if (sight == PilotSight::prism) {
                part(railX, -.154F, .96F, {.158F, .084F, .31F}, rubber);
                part(railX, -.17F, .95F, {.194F, .023F, .34F}, anodized);
                constexpr float length = .42F;
                part(railX, -.099F, .87F + length * .5F, {.135F, .125F, length}, graphite, .023F);
                for (float z : {1.03F, .83F + length})
                    part(railX, -.102F, z, {.154F, .14F, .057F}, rubber);
            } else
                open_sight(model, sight);
            if (slot == 3)
                for (float z : {1.44F, 1.58F, 1.72F, 1.86F})
                    part(.36F, -.28F, z, {.24F, .22F, .05F}, rubber);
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
            if (slot == heavyARSlot || slot == chargeRifleSlot || slot == lightARSlot) {
                part(magX, magY, 1.02F, {.17F, .32F, .234F}, graphite);
                part(magX, magY - .128F, 1.02F, {.185F, .035F, .25F}, gun.shot.color);
            } else if (slot == sideWinderSlot) {
                part(.36F, -.3F, .67F, {.23F, .22F, .45F}, graphite, .023F);
            } else if (launcher) {
                part(.36F, -.30F - removal * .13F, .67F - removal * .35F, {.23F, .22F, .45F}, tint, .026F);
            } else
                part(magX, magY, slot == 1 ? .80F : 1.02F,
                     {slot == 3 ? .32F : .12F, slot == 1 ? .32F : .23F, slot == 3 ? .27F : .17F},
                     slot == 3 ? graphite : bone);
            // Grip positions are in the visible weapon's local space (including the
            // old weapon during stow). The palm meets the *outside* of each lug.
            struct Grips {
                float rearX, rearZ, frontZ, frontY;
            };
            constexpr std::array<Grips, pilotSlots> grips{{{.413F, .70F, 1.48F, -.39F},
                                                           {.414F, .64F, 1.37F, -.39F},
                                                           {.414F, .72F, 1.72F, -.39F},
                                                           {.424F, .68F, 1.64F, -.45F},
                                                           {.414F, .71F, 1.55F, -.39F},
                                                           {.49F, .79F, 1.52F, -.49F},
                                                           {.49F, .79F, 1.58F, -.49F},
                                                           {.422F, .71F, 1.58F, -.433F},
                                                           {.421F, .71F, 1.67F, -.43F},
                                                           {.412F, .68F, 1.18F, -.41F},
                                                           {.413F, .69F, 1.42F, -.39F},
                                                           {.413F, .7F, 1.48F, -.39F}}};
            const auto grip = grips[slot];
            rearLug = {grip.rearX, -.48F, grip.rearZ};
            foreLug = {.32F, grip.frontY, grip.frontZ};
            brick(model, rearLug, {.084F, .14F, .13F}, iron);
            brick(model, foreLug, {.084F, .13F, .17F}, iron);
            rest = foreLug + Vec3{-.096F, -.017F, 0};
            loader = slot == sideWinderSlot
                         ? Vec3{.06F - removal * .17F, -.49F - removal * .27F, .83F}
                     : launcher
                         ? Vec3{.36F - .115F - .054F, -.40F - removal * .13F, .67F - removal * .35F}
                         : Vec3{magX - (slot == 3 ? .16F : .06F) - .054F, magY - .045F,
                                slot == 1 ? .80F : 1.02F};
        }
        if (!display && using_torch(game, p)) {
            model.vertices.clear();
            const Color orangeTank{.99F, .46F, .08F, 1};
            brick(model, {.29F,-.29F,.93F}, {.18F,.21F,.83F}, iron);
            brick(model, {.29F,-.24F,1.52F}, {.11F,.11F,.55F}, steel);
            for (int j = 0; j < 4; ++j)
                brick(model, {.29F,-.24F,1.53F + .075F*j}, {.15F,.15F,.036F}, j == 3 ? brass : rubber);
            for (float x : {.17F, .41F}) {
                brick(model, {x,-.34F,.85F}, {.13F,.19F,.68F}, orangeTank);
                for (float z : {.65F,1.08F})
                    brick(model, {x,-.34F,z}, {.14F,.20F,.062F}, rubber);
            }
            brick(model, {.29F,-.18F,1.78F}, {.026F,.049F,.027F}, orangeTank, true);
            rearLug = {.26F,-.37F,.69F};
            rest = {.16F,-.39F,1.14F};
            displayedGun = nullptr;
            lensRadius = 0;
            sight = PilotSight::launcher;
        }
        // Use the held mesh before arms, recoil and first-person projection.
        if (display) {
            foreground = std::move(model);
            return;
        }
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
        const Vec3 rightRest = (pistol || slot == magnumSlot) ? rearLug + Vec3{.065F, -.015F, 0}
                                      : rearLug + Vec3{.096F, -.017F, 0};
        const Vec3 rightPalm =
            sniper ? lerp(rightRest, boltKnob + Vec3{.055F, -.01F, -.02F}, boltHand) : rightRest;
        hand(rightPalm, {.69F + boltHand * .08F, -.67F + boltHand * .09F, .45F}, 1);
        const float reach =
            sniper ? ease((reloadPhase - .16F) * 6.F) * (1.F - ease((reloadPhase - .66F) * 6.F))
                   : ease((reloadPhase - .015F) * 6.F) * (1.F - ease((reloadPhase - .80F) * 5.F));
        Vec3 palm = lerp(rest, loader, reach);
        palm.y -= .18F * 4.F * reach * (1.F - reach);
        palm.x -= .08F * 4.F * reach * (1.F - reach);
        // The free hand braces low on a slide and reaches out on a latch.
        // Keep equip, reload and the seated sight in charge of their own pose.
        const float line = p.hook.active ? freeHand : 0.F;
        palm = lerp(palm, {-.26F, -.37F, 1.03F}, slide);
        palm = lerp(palm, {-.33F, -.20F, .84F}, line);
        if (!p.throwTicks)
            hand(palm, {-.10F - .34F * std::max(slide, line), -.72F, .49F}, -1);
        const Vec3 cuff = palm + Vec3{-.060F, -.071F, -.077F};
        if (p.hook.active)
            brick(model, cuff + Vec3{0, .04F, 0}, {.112F, .04F, .064F}, {1.F, .68F, .03F, 1});
        // Keep the departing sight seated until the reticle hands back to the HUD.
        const float stow =
            (1.F - raise) *
            (equipPhase < .43F ? ease(equipPhase / .43F) : 1.F - ease((equipPhase - .43F) / .57F));
        // The receiver hits the shoulder first. The muzzle follows through
        // as the hands catch it. At full aim only the axial travel remains.
        const float shoulder = p.kick.phase() * (p.equipTicks ? 0.F : 1.F);
        const float travel = gun.recoil.setback * (snap + .66F * shoulder);
        // The bolt and hand can cycle under a seated scope. Rotating the receiver
        // around the shoulder would drag the etched point off the camera axis.
        const float climb =
            (gun.recoil.rise * (.48F * snap + 2.95F * shoulder) + boltCant * .09F) * (1.F - raise);
        const float axisY = sniper ? scopeY : sight == PilotSight::irons ? postY : lensY;
        const float cant =
            roll + climb * (p.ammo % 2 ? -.31F : .19F) - boltCant * .24F * (1.F - raise);
        const float c = std::cos(cant), s = std::sin(cant);
        const float cp = std::cos(climb), sp = std::sin(climb);
        const float setback = std::lerp(travel, .103F + travel * .34F, raise);
        const auto pose = [&](Vec3 v) {
            const float z = .65F + (v.z - .65F) * cp - (v.y + .34F) * sp - setback;
            // Leave room to see the beam travel from the emitter at the hip.
            const float offset = slot == chargeRifleSlot ? .14F : 0.F;
            const float x = v.x + std::lerp(.09F + offset - .105F * (z - .75F), -railX, raise);
            const float dip = p.jetTicks ? .055F * p.jetTicks / 13.F * motion * freeHand : 0.F;
            const float y = -.34F + (v.y + .34F) * cp + (v.z - .65F) * sp +
                            std::lerp(bob - .018F - offset * .74F, -axisY, raise) - .045F * slide - dip;
            const Vec3 q{x - railX, y + .40F, z};
            return Vec3{railX + q.x * c - q.y * s - tilt * .12F,
                        -.40F + q.y * c + q.x * s - stow * .42F + tilt * .06F, q.z + stow * .18F};
        };
        float drop = 0.F;
        // Bring the whole rifle into view together, keeping the sight line
        // through both collars and the reticle on the same projection.
        const float scopeZoom = scoped ? std::lerp(1.F, sniper ? 2.7F : 1.55F,
                                                   ease((ads - .52F) / .48F)) : 1.F;
        focal *= scopeZoom;
        if (sight == PilotSight::prism) {
            const auto mount = pose({railX, lensY, .85F});
            eyepiece = project(mount);
            const float approach = ease((ads - .48F) / .52F);
            lensRadius =
                std::lerp(.075F * focal / mount.z, .265F * std::min(width, height), approach);
            // Clear the projected receiver before the glass becomes transparent.
            drop = lensRadius * ease(2.F * ads) / focal;
        }
        const auto muzzle = pose(muzzleLocal);
        pilotTip = muzzle - Vec3{0, drop * muzzle.z, 0};
        barrelTip = project(pilotTip);
        // Undo the foreground FOV clamp so the world cable meets the cuff at zoom.
        socket = pose(cuff + Vec3{0, .06F, 0});
        socket.y -= drop * socket.z;
        const float depthScale = std::tan(itemFov * std::numbers::pi_v<float> / 360.F) /
                                 std::tan(fov * std::numbers::pi_v<float> / 360.F);
        socket.z *= depthScale / scopeZoom;
        pilotTip.z *= depthScale / scopeZoom;
        const Color flash = pilot_flash_tint(slot, {1.F, .56F, .18F, 1.F});
        for (auto &v : model.vertices) {
            // Light the forward hardware without putting a flare on the optic.
            if (snap && v.position.z > 1.25F &&
                !(slot == lightARSlot && v.normal == kEmissiveWorldNormal))
                v.color = blend(v.color, flash,
                                snap * std::min(.52F, (v.position.z - 1.25F) * .55F));
            v.position = pose(v.position);
            v.position.y -= drop * v.position.z;
        }
        if (p.throwTicks) {
            const ThrowPose throwPose(p.throwTicks);
            const float throwBlend = throwPose.lift * (1 - throwPose.recover);
            // Keep the optic on axis until the hip crosshair takes over.
            for (auto &v : model.vertices)
                v.position.y -= .38F * throwBlend * (1.F - raise) * v.position.z;
            if (ads <= seated)
                lensRadius = 0;

            // The support arm draws back beside the eye, sweeps overhand, then
            // follows through across the sight before returning to the foregrip.
            const float swing = throwPose.swing;
            const float arc = std::sin(swing * std::numbers::pi_v<float>);
            const auto ready = Vec3{-.34F, -.20F + bob, .57F};
            const auto release = Vec3{-.065F, -.115F, .92F};
            const auto follow = Vec3{.14F, -.49F, .78F};
            const auto path = lerp(ready, release, swing) + Vec3{-.055F, .18F, -.07F} * arc;
            const auto grip = pose(palm);
            const auto held = lerp(grip, path, throwPose.lift);
            const auto end = lerp(lerp(held, follow, ease(throwPose.recover * 2.4F)), grip,
                                  ease((throwPose.recover - .32F) / .68F));
            const auto elbow = lerp(Vec3{-.16F, -.72F, .49F},
                                    lerp(Vec3{-.54F, -.48F, .31F}, {-.24F, -.39F, .54F}, swing),
                                    throwBlend);
            hand(end, elbow, -1);
            if (p.throwTicks > throwRelease) {
                const auto first = model.vertices.size();
                const auto center = end + Vec3{.035F, .074F, .026F};
                grenade_model(model, center, p.throwSlot);
                for (auto i = first; i < model.vertices.size(); ++i) {
                    auto &v = model.vertices[i].position;
                    v = center + (v - center) * .68F;
                }
                pitch_parts(model, first, center, -.32F + swing * 1.25F);
            } else {
                for (int finger = 0; finger < 4; ++finger) {
                    const auto base = end + Vec3{.026F - finger * .021F, .025F, .04F};
                    strut(model, base, base + Vec3{.02F - finger * .013F, .055F, .085F},
                          .019F, .021F, rubber);
                }
            }
        }
    } else if (is_aircraft(chassis)) {
        for (float side : {-1.F, 1.F}) {
            strut(model, {side * .51F, -.57F, .56F}, {side * 1.29F, .83F, 1.51F}, .065F, .065F,
                  iron);
            part(side * .38F, -.50F, .88F, {.28F, .15F, .17F}, rubber);
            part(side * .38F, -.413F, .88F, {.22F, .019F, .12F}, visor);
        }
        // The aircraft guns are outside the cockpit. Put their remaining capacity
        // on the starboard instrument pod, following the selected gun.
        float available = float(p.ammo) / p.magazine();
        if (chassis == Chassis::goliath) {
            if (p.selected == 0)
                available = 1.F - float(p.heat) / 240.F;
            else if (p.selected == 1)
                available = float(p.hammerAmmo) / p.magazine();
            else
                available = 1.F - float(p.colossusCooldown) / Player::colossusCycle;
        }
        ammo_meter({.38F, -.395F, .85F}, .64F, available);
    } else {
        const bool rail = chassis == Chassis::lynx;
        const bool heavy = chassis == Chassis::heavy;
        const bool light = chassis == Chassis::light || chassis == Chassis::viper;
        const float breadth = heavy ? .49F : light ? .30F : .38F;
        const Color body = blend(iron, paint[index(chassis)], .74F);
        const Color accent = blend(shell, paper, stroke.flash * .6F);
        // Layer the aft armor over a recessed mount. Keep the bright chassis
        // stripe narrow so that cycling light remains legible even at noon.
        part(.62F, -.54F, .93F, {breadth, .34F, .38F}, iron, .048F);
        part(.62F, -.53F, .89F, {breadth + .02F, .30F, .28F}, body, .046F);
        part(.62F, -.54F, .79F, {breadth + .04F, .31F, .035F}, rubber, .048F);
        part(.62F, -.54F, .84F, {breadth + .04F, .31F, .030F}, steel, .048F);
        part(.62F, -.54F, .90F, {breadth + .04F, .31F, .045F}, accent, .048F);
        part(.62F, -.37F, .90F, {breadth - .096F, .008F, .026F}, accent);
        part(.60F, -.45F, 1.28F, {breadth, .34F, .55F}, body, .032F);
        part(.60F, -.276F, 1.28F, {breadth, .024F, .55F}, steel, .012F);
        part(.60F, -.259F, 1.28F, {breadth * .82F, .025F, .53F}, iron);
        const float loaded = p.infinite_belt() ? 1.F : float(p.ammo) / p.magazine();
        ammo_meter({.60F, -.236F, 1.065F}, breadth * 2.15F, loaded,
                   heavy || rail ? p.magazine() : 1);
        const float ready = chassis == Chassis::ares
                                ? float(p.spin) / AresKit::spoolTicks
                                : 1.F - float(p.cooldown[0]) / std::max(1, p.primary_cycle());
        for (int i = 0; i < 5; ++i) {
            float z = 1.07F + float(i) * .1F;
            part(.60F - breadth * .43F, -.245F, z, {.036F, .023F, .069F},
                 ready * 5.F >= float(i + 1) ? accent : iron);
            part(.60F - breadth * .51F, -.451F, z, {.022F, .125F, .039F}, rubber);
        }
        part(.59F, -.45F, 1.65F, {.30F, .27F, .31F}, iron, .033F);
        // Fixed rails and moving collar make the stroke readable from the seat.
        for (float side : {-1.F, 1.F}) {
            part(.60F + side * .188F, -.376F, 1.54F, {.04F, .054F, .83F}, steel);
            part(.60F + side * .188F, -.376F, 1.26F, {.073F, .10F, .24F}, rubber);
        }
        const auto carriage = model.vertices.size();
        switch (chassis) {
        case Chassis::viper:
            part(.58F, -.41F, 2.27F, {.17F, .17F, 1.18F}, steel, .023F);
            for (float z : {1.94F, 2.08F, 2.22F, 2.69F, 2.80F})
                part(.58F, -.41F, z, {.24F, .24F, .07F}, iron, .026F);
            part(.58F, -.41F, 2.59F, {.21F, .21F, .06F}, accent);
            break;
        case Chassis::ares:
            for (int i = 0; i < 6; ++i) {
                const float angle = rotor_angle(&p, game.tick()) + i * 1.047198F;
                part(.58F + .132F * std::cos(angle), -.41F + .132F * std::sin(angle),
                     2.32F, {.084F, .084F, 1.12F}, i % 2 ? steel : iron);
            }
            for (float v : {1.91F, 2.31F, 2.76F})
                part(.58F, -.41F, v, {.37F, .37F, .09F}, v == 2.31F ? body : rubber);
            for (int i = 0; i < 7; ++i)
                part(.31F + .035F * i, -.36F, 1.36F, {.029F, .14F, .12F}, shell);
            break;
        case Chassis::light:
            part(.56F, -.40F, 1.95F, {.16F, .19F, .70F}, steel, .025F);
            part(.56F, -.36F, 2.42F, {.11F, .11F, .46F}, iron);
            part(.56F, -.34F, 2.58F, {.19F, .16F, .18F}, bone);
            part(.62F, -.237F, 1.30F, {.13F, .04F, .33F}, visor);
            for (float z : {1.33F, 1.42F, 1.51F})
                part(.62F, -.206F, z, {.16F, .038F, .031F}, iron);
            break;
        case Chassis::medium:
            for (const float sign : {-1.F, 1.F}) {
                part(.58F + .09F * sign, -.41F, 2.03F, {.12F, .15F, .77F}, steel, .025F);
                part(.58F + .09F * sign, -.41F, 2.40F, {.17F, .18F, .19F}, shell);
            }
            for (float side : {-1.F, 1.F}) {
                part(.60F + side * .074F, -.226F, 1.58F, {.118F, .089F, .73F}, iron);
                part(.60F + side * .074F, -.193F, 1.31F, {.119F, .068F, .12F}, bone);
            }
            break;
        case Chassis::lynx:
            for (float side : {-1.F, 1.F})
                part(.59F + side * .09F, -.39F, 2.79F, {.08F, .15F, 2.48F}, steel);
            part(.59F, -.39F, 2.76F, {.063F, .062F, 2.5F}, shell);
            part(.60F, -.235F, 1.56F, {.17F, .13F, .65F}, iron);
            part(.60F, -.202F, 1.37F, {.22F, .176F, .18F}, body, .03F);
            part(.60F, -.202F, 1.269F, {.18F, .139F, .028F}, rubber);
            part(.60F, -.202F, 1.249F, {.13F, .081F, .015F}, accent);
            part(.60F, -.20F, 1.238F, {.096F, .052F, .014F}, iron);
            for (float z : {1.55F, 1.66F, 1.77F})
                part(.60F, -.167F, z, {.182F, .036F, .044F}, steel);
            break;
        case Chassis::ion: {
            const bool split = p.focus.phase() > .45F && p.ion.energy >= IonKit::splitCost;
            const Color railGlow = split ? Color{.74F, .95F, 1.F, 1} : shell;
            part(.58F, -.41F, 1.98F, {.38F, .28F, .78F}, body, .035F);
            for (float side : {-1.F, 0.F, 1.F}) {
                part(.58F + side * .125F, -.40F, 2.46F, {.068F, .092F, .84F}, steel);
                brick(model, {.58F + side * .125F, -.35F, 2.46F}, {.038F, .026F, .78F}, railGlow,
                      true);
            }
            brick(model, {.58F, -.245F, 1.56F}, {.24F, .032F, .46F}, railGlow, true);
            break;
        }
        case Chassis::heavy:
            part(.57F, -.37F, 1.82F, {.37F, .32F, .52F}, body, .048F);
            for (float side : {-1.F, 1.F}) {
                part(.57F + side * .21F, -.31F, 1.94F, {.10F, .27F, .62F}, iron);
                for (float z : {1.75F, 1.92F, 2.09F})
                    part(.57F + side * .21F, -.174F, z, {.11F, .037F, .073F}, bone);
            }
            part(.57F, -.36F, 2.22F, {.23F, .23F, .48F}, steel);
            part(.57F, -.36F, 2.52F, {.34F, .30F, .23F}, iron);
            part(.57F, -.21F, 1.70F, {.19F, .045F, .26F}, bone);
            break;
        default:
            break;
        }
        const float tip = chassis == Chassis::ares ? 2.88F :
                          chassis == Chassis::viper ? 2.86F :
                          chassis == Chassis::ion  ? 2.88F :
                          rail ? 4.04F : heavy ? 2.64F : chassis == Chassis::light ? 2.68F : 2.5F;
        const float y = rail ? -.39F : heavy ? -.36F : chassis == Chassis::light ? -.34F : -.41F;
        const float x = rail ? .59F : heavy ? .57F : chassis == Chassis::light ? .56F : .58F;
        part(.60F, -.38F, 1.84F, {.45F, .15F, .14F}, iron);
        part(.60F, -.302F, 1.84F, {.37F, .022F, .064F}, shell);
        if (rail) {
            for (float z : {2.19F, 2.34F, 3.49F, 3.86F}) {
                part(x, y, z, {.33F, .218F, .075F}, iron);
                part(x, y + .113F, z, {.24F, .018F, .033F}, shell);
            }
        }
        socket = {light && p.leftBarrel ? -x : x, y + .024F,
                  tip - stroke.mount * .32F - stroke.slide};
        socket.y += stroke.slide * .062F * (socket.z - 1.2F) + bob - reloadArc * .09F;
        barrelTip = project(socket);
        socket.z *= std::tan(itemFov * std::numbers::pi_v<float> / 360.F) /
                    std::tan(fov * std::numbers::pi_v<float> / 360.F);
        const auto collarEnd = model.vertices.size();
        for (int i = 0; i < 3; ++i)
            part(.405F, -.45F, 1.16F + i * .112F, {.032F, .17F, .048F}, steel);
        const auto half = model.vertices.size();
        // Mirror the rig before applying recoil, so the inactive barrel stays planted.
        if (light) {
            model.vertices.reserve(2 * half);
            for (size_t i = 0; i < half; ++i) {
                auto v = model.vertices[i];
                v.position.x *= -1;
                v.normal.x *= -1;
                if (p.leftBarrel)
                    model.vertices[i].position.z += stroke.mount * .32F;
                else
                    v.position.z += stroke.mount * .32F;
                model.vertices.push_back(v);
            }
            // The reflected mesh needs its original outward winding for flatten().
            for (auto i = half; i < model.vertices.size(); i += 3)
                std::swap(model.vertices[i], model.vertices[i + 2]);
        }
        const auto active = light && p.leftBarrel ? half : 0;
        for (auto i = carriage; i < collarEnd; ++i) {
            auto &v = model.vertices[active + i];
            v.position.z -= stroke.slide;
            v.position.y += stroke.slide * .062F * (v.position.z - 1.2F);
        }
        for (auto &v : model.vertices)
            v.position.y -= reloadArc * .09F;
    }
    if (p.meleePose) {
        const float drive = strike_extension(p.meleePose);
        if (chassis == Chassis::pilot && !p.meleeKick) {
            const float angle = drive * 1.64F;
            for (auto &v : model.vertices) {
                auto q = v.position - Vec3{.16F, -.18F, .52F};
                v.position = {.16F - drive * .19F + q.x * std::cos(angle) + (q.z) * std::sin(angle),
                              -.18F + drive * .16F + q.y,
                              .52F + .32F * drive + q.z * std::cos(angle) - q.x * std::sin(angle)};
            }
        } else {
            for (auto &v : model.vertices)
                v.position.y -= drive * .25F;
            Vec3 end{.28F - drive * .23F, -.68F + drive * .61F, .44F + .53F * drive};
            strut(model, {.32F, -.61F, .32F}, end, .18F, .18F, steel);
            if (chassis == Chassis::pilot) {
                brick(model, end, {.19F, .16F, .29F}, rubber);
                brick(model, end + Vec3{0, .07F, .06F}, {.18F, .12F, .14F}, iron);
            } else {
                brick(model, end, {.31F, .29F, .31F}, paint[index(chassis)]);
                for (int j = -1; j <= 1; ++j)
                    brick(model, end + Vec3{j * .09F, .09F, .11F}, {.08F, .14F, .18F}, iron);
            }
        }
    }
    if (controllerLift && controllerLift <= 5) {
        lensRadius = 0;
        sight = PilotSight::none;
        for (auto &v : model.vertices)
            v.position.y -= .18F * controllerLift * v.position.z;
    }
    const auto surface = [&](Vec3 v) {
        auto screen = project(v);
        screen.z = 1.F - .05F / v.z;
        return screen;
    };
    auto flat = flatten(model, [](Vec3 p, Vec3 n) { return std::pair{-dot(n, p), p.z}; }, surface,
                        axes);
    if (p.cloakTicks && !controllerLift)
        for (auto &v : flat.vertices)
            v.color = {.54F, .88F, 1, .055F};
    // Keep the pilot's flash behind the receiver and the glass in front.
    if (chassis == Chassis::pilot) {
        barrelTip.z = 1.F;
        if (p.beamCharge && ads < .70F) {
            const float amount = float(p.beamCharge) / chargeTicks;
            birch::draw_projected_glow(foreground, barrelTip, pilot_gun(chargeRifleSlot).shot.color,
                                       .082F * height, 2.15F, amount * (1.F - ads / .70F));
        }
        barrel_flare(foreground, barrelTip, p, height);
    }
    foreground.vertices.insert(foreground.vertices.end(), flat.vertices.begin(),
                               flat.vertices.end());
    if (chassis != Chassis::pilot && !is_aircraft(chassis) && !p.cloakTicks)
        barrel_flare(foreground, barrelTip, p, height);
    if (lensRadius > 0 && displayedGun)
        prism_lens(foreground, eyepiece, lensRadius, ads, roll, height);
    if ((sight == PilotSight::reflex || sight == PilotSight::marksman) && ads > seated) {
        const Vec3 center{width * .5F, height * .5F, 0};
        const float light = sight_opacity(ads);
        const auto &shot = displayedGun->shot;
        if (sight == PilotSight::marksman || shot.id == WeaponId::lightAr ||
            shot.id == WeaponId::f303b) {
            // Keep the luminous point the same apparent size through either optic.
            const float dot = std::max(1.5F, height * .0025F);
            auto accent = shot.color;
            accent.a = light;
            auto halo = accent;
            halo.a *= .34F;
            lens_band(foreground, center, dot, dot * 3.F, halo, {halo.r, halo.g, halo.b, 0});
            lens_band(foreground, center, 0, dot, accent, accent);
        } else {
            const float dot = std::max(1.25F, height * .0016F);
            soft_disc(foreground, center, {dot * 2.4F, 0, 0}, {0, dot * 2.4F, 0},
                      {1, .03F, 0, .28F * light});
            lens_band(foreground, center, 0, dot * 1.25F, {.25F, 0, 0, light}, {.33F, 0, 0, light});
            lens_band(foreground, center, 0, dot, {1, .47F, .31F, light}, {1, .04F, .02F, light});
        }
    }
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

void selection(DrawList &d, float w, float h, const Game &game, const Prompts &keys) {
    const auto &p = game.player();
    const bool roam = game.mission().roam();
    std::span<const Chassis> order = deploymentOrder;
    if (keys.calling)
        order = !game.team_match() && game.mission().olympus()
                    ? TitanClass::vehicles.first(TitanClass::walkers)
                    : titan_cards(game.match());
    const int count = int(order.size());
    const float x = 27.F, y = (h - 290.F) * .5F;
    const float card = (w - 2 * x - (count - 1) * 8.F) / count;
    d.rect(0, 0, w, h, {.035F, .05F, .057F, .78F});
    caption(d, x, y - 42,
            keys.calling ? (keys.callReady ? "Call Titan" : "Titan unavailable")
                         : (roam ? "Downtown" : "Firing Range"),
            3.1F);
    for (int i = 0; i < count; ++i) {
        const auto c = order[i];
        const auto choice = index(c);
        const float left = x + i * (card + 8.F);
        birch::ui::hud_card(d, left, y, card, 282);
        if (keys.calling ? keys.cardFocus == i : c == p.chassis)
            birch::ui::hud_rounded_fill(d, left + 3, y + 3, card - 6, 3, 1, birch::ui::panelAction);
        const auto keyW = std::max(22.F, d.text_width(keys.picks[choice], 1.55F) + 8);
        keycap(d, left + 10, y + 12, keyW, keys.picks[choice]);
        const float weightFit = (card - keyW - 24.F) / d.text_width(weight[choice], 1.F);
        caption(d, left + 18 + keyW, y + 13, weight[choice], std::min(1.60F, weightFit), muted);
        if (keys.calling && c == Chassis::goliath && keys.callLocked)
            caption(d, left + 6, y + 288, "In service", 1.4F);
        caption(d, left + 11, y + 36, frame(c).name,
                std::min(2.86F, (card - 20.F) / d.text_width(frame(c).name, 1.F)));
        const float scale = c == Chassis::pilot      ? 39.F
                            : c == Chassis::ares     ? 9.2F
                            : c == Chassis::goliath  ? 4.6F
                            : c == Chassis::aircraft ? 12.F
                                                     : 10.6F;
        for (const auto &v : portrait(c).vertices)
            d.vertices.push_back(
                {v.position * scale +
                     Vec3{left + card * .54F, y + (is_aircraft(c) ? 108.F : 145.F), 0},
                 v.normal, v.color});
        const int total = static_cast<int>(frame(c).armor);
        const int shield = int(frame(c).shield);
        const auto hp = std::to_string(total - shield) + " HP";
        const auto protection = shield ? " + " + std::to_string(shield) + " SH" : "";
        const auto size = std::min(1.77F, (card - 22.F) / d.text_width(hp + protection, 1.F));
        caption(d, left + 11, y + 160, hp, size, paper);
        caption(d, left + 11 + d.text_width(hp, size), y + 160, protection, size, shieldInk);
        auto line = [&](int row, const std::string &text, Color tint = paper) {
            const auto fit = (card - 20.F) / std::max(1.F, d.text_width(text, 1.56F));
            caption(d, left + 11, y + 186 + (c == Chassis::pilot ? 15.5F : 18.F) * row, text,
                    1.56F * std::min(1.F, fit), tint);
        };
        if (c == Chassis::pilot) {
            line(0, keys.slots[0] + " AR    " + keys.slots[1] + " SMG");
            line(1, keys.slots[2] + " Sniper  " + keys.slots[3] + " LMG");
            line(2, keys.slots[4] + " Rail DMR   " + keys.slots[5] + " Rocket");
            line(3, keys.slots[6] + " Sparrow " + keys.slots[heavyARSlot] + " Heavy AR");
            line(4, keys.slots[chargeRifleSlot] + " Charge  " + keys.slots[pistolSlot] + " Pistol");
            line(5,
                 keys.slots[lightARSlot] + " Light AR  " + keys.slots[sideWinderSlot] +
                     " Side Winder",
                 pilot_gun(lightARSlot).shot.color);
        } else {
            for (size_t j = 0; j < frame(c).weapons.size(); ++j)
                line(static_cast<int>(j), (j ? keys.slots[j - 1] : keys.fire) + "  " +
                                              std::string(frame(c).weapons[j].name));
            if (c == Chassis::aircraft)
                line(4, keys.boom + " Sonic boom   " + keys.flare + " Flares", signal[3]);
            else
                line(4, keys.slots[3] + "  " + std::string(frame(c).coreName), signal[choice]);
        }
    }
    caption(d, x, y + 298,
            keys.calling ? "Esc   Cancel"
                         : "Click a deployment       " + keys.deploy + "   Resume       Esc   Menu",
            1.77F);
}
std::string clock_time(int ticks) {
    char value[32];
    std::snprintf(value, sizeof(value), "%.2f", ticks / 60.0);
    return value;
}
void result(DrawList &d, float w, float h, const Game &g, const Prompts &keys) {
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
        centered(d, w * .5F, h * .5F + 49, keys.retry + "   Retry       Esc   Menu", 1.8F, muted);
        return;
    }
    if (g.basin() && g.phase() == Phase::defeat && is_aircraft(g.player().chassis)) {
        const auto &p = g.player();
        const bool watching = p.wreckTicks || p.killCamTicks;
        const float cx = w * .5F, top = watching ? h - 148.F : h * .5F - 63.F;
        if (!watching)
            d.rect(0, 0, w, h, {.035F, .045F, .065F, .54F});
        constexpr Color red{1.F, .36F, .22F, 1};
        birch::ui::hud_card(d, cx - 226, top, 452, 122);
        d.rect(cx - 217, top + 2, 434, 3, red);
        const auto title = std::string(frame(p.chassis).name) + " destroyed";
        centered(d, cx, top + 14, title, 3.35F, red);
        std::string reason = p.crashed ? "Collision" : "Hull destroyed by enemy fire";
        if (!p.crashed && (p.killCamTicks || !p.killerName.empty())) {
            const auto gun = weapon_name(p.killWeapon);
            const bool gunship = p.killWeapon == WeaponId::none ||
                                 p.killWeapon == WeaponId::rattler ||
                                 p.killWeapon == WeaponId::hammer ||
                                 p.killWeapon == WeaponId::colossus;
            reason = p.killerName.empty() ? (gunship ? "Goliath" : "Enemy") : p.killerName;
            reason += "    /    ";
            reason += gun.empty() ? gunship_gun(p.killGun).name : gun;
        }
        centered(d, cx, top + 54, reason, 1.94F, paper);
        if (p.wreckTicks) {
            centered(d, cx, top + 86, "Redeploy available in " + decimal_tenth(p.wreckTicks), 1.72F,
                     muted);
            d.rect(cx - 189, top + 110, 378 * (1.F - float(p.wreckTicks) / Player::wreckDuration),
                   2.F, red);
        } else {
            auto actions = keys.reload + "   Redeploy     " + keys.deploy + "   Chassis";
            if (p.killCamTicks)
                actions += "     " + keys.rise + "   Skip";
            centered(d, cx, top + 86, actions, 1.72F, paper);
        }
        return;
    }
    if (!g.assault_state() && g.phase() == Phase::defeat && g.player().killCamTicks) {
        const auto &p = g.player();
        const auto gun = weapon_name(p.killWeapon);
        const bool gunship = p.killWeapon == WeaponId::none ||
                             p.killWeapon == WeaponId::rattler ||
                             p.killWeapon == WeaponId::hammer ||
                             p.killWeapon == WeaponId::colossus;
        const auto name = gunship ? (p.killerName.empty() ? "Goliath"
                                                          : "Goliath    /    " + p.killerName)
                                  : (p.killerName.empty() ? "Enemy" : p.killerName);
        birch::ui::hud_card(d, w * .5F - 225, h - 105, 450, 82);
        centered(d, w * .5F, h - 95, name, 2.35F, signal[5]);
        centered(d, w * .5F, h - 67, gun.empty() ? gunship_gun(p.killGun).name : gun, 1.72F, paper);
        centered(d, w * .5F, h - 45, keys.rise + "   Skip      " + keys.reload + "   Redeploy",
                 1.55F, muted);
        return;
    }
    if (g.phase() == Phase::defeat && g.player().chassis != Chassis::pilot &&
        std::ranges::any_of(g.deaths(), [&](const TitanDeath &d) {
            return !d.hostile && d.age < 90 && d.feet == g.player().feet;
        })) {
        centered(d, w * .5F, h - 65, "Deployment lost    /    " + keys.reload + "   Redeploy", 1.9F,
                 muted);
        return;
    }
    const bool won = g.phase() == Phase::victory;
    // Keep the pilot's last incoming directions clear of the restart card.
    const float x = w * .5F - 167;
    const float y = !won && g.player().chassis == Chassis::pilot ? h - 164.F : h * .5F - 70;
    d.rect(0, 0, w, h, {.035F, .05F, .057F, .52F});
    birch::ui::hud_card(d, x, y, 334, 140);
    d.rect(x, y, 334, 3, won ? signal[0] : signal[2]);
    centered(d, w * .5F, y + 20, g.assault_state() ? (won ? "Victory" : "Defeat") : won ? "Relay secured" : "Deployment lost", 3.7F);
    centered(d, w * .5F, y + 66, std::to_string(g.kills()) + " kills     " + elapsed(g.tick()), 2.F,
             muted);
    if (g.assault_state() && g.match().online)
        return;
    centered(d, w * .5F, y + 102,
             (g.mission().olympus()||g.assault_state()) ? keys.reload + "   Restart"
                                   : keys.reload + (g.basin() ? "   Redeploy     " : "   Restart     ") +
                                         keys.deploy + "   Chassis",
             1.9F);
}

constexpr float radarScale = .4F;
void city_radar(DrawList &d, const Arena &city, Vec3 feet, Vec3 right, Vec3 forward, Vec3 center,
                float scale) {
    // Clip the rotated street plan to the same square as the contacts.
    constexpr std::array colors{Color{.62F, .74F, .82F, .38F}, Color{1.F, .79F, .31F, .55F},
                                Color{.28F, .68F, .34F, .42F}, Color{.06F, .56F, .70F, .52F},
                                Color{.14F, .22F, .28F, .96F}};
    for (const auto &lot : city.footprints()) {
        auto delta = Vec3{lot.x, 0, lot.z} - feet;
        if (std::abs(delta.x) > 245 + lot.width * .5F || std::abs(delta.z) > 245 + lot.depth * .5F)
            continue;
        Vec3 p = Vec3{dot(delta, right), -dot(delta, forward), 0} * scale;
        auto u = Vec3{right.x, -forward.x, 0} * (lot.width * .5F * scale);
        auto v = Vec3{right.z, -forward.z, 0} * (lot.depth * .5F * scale);
        if (lot.yaw != 0.F) {
            const float c = std::cos(lot.yaw), s = std::sin(lot.yaw);
            const auto dx = Vec3{right.x, -forward.x, 0}, dz = Vec3{right.z, -forward.z, 0};
            u = (dx * c - dz * s) * (lot.width * .5F * scale);
            v = (dz * c + dx * s) * (lot.depth * .5F * scale);
        }
        // The intersection of two rectangles has at most eight vertices.
        std::array<Vec3, 8> points{p - u - v, p + u - v, p + u + v, p - u + v};
        int count = 4;
        for (Vec3 side : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}}) {
            if (!count)
                break;
            std::array<Vec3, 8> clipped{};
            int next = 0;
            Vec3 a = points[count - 1];
            float da = 68 - dot(side, a);
            for (int i = 0; i < count; ++i) {
                Vec3 b = points[i];
                float db = 68 - dot(side, b);
                if ((da > 0 && db < 0) || (da < 0 && db > 0))
                    clipped[next++] = a + (b - a) * (da / (da - db));
                if (db >= 0)
                    clipped[next++] = b;
                a = b;
                da = db;
            }
            points = clipped;
            count = next;
        }
        for (int i = 2; i < count; ++i)
            for (auto k : {0, i - 1, i})
                d.vertices.push_back(
                    {center + points[k], {}, colors[static_cast<size_t>(lot.kind)]});
    }
}

// Transform both the glass masks and contents of a single HUD group.
struct CardGroup {
    DrawList &draw;
    size_t firstVertex = draw.vertices.size(), firstMask = draw.blurRegions.size();

    void scale_from(float x, float y, float factor) const {
        for (auto &v : std::span(draw.vertices).subspan(firstVertex)) {
            v.position.x = x + (v.position.x - x) * factor;
            v.position.y = y + (v.position.y - y) * factor;
        }
        for (auto &mask : std::span(draw.blurRegions).subspan(firstMask)) {
            mask.x = x + (mask.x - x) * factor;
            mask.y = y + (mask.y - y) * factor;
            mask.w *= factor;
            mask.h *= factor;
            mask.radius *= factor;
        }
    }
};

void card_meter(DrawList &d, float x, float y, float width, std::string_view title,
                std::string_view value, float current, float maximum, Color tint, int segments = 0,
                float height = 5.F) {
    birch::ui::draw_value_bar(d, x, y, width, title, value, current, maximum, tint,
                              {.label = {.94F, .94F, .94F, 1},
                               .unit = {.9F, .9F, .9F, 1},
                               .bar_height = height,
                               .rounded = true,
                               .shadow = true,
                               .segments = segments});
}

void card_caption(DrawList &d, float x, float y, std::string_view label, float scale,
                  Color ink = paper) {
    caption(d, x, y + .8F, label, scale, {0, 0, 0, .8F});
    caption(d, x, y, label, scale, ink);
}

#include "air_hud.inc"

void vitals(DrawList &d, const Player &p, float center, float top) {
    const auto total = frame(p.chassis).armor;
    const bool pilot = p.chassis == Chassis::pilot;
    const float capacity = frame(p.chassis).shield;
    constexpr float width = 228.F, gap = 6.F;
    const auto card = [&](float x, std::string_view name, float current, float maximum, Color ink) {
        birch::ui::glass_card(d, x, top, width, 44.F);
        const auto value =
            std::to_string(int(std::ceil(current))) + "/" + std::to_string(int(maximum));
        card_meter(d, x + 9, top + 7, width - 18, name, value, current, maximum, ink, 0, 8.F);
    };
    card(center - (pilot ? width * .5F : width + gap * .5F), "Health",
         p.critical ? 0.F : p.armor - p.shields.charge,
         p.lastStand ? float(p.maxHull()) : total - capacity, healthInk);
    if (p.lastStand) {
        float x0 = center - width - gap * .5F + 9.F;
        d.rect(x0, top + 36, width - 18.F, 6, {.04F, .035F, .02F, 1});
        for (float dx = 0; dx < width - 30; dx += 14.F)
            for (int j = 0; j < 6; ++j)
                d.rect(x0 + dx + j, top + 36 + j, 7, 1, {.98F, .72F, .06F, 1});
    }
    if (pilot)
        return;
    const auto x = center + gap * .5F;
    const auto label = p.shields.delay && p.shields.charge < capacity
                           ? "Shield  " + decimal_tenth(p.shields.delay)
                           : "Shield";
    if (p.breakFlash && !p.shields.charge) {
        const float fade = float(p.breakFlash) / Burst::breakTicks;
        const float t = 1.F - fade;
        // The empty meter splinters upwards, even in first person or an orbit sight.
        for (int i = 0; i < 15; ++i) {
            const float speed = 64.F + float((i * 29) % 61);
            const auto origin = Vec3{x + 9 + 14.F * i + (i - 7) * 6.F * t,
                                     top + 28.F - speed * t + 39.F * t * t, 0};
            const auto edge = Vec3{13.F, (i % 2 ? -21.F : 18.F) * t, 0} * fade;
            tri(d, origin, origin + edge, origin + Vec3{4.F, -9.F, 0} * fade,
                {.53F, .94F, 1.F, fade});
        }
    }
    card(x, label, p.shields.charge + p.ares.overshield,
         capacity + (p.ares.overshield > 0 ? AresKit::capacity : 0.F), shieldInk);
}

void shield_flash(DrawList &d, float w, float h, const Player &p) {
    const float fade = float(p.breakFlash) / Burst::breakTicks, t = 1.F - fade;
    // Leave the reticle clear. Two fans of glass separate at the screen edges.
    for (int side : {-1, 1})
        for (int i = 0; i < 12; ++i) {
            const float y = h * (i + .5F) / 12.F;
            const float depth = (25.F + float((i * 31) % 62)) * fade;
            const auto root = Vec3{side < 0 ? 0.F : w, y + 52.F * t * t, 0};
            const auto tip = root + Vec3{-side * depth, (i % 2 ? 22.F : -22.F) * fade, 0};
            const auto edge = Vec3{0, h * fade / 24.F, 0};
            tri(d, root - edge, root + edge, tip, {.10F, .69F, 1.F, .22F * fade});
            tri(d, root - edge, root - edge + Vec3{0, 3.F, 0}, tip, {.60F, .95F, 1.F, .9F * fade});
        }
}

// A hit remembers a world direction, never a live target. Reproject against
// the rendered sight so free look, a rotating turret and the side gun all agree.
void damage_arcs(DrawList &d, float w, float h, const Player &p, int tick,
                 const birch::CameraView &view) {
    if (!p.incoming.front().visible(tick))
        return;
    auto forward = view.target - view.eye;
    forward.y = 0.F;
    forward = normalized(forward);
    const Vec3 right{forward.z, 0, -forward.x};
    const Vec3 center{w * .5F, h * .5F, 0};
    const bool pilot = p.chassis == Chassis::pilot;
    const float halfSpan = pilot ? .56F : .46F;
    const float thickness = pilot ? 19.F : 14.F;
    for (const auto &hit : p.incoming) {
        if (!hit.visible(tick))
            continue;
        const auto dir = hit.direction;
        const float bearing = std::abs(dir.y) > .98F
                                  ? (dir.y > 0 ? 0.F : 2 * flight::halfPi)
                                  : std::atan2(dot(dir, right), dot(dir, forward));
        const float age = float(tick - hit.tick) / DamageBearing::lifetime;
        const float flash = std::max(0.F, 1.F - age * 6.F);
        const float alpha = std::min(1.F, (1.F - age) * 1.6F);
        const float radius = h * .17F + 6.F * flash;
        const auto point = [&](float t, float depth) {
            const float angle = bearing - view.roll + t * halfSpan;
            const float taper = 1.F - t * t;
            return center + Vec3{std::sin(angle), -std::cos(angle), 0} * (radius - depth * taper);
        };
        const auto band = [&](float outer, float inner, Color ink) {
            for (int i = -12; i < 12; ++i) {
                const float a = i / 12.F, b = (i + 1) / 12.F;
                const auto v0 = point(a, outer), v1 = point(b, outer);
                const auto v2 = point(b, inner), v3 = point(a, inner);
                tri(d, v0, v1, v2, ink);
                tri(d, v2, v3, v0, ink);
            }
        };
        band(-3, thickness + 3, {.19F, .008F, .01F, .88F * alpha});
        band(0, thickness, {.99F, .055F, .03F, .97F * alpha});
        band(0, 2, {1.F, .48F + .44F * flash, .32F + .51F * flash, alpha});
        tri(d, point(-.14F, 0), point(0, -9), point(.14F, 0), {1, .12F, .06F, alpha});
    }
}

// Project the outside of the pellet cone with the current camera, including sprint FOV.
float shotgun_reticle(DrawList &d, Vec3 center, float fov, float hudScale) {
    const float halfView = std::tan(fov * std::numbers::pi_v<float> / 360.F);
    const float radius = center.y * pilot_gun(model2097Slot).shot.radius / halfView;
    const float stroke = std::max(.85F, .75F / hudScale);
    constexpr float step = 2.F * std::numbers::pi_v<float> / scatterPellets;
    for (bool outline : {true, false}) {
        const float width = outline ? 2.F * stroke : stroke;
        const float span = step * (outline ? .38F : .29F);
        const Color ink = outline ? Color{.045F, .06F, .06F, .88F} : paper;
        for (int i = 0; i < scatterPellets; ++i) {
            const auto direction = [&](float t) {
                const float angle = i * step + t * span;
                return Vec3{std::cos(angle), std::sin(angle), 0};
            };
            auto a = direction(-1.F);
            for (int j = 1; j <= 4; ++j) {
                const auto b = direction(j * .5F - 1.F);
                const auto outerA = center + a * (radius + width);
                const auto outerB = center + b * (radius + width);
                const auto innerA = center + a * (radius - width);
                const auto innerB = center + b * (radius - width);
                tri(d, outerA, outerB, innerB, ink);
                tri(d, innerB, innerA, outerA, ink);
                a = b;
            }
        }
    }
    return radius;
}

#include "award_hud.inc"
#include "domination_hud.inc"
#include "strike_view.inc"
#include "titan_effects.inc"
void demolition_hud(DrawList &d, float w, float h, const Game &g, const Prompts &keys,
                    const birch::CameraView &view) {
    const auto &b = g.bomb_drill();
    const auto &p = g.player();
    const bool pilot = p.chassis == Chassis::pilot;
    const bool close = pilot && b.near_site(p.feet);
    const float distance = length(p.feet - b.site);
    constexpr Color mint{.24F, 1.F, .83F}, amber{1.F, .72F, .19F}, danger{1.F, .31F, .15F};
    constexpr Color backing{.025F, .055F, .073F, .92F};
    const auto ink = b.cooldown ? (b.defused ? mint : amber) : b.fuse ? danger : mint;
    if (!close && !b.cooldown && ((pilot && distance < 38) || b.fuse)) {
        const auto at = birch::ui::project_world_anchor(view, {w, h}, b.site + Vec3{0, 1.7F, 0});
        if (at && at->x > 55 && at->x < w - 55 && at->y > 68 && at->y < h - 24) {
            const auto label = "BOMB  " + std::to_string(int(std::ceil(distance))) + " m";
            const float width = d.text_width(label, 1.35F) + 18.F;
            birch::ui::hud_rounded_fill(d, at->x - width / 2, at->y - 34, width, 20, 3, backing);
            centered(d, at->x, at->y - 31, label, 1.35F, ink);
            d.rect(at->x - 1, at->y - 14, 2, 10, ink);
        }
    }
    if (!close && !b.fuse && !b.cooldown)
        return;
    const std::string key = keys.pad ? "RS" : keys.track;
    const std::string action = b.cooldown ? (b.defused ? "BOMB DEFUSED" : "BOMB DETONATED")
        : b.hold ? (b.fuse ? "DEFUSING" : "PLANTING")
        : !b.fuse ? "HOLD " + key + " TO PLANT"
        : close && !b.releaseRequired ? "HOLD " + key + " TO DEFUSE"
        : distance < b.radius ? "CLEAR THE BLAST" : "BOMB ARMED";
    const auto ticks = b.cooldown ? b.cooldown : b.fuse ? b.fuse : b.plantTicks - b.hold;
    const auto time = decimal_tenth(ticks);
    const float width = std::max(236.F, d.text_width(action, 1.6F) + 90.F);
    const float x = (w - width) / 2, y = h * (b.lift ? .17F : .67F);
    birch::ui::hud_rounded_fill(d, x, y, width, 42, 5, backing);
    caption(d, x + 12, y + 7, action, 1.6F, paper);
    caption(d, x + width - 12 - d.text_width(time, 1.6F), y + 7, time, 1.6F, ink);
    const float progress = b.cooldown ? 1.F - float(b.cooldown) / b.resetTicks
                            : b.fuse ? float(b.fuse) / b.fuseTicks : float(b.hold) / b.plantTicks;
    d.rect(x + 12, y + 29, width - 24, 4, iron);
    if (progress > 0)
        d.rect(x + 12, y + 29, (width - 24) * progress, 4, ink);
    if (b.fuse && b.hold)
        d.rect(x + 12, y + 36, (width - 24) * b.hold / b.defuseTicks, 3, mint);
}

void hud(DrawList &d, float w, float h, float hudScale, const Game &g, const Prompts &keys,
         const birch::CameraView &view) {
    const auto &p = g.player();
    const auto &spec = frame(p.chassis);
    const auto accent = signal[index(p.chassis)];
    constexpr float margin = 14.F;
    const bool pilot = p.chassis == Chassis::pilot;
    const bool paired = pilot && g.team_match();
    constexpr float radarWidth = 154.F;
    const float radarTop = paired ? margin : 100.F;
    if (is_aircraft(p.chassis))
        flight_damage_overlay(d, w, h, p, g.tick());
    // Limit combat bars to the sight and nearby wounded Titans. Project their
    // body separately so a high camera cannot stack the bars on the crosshair.
    std::array<Vec3, 5> labels{};
    size_t used = 0;
    const auto combat_bars = [&](Vec3 feet, float height, float total, float maximum, float charge,
                                 float capacity, std::string_view name) {
        const auto body = feet + Vec3{0, height * .53F, 0};
        const auto range = lengthSquared(body - view.eye);
        if (total <= 0.F || range > view.far_distance * view.far_distance)
            return false;
        const auto at = birch::ui::project_world_anchor(view, {w, h}, body);
        const float aimRadius = range > 110.F * 110.F ? .073F : .14F;
        if (!at || (std::hypot(at->x - w * .5F, at->y - h * .5F) > h * aimRadius &&
                    (total >= maximum || range > 70.F * 70.F)))
            return false;
        if (g.mission().physics().raycast(view.eye, body - view.eye))
            return false;
        auto anchor = *at;
        const float scale = std::clamp(h / 800.F, .8F, 1.6F);
        anchor.y -= 34.F * scale;
        if (auto head =
                birch::ui::project_world_anchor(view, {w, h}, feet + Vec3{0, height + .5F, 0}))
            anchor.y = std::min(anchor.y, head->y);
        anchor.y = std::max(anchor.y, 40.F * scale);
        if (used == labels.size() || (p.breakFlash && std::abs(anchor.x - w * .5F) < 138.F &&
                                      std::abs(anchor.y - (h * .5F - 71.F)) < 37.F))
            return true;
        for (size_t i = 0; i < used; ++i)
            if (std::abs(labels[i].x - anchor.x) < 96.F * scale &&
                std::abs(labels[i].y - anchor.y) < 39.F * scale)
                return true;
        labels[used++] = anchor;
        birch::ui::EntityBar{healthInk}.draw(d, {w, h},
                                             {anchor, {}, total - charge, 0.F, maximum - capacity});
        anchor.y -= 9.F * scale;
        birch::ui::EntityBar{shieldInk}.draw(d, {w, h}, {anchor, name, charge, 0.F, capacity});
        return true;
    };
    if (!paired && (g.basin() || g.gauntlet()))
        birch::ui::glass_card(d, margin, 44.F, 207, 50);

    if (g.basin()) {
        if (g.team_match() && !paired) {
            const auto &seat = g.match().roster[g.match().local];
            const auto label =
                seat.owns()       ? (is_aircraft(p.chassis) ? "In flight" : "Hold F   Exit")
                : seat.can_call() ? "T   Titan ready  20/20"
                                  : "T   Titan   " + std::to_string(seat.meter) + " / 20";
            card_caption(d, margin + 12, 50, label, 1.85F, teamBlue);
            card_caption(d, margin + 12, 72, "L   Loadout", 1.43F, paper);
            const auto score = std::to_string(p.points) + " pts";
            card_caption(d, margin + 195 - d.text_width(score, 1.6F), 70, score, 1.6F, paper);
            d.rect(margin + 11, 87, 184 * seat.meter / 20.F, 5, teamBlue);
        } else if (!g.team_match()) {
            card_caption(d, margin + 13, 51,
                         g.mission().eden()   ? "New Eden"
                         : g.mission().roam() ? "Downtown"
                                              : Arena::district(p.feet),
                         1.9F);
            card_caption(d, margin + 13, 73,
                         std::to_string(std::ranges::count_if(g.allies(),
                                                              [](const auto &entry) {
                                                                  return !entry.second.parked;
                                                              }) +
                                        1) +
                             "/5   " + std::to_string(g.kills()) +
                             (g.kills() == 1 ? " squad kill" : " squad kills"),
                         1.65F, paper);
        }
        constexpr Color cyan{.21F, .98F, .88F, 1};
        const Vec3 right{-std::cos(p.yaw), 0, -std::sin(p.yaw)};
        const Vec3 forward{std::sin(p.yaw), 0, -std::cos(p.yaw)};
        const Vec3 radarCenter{margin + radarWidth * .5F, radarTop + radarWidth * .5F, 0};
        birch::ui::hud_card(d, margin, radarTop, radarWidth, radarWidth);
        const float mapScale = g.match().demolition() ? 1.2F : radarScale;
        if (!g.assault_state())
            city_radar(d, g.mission(), p.feet, right, forward, radarCenter, mapScale);
        const Color grid{.65F, .85F, .89F, .16F};
        for (float offset : {37.F, 77.F, 117.F}) {
            d.rect(margin + offset, radarTop + 5, 1, 144, grid);
            d.rect(margin + 5, radarTop + offset, 144, 1, grid);
        }
        for (const auto &field : g.effects()) {
            if (field.kind != FieldKind::fallout && field.kind != FieldKind::barrage)
                continue;
            const auto delta = field.point - p.feet;
            const auto x = dot(delta, right) * mapScale, y = -dot(delta, forward) * mapScale;
            const auto radius = (field.kind == FieldKind::fallout ? 50 : 30) * mapScale;
            if (std::max(std::abs(x), std::abs(y)) + radius < 68.F)
                strike_footprint(d, radarCenter + Vec3{x, y, 0}, mapScale, field.kind,
                                 g.tick() - field.start);
        }

        const auto on_map = [&](Vec3 pos, bool clamp) -> std::optional<Vec3> {
            auto delta = pos - p.feet;
            auto x = dot(delta, right) * mapScale, y = -dot(delta, forward) * mapScale;
            float limit = std::max(std::abs(x), std::abs(y)) / 68.F;
            if (limit > 1 && !clamp)
                return {};
            return radarCenter + Vec3{x, y, 0} / std::max(1.F, limit);
        };
        const auto dot_at = [&](Vec3 pos, Color c, float size, bool clamp) {
            if (auto at = on_map(pos, clamp))
                d.rect(at->x - size * .5F, at->y - size * .5F, size, size, c);
        };
        if (auto a = g.assault_state())
            for (int i = 0; i <= 6; ++i)
                if (a->active(i))
                    dot_at(a->goal(i), {1, .52F, .12F}, 9, true);
        for (const auto &u : g.defenders()) {
            if (p.chassis == Chassis::goliath && u.unit == Unit::rifleman)
                continue;
            dot_at(u.feet, u.unit == Unit::rifleman ? paper : Color{1, .52F, .12F, 1},
                   u.unit == Unit::rifleman ? 3.F : 6.F, false);
        }
        for (const auto &drone : g.drones()) {
            if (drone.health <= 0)
                continue;
            if (g.domination()) {
                if (auto at = on_map(drone.position, false))
                    radar_contact(d, *at, team_color(g.match(), drone.team), Chassis::aircraft,
                                  false, 0);
            } else
                dot_at(drone.position,
                       drone.team >= 0  ? team_color(g.match(), drone.team)
                       : drone.locust() ? signal[5]
                                        : signal[2],
                       drone.locust() ? 2.F : 5.F, false);
        }
        if (!g.team_match())
            dot_at(AirRelay::location, g.relay().active() ? signal[3] : signal[0], 6, false);
        if (p.chassis == Chassis::goliath) {
            const Vec3 center = p.orbit              ? p.orbitCenter
                                : g.mission().roam() ? Vec3{}
                                                     : flight::district(p.feet);
            dot_at(center, signal[5], 5, true);
            for (int i = 0; i < 48; ++i) {
                float a = i * std::numbers::pi_v<float> / 24.F;
                dot_at(center + Vec3{std::cos(a), 0, std::sin(a)} * flight::orbitRadius, signal[5],
                       2, false);
            }
        }
        for (const auto &[id, copy] : g.doubles()) {
            const auto &other = copy.body;
            if (!p.friendly(other) &&
                (p.chassis == Chassis::goliath ||
                 g.mission().physics().raycast(view.eye, other.feet + Vec3{0, .9F, 0} - view.eye)))
                continue;
            if (auto at = on_map(other.feet, true))
                radar_contact(d, *at, team_color(g.match(), DominationMatch::team(id)),
                              Chassis::pilot, false, 0);
        }
        for (const auto &[id, other] : g.allies()) {
            if (other.armor <= 0)
                continue;
            const bool ally = g.team_match() && p.friendly(other);
            const auto marker = g.team_match()
                                    ? team_color(g.match(), DominationMatch::team(other.actor))
                                : other.markedTicks ? signal[5]
                                                    : cyan;
            const bool grunt = DominationMatch::grunt(other.actor);
            const bool friendlySquare = ally && p.chassis == Chassis::goliath;
            const bool hiddenInfantry = !friendlySquare && p.chassis == Chassis::goliath &&
                                        other.chassis == Chassis::pilot && !other.markedTicks;
            const auto body = other.feet + Vec3{0, frame(other.chassis).height * .5F, 0};
            const bool checkCover = g.team_match() || other.chassis != Chassis::pilot ||
                                    is_aircraft(p.chassis) || other.markedTicks;
            const bool visible =
                !other.cloakTicks && !hiddenInfantry &&
                (!checkCover || !g.mission().physics().raycast(view.eye, body - view.eye));
            // Radio contacts never confer line of sight for the world-space overlays.
            if (g.team_match() && (ally || visible || (other.radarTicks && !other.cloakTicks))) {
                const auto pos = ally || visible ? other.feet : other.radarOrigin;
                if (auto at = on_map(pos, !grunt))
                    radar_contact(d, *at, marker, other.chassis, grunt, other.radarTicks);
            }
            if (!visible)
                continue;
            if (!g.team_match())
                dot_at(other.feet, marker, grunt ? 3.F : 6.F, true);
            if (friendlySquare) {
                if (const auto at = birch::ui::project_world_anchor(view, {w, h}, body)) {
                    const float size = other.chassis == Chassis::pilot ? 7.F : 10.F;
                    d.rect(at->x - size / 2 - 1, at->y - size / 2 - 1, size + 2, size + 2,
                           {.01F, .05F, .16F, .9F});
                    d.rect(at->x - size / 2, at->y - size / 2, size, size, {.10F, .61F, 1.F, 1.F});
                }
            }
            if (g.team_match() && (DominationMatch::grunt(other.actor) ||
                                   lengthSquared(other.feet - p.feet) > 160 * 160))
                continue;
            const auto &target = frame(other.chassis);
            // Keep Domination names on the scoreboard and in the kill feed.
            std::string tag;
            if (!g.team_match() && !other.parked && other.callsign != "Practice")
                tag = other.callsign.empty() ? "Pilot " + std::to_string(id) : other.callsign;
            if (other.chassis != Chassis::pilot &&
                combat_bars(other.feet, target.height, other.armor + other.ares.overshield,
                            target.armor + (other.ares.overshield > 0 ? AresKit::capacity : 0.F),
                            other.shields.charge + other.ares.overshield,
                            target.shield + (other.ares.overshield > 0 ? AresKit::capacity : 0.F), tag))
                continue;
            if (tag.empty())
                continue;
            auto at = other.feet + Vec3{0, target.height + 1.F, 0};
            if (auto xy = birch::ui::project_world_anchor(view, {w, h}, at)) {
                const auto width = d.text_width(tag, 1.5F) + 12;
                birch::ui::hud_card(d, xy->x - width * .5F, xy->y - 4, width, 21);
                centered(d, xy->x, xy->y, tag, 1.5F, marker);
            }
        }
        if (g.match().demolition())
            breakers_radar(d, g.match(), p.feet, right, forward, radarCenter, mapScale);
        else if (g.domination())
            radar_flags(d, g.match(), p.feet, right, forward, radarCenter);
        const auto self = g.team_match() ? teamBlue : cyan;
        dot_at(p.feet, self, 8, true);
        d.rect(radarCenter.x - 1, radarCenter.y - 10, 2, 7, self);
        if (p.jamUntil > g.tick()) {
            d.rect(margin, radarTop, radarWidth, radarWidth, {.06F,.10F,.14F,1});
            for (int i = 0; i < 48; ++i)
                d.rect(margin + (i * 37 + g.tick() % 113) % 94, radarTop + i * 3 + 3,
                       12.F + float((i * 29) % 44), 1, {.47F,.87F,1.F,.41F});
        }
    } else if (g.gauntlet()) {
        const auto &s = g.score();
        card_caption(d, margin + 13, 51.F,
                     s.started < 0 ? "Kilnworks / staging"
                                   : clock_time(s.raw) + " s     " + std::to_string(s.hits) + "/15",
                     2.1F);
        card_caption(d, margin + 13, 73.F, s.best ? "Best " + clock_time(s.best) : "Pilot's Gauntlet",
                1.6F, paper);
    }
    for (const auto &u : g.defenders())
        if (u.unit != Unit::rifleman)
            combat_bars(u.feet, u.height, u.health, u.maxHealth, u.shields.charge,
                        TitanShield::capacity(u.maxHealth),
                        g.in_first_light() ? frame(unit_chassis(u.unit)).name
                                           : (u.unit == Unit::lancer ? "Lancer" : "Bulwark"));
    const bool gunshipView = p.chassis == Chassis::goliath;
    const std::string status =
        g.gauntlet() ? keys.retry + "   Retry     Esc   Menu"
        : p.chassis == Chassis::lynx
            ? keys.optic + (p.selected ? "  12x" : "  3x") + "    " + keys.aim + "  Focus"
        : gunshipView
            ? keys.gunCycle + "  Gun    " + keys.night + "  Night    " + keys.aim + "  Zoom"
        : p.chassis == Chassis::aircraft && g.basin()
            ? keys.camera + "  Camera    " + keys.freeLook + "  Look    " + keys.aim + "  Track"
        : p.chassis == Chassis::aircraft ? keys.left + "/" + keys.right + "   Bank    " +
                                               keys.rise + "/" + keys.dive + "   Altitude"
        : p.chassis == Chassis::pilot ? keys.aim + "   Aim"
                                      : keys.run + "   Run    " + keys.aim + "   Zoom";
    if (!paired && !g.in_first_light()) {
        const float sw = d.text_width(status, 1.52F) + 20.F;
        birch::ui::glass_card(d, w - margin - sw, 44, sw, 25);
        card_caption(d, w - margin - sw + 10, 50, status, 1.52F);
    }
    const auto &kit = g.match().roster[g.match().local].current;
    const size_t count = paired ? 3 : pilot ? pilotSlots : 5;
    birch::ui::ActionBar bar(count);
    constexpr float cardScale = 1.1F;
    const float gearTop = bar.top({w, h}, margin).value_or(h - margin);
    // Lay out the Pilot row before scaling so its final span is 80% at any aspect ratio.
    constexpr float rowScale = .9F;
    const float rowWidth = w * .8F / rowScale;
    const float rowLeft = (w - rowWidth) * .5F, rowTop = h - margin - pilotCardHeight;
    const float sideWidth = (rowWidth - 2 * margin) / 3;
    const float meterTop = rowTop + (pilotCardHeight - 30.F) * .5F;
    const float ammoWidth = paired ? sideWidth : 214.F;
    const CardGroup leftCards{d};
    const bool aboveBar =
        !paired && !(g.in_first_light() && pilot) &&
        bar.side_clearance({w, h}) < margin + ammoWidth * cardScale + 10.F;
    const float sideInset = aboveBar ? h - margin - gearTop + 10.F : 0.F;
    const float foot = h - margin - 30 - sideInset;
    if (!paired) {
        birch::ui::glass_card(d, margin, foot, 197, 30);
        birch::ui::draw_icon(d, birch::ui::UiIcon::shield, margin + 9, foot + 6, 16);
        card_caption(d, margin + 31, foot + 7, spec.name, 1.85F);
    }
    if (!paired && (pilot || is_aircraft(p.chassis))) {
        const auto speed = std::lround(std::hypot(p.velocity.x, p.velocity.z));
        if (!pilot || speed > 0)
            card_caption(d, margin + 114, foot + 8, std::to_string(speed) + " m/s", 1.53F, muted);
    }
    if (!paired && !is_aircraft(p.chassis) && !g.gauntlet()) {
        birch::ui::glass_card(d, margin, foot - 38, 197, 35);
        card_meter(d, margin + 11, foot - 35, 175, pilot ? "Jump kit" : "Jets",
                   pilot && !g.team_match()
                       ? (p.jetFuel ? "Ready" : "Spent")
                       : std::to_string(100 * p.jetFuel / Player::jetCapacity) + "%",
                   float(p.jetFuel), float(Player::jetCapacity), p.jetTicks ? signal[3] : accent);
    }
    if (pilot) {
        const auto &hook = p.hook;
        const float top = paired ? radarTop + radarWidth + 6.F
                                 : foot - (g.gauntlet() ? 38.F : g.firing_range() ? 110.F : 76.F);
        const float width = paired ? radarWidth : 197.F;
        birch::ui::glass_card(d, margin, top, width, 35);
        const auto charges = std::to_string(hook.charges()) + "/2";
        const auto label = hook.active      ? "Release " + charges
                           : hook.charges() ? charges
                                            : decimal_tenth(hook.cooldown - Hook::recharge);
        pilot_icon(d, margin + 9, top + 8, grappleIcon, {1.F, .76F, .13F, 1});
        if (g.hero_mode())
            hero_meter(d, g, margin, top + 38, width);
        card_meter(d, margin + 35, top + 3, width - 45, keys.grapple + "   Grapple", label,
                   float(Hook::capacity - hook.cooldown), float(Hook::capacity),
                   {1.F, .73F, .05F, 1});
    }
    if (spec.lurchCharges) {
        const bool jet = p.chassis == Chassis::aircraft;
        const float top = foot - (jet ? 38.F : 76.F);
        birch::ui::glass_card(d, margin, top, 197, 35);
        const int ready = p.lurch.stamina / Lurch::charge;
        const auto value = std::to_string(ready) + "/" + std::to_string(spec.lurchCharges);
        card_meter(d, margin + 11, top + 3, 175,
                   jet ? keys.boom + "   Sonic boom" : keys.boost + "   Lurch", value,
                   float(p.lurch.stamina), float(spec.lurchCharges * Lurch::charge),
                   p.lurch.active ? paper : signal[3]);
        for (int i = 1; i < spec.lurchCharges; ++i)
            d.rect(margin + 10 + 175.F * i / spec.lurchCharges, top + 24, 3, 5, rubber);
    }
    if (p.chassis == Chassis::ion) {
        const float top = foot - 114.F;
        birch::ui::glass_card(d, margin, top, 197, 35);
        const int pct = 100 * p.ion.energy / IonKit::maxEnergy;
        const std::string value =
            p.ion.vortex && p.ion.vortexCount > 0
                ? std::to_string(pct) + "%  +" + std::to_string(p.ion.vortexCount)
                : std::to_string(pct) + "%";
        const Color barTint = p.ion.vortex                          ? Color{.24F, .86F, 1.F, 1}
                              : p.ion.energy < IonKit::tripwireCost ? Color{1.F, .45F, .16F, 1}
                                                                    : signal[index(Chassis::ion)];
        card_meter(d, margin + 11, top + 3, 175, "Energy", value, float(p.ion.energy),
                   float(IonKit::maxEnergy), barTint);
        d.rect(margin + 10 + 175.F * (float(IonKit::tripwireCost) / IonKit::maxEnergy), top + 24, 2,
               5, rubber);
        d.rect(margin + 10 + 175.F * (float(IonKit::laserCost) / IonKit::maxEnergy), top + 24, 2, 5,
               rubber);
    }
    if (gunshipView)
        gunship_defenses(d, p, keys, foot);
    if (!paired)
        leftCards.scale_from(margin, foot + 30.F, cardScale);

    std::array<birch::ui::ActionSlotView, pilotSlots> slots{};
    const std::string launcher = keys.slots[5] + "  Rocket";
    const std::string charge = keys.slots[chargeRifleSlot] + "  Charge";
    for (size_t i = 0; i < count; ++i) {
        auto &slot = slots[i];
        slot.keyLabel = pilot ? keys.slots[i] : (i ? keys.slots[i - 1] : keys.fire);
        slot.name = pilot                     ? pilot_gun(static_cast<int>(i)).shot.name
                    : i < spec.weapons.size() ? spec.weapons[i].name
                                              : spec.coreName;
        // Use both stock text rows for the full secondary label at small resolutions.
        if (pilot && !paired && i == 5) {
            slot.keyLabel = launcher;
            slot.name = "Launcher";
        } else if (pilot && !paired && i == chargeRifleSlot) {
            slot.keyLabel = charge;
            slot.name = "Rifle";
        }
        if (paired)
            slot.name = pilot_gun(kit.weapons()[i]).shot.name;
        slot.action = birch::ui::ActionId{static_cast<unsigned>(i + 1)};
        if (pilot)
            continue;
        if (i == 4) {
            if (p.chassis == Chassis::aircraft) {
                slot.keyLabel = keys.flare;
                slot.name = "Flares";
                slot.active = p.flareTicks > 0;
                slot.cooldownRemaining = p.flareDebt / 600.F;
            } else {
                slot.active = p.core_ready() || p.escalated || p.coreTicks;
            }
            continue;
        }
        slot.active =
            (i == 1 && p.salvoTicks) ||
            (i == 2 && (p.dashBoostTicks || p.scanTicks || p.thermalTicks || p.ares.deployed)) ||
            (i == 3 && (p.conversionTicks || p.barrierTicks || p.cloakTicks || p.shieldTicks ||
                        p.ares.overshield > 0 || p.ion.vortex));
        if (p.chassis == Chassis::ion) {
            if (i == 1)
                slot.insufficientResource = p.ion.energy < IonKit::laserCost;
            else if (i == 2)
                slot.insufficientResource = p.ion.energy < IonKit::tripwireCost;
            else if (i == 3)
                slot.insufficientResource = !p.ion.vortex && p.ion.energy < IonKit::vortexMinEnergy;
        }
        if (i == 2 && p.ares.transition)
            slot.cooldownRemaining = float(p.ares.transition) / AresKit::transitionDuration;
        if (gunshipView && i == 0)
            slot.name = gunship_gun(p.selected).name;
        if (gunshipView && i == 2 && p.thermalCooldown)
            slot.cooldownRemaining = p.thermalCooldown / 1500.F;
        else if (i && p.cooldown[i] && spec.weapons[i].cooldownTicks > 0)
            slot.cooldownRemaining =
                static_cast<float>(p.cooldown[i]) / spec.weapons[i].cooldownTicks;
    }
    if (pilot)
        bar.move_selection(paired ? kit.slot_for(p.selected) : p.selected);
    const auto sight = p.pilot_ads() > seated
                           ? pilot_gun(p.equipTicks ? p.previousWeapon : p.selected).sight
                           : PilotSight::none;
    const CardGroup pilotRow{d};
    if (sight != PilotSight::scope) {
        if (paired)
            pilot_weapons(d, (w - sideWidth) * .5F, rowTop, sideWidth, {slots.data(), count},
                          bar.selected_slot());
        else if (!g.in_first_light() || !pilot)
            bar.draw(d, {w, h}, {slots.data(), count}, margin, true);
    }
    if (!pilot && p.chassis != Chassis::aircraft)
        core_meter(d, {w, h}, bar, p, g.tick());
    if (paired) {
        pilot_status(d, rowLeft, w - rowLeft, rowTop, g);
        birch::ui::glass_card(d, rowLeft, rowTop, sideWidth, pilotCardHeight);
        const auto hp =
            std::to_string(int(std::ceil(p.armor))) + "/" + std::to_string(int(spec.armor));
        card_meter(d, rowLeft + pilotPadding, meterTop, sideWidth - 2 * pilotPadding, "Health",
                   hp, p.armor, spec.armor, healthInk, 0, 9.F);
    } else {
        const auto bottom = sight == PilotSight::scope || (g.in_first_light() && pilot)
                                ? h - margin : gearTop;
        const CardGroup centerCards{d};
        vitals(d, p, w * .5F, bottom - 50.F);
        centerCards.scale_from(w * .5F, bottom - 6.F, cardScale);
    }
    const CardGroup rightCards{d};
    const float ammoX = w - (paired ? rowLeft : margin) - ammoWidth,
                ammoTop = paired ? rowTop : h - margin - 64 - sideInset;
    if (pilot && !g.gauntlet() && !DominationMatch::grunt(p.actor) && p.armor > 0) {
        const int equipped = paired ? kit.ordnance : keys.grenadeSlot;
        const auto &grenade = grenades.at(p.throwTicks ? p.throwSlot : equipped);
        const auto timer = p.fragFuse ? "Fuse " + decimal_tenth(p.fragFuse)
                           : p.cooldown[1] ? decimal_tenth(p.cooldown[1])
                           : p.throwTicks ? "Throwing"
                                          : "Ready";
        const auto ink = p.fragFuse ? pilotGrenade.color
                         : p.cooldown[1] ? paper
                                         : Color{.52F, 1.F, .78F, 1.F};
        // Leave room for the team loadout and Titan status strip.
        const float top = ammoTop - (paired ? 62.F : 36.F);
        const float scale = std::min(1.55F, (ammoWidth - 36.F) /
                                                (d.text_width(grenade.name, 1.F) +
                                                 d.text_width("Fuse 4.0s", 1.F)));
        birch::ui::glass_card(d, ammoX, top, ammoWidth, 30.F);
        const float y = top + 15.F - scale * 4.F;
        card_caption(d, ammoX + 11.F, y, grenade.name, scale);
        card_caption(d, ammoX + ammoWidth - 11.F - d.text_width(timer, scale), y, timer, scale, ink);
    }
    birch::ui::glass_card(d, ammoX, ammoTop, ammoWidth, paired ? pilotCardHeight : 64.F);
    if (gunshipView) {
        gunship_panel(d, p, keys, ammoTop, ammoX);
    } else if (paired) {
        const auto title = keys.details ? pilot_gun(p.selected).shot.name : "Ammunition";
        const auto amount = std::to_string(p.ammo) + "/" + std::to_string(g.magazine());
        card_meter(d, ammoX + pilotPadding, meterTop, ammoWidth - 2 * pilotPadding, title,
                   amount, float(p.ammo), float(g.magazine()), accent, g.magazine(), 9.F);
        if (p.selected == chargeRifleSlot && !p.reloadTicks && !p.equipTicks) {
            const auto state = p.cooldown[0]  ? "Cooling"
                               : p.beamCharge ? "Charging"
                                              : "Hold " + keys.fire;
            card_caption(d, ammoX + pilotPadding, meterTop - 16, state, 1.4F,
                         blend(pilot_gun(p.selected).shot.color, paper, .42F));
        }
    } else {
        if (pilot && p.selected == chargeRifleSlot && !p.reloadTicks && !p.equipTicks) {
            const auto label = p.cooldown[0]  ? "Cooling"
                               : p.beamCharge ? "Charging"
                                              : "Hold " + keys.fire;
            card_caption(d, ammoX + 11, ammoTop + 7, label, 1.85F,
                         blend(pilot_gun(p.selected).shot.color, paper, .42F));
        } else if (keys.details)
            card_caption(d, ammoX + 11, ammoTop + 7,
                         pilot ? pilot_gun(p.selected).shot.name : spec.weapons[0].name, 1.85F);
        else
            card_caption(d, ammoX + 11, ammoTop + 7, "Ammunition", 1.85F);
        if (p.infinite_belt() || p.ion_core_active()) {
            const float maxCore =
                float(p.chassis == Chassis::ion ? IonKit::coreTotal : AresKit::coreDuration);
            card_meter(d, ammoX + 11, ammoTop + 29, 192, spec.coreName, decimal_tenth(p.coreTicks),
                       float(p.coreTicks), maxCore, accent);
        } else if (p.reloadTicks) {
            const float duration = static_cast<float>(g.reload_duration());
            card_meter(d, ammoX + 11, ammoTop + 29, ammoWidth - 22, "Reload",
                       decimal_tenth(p.reloadTicks), duration - p.reloadTicks, duration, accent);
        } else {
            card_meter(d, ammoX + 11, ammoTop + 29, ammoWidth - 22, keys.reload + "   Reload",
                       std::to_string(p.ammo) + "/" + std::to_string(g.magazine()),
                       static_cast<float>(p.ammo), static_cast<float>(g.magazine()), accent,
                       g.magazine());
        }
    }
    if (paired)
        pilotRow.scale_from(w * .5F, h - margin, rowScale);
    else
        rightCards.scale_from(w - margin, ammoTop + 64.F, cardScale);
    air_cues(d, w, h, g, keys, view);
    const float cx = w * .5F, cy = h * .5F;
    const auto mark = [&](float x, float y, float width, float height) {
        d.rect(x - 1, y - 1, width + 2, height + 2, {.045F, .06F, .06F, .88F});
        d.rect(x, y, width, height, paper);
    };
    float reticleRadius = 0.F;
    if (pilot && g.match().demolition() && controller_pose(g).lift)
        return;
    if (pilot && g.firing_range() && g.bomb_drill().lift) {
        demolition_hud(d, w, h, g, keys, view);
        return;
    }
    if (pilot && p.selected == model2097Slot && sight == PilotSight::none) {
        reticleRadius = shotgun_reticle(d, {cx, cy, 0}, view.fov_deg, hudScale);
    } else if ((sight == PilotSight::none || sight == PilotSight::launcher) &&
               !(g.basin() && is_aircraft(p.chassis) && !p.orbit)) {
        mark(cx - 13, cy - .6F, 6, 1.2F);
        mark(cx + 7, cy - .6F, 6, 1.2F);
        mark(cx - .6F, cy + 7, 1.2F, 5);
        mark(cx - 1, cy - 1, 2, 2);
    }
    if (pilot && p.fragFuse) {
        const float y = cy + std::max(28.F, reticleRadius + 8.F);
        const auto tint = p.fragFuse <= 60 ? Color{1.F, .16F, .06F} : pilotGrenade.color;
        for (int i = 0; i < fragFuseTicks / 60; ++i) {
            const float left = cx - 35.F + i * 18.F;
            d.rect(left - 1, y - 1, 18, 6, rubber);
            const float remaining = std::clamp((p.fragFuse - i * 60) / 60.F, 0.F, 1.F);
            if (remaining > 0)
                d.rect(left, y, 16 * remaining, 4, tint);
        }
    }
    if (pilot && p.beamCharge > 0) {
        const float progress = float(p.beamCharge) / chargeTicks;
        for (float side : {-1.F, 1.F}) {
            const float left = cx + side * 24.F;
            d.rect(left - 19.F, cy + 29.F, 38.F, 6.F, rubber);
            const float fill = 34.F * progress;
            d.rect(side > 0 ? left - 17.F : left + 17.F - fill, cy + 30.F, fill, 4.F,
                   pilot_gun(chargeRifleSlot).shot.color);
        }
    }
    if (pilot && p.traversal.wallSide) {
        // A short turquoise bracket hugs the contact side of the sight.
        const float side = static_cast<float>(p.traversal.wallSide);
        const float x = cx + side * std::max(31.F, reticleRadius + 12.F);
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
    if (!g.gauntlet() && !g.in_first_light()) {
        if (!g.team_match()) {
            const auto score = "Score   " + std::to_string(p.points);
            const float scoreW = d.text_width(score, 1.75F) + 20;
            birch::ui::glass_card(d, w - margin - scoreW, 73, scoreW, 26);
            card_caption(d, w - margin - scoreW + 10, 78, score, 1.75F);
        }
        draw_awards(d, cx, cy, hudScale, g);
    }
    constexpr Color criticalInk{1.F, .48F, .06F, 1.F};
    for (size_t i = p.hits.ticks.size(); i-- > 0;) {
        const int age = g.tick() - p.hits.ticks[i];
        if (!p.hits.ticks[i] || age < 0 || age >= HitPulses::lifetime)
            continue;
        const auto start = d.vertices.size();
        birch::ui::HitMarker marker;
        if (p.hits.kinds[i] == HitKind::shield)
            marker.ink = shieldInk;
        else if (p.hits.kinds[i] == HitKind::titan)
            marker.ink = {1.F, .83F, .09F, 1.F};
        const bool finish = pilot && p.scored_hit(p.hits.ticks[i]);
        const bool head = p.hits.kinds[i] == HitKind::headshot;
        const bool critical = head || p.hits.kinds[i] == HitKind::titanCritical;
        marker.emphasizedInk = head ? Color{1.F, .86F, 0.F, 1.F}
                               : critical ? criticalInk : Color{1.F, .32F, .13F, 1.F};
        const int fadeAge = critical ? std::max(0, age - 2) : age;
        marker.draw(d, {w, h}, HitPulses::opacity(fadeAge), finish || critical);
        const Vec3 center{cx, cy, 0.F};
        // The brackets close sharply on contact, then fall away between rounds.
        const float expansion = head ? 1.32F + .26F * std::max(0, 3 - age)
                                      : critical ? 1.65F + .22F * std::max(0, 3 - age)
                                      : pilot ? 1.22F + .26F * std::max(0, 2 - age) + .09F * std::max(0, age - 2)
                                      : 1.F + .10F * age;
        for (auto n = start; n < d.vertices.size(); ++n)
            d.vertices[n].position = center + (d.vertices[n].position - center) * expansion;
    }
    if (g.firing_range())
        demolition_hud(d, w, h, g, keys, view);
    if (g.firing_range() && p.hits.ticks[0] > 0 && p.hits.damages[0] > 0.F) {
        const int age = g.tick() - p.hits.ticks[0];
        if (age >= 0 && age < HitPulses::damageLifetime) {
            const float dmg = p.hits.damages[0];
            char text[16]{};
            if (std::abs(dmg - std::round(dmg)) < .05F)
                std::snprintf(text, sizeof(text), "%.0f", static_cast<double>(dmg));
            else
                std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(dmg));
            const float t = static_cast<float>(age) / HitPulses::damageLifetime;
            const float alpha = 1.F - t * t;
            const bool critical = p.hits.kinds[0] == HitKind::titanCritical;
            Color ink = critical ? criticalInk
                        : p.hits.kinds[0] == HitKind::shield ? shieldInk
                        : p.hits.kinds[0] == HitKind::titan ? Color{1.F, .83F, .09F, 1.F}
                                                            : paper;
            ink.a = alpha;
            const Color shadow{.04F, .04F, .04F, alpha * .85F};
            const float damageX = cx + std::max(critical ? 38.F : 22.F, reticleRadius + 6.F);
            caption(d, damageX + 1.F, cy - 10.F, text, 1.55F, shadow);
            caption(d, damageX, cy - 11.F, text, 1.55F, ink);
        }
    }
    if (p.breakFlash)
        shield_flash(d, w, h, p);
    if (p.damageFlash > 0 && !is_aircraft(p.chassis)) {
        auto danger = p.shields.charge > 0.F ? shieldInk : Color{1.F, .30F, .20F, 1};
        danger.a = static_cast<float>(p.damageFlash) / 14.F;
        d.rect(0, 0, w, 4, danger);
        d.rect(0, h - 4, w, 4, danger);
        d.rect(0, 0, 4, h, danger);
        d.rect(w - 4, 0, 4, h, danger);
    }
    if (!g.team_match())
        damage_arcs(d, w, h, p, g.tick(), view);
}
} // namespace

void draw_loadout_item(DrawList &ui, const Game &game, std::optional<int> gun, float centerX,
                       float centerY, float width, float height, int ordnance) {
    // Project once per item. No simulated ammo, camera or selection is changed.
    struct Preview {
        DrawList mesh;
        Vec3 size;
    };
    static std::array<Preview, pilotSlots + Loadout::ordnanceSlots.size()> previews;
    auto &preview = previews.at(gun.value_or(pilotSlots + ordnance));
    if (preview.mesh.vertices.empty()) {
        DrawList model;
        if (gun) {
            pilot_item_model(model, game, *gun);
        } else {
            grenade_model(model, {}, ordnance);
        }
        const Vec3 eye = normalized(Vec3{-.95F, .28F, .34F});
        const auto right = normalized(cross({0, 1, 0}, eye)), up = cross(eye, right);
        Vec3 low{100, 100, 0}, high{-100, -100, 0};
        preview.mesh = flatten(
            model, [&](Vec3 p, Vec3 n) { return std::pair{dot(n, eye), -dot(p, eye)}; },
            [&](Vec3 p) {
                const float x = dot(p, right), y = -dot(p, up);
                const Vec3 v{x + .13F * y, y - .13F * x, 0};
                low.x = std::min(low.x, v.x);
                low.y = std::min(low.y, v.y);
                high.x = std::max(high.x, v.x);
                high.y = std::max(high.y, v.y);
                return v;
            });
        preview.size = high - low;
        for (auto &v : preview.mesh.vertices) {
            v.position = v.position - (low + high) * .5F;
            if (!gun && ordnance == Loadout::stickySlot)
                continue;
            const float l =
                std::min(1.F, .07F + v.color.r * .42F + v.color.g * .8F + v.color.b * .18F);
            v.color = v.color.r > .8F && v.color.b < .3F ? Color{.89F, .68F, .36F, 1}
                                                         : Color{l, l * .97F, l * .91F, 1};
        }
    }
    const float scale = std::min(width / preview.size.x, height / preview.size.y);
    for (auto v : preview.mesh.vertices) {
        v.position = v.position * scale + Vec3{centerX, centerY, 0};
        ui.vertices.push_back(v);
    }
}

// The same replicated match tick drives both the physical ride and the
// platform, doors and illuminated indicators seen from the street.
void draw_headquarters_lifts(birch::DrawList &scene, birch::DrawList &alpha, int elapsed) {
    namespace hq = city_layout::hq;
    constexpr Color ready{.24F, 1.F, .78F}, hold{1.F, .64F, .16F}, pearl{.86F, .9F, .92F};
    constexpr Color glassTint{.43F, .86F, 1.F, .085F};
    for (float side : {-1.F, 1.F}) {
        const hq::Car car(elapsed, side);
        const Vec3 at{side * hq::carX, car.height(), hq::z};
        const float open = car.door_fraction();
        const auto signalColor = side < 0 ? hold : ready;
        // Across the outer wall and both ends, the moving glass has a thin
        // tint behind the metal rails. The fixed glazing stops incoming fire.
        brick(scene, at + Vec3{0, -.12F, 0}, {5.38F, .32F, 5.38F}, iron);
        brick(scene, at + Vec3{0, 3.56F, 0}, {5.38F, .24F, 5.38F}, steel);
        brick(scene, at + Vec3{side * 2.59F, 1, 0}, {.1F, .085F, 5.15F}, steel);
        brick(alpha, at + Vec3{side * 2.62F, 1.72F, 0}, {.03F, 3.44F, 5.18F}, glassTint);
        for (float t : {-1.F, 1.F}) {
            for (float u : {-1.F, 1.F})
                brick(scene, at + Vec3{u * 2.58F, 1.72F, t * 2.58F}, {.13F, 3.44F, .13F}, pearl);
            brick(alpha, at + Vec3{0, 1.72F, t * 2.61F}, {5.18F, 3.44F, .03F}, glassTint);
            brick(scene, at + Vec3{0, 1, t * 2.54F}, {5.18F, .085F, .1F}, steel);
            for (float y : {.065F, 3.34F})
                brick(scene, at + Vec3{0, y, t * 2.59F}, {5.3F, .11F, .14F}, signalColor, true);
            brick(scene, at + Vec3{-side * 2.6F, 1.72F, t * 2.18F}, {.11F, 3.44F, .86F}, iron);
        }
        const auto doors = [&](float x, float y, float gap) {
            // Retract into the jamb, without drawing through the glass corners.
            const float span = hq::opening * (1 - gap);
            if (span < .01F)
                return;
            for (float t : {-1.F, 1.F}) {
                const float dz = t * (hq::opening - span * .5F);
                brick(scene, {x, y + 1.74F, hq::z + dz}, {.09F, 3.48F, span}, steel);
                brick(scene, {x, y + 1.74F, hq::z + t * (hq::opening - span + .035F)},
                      {.13F, 3.46F, .067F}, rubber);
            }
        };
        doors(side * (hq::door + .21F), at.y, open);
        const int floor = 1 + int(std::round((at.y - hq::ground) / 4.F));
        const auto indicator = [&](float x, float y, float facing, Color color) {
            brick(scene, {x, y, hq::z}, {.08F, .53F, .94F}, rubber);
            constexpr int digits[] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
            for (int i = 0; i < 2; ++i) {
                const int mask = digits[i ? floor % 10 : floor / 10];
                for (int j = 0; j < 7; ++j) {
                    if (!(mask & (1 << j)))
                        continue;
                    const bool flat = j == 0 || j == 3 || j == 6;
                    const float r = flat ? 0 : (j == 1 || j == 2) ? .096F : -.096F;
                    const float h = j == 0               ? .18F
                                    : j == 3             ? -.18F
                                    : j == 6             ? 0
                                    : (j == 1 || j == 5) ? .09F
                                                         : -.09F;
                    brick(scene,
                          {x + facing * .05F, y + h, hq::z + facing * ((i - .5F) * .32F + r)},
                          {.025F, flat ? .035F : .15F, flat ? .19F : .035F}, color, true);
                }
            }
        };
        brick(scene, {side * (hq::door + .29F), at.y + 3.16F, hq::z}, {.06F, .56F, 3.5F}, iron);
        indicator(side * (hq::door + .36F), at.y + 3.13F, side, signalColor);
        for (bool top : {false, true}) {
            const float y = top ? hq::executive : hq::ground;
            const float gap = top != car.up ? open : 0.F;
            const auto color = gap > .95F && car.time <= hq::Car::board ? ready : hold;
            doors(side * (hq::door - .08F), y, gap);
            indicator(side * (hq::door - .36F), y + 3.78F, -side, color);
            brick(scene, {side * (hq::door - .34F), y + 3.48F, hq::z}, {.11F, .08F, 3.5F}, color,
                  true);
        }
    }
}

#include "heavenfall_view.inc"
#include "fissure_view.inc"
#include "olympus_view.inc"
#include "assault_view.inc"
#include "uplink_view.inc"

namespace {
thread_local std::vector<DrawVertex> gUplinkCloudVertices;
} // namespace

void basin_sky(birch::CameraView &camera, float haze, int tick, HarborTime mode) {
    const auto hour = harbor_hour(mode, tick);
    auto &sky = camera.atmosphere;
    sky = birch::sample_atmosphere(hour, 1.F, {1.02F, 1.12F, 1.F});
    const float day = sky.ambient[3];
    for (int i = 0; i < 3; ++i) {
        constexpr std::array coast{.78F, .855F, .89F}, blue{.20F, .45F, .69F};
        sky.horizon[i] = std::lerp(sky.horizon[i], coast[i], .58F * day);
        sky.zenith[i] = std::lerp(sky.zenith[i], blue[i], .61F * day);
    }
    camera.waterMotion = true;
    camera.surfaceSeconds = tick / 60.F;
    camera.haze_scale = haze * (.23F + .035F * Arena::wetness(camera.eye.x, camera.eye.z));
    if (camera.graphics == birch::GraphicsProfile{})
        camera.graphics = {.saturation = 1.17F,
                           .darkWarmth = -.05F,
                           .lightWarmth = .12F,
                           .shadows = .85F,
                           .bloom = std::lerp(.52F, .10F, day)};
}

void harbor_lights(birch::CameraView &camera, const Arena &arena, DrawList &alpha, float storm) {
    const float dusk = arena.uplink()       ? storm
                       : (arena.heavenfall() || arena.first_light()) ? .79F
                       : (arena.olympus() || arena.assault() || arena.breakers()) ? .86F
                       : arena.fissure()
                           ? std::lerp(.62F, .98F, storm)
                           : std::clamp((.86F - camera.atmosphere.ambient[3]) * 1.45F, 0.F, 1.F);
    if (dusk == 0)
        return;
    const auto [facing, right, vertical] = camera.axes();
    birch::LightingVolume lights{};
    std::array<float, lights.lights.size()> ranks{};
    float cutoffRank = 0.F;
    // Large districts have thousands of lit windows, but only nearby
    // fixtures use an irradiance slot. Emissive glass is a single batch.
    using Kind = Arena::Lamp::Kind;
    const float range = std::min(camera.far_distance, 920.F);
    const float halfView = std::tan(camera.fov_deg * std::numbers::pi_v<float> / 360.F);
    for (const auto &lamp : arena.lamps()) {
        const auto delta = lamp.center - camera.eye;
        const float d2 = lengthSquared(delta);
        if (d2 > range * range)
            continue;
        const bool beacon = lamp.kind == Kind::beacon;
        const float pulse =
            beacon ? .68F + .32F * std::cos(camera.surfaceSeconds * 3.F + lamp.center.z) : 1.F;
        if (lamp.radius > 0 && d2 < 6.25F * lamp.radius * lamp.radius) {
            const float rank = lamp.radius * lamp.radius / (d2 + 3);
            auto weakest = std::min_element(ranks.begin(), ranks.end());
            if (rank > *weakest) {
                cutoffRank = std::max(cutoffRank, *weakest);
                const auto c = lamp.color;
                const float fade =
                    std::clamp(1.25F - d2 / (5.F * lamp.radius * lamp.radius), 0.F, 1.F);
                lights.lights[weakest - ranks.begin()] = {
                    lamp.center, lamp.radius,
                    Vec3{c.r * c.r, c.g * c.g, c.b * c.b} * (dusk * fade * pulse * 5.4F), true};
                *weakest = rank;
            } else {
                cutoffRank = std::max(cutoffRank, rank);
            }
        }
        const float depth = dot(delta, facing);
        const float margin = std::max({lamp.width, lamp.height, 12.F});
        if (lamp.width <= 0 || d2 < .001F || depth < -margin ||
            std::abs(dot(delta, vertical)) > std::max(0.F, depth) * halfView + margin ||
            dot(delta, lamp.normal) > 0)
            continue;
        const bool bulb = lamp.normal == Vec3{};
        const float distance = std::sqrt(d2);
        float opacity =
            dusk * pulse * std::clamp((range - distance) / (range * .18F), 0.F, 1.F);
        if (!bulb && std::max(lamp.width, lamp.height) < .55F) {
            if (distance > 240.F)
                continue;
            opacity *= std::clamp((240.F - distance) / 40.F, 0.F, 1.F);
        }
        // Keep the glow in front of its own fixture at long range, still
        // depth-tested against buildings and other solid cover.
        auto p = lamp.center - delta * (std::min(1.2F, .016F + .000002F * d2) / distance);
        const auto axis = bulb ? right : cross(Vec3{0, 1, 0}, lamp.normal);
        const float bulbSize = std::max(lamp.width, depth * halfView * .0075F);
        const auto x = axis * ((bulb ? bulbSize : lamp.width) * .5F);
        const auto y = (bulb ? vertical : Vec3{0, 1, 0}) * ((bulb ? bulbSize : lamp.height) * .5F);
        // Bright panes still fade into fog, but hold their colour across the bay.
        const bool window = lamp.kind == Kind::window;
        const float power =
            (window ? 1.16F : 1.48F) + .0000038F * d2 + (arena.downtown() ? .32F : 0.F);
        auto c = shade(lamp.color, power);
        c.a = opacity * (window ? .91F : 1.F);
        const auto sill = window ? shade(c, .69F) : c;
        const auto corner = [](Vec3 at, Color tint) {
            return DrawVertex{at, kEmissiveWorldNormal, tint};
        };
        const auto a = corner(p - x - y, sill), b = corner(p + x - y, sill);
        const auto e = corner(p + x + y, c), f = corner(p - x + y, c);
        alpha.vertices.insert(alpha.vertices.end(), {a, b, e, a, e, f});
        if (bulb) {
            const float spread =
                birch::glow_radius(camera, p, lamp.width * 3.0F, beacon ? .011F : .0065F, .045F);
            c.a = opacity * (beacon ? .72F : .46F);
            if (spread > 0.F)
                light_disc(alpha, p, right * spread, vertical * spread, c);
        }
        if (lamp.kind == Kind::street && distance > 25.F && lamp.center.y < 14.F) {
            // The nearest lamps already illuminate the pavement. At distance,
            // keep their pools on the road without allocating more light slots.
            c.a = opacity * .34F * std::clamp((distance - 25.F) / 32.F, 0.F, 1.F);
            light_disc(alpha, {lamp.center.x, .09F, lamp.center.z}, {7.F, 0, 0}, {0, 0, 11.F}, c);
        }
    }
    if (*std::max_element(ranks.begin(), ranks.end()) > 0) {
        // Smoothly fade fixtures near the 8-slot rank boundary so walking past
        // dense rows of lamps never hard-snaps lights on or off.
        if (cutoffRank > 0.F) {
            for (std::size_t i = 0; i < ranks.size(); ++i) {
                if (ranks[i] <= 0.F)
                    continue;
                const float t = std::clamp((ranks[i] / cutoffRank - 1.F) * 2.5F, 0.F, 1.F);
                lights.lights[i].color *= t * t * (3.F - 2.F * t);
            }
        }
        if (arena.uplink())
            uplink_fx::shade_hall(lights, camera);
        camera.lighting = lights;
    }
}

void charge_case(DrawList &scene, Vec3 base, Color light, int fuse, int hold, int fuseTicks,
                 int plantTicks);

void demolition_station(DrawList &scene, DrawList &glass, const Game &game) {
    const auto &b = game.bomb_drill();
    const auto base = b.site + Vec3{0, .92F, 0};
    constexpr Color yellow{1.F, .62F, .05F}, alert{1.F, .09F, .025F}, ready{.1F, .95F, .81F};
    const bool flash = b.fuse && b.fuse % b.interval() < b.interval() / 2;
    const auto light = b.fuse ? (flash ? alert : yellow) : ready;
    for (float side : {-1.F, 1.F}) {
        brick(scene, base + Vec3{side * .73F, .07F, 0}, {.13F, .14F, 1.08F}, rubber);
        brick(scene, base + Vec3{side * .73F, .15F, 0}, {.07F, .025F, .91F}, light, true);
        brick(scene, base + Vec3{0, -.28F, side * .512F}, {.92F, .045F, .031F}, light, true);
    }
    brick(scene, base, {1.25F, .04F, .83F}, rubber);
    if (b.cooldown && !b.defused) {
        smoke_column(glass, base, {1, 5, 0}, b.resetTicks - b.cooldown, 10, .85F,
                     {.16F, .15F, .14F, .6F * b.cooldown / b.resetTicks}, true);
        return;
    }
    charge_case(scene, base, light, b.fuse, b.hold, b.fuseTicks, b.plantTicks);
}

void charge_case(DrawList &scene, Vec3 base, Color light, int fuse, int hold, int fuseTicks,
                 int plantTicks) {
    constexpr Color yellow{1.F, .62F, .05F};
    if (!fuse && !hold) {
        for (int i = -2; i <= 2; ++i)
            brick(scene, base + Vec3{i * .2F, .023F, 0}, {.1F, .012F, .37F}, yellow);
        return;
    }
    // The pilot seats the cassette in the cradle as the plant completes.
    const auto p =
        base + Vec3{0, .19F + (fuse ? 0.F : .24F * (1.F - float(hold) / float(plantTicks))), 0};
    brick(scene, p, {1.12F, .32F, .66F}, iron);
    for (float s : {-1.F, 1.F}) {
        brick(scene, p + Vec3{s * .46F, 0, 0}, {.13F, .37F, .7F}, rubber);
        brick(scene, p + Vec3{s * .34F, 0, 0}, {.085F, .35F, .68F}, yellow);
        brick(scene, p + Vec3{0, 0, s * .34F}, {.56F, .25F, .03F}, rubber);
        for (float latch : {-1.F, 1.F}) {
            brick(scene, p + Vec3{latch * .46F, 0, s * .357F}, {.09F, .12F, .018F}, steel);
            brick(scene, p + Vec3{latch * .46F, .015F, s * .37F}, {.05F, .04F, .012F}, iron);
        }
        // Backlit seven-segment display on both sides of the planted case.
        const int seconds = std::min(99, (fuse + 59) / 60);
        for (int i = 0; i < 2; ++i) {
            const auto center = p + Vec3{s * (i ? -.077F : .077F), .004F, s * .36F};
            seven_segments(scene, center, fuse ? (i ? seconds % 10 : seconds / 10) : -1,
                           .043F, s, light, iron);
        }
        for (float side : {-1.F, 1.F})
            brick(scene, p + Vec3{side * .208F, 0, s * .36F}, {.023F, .157F, .01F}, light, true);
    }
    brick(scene, p + Vec3{0, .176F, 0}, {.56F, .05F, .49F}, rubber);
    for (int i = 0; i < 12; ++i) {
        const bool on = fuse ? i * fuseTicks < 12 * fuse : i * plantTicks < 12 * hold;
        brick(scene, p + Vec3{-.22F + .04F * i, .207F, 0}, {.026F, .017F, .25F},
              on ? light : iron, on);
    }
}

#include "breakers_view.inc"

void draw_campus(DrawList &scene, DrawList &glass, const Game &game) {
    draw_tanks(scene, glass, game);
    demolition_station(scene, glass, game);
    constexpr Color teal{.08F, .93F, .89F}, amber{1, .42F, .08F}, carriage{.17F, .24F, .28F};
    for (float side : {-1.F, 1.F}) {
        brick(glass, {side * 12.75F, 5.35F, 20}, {10.5F, 10.7F, .045F}, {.39F, .81F, .92F, .095F});
        brick(glass, {side * 7.5F, 11.1F, 34}, {15, .04F, 29}, {.42F, .78F, .88F, .08F});
    }
    brick(glass, {-35, 3.5F, 12}, {30, 7, .04F}, {.37F, .82F, .94F, .15F});
    // Water highlights move independently of the practice rail.
    for (int i = 0; i < 18; ++i) {
        const float t = float(game.tick() % 3600) / 60.F;
        const float fall = std::fmod(t * 17.F + i * 13.7F, 40.F);
        brick(glass, {-97.F + (i % 11) * .85F, 41.F - fall, -114.1F}, {.38F, 3.F, .08F},
              {.8F, .98F, 1.F, .63F});
        const float x = 6.4F + std::sin(t * 1.15F + i) * .42F;
        brick(glass, {x, .125F, 28.2F + i * .55F}, {.95F, .012F, .075F}, {.82F, 1.F, 1.F, .43F});
    }
    auto display = [&](Chassis type, Vec3 feet, float heading) {
        if (is_aircraft(type)) {
            birch::FlightState flight;
            flight.position = feet + Vec3{0, type == Chassis::goliath ? 4.F : 1.6F, 0};
            flight.heading = heading;
            if (type == Chassis::goliath)
                gunship(scene, flight, 0);
            else
                airframe(scene, flight);
        } else {
            WalkerPose pose{};
            pose.advance(feet, heading, frame(type).height, {}, type == Chassis::heavy);
            mech(scene, type, feet, heading, pose, 0);
        }
    };
    display(Chassis::heavy, campus::exhibit, -2.3F);
    for (auto bay : campus::bays) {
        display(bay.chassis, bay.stand(), bay.chassis == Chassis::light ? -2.7F : 0.F);
        brick(scene, bay.console() + Vec3{0, 1.27F, 0}, {.52F, .035F, .44F}, teal, true);
    }
    for (auto station : campus::stations) {
        brick(scene, station.button(false) + Vec3{0, 1.3F, 0}, {.42F, .08F, .42F},
              station.lane == game.active_lane() ? teal : amber, true);
        if (station.lane == campus::Lane::traverse)
            for (float dx : {-.12F, .12F})
                brick(scene, station.button(true) + Vec3{dx, 1.3F, 0}, {.12F, .08F, .44F},
                      game.rail_running() ? teal : amber, true);
    }
    for (const auto &target : game.targets()) {
        const auto it = game.allies().find(target.actor);
        const auto feet = it == game.allies().end() ? target.feet : it->second.feet;
        const float width = target.chassis == Chassis::pilot ? 1.35F : 4.F;
        if (!is_aircraft(target.chassis)) {
            brick(scene, feet - Vec3{0, .07F, 0}, {width, .12F, width}, carriage);
            if (target.respawn) {
                // Fold the carriage into its socket, then extend before the target comes back.
                float h = 1.5F * std::clamp((std::abs(target.respawn - 90) - 60) / 30.F, 0.F, 1.F);
                brick(scene, feet + Vec3{0, h * .5F, 0}, {.24F, h + .04F, .24F}, carriage);
                brick(scene, feet + Vec3{0, h, 0}, {width * .7F, .12F, .38F}, amber, true);
            }
        }
        brick(scene, feet + Vec3{0, .01F, width * .5F}, {width, .11F, .09F},
              target.flash ? amber : teal, true);
    }
}

// Fixtures are paired with the static overhead cranes. Use only the
// closest eight work lights for local spill, even across adjoining bays.
void works_lights(birch::CameraView &camera, DrawList &scene, DrawList &alpha, int tick) {
    birch::LightingVolume lights{};
    std::array<float, 8> distances{};
    distances.fill(45.F * 45.F);
    const auto lamp = [&](Vec3 p, Vec3 span, bool warm) {
        const float d = lengthSquared(camera.eye - p);
        if (d > 165.F * 165.F)
            return;
        const Color tint = warm ? Color{1, .49F, .13F} : Color{.57F, .85F, 1};
        brick(scene, p, span, tint, true);
        birch::draw_world_glow(scene, alpha, p, tint, camera.eye, {0, .72F, .85F});
        auto far = std::max_element(distances.begin(), distances.end());
        if (d < *far) {
            lights.lights[far - distances.begin()] = {
                p, 13.F, warm ? Vec3{4.F, 1.12F, .21F} : Vec3{.91F, 2.1F, 3.2F}, true};
            *far = d;
        }
    };
    for (auto h : course::halls)
        for (float z = h.nearZ - 4.F; z > h.farZ; z -= 10.F)
            for (float side : {-1.F, 1.F})
                lamp(course::point(h.x + side * 9, 6, z), {.32F, .16F, 2.2F}, h.x != 20);
    for (auto p : course::anchors)
        lamp(p + Vec3{0, -.96F, .41F}, {1.86F, .105F, .06F}, false);
    for (auto gate : {course::start, course::finish})
        for (float sign : {-1.F, 1.F})
            lamp(course::point(gate.x + sign * (gate.halfWidth + .5F), gate.y + 1.63F,
                               gate.z + .73F),
                 {.17F, 2.62F, .07F}, false);
    camera.lighting = lights;

    // Steam expands as it clears the valve and drifts across the alley.
    // Fixed-tick phase keeps it stationary when the run is paused.
    const auto [forward, right, up] = camera.axes();
    for (auto p : course::vents) {
        if (lengthSquared(p - camera.eye) > 135.F * 135.F || dot(forward, p - camera.eye) < -8)
            continue;
        for (int i = 0; i < 14; ++i) {
            const float u = std::fmod(tick * .004F + i / 14.F + std::abs(p.z) * .173F, 1.F);
            const float wave = p.z + i * 2.41F + u * 3;
            const auto center =
                p + Vec3{u * u * 3.8F + std::sin(wave) * u, .3F + u * 7.F, u * std::cos(wave)};
            const float size = .32F + 2.23F * u;
            soft_disc(alpha, center, right * size, up * size * 1.32F,
                      {.83F, .83F, .77F, .29F * (1 - u) * std::min(1.F, 12.F * u)});
        }
    }
}

birch::ShadowCasterRange draw_start_scene(const Game &game, birch::CameraView &camera,
                                          DrawList &scene, DrawList &alpha, int width, int height) {
    // Frame a display model on the title deck without changing the player's loadout or view.
    const auto feet = Arena::player_spawn();
    const float aspect = float(width) / std::max(1, height);
    const float offset = 2.17F * std::clamp(aspect, 1.25F, 2.35F);
    camera.eye = feet + Vec3{offset, 1.8F, 11.15F};
    camera.target = feet + Vec3{offset, 3.7F, 0};
    camera.fov_deg = 50.F;
    camera.atmosphere = birch::sample_atmosphere(7.35F, 1.F, {.93F, 1.7F, .95F});
    const auto first = scene.vertices.size();
    mech(scene, Chassis::ion, feet, 2.22F, {}, 0, -.14F);
    deck_contact(alpha, game.mission(), feet, frame(Chassis::ion).radius);
    return {first, scene.vertices.size() - first};
}

#include "second_shift_view.inc"
#include "first_light_life.inc"
#include "first_light_shell.inc"
#include "first_light_effects.inc"
#include "first_light_studio.inc"
#include "first_light_broadcast.inc"

static void withdrawal(const Game &game, DrawList &scene, DrawList &alpha) {
    const auto &m = game.first_light();
    if (m.sortie < 0) {
        mech(scene, Chassis::medium, FirstLight::hangar, -1.5707963F, m.parked, 0);
        deck_contact(alpha, game.mission(), FirstLight::hangar, 1.65F);
    }
    for (size_t i = 0; i < m.column.size(); ++i) {
        const auto &unit = m.column[i];
        if (unit.departed || m.hold <= int(i) * 119)
            continue;
        const auto chassis = FirstLight::Escort::chassis(i);
        mech(scene, chassis, unit.feet, unit.heading, unit.gait, 0);
        deck_contact(alpha, game.mission(), unit.feet, frame(chassis).radius);
        const float visibility = std::clamp((unit.feet.x + 101.F) / 5.F, 0.F, 1.F);
        if (visibility == 0)
            continue;
        auto &infantry = visibility < 1 ? alpha : scene;
        const auto beginEscort = infantry.vertices.size();
        for (int s : {-1, 1}) {
            Defender escort;
            escort.feet = unit.feet + Vec3{3.9F, 0, s * 2.3F};
            escort.yaw = -1.5707963F;
            escort.stride = -unit.feet.x;
            escort.height = 1.79F;
            soldier(infantry, escort, InfantryRole::grunt, true);
        }
        if (visibility < 1)
            for (auto &vertex : std::span{infantry.vertices}.subspan(beginEscort))
                vertex.color.a *= visibility;
    }
}

birch::ShadowCasterRange draw_game(const Game &game, birch::CameraView &camera, DrawList &scene,
                                   DrawList &translucent, DrawList &ui, DrawList &foreground,
                                   int width, int height, bool selecting, const Prompts &keys,
                                   CombatLighting *lighting) {
    const auto &p = game.player();
    const auto *report = game.in_first_light() && game.first_light().report.on_air()
                             ? &game.first_light().report : nullptr;
    if (report) {
        broadcast::graphics(ui, *report, width, height);
        if (!report->field()) {
            const bool closing = report->tick >= StationReport::confirmation;
            draw_news_studio(scene, translucent, camera,
                             report->tick - (closing ? StationReport::confirmation : StationReport::opening),
                             closing ? 3 : 1);
            return {};
        }
        camera = broadcast::field_camera(*report);
    }
    // Only the lens transition is local. The confirmed site and warning times
    // always come from simulation, including after a network correction.
    static thread_local int lastNormalTick = -18;
    if (!selecting && p.armor > 0 && p.targeting && width > 0 && height > 0) {
        const int age = game.tick() - lastNormalTick;
        strike_view(game, camera, ui, width, height, age < 0 ? 1.F : std::min(1.F, age / 18.F));
        return {};
    }
    lastNormalTick = game.tick();
    Player rider;
    const bool boarding =
        boarding_pose(game, p, rider, game.match().choosing_spawn() ? nullptr : &camera);
    const bool liveView = p.chassis == Chassis::goliath && p.armor > 0 && !selecting;
    if (!selecting && p.armor > 0 && p.damageFlash && p.chassis != Chassis::pilot &&
        !p.shields.charge) {
        const int duration = is_aircraft(p.chassis) ? Player::airHitDuration : 12;
        const float pulse = float(p.damageFlash) / duration;
        camera.fov_deg *= 1.F + .035F * pulse * pulse;
    }
    const bool thermal = liveView && p.thermalTicks;
    const auto vision = thermal                     ? birch::VisionMode::thermal
                        : liveView && p.nightVision ? birch::VisionMode::night
                                                    : birch::VisionMode::optical;
    if (game.in_first_light()) {
        auto &sky = camera.atmosphere;
        // Morning light rakes across the copper structure. Cool reflected fill
        // keeps the shadow side readable when the station loses power.
        sky = birch::sample_atmosphere(7.76F, 1.F, {.48F, 3.08F, 1.F});
        sky.ambient[0] *= .72F;
        sky.ambient[1] *= .91F;
        sky.ambient[2] *= 1.13F;
        camera.graphics.darkWarmth = -.23F;
        camera.graphics.lightWarmth = .07F;
        camera.graphics.saturation = 1.06F;
        sky.horizon = {.016F, .031F, .065F, 0};
        sky.zenith = {.003F, .007F, .016F, 0};
        camera.far_distance = 1500.F;
        camera.graphics.shadows = 1.F;
        camera.graphics.bloom = .30F;
        camera.haze_scale = .006F;
        camera.waterMotion = false;
        camera.surfaceSeconds = game.tick() / 60.F;
        harbor_lights(camera, game.mission(), translucent, 0.F);
    } else if (game.mission().breakers()) {
        draw_olympus(camera, translucent, game.tick(), true);
        // The yard is below the rim. Give the roads direct afternoon light.
        const auto sun = normalized(Vec3{.51F, .62F, -.66F});
        camera.atmosphere.sun = {sun.x, sun.y, sun.z, 1};
        camera.atmosphere.key = {1.86F, 1.42F, .99F, 1};
        camera.atmosphere.ambient = {.49F, .48F, .59F, 1};
        camera.atmosphere.zenith = {.15F, .21F, .32F, 0};
        camera.atmosphere.horizon = {.93F, .58F, .36F, 1};
        camera.waterMotion = false;
        camera.surfaceSeconds = float(game.tick()) / 60.F;
        harbor_lights(camera, game.mission(), translucent, 0.F);
        draw_breakers(scene, game);
    } else if (game.assault_state()) {
        draw_olympus(camera, translucent, game.tick(), true);
        camera.surfaceSeconds = game.tick() / 60.F;
        if (!thermal)
            harbor_lights(camera, game.mission(), translucent, 0.F);
        draw_assault(scene, translucent, game);
    } else if (game.mission().olympus()) {
        if (game.campaign_shot()) {
            draw_olympus(camera, translucent, game.second_shift().ticks);
            const auto first = scene.vertices.size();
            draw_second_shift(game.second_shift(), scene, translucent, camera);
            return {first, scene.vertices.size() - first};
        }
        draw_olympus(camera, translucent, game.tick());
        camera.surfaceSeconds = game.tick() / 60.F;
        if (!thermal)
            harbor_lights(camera, game.mission(), translucent, 0.F);
        draw_hoists(scene, game.tick());
    } else if (game.basin()) {
        gUplinkCloudVertices.clear();
        basin_sky(camera, game.haze, game.tick(), game.harborTime);
        float fissureStorm = 0.F;
        if (game.mission().uplink()) {
            uplink_fx::draw_uplink_world(camera, scene, translucent, gUplinkCloudVertices, game,
                                         width, height, fissureStorm);
        } else if (game.mission().heavenfall()) {
            auto &sky = camera.atmosphere;
            sky = birch::sample_atmosphere(15.3F, 1.F, {.58F, 2.64F, 1.F});
            sky.horizon = {.016F, .031F, .065F, 0};
            sky.zenith = {.003F, .007F, .016F, 0};
            camera.far_distance = std::max(camera.far_distance, 1500.F);
            camera.graphics.shadows = 1;
            camera.graphics.bloom = .27F;
            camera.graphics.lightWarmth = .18F;
            camera.graphics.darkWarmth = -.15F;
            camera.graphics.saturation = 1.035F;
            station_exterior(scene, translucent, game, camera);
            camera.haze_scale = .018F;
            camera.waterMotion = false;
        } else if (game.mission().fissure()) {
            auto &sky = camera.atmosphere;
            fissureStorm = fissure::storm_intensity(game.match().elapsed);
            // Cold austral rainstorm just broke, then periodic mountain snowstorms roll in off
            // Cordillera Darwin: overcast icy-white horizon, damped sun disk, heavy alpine mist
            // and bright amber shipyard floodlights cutting through the whiteout.
            sky = birch::sample_atmosphere(16.45F, 1.F,
                                           {std::lerp(.74F, .92F, fissureStorm),
                                            std::lerp(1.95F, .48F, fissureStorm), .94F});
            constexpr float lowMist[]{.76F, .81F, .84F}, stormZenith[]{.11F, .21F, .38F};
            constexpr float blizzardHorizon[]{.78F, .84F, .89F},
                blizzardZenith[]{.36F, .42F, .50F};
            for (int i = 0; i < 3; ++i) {
                const float clearH = std::lerp(sky.horizon[i], lowMist[i], .62F);
                const float clearZ = std::lerp(sky.zenith[i], stormZenith[i], .82F);
                sky.horizon[i] = std::lerp(clearH, blizzardHorizon[i], fissureStorm * .92F);
                sky.zenith[i] = std::lerp(clearZ, blizzardZenith[i], fissureStorm * .90F);
                sky.ambient[i] = std::lerp(sky.ambient[i], blizzardHorizon[i] * .62F,
                                           fissureStorm * .52F);
            }
            sky.horizon[3] *= std::lerp(1.F, .08F, fissureStorm);
            sky.key[3] *= std::lerp(1.F, .04F, fissureStorm);
            const float clearHaze = game.haze * .34F;
            const float stormHaze = std::max(game.haze, .55F) * .82F;
            camera.haze_scale = std::lerp(clearHaze, stormHaze, fissureStorm);
            camera.waterMotion = true;
            camera.precipitation = fissureStorm;
            camera.graphics.saturation = std::lerp(1.16F, .94F, fissureStorm);
            camera.graphics.darkWarmth = std::lerp(-.08F, -.12F, fissureStorm);
            camera.graphics.lightWarmth = std::lerp(.18F, -.03F, fissureStorm);
            camera.graphics.shadows = std::lerp(.90F, .35F, fissureStorm);
            camera.graphics.bloom = std::lerp(.24F, .35F, fissureStorm);
        } else if (game.mission().eden()) {
            auto &sky = camera.atmosphere;
            // Low angled light on the escarpment, with cool fill in the cuts.
            sky = birch::sample_atmosphere(harbor_hour(game.harborTime, game.tick()), 1.F,
                                           {.72F, 1.85F, 1.F});
            constexpr float dust[]{1.F, .52F, .34F}, upper[]{.32F, .18F, .29F};
            for (int i = 0; i < 3; ++i) {
                sky.horizon[i] = std::lerp(sky.horizon[i], dust[i], .94F * sky.ambient[3]);
                sky.zenith[i] = std::lerp(sky.zenith[i], upper[i], .91F * sky.ambient[3]);
            }
        }
        if (!thermal)
            harbor_lights(camera, game.mission(), translucent, fissureStorm);
    } else if (game.gauntlet()) {
        camera.atmosphere = birch::sample_atmosphere(
            game.cycleDay ? std::fmod(14.75F + game.tick() / 2100.F, 24.F) : 14.75F, 1.F,
            {.79F, 2.18F, .9F});
        camera.haze_scale = game.haze * .61F;
        const float daylight = camera.atmosphere.ambient[3];
        for (int i = 0; i < 3; ++i)
            camera.atmosphere.horizon[i] = std::lerp(
                camera.atmosphere.horizon[i], std::array{.96F, .71F, .48F}[i], daylight * .54F);
        if (camera.graphics == birch::GraphicsProfile{})
            camera.graphics = {.saturation = 1.07F,
                               .darkWarmth = -.10F,
                               .lightWarmth = .16F,
                               .shadows = .95F,
                               .bloom = .17F};
        works_lights(camera, scene, translucent, game.tick());
    } else if (game.firing_range() || game.superflat()) {
        camera.atmosphere = birch::sample_atmosphere(
            game.cycleDay ? std::fmod(13.5F + game.tick() / 2100.F, 24.F) : 13.5F,
            1.F, {.64F, 2.4F, 1.F});
        camera.atmosphere.horizon = {.62F, .83F, .97F, camera.atmosphere.horizon[3]};
        camera.atmosphere.zenith = {.12F, .39F, .77F, camera.atmosphere.zenith[3]};
        camera.haze_scale = game.haze * .34F;
    } else {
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
    CombatLighting singleFrame;
    if (!report)
        illumination(camera, game, lighting ? *lighting : singleFrame);
    if (game.in_first_light())
        fall_effects(game, camera, scene, translucent);
    birch::apply_vision(camera, vision);
    const auto firstCaster = scene.vertices.size();
    if (game.in_first_light()) {
        fall_life(game, scene, translucent, camera.eye);
        if (report) {
            if (!report->recording())
                broadcast::occupation(scene, *report);
            return {firstCaster, scene.vertices.size() - firstCaster};
        }
        withdrawal(game, scene, translucent);
    }
    const auto &spec = frame(p.chassis);
    const float gait = p.chassis == Chassis::pilot || is_aircraft(p.chassis)
                           ? std::sin(p.stride * 1.74F) *
                                 std::clamp(std::hypot(p.velocity.x, p.velocity.z) * .55F, 0.F, 1.F)
                           : -p.gait.compression * (45.F / spec.height);
    const auto stroke = walker_kick(p);
    const float recoil = p.walker_shot_age() >= 0 && !game.sounds().ability
                             ? stroke.slide
                             : p.kick.phase() * .29F * titanRecoilScale + p.aimKick * 3.25F;
    if (game.gauntlet()) {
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
    }
    const auto delta = camera.eye - p.feet;
    if (!p.cloakTicks && (!is_aircraft(p.chassis) || p.flight.grounded))
        deck_contact(translucent, game.mission(), p.feet, spec.radius);
    if (p.armor > 0 && !p.orbit && is_aircraft(p.chassis) && !p.firstPerson &&
        std::hypot(delta.x, delta.z) > spec.radius + 1.F) {
        if (p.cloakTicks)
            cloaked_model(translucent, p, camera, game.tick(), false);
        else
            flying_aircraft(scene, translucent, p, camera, game.tick());
    }
    Vec3 socket{-.33F, -.24F, .43F}, pilotTip{};
    const bool unarmed = game.in_first_light() &&
        (game.first_light().strike < 30 || game.first_light().eject >= 0);
    if (!unarmed && !boarding && p.armor > 0 && !p.orbit && p.firstPerson && !selecting) {
        const bool running = !p.traversal.sliding && !p.airborne;
        const float walk = p.chassis == Chassis::pilot && !running ? 0.F : gait;
        const auto camAxes = camera.axes();
        cockpit(foreground, game, recoil, walk, keys.bob, static_cast<float>(width),
                static_cast<float>(height), camera.fov_deg, socket, pilotTip, nullptr, &camAxes);
    }
    if (game.team_match() || game.mission().roam() || game.mission().olympus())
        match_world(scene, game, keys);
    if (game.mission().downtown())
        draw_headquarters_lifts(scene, translucent, game.match().elapsed);
    if (game.mission().fissure())
        draw_fissure_world(scene, translucent, game, camera);
    if (game.basin() && !game.team_match() &&
        lengthSquared(AirRelay::location - camera.eye) < camera.far_distance * camera.far_distance)
        relay_model(scene, game.relay());
    for (const auto &c : game.convoys()) {
        // Second Shift's attackers are Earth forces, using the hostile solo slot.
        const bool earth = c.mule.team == 0 || game.second_shift().ticks >= SecondShift::end;
        const bool friendly = game.team_match() && c.mule.team == DominationMatch::team(p.actor);
        draw_convoy(scene, translucent, c, earth ? ConvoyFaction::eef : ConvoyFaction::mra, friendly);
    }
    ReconOverlay scan{ui, camera, p, float(width), float(height)};
    for (const auto &t : game.transports()) {
        const auto first = scene.vertices.size();
        const bool friendly = t.team == DominationMatch::team(p.actor);
        draw_transport(scene, translucent, t, game.tick(), friendly);
        if (!friendly && t.active() && p.chassis == Chassis::viper)
            scan.reveal(scene, first, t.position, Chassis::pilot, nullptr, 0, 0, false, 0, true);
    }
    const auto firstHot = scene.vertices.size();
    for (const auto &drone : game.drones()) {
        const auto range2 = lengthSquared(drone.position - camera.eye);
        if (drone.health > 0 && range2 < camera.far_distance * camera.far_distance) {
            const auto first = scene.vertices.size();
            drone_model(scene, drone, game.tick(), range2);
            if (!drone.friendly(p.actor))
                scan.reveal(scene, first, drone.position, Chassis::pilot, nullptr, 0, 0, false, 0, true);
        }
    }
    if (game.firing_range())
        draw_campus(scene, translucent, game);
    hero_effects(translucent, game, p, camera, true);
    for (const auto &[key, copy] : game.doubles()) {
        const auto &other = copy.body;
        const auto first = scene.vertices.size();
        jump_kit(scene, other, game.tick());
        draw_infantry(scene, other, InfantryRole::pilot, !game.firing_range() && p.friendly(other));
        if (!p.friendly(other))
            scan.reveal(scene, first, other.feet, other.chassis, nullptr, 0, 0, game.revealed(key));
        deck_contact(translucent, game.mission(), other.feet, frame(other.chassis).radius);
    }
    for (const auto &[id, other] : game.allies()) {
        if(game.assault_state() && lengthSquared(other.feet+Vec3{0,1.2F,0}-camera.eye)<1.4F)continue;
        if (other.armor <= 0 ||
            lengthSquared(other.feet - camera.eye) > camera.far_distance * camera.far_distance)
            continue;
        if (boarding && id == p.actor + DominationMatch::seats &&
            std::hypot(other.feet.x - camera.eye.x, other.feet.z - camera.eye.z) <
                frame(other.chassis).radius + .65F)
            continue;
        const auto *flight = is_aircraft(other.chassis) ? &other.flight : nullptr;
        const bool hostile = !p.friendly(other);
        const bool echo = game.revealed(other.actor);
        hero_effects(translucent, game, other, camera, false);
        if (other.cloakTicks) {
            const auto first = translucent.vertices.size();
            cloaked_model(translucent, other, camera, game.tick(), thermal);
            if (hostile)
                scan.reveal(translucent, first, other.feet, other.chassis, flight, 0, 0, echo,
                            other.yaw);
            continue;
        }
        const auto first = scene.vertices.size();
        if (other.chassis == Chassis::pilot) {
            const auto &visible = boarding_pose(game, other, rider) ? rider : other;
            const auto role = DominationMatch::grunt(other.actor) || other.callsign == "Grunt"
                                  ? InfantryRole::grunt
                                  : InfantryRole::pilot;
            if (role == InfantryRole::pilot)
                jump_kit(scene, visible, game.tick());
            draw_infantry(scene, visible, role,
                          !game.firing_range() && (!game.team_match() || !hostile));
        } else if (is_aircraft(other.chassis))
            flying_aircraft(scene, translucent, other, camera, game.tick());
        else
            mech(scene, other.chassis, other.feet, other.hullYaw, other.gait,
                 other.chassis == Chassis::viper && other.muzzleFlash ? .54F * titanRecoilScale
                 : other.chassis == Chassis::light && other.muzzleFlash ? .12F * titanRecoilScale
                                                                      : 0.F,
                 other.pitch, 0, game.firing_range() || (game.team_match() && hostile),
                 other.yaw - other.hullYaw, 0, other.leftBarrel, false, &other, game.tick());
        if (hostile)
            scan.reveal(scene, first, other.feet, other.chassis, flight, 0, 0, echo, other.yaw);
        if (other.critical) {
            const Vec3 at = other.feet + Vec3{0, frame(other.chassis).height * .73F, 0};
            birch::draw_world_glow(scene, translucent, at, teamRed, camera.eye, {.6F, 6.F, 3.F},
                                   1.F);
            for (int j = 0; j < 7; ++j) {
                const auto rise = ((game.tick() + j * 7) % 49) * .16F;
                brick(scene, at + Vec3{.31F * rise, rise, 0}, Vec3{1, 1, 1} * (.9F + .15F * rise),
                      rubber);
            }
        }
    }
    for (const auto &u : game.defenders()) {
        deck_contact(translucent, game.mission(), u.feet, u.radius);
        const auto first = scene.vertices.size();
        if (u.unit == Unit::rifleman)
            soldier(scene, u, InfantryRole::grunt, false);
        else
            mech(scene, unit_chassis(u.unit), u.feet, u.yaw,
                 u.gait, u.recoil.phase() * .41F, 0, u.brace.phase(), true, 0, u.guard.phase(),
                 false, !game.in_first_light());
        scan.reveal(scene, first, u.feet,
                    u.unit == Unit::rifleman ? Chassis::pilot : Chassis::heavy, nullptr, u.height,
                    u.radius, false, u.yaw);
    }
    if (thermal)
        birch::thermal_signature(std::span{scene.vertices}.subspan(firstHot), .98F);
    const birch::ShadowCasterRange casters{firstCaster, scene.vertices.size() - firstCaster};
    const auto axes = camera.axes();
    const auto fromEye = [&](Vec3 port) {
        return camera.eye + axes.forward * port.z + axes.right * port.x + axes.up * port.y;
    };
    auto tether = [&](const Player &pilot, bool firstPerson) {
        if (!pilot.hook.active || pilot.armor <= 0 || pilot.cloakTicks)
            return;
        const auto end = pilot.hook.anchor;
        const Vec3 left{std::cos(pilot.yaw), 0, std::sin(pilot.yaw)};
        const auto forward = axes.forward;
        auto start = firstPerson ? fromEye(socket)
                                 : pilot.feet + left * .31F +
                                       Vec3{0, 1.22F - .54F * pilot.traversal.stance, 0};
        const float near = dot(start - camera.eye, forward);
        const float far = dot(end - camera.eye, forward);
        if (std::max(near, far) < .17F)
            return;
        if (near < .17F)
            start = lerp(start, end, (.17F - near) / (far - near));
        const auto to = far < .17F ? lerp(start, end, (near - .17F) / (near - far)) : end;
        if (lengthSquared(start - to) < .001F)
            return;
        constexpr Color sheath{.012F, .015F, .019F, 1}, yellow{1.F, .72F, .025F, 1};
        strut(scene, start, to, .021F, .021F, sheath);
        const auto axis = normalized(to - start);
        const auto across = normalized(cross(std::abs(axis.y) < .97F ? Vec3{0, 1, 0}
                                                                    : Vec3{0, 0, 1}, axis));
        // Anchor the wrap pattern to the hook, including when clipped at the near plane.
        const float first = length(end - to), last = length(end - start);
        for (int i = int(std::ceil(first / .24F)); i * .24F + .10F < last; ++i) {
            const auto at = end - axis * (i * .24F + .02F);
            const bool distant = lengthSquared(at - camera.eye) > 100.F;
            if (distant && i % 4)
                continue;
            const float span = distant ? .32F : .072F;
            if (i * .24F + span + .04F > last)
                break;
            const auto begin = scene.vertices.size();
            strut(scene, at, at - axis * span, .024F, .024F, yellow, true);
            for (auto j = begin; j < scene.vertices.size(); ++j) {
                auto &pos = scene.vertices[j].position;
                pos += axis * dot(pos - at, across);
            }
        }
        if (far > .38F) {
            brick(scene, end, {.26F, .26F, .26F}, iron);
            brick(scene, end - axis * .14F, {.18F, .18F, .18F}, yellow, true);
        }
    };
    // The escape uses a wrist-mounted cable and a moving pod grab bar.
    if (!unarmed)
        tether(p, p.firstPerson);
    for (const auto &[id, other] : game.allies())
        tether(other, false);
    const auto firstEffect = scene.vertices.size();
    shield_field(translucent, p, game.tick());
    for (const auto &[id, other] : game.allies())
        shield_field(translucent, other, game.tick());
    world_fields(game, scene, translucent, camera);
    const auto firstGlow = translucent.vertices.size();
    if (!selecting && !p.orbit && !p.cloakTicks && p.armor > 0.F && is_aircraft(p.chassis))
        world_barrel(scene, translucent, camera, p.chassis, p.muzzleFlash, p.feet, p.yaw,
                     p.pitch + p.aimKick, recoil, &p);
    for (const auto &[id, other] : game.allies())
        if (other.armor > 0.F && !other.cloakTicks)
            world_barrel(scene, translucent, camera, other.chassis, other.muzzleFlash, other.feet,
                         other.yaw, other.pitch, 0, &other);
    for (const auto &u : game.defenders())
        if (u.muzzleFlash)
            world_barrel(scene, translucent, camera,
                         unit_chassis(u.unit),
                         u.muzzleFlash, u.feet, u.yaw, 0, u.recoil.phase() * .41F);
    if (liveView && p.colossusCooldown > Player::colossusCycle - 4) {
        const float fade = 1.F - (Player::colossusCycle - p.colossusCooldown) * .25F;
        const auto forward = normalized(camera.target - camera.eye);
        const auto right = normalized(cross(Vec3{0, 1, 0}, forward));
        const auto up = cross(forward, right);
        // In the side optic the discharge catches the edge of the lens.
        // Keep the center clear so the player can follow the streak.
        const float half = std::tan(camera.fov_deg * std::numbers::pi_v<float> / 360.F);
        const auto origin = p.orbit ? camera.eye + forward - up * half + right * (half * p.orbitSide)
                                    : game.muzzle() + birch::flight_frame(p.flight).forward * 2.F;
        const float radius = p.orbit ? half * 1.35F : 2.8F;
        light_disc(translucent, origin, right * radius, up * radius,
                  {1.F, .72F, .31F, .8F * fade});
    }
    if (!selecting && p.throwTicks > throwRelease) {
        const auto arc = game.grenade_arc();
        for (const auto &point : arc) {
            const float depth = dot(point - camera.eye, axes.forward);
            if (depth < .3F)
                continue;
            const bool end = &point == &arc.back();
            const float size = std::max(.035F, depth * .004F) * (end ? 2.F : 1.F);
            light_disc(translucent, point, axes.right * size, axes.up * size,
                       end ? Color{1.F, .65F, .12F, 1.F} : Color{.65F, .95F, 1.F, .95F});
        }
    }
    for (const auto &shot : game.projectiles())
        projectile(scene, translucent, camera, shot);
    for (const auto &t : game.tracers()) {
        auto [a, b] = t.segment();
        const auto dir = axes.forward;
        // The foreground and the world use different FOVs. Seat a nearby
        // first-person wake on the projected tip, leaving the swept end intact.
        const bool pilotRound = t.trail == Trail::pilot || t.laser();
        const auto tip = pilotRound ? pilotTip : socket;
        const bool firing = pilotRound ? p.muzzleFlash > 0 || t.laser() : stroke.flash > 0.F;
        if (t.localLaunch && p.firstPerson && !selecting && tip.z > 0.F &&
            firing && t.trail != Trail::standard &&
            lengthSquared(a - camera.eye) < 36.F) {
            const float depth = dot(b - camera.eye, dir);
            if (depth > .25F)
                a = fromEye(tip * std::min(1.F, depth * .65F / tip.z));
        }
        float near = dot(a - camera.eye, dir), far = dot(b - camera.eye, dir);
        if (std::max(near, far) < .16F || lengthSquared(b - a) < .0001F)
            continue;
        if (near < .16F)
            a = lerp(a, b, (.16F - near) / (far - near));
        else if (far < .16F)
            b = lerp(a, b, (near - .16F) / (near - far));
        if (t.laser()) {
            const bool guide = t.trail == Trail::targeting;
            const bool quasarUlt = t.payload.id == WeaponId::laserCore;
            const bool quasarShot = t.payload.id == WeaponId::laserShot;
            const float fade = guide       ? 1.F
                               : quasarUlt ? 1.F
                                           : std::min(1.F, 1.55F * t.life / Tracer::beamTicks);
            const float widthLimit = std::max(.005F, (quasarUlt ? .09F : .055F) * dot(a - camera.eye, dir));
            const float core = std::min(t.width, widthLimit) * fade;
            const auto hot = guide ? t.color : blend(t.color, paper, .94F * fade);
            strut(scene, a, b, core, core, hot, true);
            const auto across = normalized(cross(b - a, camera.eye - a));
            if (across != Vec3{}) {
                // A clipped ribbon holds the glow along the entire beam without
                // stretching a billboard past the impact or behind the camera.
                const auto ribbon = [&](Color tint, float radius, float alphaPeak) {
                    const auto vertex = [&](Vec3 at, float offset, float opacity) {
                        Color c = tint;
                        c.a = opacity * fade;
                        return DrawVertex{at + across * (offset * core), kEmissiveWorldNormal, c};
                    };
                    for (float side : {-1.F, 1.F}) {
                        const auto x = vertex(a, 0, alphaPeak), y = vertex(b, 0, alphaPeak);
                        const auto u = vertex(a, side * radius, 0), v = vertex(b, side * radius, 0);
                        auto &out = translucent.vertices;
                        out.insert(out.end(), {x, y, u, u, y, v});
                    }
                };
                if (quasarUlt) {
                    // Astrophysical quasar relativistic jet: wide deep-cobalt outer corona
                    // around an incandescent electric cyan-blue plasma sheath.
                    ribbon({.08F, .34F, 1.F, 1.F}, 6.2F, .64F);
                    ribbon({.36F, .88F, 1.F, 1.F}, 2.7F, 1.F);
                } else {
                    const float radius = guide ? 1.9F : quasarShot ? 4.2F : 3.1F;
                    ribbon(t.color, radius, 1.F);
                }
            }
            if (quasarUlt) {
                // Counter-wound relativistic plasma filaments spiraling down the jet.
                const Vec3 beamVec = b - a;
                const float beamLen = std::min(length(beamVec), 95.F);
                if (beamLen > 2.F) {
                    const Vec3 fwd = normalized(beamVec);
                    const Vec3 ref = std::abs(fwd.y) < .92F ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
                    const Vec3 u = normalized(cross(fwd, ref));
                    const Vec3 v = cross(fwd, u);
                    constexpr int segs = 18;
                    const float spin = float(game.tick()) * .46F;
                    for (int strand = 0; strand < 2; ++strand) {
                        const float offset = strand * 3.14159265F;
                        const Color strandColor =
                            strand ? Color{.24F, .74F, 1.F, .82F} : Color{.72F, .94F, 1.F, .88F};
                        Vec3 prev{};
                        for (int s = 0; s <= segs; ++s) {
                            const float frac = float(s) / float(segs);
                            const float dist = frac * beamLen;
                            const float twist = dist * .34F - spin + offset;
                            const float swirl = core * (1.55F + 1.15F * std::sin(frac * 3.14159F));
                            const Vec3 pt = a + fwd * dist +
                                            (u * std::cos(twist) + v * std::sin(twist)) * swirl;
                            if (s > 0)
                                strut(translucent, prev, pt, core * .28F, core * .28F, strandColor,
                                      true);
                            prev = pt;
                        }
                    }
                }
            }
            continue;
        }
        if (t.trail != Trail::standard) {
            // Taper toward the back and keep the colored light on the wake.
            // A round billboard on the leading edge reads as a ball in the optic.
            const bool pilot = t.trail == Trail::pilot;
            const bool rail = t.trail == Trail::longbow || (pilot && t.long_trail());
            const float w = t.width * (pilot ? .69F : 1.F);
            const auto joint = lerp(a, b, .59F);
            strut(scene, a, joint, w * .42F, w * .42F, blend(t.color, paper, .35F), true);
            strut(scene, joint, b, w, w, blend(t.color, paper, .88F), true);
            if (!pilot || rail) {
                const auto axis = normalized(b - a);
                const auto across = normalized(cross(axis, camera.eye - a));
                if (across != Vec3{}) {
                    const float spread = w * (rail ? 3.4F : 2.35F);
                    light_disc(translucent, (a + b) * .5F, across * spread, (b - a) * .50F,
                              {t.color.r, t.color.g, t.color.b, rail ? .58F : .39F});
                }
            }
            continue;
        }
        const bool longTrail = t.long_trail();
        strut(scene, a, b, t.width, t.width, blend(t.color, paper, longTrail ? .78F : .56F), true);
        const auto mid = (a + b) * .5F;
        const auto axis = normalized(b - a), eye = normalized(camera.eye - mid);
        auto across = normalized(cross(axis, eye));
        if (lengthSquared(across) < .001F)
            across = normalized(cross(dir, Vec3{0, 1, 0}));
        if (longTrail) {
            // The hot tip still reads end-on when the pilot looks along the shot.
            const auto along = cross(eye, across);
            const float radius = t.width * 3.7F;
            light_disc(translucent, mid + eye * t.width, across * radius,
                      (b - a) * .69F + along * t.width, {1, .39F, .035F, .71F});
            shot_glow(scene, translucent, camera, b, t.color, t.width * 1.3F, .010F);
            continue;
        }
        // The glow surrounds just the moving slug, even on its first visible tick.
        light_disc(translucent, mid, across * t.width * 2.F,
                  (b - a) * .57F + cross(eye, across) * t.width * .75F,
                  {t.color.r, t.color.g, t.color.b, .30F});
    }
    for (const auto &d : game.deaths()) {
        if (lengthSquared(d.feet - camera.eye) >
            (is_aircraft(d.chassis) || is_aircraft(p.chassis)
                 ? camera.far_distance * camera.far_distance
                 : 240.F * 240.F))
            continue;
        if (d.explosion)
            detonate(scene, translucent, camera.eye, d);
        else
            collapse(scene, translucent, game.mission(), d);
    }
    for (const auto &b : game.bursts()) {
        if (b.contact == Contact::jamWave || b.contact == Contact::jamHit)
            jamming::pulse(translucent, b, camera);
        else if (b.contact == Contact::flakBurst)
            flak_burst(scene, translucent, camera.eye, b);
        else if (b.contact == Contact::empPulse)
            emp_wave(translucent, b.position, b.radius, b.duration - b.life, b.duration, true);
        else
            eruption(scene, translucent, camera.eye, b);
    }

    if (thermal) {
        birch::thermal_signature(std::span{scene.vertices}.subspan(firstEffect), 1.F);
        birch::thermal_signature(std::span{translucent.vertices}.subspan(firstGlow), 1.F);
    }
    if (width <= 0 || height <= 0)
        return casters;
    const CardGroup hudLayer{ui};
    const auto oldFace = ui.text_style;
    ui.text_style = DrawList::TextStyle::modern;
    const float scale =
        std::min(static_cast<float>(width) / 1080.F, static_cast<float>(height) / 640.F);
    const float w = static_cast<float>(width) / scale, h = static_cast<float>(height) / scale;
    if (unarmed) {
        const auto &m = game.first_light();
        if (m.aiming()) {
            ui.rect(w*.5F-3, h*.5F-3, 6, 6, {.08F,.12F,.14F,1});
            ui.rect(w*.5F-2, h*.5F-2, 4, 4, {1,1,1,1});
        }
        if (m.reel > DropPod::cut - 26)
            ui.rect(0, 0, w, h, {0,0,0, (m.reel - DropPod::cut + 26) / 26.F});
    } else if (selecting)
        selection(ui, w, h, game, keys);
    else if (game.domination() || (game.assault_state() && game.phase() == Phase::active)) {
        // Warnings and the reticle stay above the pins without reflowing them.
        if (game.domination() && !keys.scoreboard && game.match().live() && p.armor > 0 &&
            game.match().roster[game.match().local].ready)
            flag_navigation(ui, w, h, game, camera);
        if (!keys.scoreboard || game.domination()) {
            if (p.armor > 0)
                hud(ui, w, h, scale, game, keys, camera);
            if (game.assault_state())
                assault_strip(ui, w, game);
            else
                domination_strip(ui, w, game);
            team_feedback(ui, w, h, game, keys);
        }
        if (keys.scoreboard)
            team_scoreboard(ui, w, h, game);
        else if (game.match().live())
            damage_arcs(ui, w, h, p, game.tick(), camera);
    } else if (game.phase() != Phase::active) {
        result(ui, w, h, game, keys);
        if (game.phase() == Phase::defeat && p.chassis == Chassis::pilot)
            damage_arcs(ui, w, h, p, game.tick() + p.defeatTicks, camera);
    } else
        hud(ui, w, h, scale, game, keys, camera);
    hudLayer.scale_from(0, 0, scale);
    ui.text_style = oldFace;
    return casters;
}

void draw_match_status(birch::DrawList &ui, float width, float height, std::string_view readouts) {
    if (readouts.empty())
        return;
    const auto previous = ui.text_style;
    ui.text_style = birch::DrawList::TextStyle::personal;
    constexpr std::string_view version = "Bit Titans v" BITTITAN_VERSION;
    constexpr float gap = 18.F, rightMargin = 14.F;
    // Keep both chips inside the space to the right of the objective strip.
    const float hudScale = std::min(width / 1080.F, height / 640.F);
    const float room = width * .5F - 234.F * hudScale - 2 * rightMargin;
    const float total = ui.text_width(version, 1.F) + ui.text_width(readouts, 1.F);
    const float scale = std::min(1.72F, std::max(1.F, room - gap) / std::max(1.F, total));
    const auto chip = [&](float right, std::string_view text) {
        const float size = ui.text_width(text, scale);
        ui.rect(right - size - 5, 9, size + 10, 8 * scale + 8, birch::ui::panelBackground);
        caption(ui, right - size, 13, text, scale, {.95F, .98F, .93F, 1.F});
        return right - size - gap;
    };
    const float versionRight = chip(width - rightMargin, readouts);
    chip(versionRight, version);
    ui.text_style = previous;
}

void present(birch::Renderer &renderer, const Game &game, birch::CameraView camera,
             const birch::DrawList &scene, const birch::DrawList &alpha, const birch::DrawList &ui,
             const birch::DrawList &foreground, bool reverseTerrain,
             birch::ShadowCasterRange actorCasters) {
    // Camera roll keeps the city in its culled static layer during wall runs.
    renderer.set_terrain_layer(game.mission().layout() == Arena::Layout::title ? 7
                               : game.mission().olympus() || game.superflat() || game.in_first_light() ? 8
                               : game.basin()                                  ? 5
                               : game.firing_range()                           ? 6
                               : game.gauntlet() ? (reverseTerrain ? 4 : 3)
                                                 : (reverseTerrain ? 2 : 0));
    if (camera.graphics.shadows > 0.F ||
        (camera.graphics.air.steps && camera.graphics.air.localViews))
        camera.shadowCasters = {&actorCasters, 1};
    const std::vector<DrawVertex> noClouds;
    const auto &clouds = game.mission().uplink() ? gUplinkCloudVertices : noClouds;
    renderer.draw(camera, scene, ui, alpha.vertices, clouds, foreground.vertices);
    if (game.in_first_light() || game.basin() || game.mission().olympus() || game.superflat() || game.firing_range() ||
        game.gauntlet() || reverseTerrain)
        renderer.set_terrain_layer(0);
}
#include "round_view.inc"
} // namespace bittitan
