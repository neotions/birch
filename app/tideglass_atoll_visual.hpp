#pragma once

#include "../games/birch_demo/tideglass_atoll_play.hpp"
#include "birch/animation.hpp"
#include "birch/ui_style.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace birch::app {

class TideglassGliderPresentation {
  public:
    struct Camera {
        Vec3 eye, aim;
    };

    void orbit_mouse(float dx, float dy, bool invert) noexcept {
        constexpr float gain = .0024F;
        orbitYaw_ = std::remainder(orbitYaw_ + dx * gain, kTwoPi);
        orbitPitch_ = std::clamp(orbitPitch_ + dy * (invert ? -gain : gain), -.55F, .95F);
    }

    void update(bool riding, bool orbit, double elapsed, float roll = 0.F,
                float pitch = 0.F) noexcept {
        if (!riding) {
            orbitYaw_ = orbitPitch_ = 0.F;
            orbitBlend_ = 0.F;
        }
        const auto dt = std::clamp(elapsed, 0.0, .1);
        clock_ += dt;
        if (riding) {
            orbitBlend_ = std::lerp(orbitBlend_, orbit ? 1.F : 0.F,
                                    static_cast<float>(1.0 - std::exp(-dt * 14.0)));
        }
        const auto step = static_cast<float>(1.0 - std::exp(-dt * 12.0));
        aileron_ = AnimationTrack<float>{aileron_, riding ? roll : 0.F}.sample(step);
        elevator_ = AnimationTrack<float>{elevator_, riding ? pitch : 0.F}.sample(step);
    }

    template <class Pose>
    [[nodiscard]] Camera camera(const WorldPlay &play, const Pose &pose) const {
        const auto horizontal = normalized(Vec3{pose.forward.x, 0.F, pose.forward.z});
        const auto heading = std::atan2(horizontal.x, horizontal.z);
        const auto pivot = pose.position + Vec3{0.F, 1.05F, 0.F};
        const auto chase = pivot - horizontal * 5.8F + Vec3{0.F, 1.65F, 0.F};
        const auto angle = heading + orbitYaw_;
        const auto arm = 5.8F * std::cos(orbitPitch_);
        const auto orbitPos =
            pivot + Vec3{-arm * std::sin(angle), 1.65F + 5.8F * std::sin(orbitPitch_),
                         -arm * std::cos(angle)};
        const auto eye = play.mount_camera_sweep(pivot, lerp(chase, orbitPos, orbitBlend_), .22F);
        const auto target = lerp(pivot + horizontal * 1.5F, pivot, orbitBlend_);
        return {eye, normalized(target - eye)};
    }

    template <class Pose>
    void draw(DrawList &scene, DrawList &transparent, const Pose &pose) const {
        struct Part {
            Vec3 center, size;
            Color color;
        };
        constexpr Color sail{.94F, .92F, .84F, 1.F};
        constexpr Color teal{.16F, .64F, .68F, 1.F};
        constexpr Color driftwood{.54F, .42F, .29F, 1.F};
        constexpr Color sunstone{.96F, .74F, .29F, 1.F};
        constexpr Color seaGlass{.52F, .88F, .90F, .55F};
        constexpr Color trim{.28F, .31F, .34F, 1.F};

        // Sleek coastal wood-and-canvas sunstone glider (+X right wing, +Y up, +Z nose).
        constexpr std::array body{
            Part{{0.F, .02F, .08F}, {.64F, .44F, 1.72F}, driftwood},
            Part{{0.F, .06F, 1.08F}, {.46F, .34F, .46F}, teal},
            Part{{0.F, .06F, 1.36F}, {.24F, .20F, .18F}, sunstone},
            Part{{0.F, .04F, -1.10F}, {.34F, .28F, .86F}, driftwood},
            Part{{0.F, .08F, -1.62F}, {.20F, .20F, .40F}, driftwood},
            Part{{0.F, .48F, .10F}, {3.60F, .08F, .88F}, sail},
            Part{{-1.95F, .49F, .02F}, {.62F, .07F, .70F}, teal},
            Part{{1.95F, .49F, .02F}, {.62F, .07F, .70F}, teal},
            Part{{0.F, .48F, .56F}, {3.50F, .07F, .08F}, driftwood},
            Part{{0.F, .22F, -1.64F}, {1.38F, .07F, .40F}, sail},
            Part{{0.F, .42F, -1.72F}, {.09F, .42F, .36F}, teal},
            Part{{-.38F, -.36F, -.18F}, {.10F, .30F, .14F}, trim},
            Part{{.38F, -.36F, -.18F}, {.10F, .30F, .14F}, trim},
            Part{{-.42F, -.48F, -.18F}, {.14F, .14F, .58F}, driftwood},
            Part{{.42F, -.48F, -.18F}, {.14F, .14F, .58F}, driftwood},
            Part{{0.F, -.44F, .94F}, {.12F, .20F, .24F}, trim},
        };

        const auto basis = [&](Vec3 v) {
            return pose.right * v.x + pose.up * v.y + pose.forward * v.z;
        };
        const bool flipWinding = dot(cross(pose.right, pose.up), pose.forward) < 0.F;
        const auto emitPart = [&](DrawList &list, Part p, auto rotate) {
            const auto first = list.vertices.size();
            list.box(-p.size * .5F, p.size, p.color);
            if (flipWinding) {
                for (auto i = first; i < list.vertices.size(); i += 3U)
                    std::swap(list.vertices[i + 1U], list.vertices[i + 2U]);
            }
            for (auto i = first; i < list.vertices.size(); ++i) {
                auto &v = list.vertices[i];
                v.position = pose.position + basis(p.center + rotate(v.position));
                v.normal = basis(rotate(v.normal));
                if (p.color.a < 1.F && v.normal.y > .88F)
                    v.normal.y = .85F;
            }
        };
        const auto flat = [](Vec3 v) { return v; };
        for (const auto &p : body)
            emitPart(scene, p, flat);
        // Translucent sea-glass canopy cowl.
        emitPart(transparent, {{0.F, .31F, .26F}, {.54F, .26F, .78F}, seaGlass}, flat);

        const auto flap = [](float theta) {
            return [theta](Vec3 v) {
                return Vec3{v.x, v.y * std::cos(theta) - v.z * std::sin(theta),
                            v.y * std::sin(theta) + v.z * std::cos(theta)};
            };
        };
        for (const auto side : {-1.F, 1.F}) {
            emitPart(scene, {{side * 1.48F, .47F, -.42F}, {.95F, .06F, .20F}, sunstone},
                     flap(aileron_ * side * .32F));
        }
        emitPart(scene, {{0.F, .22F, -1.92F}, {1.16F, .06F, .18F}, sunstone},
                 flap(elevator_ * .28F));
    }

