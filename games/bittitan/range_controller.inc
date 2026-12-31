void seven_segments(DrawList &model, Vec3 center, int digit, float unit, float side, Color lit,
                    Color dim) {
    constexpr int mask[]{63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
    constexpr Vec3 bars[]{{0, 2, 0}, {-1, 1, 0}, {-1, -1, 0}, {0, -2, 0},
                          {1, -1, 0}, {1, 1, 0}, {0, 0, 0}};
    for (int j = 0; j < 7; ++j) {
        const auto offset = bars[j];
        const bool on = digit >= 0 && (mask[digit] & (1 << j));
        const Vec3 size = offset.x ? Vec3{.39F, 1.6F, .18F} : Vec3{1.7F, .39F, .18F};
        brick(model, center + Vec3{offset.x * side, offset.y, 0} * unit, size * unit,
              on ? lit : dim, on);
    }
}

struct ControllerPose {
    int lift{}, ticks{}, duration{};
    bool disarming{};
};

ControllerPose controller_pose(const Game &game) {
    if (game.firing_range()) {
        const auto &b = game.bomb_drill();
        return {b.lift, b.displayTicks, b.action_ticks(), b.disarming};
    }
    const auto &m = game.match();
    if (m.demolition() && m.live() && !m.bombs.intermission)
        for (const auto &s : m.bombs.sites)
            if (s.user == m.local && s.hold)
                return {std::min(s.hold, breakers::raiseTicks), s.hold,
                        s.fuse ? breakers::defuseTicks : breakers::plantTicks, s.fuse > 0};
    return {};
}

// Pilot view space, in metres. The entire unit and both hands share the lift and wrist tilt.
void demolition_controller(DrawList &model, const ControllerPose &b, float bob) {
    const auto first = model.vertices.size();
    constexpr int raise = breakers::raiseTicks;
    const float t = std::clamp((float(b.lift) - 5.F) / float(raise - 5), 0.F, 1.F);
    const float lift = t * t * (3.F - 2.F * t);
    const float progress = float(b.ticks) / float(b.duration);
    const float stroke = breakers::key_strokes(b.ticks, b.duration);
    const int step = std::min(5, int(stroke));
    const float phase = stroke - step;
    const float press = std::max(0.F, 1.F - std::abs(phase - .64F) * 5.F);
    constexpr Color casing{.27F, .33F, .34F}, trim{.76F, .42F, .07F}, screen{.013F, .048F, .055F},
        glove{.115F, .14F, .15F}, cloth{.24F, .28F, .25F}, dim{.055F, .15F, .16F};
    const Color led = b.disarming ? Color{.19F, 1.F, .81F} : Color{1.F, .61F, .09F};
    // Sealed shell, shock mounts, aerial and recessed illuminated keys.
    brick(model, {}, {.425F, .212F, .062F}, casing);
    brick(model, {0, 0, -.033F}, {.401F, .194F, .015F}, iron);
    brick(model, {-.162F, .116F, .007F}, {.037F, .032F, .042F}, rubber);
    brick(model, {-.162F, .17F, .007F}, {.014F, .088F, .017F}, iron);
    brick(model, {-.162F, .211F, .007F}, {.015F, .008F, .018F}, trim);
    for (float s : {-1.F, 1.F}) {
        brick(model, {s * .207F, 0, 0}, {.048F, .18F, .084F}, rubber);
        for (float k : {-1.F, 1.F}) {
            brick(model, {s * .199F, k * .087F, 0}, {.058F, .051F, .094F}, rubber);
            brick(model, {s * .199F, k * .087F, -.05F}, {.031F, .016F, .008F}, trim);
            brick(model, {s * .164F, k * .083F, -.043F}, {.009F, .009F, .006F}, steel);
        }
        for (int i = -2; i <= 2; ++i)
            brick(model, {s * .213F, i * .022F, -.043F}, {.035F, .009F, .007F}, iron);
    }
    brick(model, {-.058F, 0, -.043F}, {.203F, .16F, .015F}, rubber);
    brick(model, {-.058F, 0, -.052F}, {.188F, .145F, .008F}, screen, true);
    // Three digits and a segmented gauge read the same fixed ticks as the interaction.
    const int percent = 100 * b.ticks / b.duration;
    for (int i = 0; i < 3; ++i) {
        const int value = percent / (i == 0 ? 100 : i == 1 ? 10 : 1) % 10;
        const auto center = Vec3{-.12F + .052F * i, .004F, -.058F};
        seven_segments(model, center, value, .017F, -1.F, led, dim);
    }
    for (int i = 0; i < 12; ++i) {
        const bool on = i + 1 <= progress * 12.F;
        brick(model, {-.135F + i * .014F, -.051F, -.058F}, {.01F, .013F, .002F},
              on ? led : dim, true);
    }
    for (int i = 0; i < 5; ++i)
        brick(model, {-.139F + i * .009F, .049F + i * .001F, -.058F},
              {.006F, .005F + i * .002F, .002F}, led, true);
    brick(model, {-.016F, .052F, -.058F}, {.073F, .006F, .002F}, led, true);
    // Alternating contacts are visual beats of the hold, with a longer final confirm.
    const auto key = [](int i) { return Vec3{.081F + (i % 3) * .035F, .051F - (i / 3) * .036F, -.06F}; };
    constexpr int order[]{6, 1, 5, 0, 7, 10};
    const int active = order[b.disarming ? 5 - step : step];
    const int last = order[b.disarming ? 5 - std::max(0, step - 1) : std::max(0, step - 1)];
    for (int i = 0; i < 12; ++i) {
        const auto at = key(i) + Vec3{0, 0, i == active ? .007F * press : 0};
        brick(model, at + Vec3{0, 0, .011F}, {.029F, .028F, .023F}, i == active ? trim : rubber);
        brick(model, at - Vec3{0, 0, .002F}, {.014F, .005F, .003F}, i == active ? led : steel, true);
    }
    // The left fingers wrap behind the grip. The right index lifts between key presses.
    strut(model, {-.405F, -.39F, -.25F}, {-.263F, -.105F, -.068F}, .115F, .11F, cloth);
    brick(model, {-.257F, -.091F, -.065F}, {.11F, .061F, .106F}, iron);
    brick(model, {-.248F, -.026F, -.009F}, {.083F, .117F, .118F}, glove);
    for (int i = 0; i < 4; ++i)
        brick(model, {-.232F, .034F - i * .029F, .043F}, {.074F, .025F, .045F}, rubber);
    strut(model, {-.252F, -.038F, -.058F}, {-.201F, .016F, -.073F}, .042F, .037F, glove);
    brick(model, {-.195F, .019F, -.071F}, {.039F, .044F, .032F}, rubber);
    const auto tip = lerp(key(last), key(active), std::min(1.F, phase * 2.4F)) +
                     Vec3{0, 0, -.049F + .037F * press};
    const auto knuckle = tip + Vec3{.068F, -.042F, -.062F - .017F * press};
    const auto palm = knuckle + Vec3{.052F, -.046F, -.008F};
    const auto wrist = palm + Vec3{.054F, -.069F, -.036F};
    strut(model, {.41F, -.405F, -.32F}, wrist, .111F, .107F, cloth);
    strut(model, wrist, palm, .096F, .088F, iron);
    brick(model, palm, {.11F, .09F, .088F}, glove);
    for (int i = 0; i < 3; ++i) {
        const auto joint = palm + Vec3{.025F + i * .021F, .047F - i * .013F, 0};
        strut(model, joint, joint + Vec3{-.021F, .009F, .055F}, .027F, .029F, rubber);
        brick(model, joint - Vec3{0, 0, .026F}, {.018F, .024F, .015F}, casing);
    }
    const auto bend = lerp(knuckle, tip, .56F) + Vec3{-.007F, .016F, -.009F};
    strut(model, palm, knuckle, .046F, .046F, glove);
    strut(model, knuckle, bend, .032F, .033F, glove);
    strut(model, bend, tip, .029F, .029F, rubber);
    brick(model, tip, {.027F, .028F, .026F}, glove);
    pitch_parts(model, first, {}, .18F + (1.F - lift) * .36F + press * .014F);
    transform(model, first, {-.018F, -.106F + bob - .68F * (1.F - lift), .52F + press * .004F},
              -.065F + .025F * std::sin(stroke), {1, 1, 1});
}
