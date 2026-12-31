void draw_breakers(DrawList &scene, const Game &game) {
    const auto &arena = game.mission();
    const auto &bombs = game.match().bombs;
    for (int i = 0; i < int(breakers::sites.size()); ++i) {
        if (!bombs.active(i))
            continue;
        const auto center = breakers::sites[i];
        const auto &s = bombs.sites[i];
        // A recessed socket stays clear of pilot sightlines. Leave the scorched
        // plate in place after the cassette and its perimeter lights are gone.
        brick(scene, center + Vec3{0, .035F, 0}, {1.9F, .07F, 1.38F}, rubber);
        if (s.destroyed) {
            for (float side : {-1.F, 1.F})
                strut(scene, center + Vec3{-.84F, .09F, side * .53F},
                      center + Vec3{.84F, .09F, -side * .53F}, .1F, .04F, iron);
            continue;
        }
        const auto color = siteColors[i];
        const int period = breakers::beep_interval(s.fuse);
        const bool flashing = s.fuse && s.fuse % period < period / 2;
        const Color light = flashing ? Color{1.F, .105F, .025F} : color;
        objective_ring(scene, arena, center - Vec3{0, .102F, 0}, breakers::useRadius, light);
        const auto base = center + Vec3{0, .12F, 0};
        brick(scene, base, {1.45F, .1F, .98F}, iron);
        for (float side : {-1.F, 1.F}) {
            const auto rail = base + Vec3{side * .8F, 0, 0};
            brick(scene, rail, {.21F, .23F, 1.2F}, steel);
            brick(scene, rail + Vec3{0, .12F, 0}, {.11F, .02F, 1.04F}, light, true);
            brick(scene, base + Vec3{0, 0, side * .51F}, {1.3F, .065F, .04F}, light, true);
        }
        charge_case(scene, base + Vec3{0, .05F, 0}, light, s.fuse, s.hold, breakers::fuseTicks,
                    breakers::plantTicks);
    }
}
