std::string_view award_name(AwardSource source) {
    switch (source) {
    case AwardSource::piston:
        return "Piston";
    case AwardSource::grunt:
        return "Grunt";
    case AwardSource::pilot:
        return "Pilot";
    case AwardSource::titan:
        return "Titan";
    case AwardSource::capture:
        return "Capture";
    case AwardSource::drone:
        return "Drone";
    case AwardSource::transport:
        return "Transport";
    case AwardSource::assist:
        return "Assist";
    case AwardSource::strike:
        return "Strike";
    default:
        return "Elimination";
    }
}

// The score has its own 32-unit cap height. A slimmer plus and short flagged
// one keep adjacent digits close without changing the spacing of the ledger.
float score_advance(char c) {
    return c == '1' ? 17.F : c == '+' ? 38.F : 40.F;
}

void score_digits(DrawList &d, std::string_view value, float x, float y, float unit, Color ink) {
    const auto path = [&](std::initializer_list<Vec3> nodes) {
        const std::span points(nodes.begin(), nodes.size());
        const auto perpendicular = [](Vec3 a, Vec3 b) {
            return normalized(Vec3{a.y - b.y, b.x - a.x, 0});
        };
        const bool loop = points.front() == points.back();
        Vec3 incoming = loop ? perpendicular(points[points.size() - 2], points.front()) : Vec3{};
        Vec3 a{}, b{};
        for (size_t i = 0; i < points.size(); ++i) {
            const Vec3 p = points[i];
            const Vec3 outgoing = i + 1 < points.size() ? perpendicular(p, points[i + 1])
                                  : loop                ? perpendicular(points[0], points[1])
                                                        : Vec3{};
            const auto edge =
                (incoming + outgoing) * (3.F * unit / (1.F + dot(incoming, outgoing)));
            const auto center = Vec3{x, y, 0} + p * unit;
            if (i) {
                tri(d, a, b, center - edge, ink);
                tri(d, a, center - edge, center + edge, ink);
            }
            a = center + edge;
            b = center - edge;
            incoming = outgoing;
        }
    };
    for (const char c : value) {
        switch (c) {
        case '+':
            d.rect(x, y + 14 * unit, 34 * unit, 4 * unit, ink);
            d.rect(x + 15 * unit, y - unit, 4 * unit, 15 * unit, ink);
            d.rect(x + 15 * unit, y + 18 * unit, 4 * unit, 15 * unit, ink);
            break;
        case '1':
            path({{1, 5}, {10, 3.5F}, {10, 32}});
            break;
        case '0':
            path({{6, 3},
                  {30, 3},
                  {32, 4},
                  {33, 6},
                  {33, 26},
                  {32, 28},
                  {30, 29},
                  {6, 29},
                  {4, 28},
                  {3, 26},
                  {3, 6},
                  {4, 4},
                  {6, 3}});
            break;
        case '2':
            path({{1, 4},
                  {9, 3},
                  {26, 3},
                  {30, 4},
                  {33, 7},
                  {33, 11},
                  {31, 14},
                  {26, 16},
                  {10, 18},
                  {5, 20},
                  {3, 23},
                  {3, 29},
                  {36, 29}});
            break;
        case '3':
            path({{1, 4},
                  {8, 3},
                  {26, 3},
                  {31, 4},
                  {33, 7},
                  {33, 11},
                  {31, 14},
                  {27, 16},
                  {31, 18},
                  {33, 21},
                  {33, 25},
                  {31, 28},
                  {26, 29},
                  {8, 29},
                  {1, 28}});
            path({{8, 16}, {27, 16}});
            break;
        case '4':
            path({{26, 32}, {26, 3}, {22, 3}, {3, 20}, {3, 21}, {36, 21}});
            break;
        case '5':
            path({{34, 3},
                  {5, 3},
                  {4, 14},
                  {23, 14},
                  {28, 15},
                  {32, 18},
                  {33, 21},
                  {33, 24},
                  {31, 27},
                  {26, 29},
                  {10, 29},
                  {2, 28}});
            break;
        case '6':
            path({{34, 4},
                  {27, 3},
                  {11, 3},
                  {6, 5},
                  {3, 10},
                  {3, 25},
                  {5, 28},
                  {9, 29},
                  {27, 29},
                  {31, 28},
                  {33, 25},
                  {33, 19},
                  {31, 16},
                  {27, 15},
                  {3, 15}});
            break;
        case '7':
            path({{0, 3}, {33, 3}, {33, 5}, {13, 31}});
            break;
        case '8':
            path({{7, 16},  {4, 14},  {3, 11},  {3, 7},   {4, 4},   {8, 3},   {28, 3},  {32, 4},
                  {33, 7},  {33, 11}, {32, 14}, {29, 16}, {32, 18}, {33, 21}, {33, 25}, {32, 28},
                  {28, 29}, {8, 29},  {4, 28},  {3, 25},  {3, 21},  {4, 18},  {7, 16}});
            path({{7, 16}, {29, 16}});
            break;
        case '9':
            path({{2, 28},
                  {9, 29},
                  {25, 29},
                  {30, 27},
                  {33, 22},
                  {33, 7},
                  {31, 4},
                  {27, 3},
                  {9, 3},
                  {5, 4},
                  {3, 7},
                  {3, 13},
                  {5, 16},
                  {9, 17},
                  {33, 17}});
            break;
        }
        x += score_advance(c) * unit;
    }
}