    [[nodiscard]] double clock() const noexcept { return clock_; }

  private:
    static constexpr float kTwoPi = 2.F * std::numbers::pi_v<float>;
    float orbitYaw_{}, orbitPitch_{}, orbitBlend_{};
    float aileron_{}, elevator_{};
    double clock_{};
};

inline void draw_tideglass_beacons(DrawList &scene, DrawList &transparent,
                                   std::array<bool, 3> lit, double timeSeconds) {
    constexpr Color stone{.42F, .40F, .38F, 1.F};
    constexpr Color bronze{.64F, .48F, .24F, 1.F};
    constexpr Color unlitCoal{.22F, .20F, .21F, 1.F};
    constexpr Color innerFlame{1.F, .91F, .48F, 1.F};
    constexpr Color outerFlame{.98F, .54F, .16F, .76F};

    for (std::size_t i = 0; i < birch_demo::kTideglassBeacons.size(); ++i) {
        const Vec3 base = birch_demo::kTideglassBeacons[i].world_position();
        // Carved stone brazier bowl.
        scene.box(base + Vec3{-.34F, -.12F, -.34F}, {.68F, .34F, .68F}, stone);
        scene.box(base + Vec3{-.42F, .22F, -.42F}, {.84F, .16F, .84F}, bronze);
        if (!lit[i]) {
            scene.box(base + Vec3{-.24F, .36F, -.24F}, {.48F, .14F, .48F}, unlitCoal);
            continue;
        }
        const float pulse = .88F + .16F * static_cast<float>(std::sin(timeSeconds * 6.5 + static_cast<double>(i) * 1.7));
        const float sway = .05F * static_cast<float>(std::cos(timeSeconds * 4.2 + static_cast<double>(i)));
        scene.box(base + Vec3{-.18F + sway * .5F, .38F, -.18F}, {.36F, .58F * pulse, .36F},
                  innerFlame);
        transparent.box(base + Vec3{-.30F + sway, .42F, -.30F}, {.60F, .96F * pulse, .60F},
                        outerFlame);
    }
}

inline void draw_held_sunstone_torch(DrawList &foreground, float width, float height, bool lit,
                                     double timeSeconds) {
    if (width < 320.F || height < 240.F)
        return;
    // Screen-space foreground torch positioned cleanly in the lower-right, clear of reticle.
    const float sx = width * .78F;
    const float sy = height * .74F;
    const float unit = std::min(width, height) * .0016F;
    const float bob = lit ? 4.F * unit * static_cast<float>(std::sin(timeSeconds * 5.2)) : 0.F;
    constexpr Color wood{.49F, .35F, .22F, 1.F};
    constexpr Color bronze{.68F, .52F, .26F, 1.F};
    constexpr Color unlitStone{.45F, .42F, .35F, 1.F};
    constexpr Color litCore{1.F, .92F, .52F, 1.F};
    constexpr Color litGlow{.98F, .58F, .18F, 1.F};

    foreground.rect(sx, sy + 24.F * unit + bob, 26.F * unit, 130.F * unit, wood);
    foreground.rect(sx - 8.F * unit, sy + 8.F * unit + bob, 42.F * unit, 22.F * unit, bronze);
    if (lit) {
        const float flicker = 1.F + .12F * static_cast<float>(std::sin(timeSeconds * 11.F));
        foreground.rect(sx - 6.F * unit, sy - 30.F * unit * flicker + bob, 38.F * unit,
                        40.F * unit * flicker, litGlow);
        foreground.rect(sx + 2.F * unit, sy - 18.F * unit * flicker + bob, 22.F * unit,
                        26.F * unit * flicker, litCore);
    } else {
        foreground.rect(sx - 2.F * unit, sy - 10.F * unit + bob, 30.F * unit, 20.F * unit,
                        unlitStone);
    }
}

inline void draw_tideglass_beacon_hud(DrawList &ui, float width,
                                      const birch_demo::TideglassAtollPlay &atoll) {
    if (width < 460.F)
        return;
    char label[48]{};
    const auto lit = atoll.lit_count();
    std::snprintf(label, sizeof(label), "Signal Beacons %zu / 3", lit);
    const float scale = 1.48F;
    const float tw = ui.text_width(label, scale);
    const float cardW = tw + 24.F;
    const float x = (width - cardW) * .5F;
    const float y = 44.F;
    ui::hud_card(ui, x, y, cardW, 28.F);
    const Color ink = lit == 3 ? Color{.45F, .95F, .74F, 1.F} : Color{.97F, .94F, .84F, 1.F};
    ui.text(x + 12.F, y + 6.F, label, scale, ink);
}

} // namespace birch::app
