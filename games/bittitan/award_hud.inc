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
    const float line = middle + std::round(4.25F * cell);
    const auto style = d.text_style;
    d.text_style = DrawList::TextStyle::personal;
    const auto start = d.vertices.size();
    const auto number = "+" + std::to_string(last.total);
    // Match the previous 32-unit cap height using the same mono face as XP.
    constexpr float scoreScale = 5.5F;
    const float units = d.text_width(number, scoreScale);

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
    const float font = scoreScale * size;
    const float top = middle - 4.25F * font;
    const float drop = std::max(1.F, std::round(1.6F * hudScale));
    const Color yellow{1.F, .86F, 0.F, alpha};
    d.text(x + drop * .5F, top + drop, number, font, {.035F, .022F, .01F, .88F * alpha});
    d.text(x, top, number, font, yellow);
    if (last.totalXP) {
        const auto xp = "+" + std::to_string(last.totalXP) + " XP";
        draw(xp, left + units * base * (1.22F + .09F * punch) + cell, middle,
             small * (1.F + .24F * punch), blend({.91F, .94F, .99F, alpha}, yellow, punch));
    }

    d.text_style = DrawList::TextStyle::sharpMono;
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
