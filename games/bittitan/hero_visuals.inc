// Nine-pixel glyphs keep the same footprint in the 800 x 600 layout.
using PilotGlyph = std::array<unsigned, 9>;
constexpr PilotGlyph grappleIcon{0x038, 0x028, 0x038, 0x010, 0x010, 0x092, 0x1d7, 0x0fe, 0x038};
constexpr std::array<PilotGlyph, int(Hero::count)> heroIcons{{
    {0x038, 0x038, 0x038, 0x1ff, 0x1ff, 0x1ff, 0x038, 0x038, 0x038}, // Stim
    {0x038, 0x07c, 0x0fe, 0x0fe, 0x0aa, 0x0fe, 0x0fe, 0x1ff, 0x144}, // Cloak
    {0x044, 0x082, 0x129, 0x145, 0x155, 0x145, 0x129, 0x082, 0x044}, // Echo
    {0x0ee, 0x0aa, 0x0ee, 0x000, 0x0ee, 0x1ef, 0x1ef, 0x1ef, 0x0aa}, // Split
    {0x010, 0x018, 0x058, 0x07a, 0x07e, 0x0fe, 0x0ee, 0x0c6, 0x07c}, // Flame
    {0x045, 0x08a, 0x134, 0x14d, 0x111, 0x065, 0x059, 0x0a2, 0x140}, // Jammer
}};
void pilot_icon(DrawList &d, float x, float y, const PilotGlyph &glyph, Color color) {
    for (int row = 0; row < 9; ++row)
        for (int column = 0; column < 9; ++column)
            if (glyph[row] & (256u >> column))
                d.rect(x + 2 * column, y + 2 * row, 2, 2, color);
}

void hero_meter(DrawList &d, const Game &game, float x, float y, float width) {
    const int seat = game.local_pilot();
    const auto choice = game.hero(seat);
    const auto &state = game.ability(seat);
    const auto &p = game.player();
    const bool jam = p.jamUntil > game.tick() && heroes[int(choice)].electronic;
    const bool blocked = jam || (choice == Hero::doc && p.armor >= frame(Chassis::pilot).armor);
    const int wait = std::max(0, state.readyAt - game.tick());
    const float fraction = 1.F - float(wait) / std::max(1, state.recharge);
    const auto tint = jam       ? Color{1.F, .35F, .18F, 1}
                      : blocked ? Color{.51F, .63F, .68F, 1}
                      : wait    ? Color{.37F, .84F, .95F, 1}
                                : Color{.42F, 1.F, .85F, 1};
    birch::ui::glass_card(d, x, y, width, 31);
    pilot_icon(d, x + 10, y + 6, heroIcons[int(choice)], wait && !jam ? paper : tint);
    const float span = width - 48.F;
    birch::ui::hud_rounded_fill(d, x + 37, y + 12, span, 7, 2, {.24F, .32F, .38F, 1});
    if (fraction > .01F)
        birch::ui::hud_rounded_fill(d, x + 37, y + 12, span * fraction, 7, 2, tint);
    if (jam)
        for (int k = 4; k < int(span); k += 9)
            d.rect(x + 37 + k, y + 12, 3, 7, rubber);
}

bool using_torch(const Game &game, const Player &p) {
    return game.hero_mode() && p.chassis == Chassis::pilot && p.actor <= DominationMatch::seats &&
           game.hero(p.actor) == Hero::pyro && game.ability(p.actor).activeUntil > game.tick();
}

void hero_effects(DrawList &alpha, const Game &game, const Player &p,
                  const birch::CameraView &camera, bool local) {
    if (p.armor <= 0)
        return;
    const int tick = game.tick();
    if (!local && p.burnUntil > tick)
        smoke_column(alpha, p.feet + Vec3{0, .5F, 0}, {.1F, 1.2F, 0}, tick, 8, .34F,
                     {1, .38F, .02F, 1}, true);
    if (!local && p.jamUntil > tick) {
        const auto cap = p.feet + Vec3{0, frame(p.chassis).height * .8F, 0};
        for (int k = 0; k < 5; ++k) {
            const float a = tick * .17F + k * 1.26F;
            brick(alpha, cap + Vec3{.47F * std::cos(a), .26F * std::sin(a * 3), .47F * std::sin(a)},
                  {.16F, .045F, .08F}, {.34F, .92F, 1.F, .82F}, true);
        }
    }
    if (!using_torch(game, p) || !p.muzzleFlash)
        return;
    const auto axis = local ? normalized(camera.target - camera.eye)
                            : Vec3{std::sin(p.yaw) * std::cos(p.pitch), std::sin(p.pitch),
                                   -std::cos(p.yaw) * std::cos(p.pitch)};
    const auto across = normalized(cross(Vec3{0, 1, 0}, axis));
    const auto start =
        local ? camera.eye + across * .26F + Vec3{0, -.19F, 0} : p.feet + Vec3{0, 1.4F, 0};
    const auto wall = game.mission().physics().raycast(start, axis * 12.F);
    const float extent = wall ? 12.F * wall->fraction : 12.F;
    for (int k = 0; k < 54; ++k) {
        const float t = ((k * 17 + tick * 3) % 54) / 54.F;
        const float along = .78F + 11.F * t;
        if (along >= extent)
            continue;
        const float angle = k * 2.4F + tick * .09F;
        const float r = .07F + .54F * t;
        const auto at = start + axis * along + across * (t * 1.2F * std::sin(angle)) +
                        Vec3{0, t * (std::cos(angle) + .58F), 0};
        brick(alpha, at, {r, r * 1.2F, r}, {1.F, .73F - .62F * t, .06F, .78F - .51F * t}, true);
    }
}