// Sample the impact, brief undershoot and recovery at the simulation tick.
// Only the number moves. The baseline of every contribution stays fixed.
float award_bounce(int age) {
    constexpr std::array curve{1.16F, 1.33F, 1.43F, 1.38F, 1.26F, 1.12F, 1.02F, .96F, .98F, 1.01F};
    return age < int(curve.size()) ? curve[age] : 1.F;
}

void draw_awards(DrawList &d, float cx, float cy, float hudScale, const Game &g) {
    const auto &recent = g.player().awards;
    const auto &last = recent.front();
    const int age = g.tick() - last.tick;
    if (!last.points || age < 0 || age >= Award::lifetime)
        return;

    const float alpha = std::min(1.F, (Award::lifetime - age) / 20.F);
    const float left = std::round((cx + 46.F) * hudScale);
    const float middle = std::round((cy - 24.F) * hudScale);
    const float small = std::max(8.F, std::round(9.F * hudScale)) / 5.F;
    const float cell = small * 5.F;
    const float row = std::round(1.85F * cell);
    const float base = .75F * hudScale;
    const float line = middle + std::round(3.F * cell);
    const auto style = d.text_style;
    d.text_style = DrawList::TextStyle::sharpMono;
    const auto start = d.vertices.size();
    const auto number = "+" + std::to_string(last.total);
    float units = 0;
    for (char c : number)
        units += score_advance(c);

    const auto draw = [&](const std::string &text, float x, float y, float size, Color ink) {
        d.text(x + 1, y - 4.5F * size + 1, text, size, {.012F, .01F, .008F, alpha});
        d.text(x, y - 4.5F * size, text, size, ink);
    };
    float punch = 0.F;
    if (last.chain && age < HitPulses::lifetime) {
        const auto &hits = g.player().hits;
        for (size_t i = 0; i < hits.ticks.size(); ++i)
            if (hits.ticks[i] == last.tick && hits.kinds[i] == HitKind::headshot)
                punch = std::min(1.F, (HitPulses::lifetime - age) / 6.F);
    }
    const float size = base * (award_bounce(age) + .18F * punch);
    const float x = left + (base - size) * units * .5F;
    const float top = middle - 16.F * size;
    const float drop = std::max(1.F, std::round(1.6F * hudScale));
    const Color yellow{1.F, .86F, 0.F, alpha};
    score_digits(d, number, x + drop * .5F, top + drop, size, {.035F, .022F, .01F, .88F * alpha});
    score_digits(d, number, x, top, size, yellow);
    if (last.totalXP) {
        const auto xp = "+" + std::to_string(last.totalXP) + " XP";
        draw(xp, left + units * base * (1.22F + .09F * punch) + cell, middle,
             small * (1.F + .24F * punch), blend({.91F, .94F, .99F, alpha}, yellow, punch));
    }

    // The newest kill owns the streak line, even if a capture followed it.
    const auto kill = std::ranges::find_if(recent, [](const Award &a) { return a.chain > 0; });
    const bool streak = kill != recent.end() && kill->chain >= 2;
    if (streak) {
        const auto tag = kill->chain == 2   ? "Double Kill"
                         : kill->chain == 3 ? "Triple Kill"
                                            : "Multi Kill x" + std::to_string(kill->chain);
        draw(tag, left + 2.F * cell, line, small, yellow);
    }

    int slot = 0;
    for (auto it = recent.rbegin(); it != recent.rend(); ++it) {
        if (!it->points)
            continue;
        const float column = left + (slot / 3) * 17.F * cell;
        const float y = line + (slot % 3 + int(streak)) * row;
        ++slot;
        const auto amount = "+" + std::to_string(it->points);
        const auto name = std::string(award_name(it->source));
        draw(amount, column + 5.F * cell - d.text_width(amount, small), y, small,
             {.98F, .98F, .98F, alpha});
        draw(name, column + 6.F * cell, y, small, {.84F, .88F, .93F, alpha});
    }

    // The enclosing HUD applies its scale once after layout. Snap every glyph
    // corner in device pixels, including the intermediate bounce frames.
    for (auto &v : std::span(d.vertices).subspan(start)) {
        v.position.x = std::round(v.position.x) / hudScale;
        v.position.y = std::round(v.position.y) / hudScale;
    }
    d.text_style = style;
}
