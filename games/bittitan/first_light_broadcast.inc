// Broadcast graphics are part of the programme. They are drawn only after
// the exterior shot fades and never over the player's controls.
namespace broadcast {
void graphics(DrawList &d, const StationReport &report, int width, int height) {
    if (width <= 0 || height <= 0)
        return;
    const float scale = std::min(width / 1040.F, height / 720.F);
    const float w = width / scale, h = height / scale;
    const float left = w * .052F, span = w - left * 2;
    const CardGroup screen{d};
    const auto old = d.text_style;
    const int tick = report.tick;
    const auto smooth = [](float f) {
        const float k = std::clamp(f, 0.F, 1.F);
        return k * k * (3 - 2 * k);
    };
    constexpr Color white{.98F, .985F, 1}, ink{.027F, .057F, .122F}, red{.79F, .038F, .091F};
    const auto label = [&](float x, float y, const std::string &text, float size, Color color,
                           float space, bool mono = false) {
        d.text_style = mono ? DrawList::TextStyle::personal : DrawList::TextStyle::modern;
        const float font = std::min(size, space / std::max(.1F, d.text_width(text, 1.F)));
        d.text(x, y - font * 4.4F, text, font, color);
    };
    if (tick < 78) {
        const float slide = smooth((tick - 50) / 26.F) * (w + 42);
        d.rect(slide, 0, w, h, ink);
        d.rect(slide - 26, 0, 26, h, red);
        const float rise = 1 - smooth((tick - 11) / 18.F);
        const float x = slide + w * .5F - 263;
        d.rect(x, h * .5F - 46, 159, 92, red);
        label(x + 12, h * .5F - 4, "MNN", 8.4F, white, 136);
        label(x + 182, h * .5F - 22 + rise * 18, "MARS NEWS NETWORK", 2.28F, {.67F, .81F, .94F},
              350, true);
        label(x + 180, h * .5F + 11 + rise * 18, "SPECIAL REPORT", 5.75F, white, 350);
        d.rect(x, h * .5F + 65, 530 * smooth((tick - 7) / 41.F), 3, red);
        d.rect(0, 0, w, h, {0, 0, 0, 1 - smooth((tick - 5) / 21.F)});
    } else {
        const bool declared = tick >= StationReport::war;
        const bool taken = tick >= StationReport::occupation;
        const float y = h - 130.F + (1 - smooth((tick - 78) / 22.F)) * 174.F;
        const std::string headline = declared ? "MARS AND EARTH AT WAR"
                                     : taken  ? "EARTH FORCES TAKE CENTRAL STATION"
                                              : "EARTH ATTACKS HEAVENFALL";
        const std::string detail =
            declared ? "Colonial governor confirms outbreak of war"
            : taken  ? "Martian garrison withdraws from the transit hub"
                     : "Missiles strike the orbital station during the morning commute";
        d.rect(left, y - 32, 196, 33, red);
        label(left + 14, y - 17, "BREAKING NEWS", 2.44F, white, 170);
        d.rect(left, y, span, 62, white);
        d.rect(left, y, 135, 62, red);
        label(left + 14, y + 28, "MNN", 6.4F, white, 106);
        label(left + 156, y + 28, headline, 5.4F, ink, span - 175);
        d.rect(left, y + 62, span, 36, ink);
        label(left + 16, y + 79, detail, 2.6F, white, span - 34);
        // Keep the station recording distinct from the live studio return.
        const std::string feed = report.recording() ? "CENTRAL   /   EARLIER"
                                 : report.field()   ? "HEAVENFALL   /   ORBIT"
                                                    : "MARS   /   LIVE";
        d.text_style = DrawList::TextStyle::personal;
        const auto tag = d.text_width(feed, 1.96F) + 28;
        d.rect(left, 34, tag, 32, {.023F, .04F, .092F, .88F});
        d.rect(left, 34, 5, 32, report.recording() ? white : red);
        label(left + 15, 49, feed, 1.96F, white, tag - 25, true);
        if (tick > StationReport::end - 37)
            d.rect(0, 0, w, h, {0, 0, 0, smooth((tick - StationReport::end + 37) / 37.F)});
    }
    d.text_style = old;
    screen.scale_from(0, 0, scale);
}

birch::CameraView field_camera(const StationReport &r) {
    if (r.recording())
        return {{-16.F, 17.5F, 9.F}, {-14.5F, 11.5F, 37.F}, 59.F, 1500.F};
    const float t = (r.tick - StationReport::occupation) / 60.F;
    return {{-55 + t * 1.73F, 7.75F + .18F * t, 9.1F}, {-9, 8.7F, 17.3F}, 51.F - 1.22F * t, 1500.F};
}

void occupation(DrawList &scene, const StationReport &r) {
    const float time = (r.tick - StationReport::occupation) / 60.F;
    for (const auto at : {Vec3{-18, .08F, 16}, Vec3{4, .08F, 7}}) {
        WalkerPose pose{};
        pose.advance(at, -1.57F, frame(Chassis::heavy).height, {}, true);
        mech(scene, Chassis::heavy, at, -1.57F, pose, 0, 0, 0, true, .18F * std::sin(time + at.x));
    }
    for (int i = 0; i < 7; ++i) {
        Defender guard;
        guard.feet = {-22.F + 2.18F * i - time * 1.6F, .07F, 11.F + (i % 3) * 1.47F};
        guard.stride = time * 1.6F + i;
        guard.yaw = -1.57F;
        guard.height = 1.79F;
        soldier(scene, guard, InfantryRole::grunt, false);
    }
}
} // namespace broadcast
