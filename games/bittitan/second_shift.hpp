#pragma once
#include "birch/render.hpp"

namespace bittitan {
// Fixed-tick staging ends when the Railhead motor takes over.
struct SecondShift {
    static constexpr int warp = 4 * 60, launch = 7 * 60, hit = 10 * 60, bay = 13 * 60,
                         plunge = 21 * 60, impact = 23 * 60, end = 25 * 60;
    static constexpr birch::Vec3 landing{80, 560.12F, -143};
    int ticks{-1}, boarded{-1}, jumped{-1};
    bool active() const {
        return ticks >= 0 && ticks < end;
    }
    float since(int event) const {
        return static_cast<float>(ticks - event) / 60.F;
    }
    float seconds() const {
        return since(0);
    }
    static float ease(float u) {
        u = std::clamp(u, 0.F, 1.F);
        return u * u * (3 - 2 * u);
    }
    bool exterior() const {
        return (since(hit) >= -.7F && since(hit) < 2.F) || jumped >= 0 || ticks >= plunge;
    }
    birch::Vec3 hull() const {
        const float fall = std::clamp(since(hit) / 13.F, 0.F, 1.F);
        const float rise = std::min(seconds(), 10.F);
        return {80 + 29 * fall, 1100 + 8 * rise - 620 * fall * fall, -110 - 10 * rise + 67 * fall};
    }
    birch::Vec3 interceptor() const {
        const float arrival = 1 - ease(since(warp) / .7F);
        return hull() + birch::Vec3{230 + 920 * arrival - 8 * since(warp), 52 + 150 * arrival,
                                    410 + 1800 * arrival};
    }
    birch::Vec3 missile() const {
        const float u = std::clamp(since(launch) / 3.F, 0.F, 1.F);
        return interceptor() * (1 - u) + (hull() + birch::Vec3{11, 5, 6}) * u +
               birch::Vec3{0, 52 * u * (1 - u) - 8 * (1 - u), -22 * (1 - u)};
    }
    float boarding() const {
        return boarded < 0 ? 0.F : ease(since(boarded) / .85F);
    }
    birch::Vec3 titan() const {
        const float age = since(jumped);
        const float separation = 1 - std::exp(-age * 2.4F);
        const float brake = ease((since(impact) + 1.5F) / 2.8F);
        const auto p = hull();
        return {std::lerp(p.x - 7, landing.x, separation),
                std::lerp(p.y + 2 + 14 * separation + 28 * brake, landing.y, brake),
                std::lerp(p.z - 3, landing.z, brake) + 9 * separation * (1 - brake)};
    }
    birch::CameraView camera(float fov) const {
        using birch::Vec3;
        const auto p = hull();
        if (exterior()) {
            if (ticks < bay) {
                const float a = since(hit);
                const float shake = a < 0 ? 0 : 1.3F * std::sin(a * 48) * std::exp(-a * 2);
                const float approach = ease(-a / .7F);
                return {p + Vec3{-44 - 32 * approach, 20 + 16 * approach + shake, 33 + 36 * approach},
                        p + Vec3{5 + 22 * approach, 6 + 12 * approach, 5 + 50 * approach}, 62, 14000};
            }
            const float after = std::max(0.F, since(impact));
            const float shake = .72F * std::sin(after * 41) * std::exp(-after * 3);
            const auto pilot = jumped < 0 ? p : titan();
            const auto focus = pilot + (p - pilot) * (.42F * (1 - ease(after))) + Vec3{0, 4, 0};
            const float wide = jumped < 0 ? 1 : ease(since(jumped)) * (1 - ease(after));
            return {focus + Vec3{-10 - 15 * wide, 8 + 11 * wide + shake, 2 + 27 * wide}, focus, 60,
                    14000};
        }
        const float pan = ease((seconds() - 1) / 2.2F);
        const float turn = ease(since(hit) - 2);
        const float angle = std::lerp(.47F * pan, 3.141593F, turn);
        const float u = boarding();
        const auto eye = p + Vec3{0, 1.7F + 4.1F * u, 4 + 2.8F * pan * (1 - turn) - 10 * u};
        const float tilt = std::lerp(-.18F + .27F * pan, .16F, turn) - .18F * u;
        const float zoom = pan * (1 - turn);
        birch::CameraView view{eye, eye + Vec3{std::sin(angle), tilt, std::cos(angle)},
                               std::lerp(fov, 43.F, zoom), 14000};
        if (ticks >= hit)
            view.roll = .12F * std::sin(seconds() * 3) + .2F * std::sin(turn * 24) * (1 - turn);
        return view;
    }
};
} // namespace bittitan
