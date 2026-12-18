// Original fixed-pitch score lettering. Both sizes share an 8 by 12 stroke grid
// so a personal font or a filtered atlas can't change the spacing or soften the pop.
void award_text(DrawList &d, std::string_view value, float x, float y, float unit, float advance,
                float thickness, Color ink) {
    const auto stroke = [&](std::initializer_list<Vec3> points) {
        const auto path = std::span(points.begin(), points.size());
        const auto normal = [](Vec3 a, Vec3 b) {
            return normalized(Vec3{a.y - b.y, b.x - a.x, 0});
        };
        const bool closed = path.front() == path.back();
        auto before = closed ? normal(path[path.size() - 2], path.front()) : Vec3{};
        const auto end = closed ? normal(path.front(), path[1]) : Vec3{};
        Vec3 left{}, right{};
        for (size_t i = 0; i < path.size(); ++i) {
            const auto p = path[i];
            const auto after = i + 1 < path.size() ? normal(p, path[i + 1]) : end;
            // Join the two edges at their intersection so the counters stay open.
            const auto edge = (before + after) * (.5F * thickness / (1.F + dot(before, after)));
            const auto center = Vec3{x, y, 0} + p * unit;
            const auto a = center + edge, b = center - edge;
            if (i) {
                tri(d, left, right, b, ink);
                tri(d, left, b, a, ink);
            }
            left = a;
            right = b;
            before = after;
        }
    };
    // Butt the strokes together so their opacity doesn't double during the fade.
    const float half = .5F * thickness / unit;
    for (char c : value) {
        switch (c) {
        case '+':
            stroke({{-1, 6}, {9, 6}});
            stroke({{4, 1}, {4, 6 - half}});
            stroke({{4, 6 + half}, {4, 11}});
            break;
        case 'O':
        case '0':
            stroke({{2, 0}, {6, 0}, {8, 2}, {8, 10}, {6, 12}, {2, 12}, {0, 10}, {0, 2}, {2, 0}});
            break;
        case '1':
            stroke({{0, 3}, {4, 0}, {5, 0}, {5, 12 - half}});
            stroke({{0, 12}, {9, 12}});
            break;
        case '2':
            stroke({{0, 3}, {0, 2}, {2, 0}, {6, 0}, {8, 2}, {8, 4}, {0, 11}, {0, 12}, {9, 12}});
            break;
        case '3':
            stroke({{-1, 0}, {6, 0}, {8, 2}, {8, 4}, {6, 6}, {2, 6}});
            stroke({{6, 6}, {8, 8}, {8, 10}, {6, 12}, {-1, 12}});
            break;
        case '4':
            stroke({{7, 13}, {7, 0}, {6, 0}, {0, 8}, {0, 9}, {10, 9}});
            break;
        case '5':
            stroke({{9, 0}, {0, 0}, {0, 6}, {6, 6}, {8, 8}, {8, 10}, {6, 12}, {-1, 12}});
            break;
        case '6':
            stroke({{8, 0},
                    {2, 0},
                    {0, 2},
                    {0, 10},
                    {2, 12},
                    {6, 12},
                    {8, 10},
                    {8, 8},
                    {6, 6},
                    {0, 6}});
            break;
        case '7':
            stroke({{-1, 0}, {8, 0}, {8, 1}, {2, 13}});
            break;
        case '8':
            for (float top : {0.F, 6.F})
                stroke({{2, top},
                        {6, top},
                        {8, top + 2},
                        {8, top + 4},
                        {6, top + 6},
                        {2, top + 6},
                        {0, top + 4},
                        {0, top + 2},
                        {2, top}});
            break;
        case '9':
            stroke({{0, 12},
                    {6, 12},
                    {8, 10},
                    {8, 2},
                    {6, 0},
                    {2, 0},
                    {0, 2},
                    {0, 4},
                    {2, 6},
                    {8, 6}});
            break;
        case 'A':
            stroke({{0, 13}, {0, 4}, {3, 0}, {5, 0}, {8, 4}, {8, 13}});
            stroke({{0, 7}, {8, 7}});
            break;
        case 'D':
            stroke({{0, 0}, {5, 0}, {8, 3}, {8, 9}, {5, 12}, {0, 12}, {0, 0}});
            break;
        case 'E':
        case 'L':
            stroke({{0, -1}, {0, 12}, {9, 12}});
            if (c == 'E') {
                stroke({{0, 0}, {9, 0}});
                stroke({{0, 6}, {7, 6}});
            }
            break;
        case 'I':
        case 'T':
            stroke({{-1, 0}, {9, 0}});
            stroke({{4, 0}, {4, 13}});
            if (c == 'I')
                stroke({{0, 12}, {8, 12}});
            break;
        case 'N':
            stroke({{0, 13}, {0, -1}});
            stroke({{0, 0}, {8, 12}});
            stroke({{8, 13}, {8, -1}});
            break;
        case 'P':
        case 'R':
            stroke({{0, 13}, {0, 0}, {6, 0}, {8, 2}, {8, 5}, {6, 7}, {0, 7}});
            if (c == 'R')
                stroke({{4, 7}, {8, 13}});
            break;
        case 'S':
            stroke({{9, 0},
                    {2, 0},
                    {0, 2},
                    {0, 4},
                    {2, 6},
                    {6, 6},
                    {8, 8},
                    {8, 10},
                    {6, 12},
                    {-1, 12}});
            break;
        case 'U':
            stroke({{0, -1}, {0, 10}, {2, 12}, {6, 12}, {8, 10}, {8, -1}});
            break;
        case 'Z':
            stroke({{-1, 0}, {8, 0}, {8, 1}, {0, 11}, {0, 12}, {9, 12}});
            break;
        }
        x += advance;
    }
}

