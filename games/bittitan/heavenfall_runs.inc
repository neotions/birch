// One uninterrupted collision face per stretch. Keep all the inlays,
// thresholds and service lights inside the pilot's contact clearance.
enum class Skin { spillway, track, hold, crossing, arrivals };

void running_face(Block &b, Skin skin, Vec3 base, float yaw, float width, float height,
                  float depth) {
    place(b, base, yaw, 0, [&] {
        const bool water = skin == Skin::spillway, freight = skin == Skin::hold;
        const bool tramway = skin == Skin::track;
        const Color paint = water ? jade : freight ? iron : tramway ? deepBlue : bronze;
        const Color lip = water ? ivory : freight ? basalt : copper;
        const Color guide = water ? ice : freight ? apricot : tungsten;
        b.box(0, 0, -depth * .5F, width, height, depth, paint, true);
        if (!b.draw)
            return;
        // Long service lights use the same visual language as runnable
        // surfaces on the ground. All seams are drawn on the flat skin.
        const auto band = [&](float x, float y, float z, float w, float h, Color c) {
            b.panel({x, y, z}, north, w, h, c, c);
        };
        const float edge = width * .5F;
        const int bays = int(width / 2.2F);
        const float panel = width / bays;
        for (int i = 0; i < bays; ++i) {
            const float x = (i + .5F) * panel - edge;
            const auto shade = hash(i * 31 + 13);
            const Color tone = tint(paint, .92F + (shade % 9) * .02F);
            b.panel({x, .25F, .013F}, north, panel - .056F, height - .61F, tint(tone, .68F), tone);
            if (freight) {
                band(x, height - .76F, .036F, panel - .31F, .19F,
                     i % 3 ? drydock::rescue : drydock::ceramic);
                for (int k = 0; k < 5; ++k)
                    band(x, .61F + k * .167F, .033F, panel * .65F, .086F, basalt);
                for (float s : sides) {
                    band(x + s * panel * .42F, .53F, .04F, .056F, .18F, stone);
                    band(x + s * panel * .42F, height - 1.2F, .04F, .056F, .18F, stone);
                }
            } else if (water) {
                // The old glazed waterline and a mosaic of leaping fish.
                const float level = .67F + .16F * std::sin(i * 1.45F);
                band(x, level, .024F, panel, .41F, sea);
                band(x, level + .37F, .027F, panel, .083F, ice);
                if (i % 3 != 0)
                    continue;
                const Vec3 p{x, 1.54F + (shade % 5) * .107F, .041F};
                const Vec3 nose = p + east * .59F;
                b.quad(p - east * .55F, p - up * .24F, nose, p + up * .24F, brass, honey);
                b.quad(p - east * .91F - up * .23F, p - east * .49F, p - east * .87F + up * .27F,
                       p - east * .9F, honey, brass);
                band(x + .25F, p.y, .063F, .091F, .084F, deepBlue);
            } else if (tramway) {
                band(x, height - 1.41F, .033F, panel, .13F, tram);
                band(x - .45F, height - 1.56F, .047F, .42F, .42F, ivory);
                band(x - .45F, height - 1.47F, .055F, .24F, .24F, paint);
                for (int j = 0; j < 3; ++j)
                    band(x, height - 1.91F - j * .13F, .039F, .73F - j * .12F, .06F, stone);
            } else {
                const Color glow = i % 4 ? solar : oak;
                b.panel({x, .42F, .031F}, north, panel - .14F, height - .87F, glass, glow);
                band(x, .42F, .04F, .075F, height - .87F, brass);
                band(x, height - .94F, .053F, panel - .12F, .13F, honey);
            }
        }
        for (float y : {.04F, height - .31F})
            band(0, y, .042F, width, .26F, lip);
        const float stripe = skin == Skin::crossing   ? height * .48F
                             : skin == Skin::arrivals ? .74F
                                                      : 2.51F;
        wallrun_strip(b, {0, stripe, .033F}, north, width - .31F, guide);
        if (freight || tramway) {
            const float x = width * .25F;
            band(x, .63F, .051F, 5.41F, 1.35F, freight ? drydock::rescue : azure);
            lettering(b, {x, 1.33F, .06F}, north, freight ? "HOLD 02" : "LINE 01", .163F, ivory);
        }
        // Put a light on the recessed ends without adding a raised rim.
        for (float s : sides) {
            band(s * (edge - .22F), .29F, .08F, .21F, height - .6F, lip);
            b.bulb({s * (edge - .55F), stripe + .21F, .11F}, guide, .17F, 5);
        }
    });
}

void wall_routes(Block &b) {
    constexpr float back = std::numbers::pi_v<float>;
    // Reservoir linings along the two grassy approaches, ending beside
    // orchard islands. Keep the culverts under the aqueduct accessible.
    for (float x : {-43.5F, 34.5F}) {
        running_face(b, Skin::spillway, {x, 9, -75.07F}, 0, 29, 5.48F, .59F);
        b.box(x, 14.48F, -75.47F, 29, .19F, .8F, ivory, true);
    }
    // Long enameled service plates below departures. A pilot can pass
    // behind the train or kick across to its open doors and broken supports.
    running_face(b, Skin::track, {-20, -8, 4.29F}, back, 28, 7.41F, .89F);
    running_face(b, Skin::track, {19, -8, 4.29F}, back, 28, 7.41F, .89F);
    // One transverse route across both levels of station traffic. This
    // glazed skirt follows the transfer bridge and clears the upper Sledge.
    running_face(b, Skin::crossing, {-35.78F, 14.61F, 0}, -back * .5F, 32, 4.38F, .52F);
    // Follow the high lintels over the cargo doors. Keep both ramps and
    // the rear door of the clinic open for the shortcut into the hold.
    running_face(b, Skin::hold, {-45, -5.84F, 47.36F}, 0, 32, 6.65F, .75F);
    running_face(b, Skin::hold, {25, -5.84F, 47.36F}, 0, 29, 6.65F, .75F);
    // A second, higher run along the service mezzanine inside the ship.
    running_face(b, Skin::hold, {-4, -2.8F, 90.94F}, back, 34, 5.4F, 1.08F);
    // The first run out of each deployment bay is on the long transom
    // above the check-in counters. Leave both street-level doors clear.
    running_face(b, Skin::arrivals, {-99, 2.98F, -21.63F}, 0, 33, 5.52F, .82F);
    running_face(b, Skin::arrivals, {101, 2.98F, 21.63F}, back, 39, 5.52F, .82F);
}
