#pragma once
#include "birch/render.hpp"
#include "patrons.hpp"

namespace casino {
struct Brawl;
struct Scene {
    birch::DrawList neon, glow;
    Scene(birch::Renderer &renderer, const Floor &floor);
    void draw(birch::Renderer &renderer, const birch::CameraView &view, const birch::DrawList &ui,
              float seconds, bool vip, const Patrons &patrons, const Brawl &fight,
              const CasinoGoons &goons);
};
birch::CameraView camera(Vec3 eye, Vec3 aim);
} // namespace casino