void draw_awards(DrawList &d, float cx, float cy, float hudScale, const Game &g) {
    const int duration = g.domination() ? 120 : 68;
    float y = cy - 20.F;
    for (const auto &award : g.player().awards) {
        const int age = g.tick() - award.tick;
        if (award.points <= 0 || age < 0 || age >= duration)
            continue;

        // Two ticks to punch out, seven to settle. Keep the first frame large
        // enough to read even when a client coalesces several simulation ticks.
        const float t = std::clamp((age - 2) / 7.F, 0.F, 1.F);
        const float pop = age < 2 ? .5F + .25F * age : (1.F - t) * (1.F - t);
        const float alpha = std::min(1.F, (duration - age) / 20.F);
        const auto value = "+" + std::to_string(award.points);
        const float cells = static_cast<float>(value.size());
        const float base = 1.32F * hudScale;
        const float unit = base * (1.F + .41F * pop);
        const float advance = std::round(13.5F * unit);
        const float thickness = std::max(1.F, std::round(3.F * unit));
        const float restWidth = cells * std::round(13.5F * base);
        const float center = (cx + 46.F) * hudScale + restWidth * .5F;
        const float x = center - (cells - 1.F) * advance * .5F - 4.F * unit;
        const float top = y * hudScale - 6.F * unit;
        const float rim = std::max(1.F, std::round(hudScale * .8F));
        const Color shadow{.055F, .035F, .01F, alpha * .9F};
        const float flash = std::max(0.F, 1.F - age / 7.F);
        const Color gold{1.F, .84F + .13F * flash, .07F + .43F * flash, alpha};
        const auto start = d.vertices.size();
        award_text(d, value, x, top + rim, unit, advance, thickness + 2 * rim, shadow);
        award_text(d, value, x, top, unit, advance, thickness, gold);

        // Let the caption appear in its final position as the number contracts.
        if (age >= 4) {
            const auto name = award.points == 10 ? "TITAN"
                              : g.domination()   ? "POINTS"
                                                 : "NEUTRALIZED";
            const float label = std::round(center + restWidth * .5F + 7.F * hudScale);
            const float small = std::max(.60F, .66F * hudScale);
            const float pitch = std::round(13.F * small);
            const float stem = std::round(2.2F * small);
            const float labelTop = y * hudScale - 6.F * small;
            const float reveal = std::min(1.F, (age - 3) / 4.F);
            Color labelShadow = shadow;
            labelShadow.a *= reveal;
            award_text(d, name, label + rim, labelTop + rim, small, pitch, stem, labelShadow);
            award_text(d, name, label, labelTop, small, pitch, stem,
                       {1.F, .93F, .64F, alpha * reveal});
        }
        // The rest of the HUD is scaled once after layout. Quantize here in
        // physical pixels so even the in-between sizes have sharp, even stems.
        for (auto &v : std::span(d.vertices).subspan(start)) {
            v.position.x = std::round(v.position.x) / hudScale;
            v.position.y = std::round(v.position.y) / hudScale;
        }
        y -= 34.F;
    }
}
