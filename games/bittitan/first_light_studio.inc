// A fixed lens sees one hundred design units vertically at the anchor's seat.
// Keep the set in local coordinates until the last transform, well outside
// the habitat, so a studio cut needs no map or framebuffer replacement.
namespace studio {
constexpr Color midnight{.037F, .065F, .132F}, marine{.074F, .16F, .267F}, frost{.69F, .91F, 1.F},
    copper{.91F, .46F, .23F}, ivory{.94F, .94F, .89F};

void video_wall(DrawList &d, float time) {
    brick(d, {0, 0, 96}, {680, 220, 3}, midnight, true);
    for (int j = -9; j <= 9; ++j)
        brick(d, {0, 8.F * j, 93}, {640, 8, .3F},
              blend(midnight, marine, 1.F - std::abs(j) * .105F), true);
    // A backlit planet with a moving terminator in the segmented LED wall.
    // Each strip belongs to the display plane, leaving the desk in front.
    const auto tile = [&](Vec3 a, Vec3 b, Color c) {
        const Vec3 u{b.x, a.y, a.z}, v{a.x, b.y, a.z};
        for (const auto p : {a, v, b, a, b, u})
            d.vertices.push_back({p, kEmissiveWorldNormal, c});
    };
    constexpr Vec3 disk{91, 8, 89};
    for (int j = -31; j <= 31; ++j)
        for (int i = -31; i <= 31; ++i) {
            const float x = i / 31.5F, y = j / 31.5F, r = x * x + y * y;
            if (r >= 1.F)
                continue;
            const float z = std::sqrt(1 - r);
            const float lit = std::clamp(-.68F * x + .53F * y + .33F * z + .12F, 0.F, 1.F);
            const float lon = std::atan2(x, z) + time * .051F;
            const float field = std::sin(lon * 9 + 6 * y) + std::cos(20 * y - 5 * lon) +
                                .52F * std::sin(19 * lon + 33 * y);
            const auto ground = field > .68F ? Color{.82F, .29F, .154F} : Color{.59F, .167F, .119F};
            auto ink = blend(midnight, y > .84F ? ivory : ground, lit);
            if (r > .939F)
                ink = blend(ink, copper, .52F * lit);
            const auto p = disk + Vec3{2.F * i, 2.F * j, 0};
            tile(p - Vec3{1, 1, 0}, p + Vec3{1, 1, 0}, ink);
        }
    for (int j = 0; j < 2; ++j) {
        const auto orbit = [&](float a) {
            const float u = std::cos(a) * (93 + 8 * j), v = std::sin(a) * (24 + 3 * j);
            return Vec3{91 + .9F * u - .44F * v, 8 + .44F * u + .9F * v, 87};
        };
        for (int k = 0; k < 72; ++k) {
            constexpr float step = std::numbers::pi_v<float> / 36;
            if (k < 36 && (k < 12 || k > 24))
                continue;
            strut(d, orbit(k * step), orbit((k + 1) * step), .21F, .17F, j ? steel : ivory, true);
        }
        brick(d, orbit(3.81F + time * .096F + j * .5F), {1.4F, 1.4F, 1.F}, ivory, true);
    }
    for (int i = -7; i <= 7; ++i)
        brick(d, {i * 32.F, 0, 85}, {.29F, 160, .5F}, midnight, true);
    for (int i = -3; i <= 3; ++i)
        brick(d, {0, i * 22.F, 85}, {450, .26F, .5F}, midnight, true);
    // Left bank of lit windows, with separate floor and inspection lights.
    for (int i = 0; i < 29; ++i) {
        const float x = -43 - i * 6.35F, h = 28.F + (i * 17 % 13) * 3;
        brick(d, {x, -48 + h * .5F, 73}, {6.23F, h, 6}, midnight);
        for (int k = 0; k < 18 && k * 3.F < h - 3; ++k) {
            const auto ink = (k * 7 + i * 5) % 13 ? marine : (i % 3 ? frost : copper);
            brick(d, {x, -46 + k * 3.F, 69.9F}, {4.34F, 1.12F, .31F}, ink, true);
        }
    }
    for (float x : {-110.F, -104.F, -43.F, 144.F}) {
        brick(d, {x, 0, 62}, {4, 160, 6}, midnight);
        brick(d, {x - .74F, 0, 58}, {.42F, 160, 1}, frost, true);
    }
    for (float y : {-18.F, -14.F, 47.F}) {
        brick(d, {0, y, 59}, {420, 2.7F, 6}, midnight);
        brick(d, {0, y + .7F, 55}, {420, .56F, 1}, y < 0 ? copper : frost, true);
    }
}

// Jaw keys for the two studio takes. One digit per 50 ms of mono news1 / news3,
// rounded from 9 * (max(0, RMS - .007) / 95th-percentile RMS)^.65, capped at 9.
// Sampling the clip timeline keeps pauses and cuts in sync even with audio muted.
float opening(int line, int tick) {
    constexpr std::string_view first =
        "0003787975358920069420399931365421651068606677777643345200000000000039984100787"
        "3354356488296431798654456653376554204554320000000006779984126332227764540325533"
        "23320000000000";
    constexpr std::string_view last =
        "0000488526994237644784127873678874455423666468555432100000000000000000297925995"
        "4347788777896484426765430000000000047999988545662068775211000000587646514787753"
        "3200000000";
    const auto keys = line == 1 ? first : last;
    if (tick < 0 || tick >= static_cast<int>(keys.size()) * 3)
        return 0.F;
    const auto key = [&](int i) {
        return i < 0 || i >= static_cast<int>(keys.size()) ? 0.F : float(keys[i] - '0');
    };
    const int i = tick / 3;
    const float a = key(i - 1) + 4 * key(i) + key(i + 1);
    const float b = key(i) + 4 * key(i + 1) + key(i + 2);
    return std::lerp(a, b, (tick % 3) / 3.F) * (1.49F / 54.F);
}

void presenter(DrawList &d, float t, float gap) {
    constexpr Color coat{.106F, .165F, .243F}, lapel{.157F, .243F, .35F}, skin{.824F, .572F, .433F},
        cheek{.78F, .48F, .362F}, hair{.14F, .084F, .078F}, lock{.214F, .12F, .087F},
        iris{.141F, .087F, .073F}, lash{.092F, .054F, .05F}, lip{.506F, .16F, .157F},
        gold{.96F, .724F, .36F};
    const float breath = .22F * std::sin(t * 2.1F);
    brick(d, {0, -14 + breath, 1}, {37, 30, 20}, coat);
    brick(d, {0, -3 + breath, 0}, {28, 10, 18}, coat);
    brick(d, {0, -8, -9.4F}, {15, 22, 2}, ivory);
    brick(d, {0, 2, 0}, {10.5F, 16, 13}, shade(skin, .81F));
    for (float s : {-1.F, 1.F}) {
        const Vec3 a{s * 19, -5 + breath, 1}, b{s * 24, -19, -5}, c{s * 13, -20, -20};
        strut(d, {s * 6, 0, 0}, a, 19, 9, coat);
        strut(d, a, b, 10.5F, 10.5F, coat);
        strut(d, b, c, 8, 8, coat);
        strut(d, c, c + Vec3{-s * 2, 0, -2}, 7, 6, ivory);
        brick(d, {s * 8, -19, -23}, {8, 4, 6}, skin);
        for (int i = 0; i < 4; ++i)
            brick(d, {s * (3 + .25F * i), -19.7F, -25.F + i * 1.5F}, {5.3F, 2.15F, 1.36F}, skin);
        for (int i = 0; i < 10; ++i) {
            const float w = 11.F - .83F * i;
            brick(d, {s * w, 1.2F - 2 * i + breath, -9.8F}, {i == 3 ? 3.7F : 6.15F, 2.04F, 2},
                  lapel);
            if (i < 4)
                brick(d, {s * (5.4F - .6F * i), 2.F - 1.53F * i, -10.8F}, {4.15F, 1.6F, .6F},
                      ivory);
        }
    }
    brick(d, {-9, -6, -11.4F}, {1.4F, 2.5F, .95F}, midnight);
    brick(d, {-9, -5, -12}, {1.82F, 1.41F, 1}, rubber);
    brick(d, {10, -4, -11.13F}, {2.47F, .69F, .68F}, gold);
    const auto start = d.vertices.size();
    const float blink = std::min(std::abs(t - 2.32F), std::abs(t - 6.14F));
    // Layered jaw and temple planes. The lower lip follows the jaw.
    brick(d, {0, 20, 0}, {20, 21, 18}, skin);
    brick(d, {0, 10, 0}, {17.6F, 5, 17.94F}, skin);
    brick(d, {0, 7.3F - gap * .32F, 0}, {14.1F, 3, 17.86F}, skin);
    brick(d, {0, 5.52F - gap * .32F, -1.4F}, {9.96F, 1.8F, 14.93F}, skin);
    brick(d, {0, 14.8F, -9.42F}, {1.89F, 4.54F, 1.29F}, skin);
    brick(d, {0, 13.01F, -9.93F}, {2.66F, 1.4F, 1.94F}, shade(skin, 1.03F));
    brick(d, {0, 12.27F, -9.47F}, {3.31F, .53F, 1.5F}, cheek);
    const float width = 6.59F - .62F * gap;
    brick(d, {0, 9.31F - gap * .5F, -9.1F}, {width, .42F + gap, .57F}, lash);
    brick(d, {0, 9.79F, -9.27F}, {width, .65F, .55F}, lip);
    if (gap > .53F)
        brick(d, {0, 9.15F, -9.45F}, {width * .76F, .45F, .23F}, ivory);
    brick(d, {0, 8.86F - gap, -9.26F}, {width * .77F, .69F, .59F}, shade(lip, 1.33F));
    for (float s : {-1.F, 1.F}) {
        const float x = s * 4.65F;
        brick(d, {s * 10, 14, 0}, {2.52F, 5, 3}, cheek);
        brick(d, {s * 10.38F, 11, -2}, {1.16F, 1.77F, 1}, gold);
        brick(d, {s * 7.7F, 14.29F, -9}, {3.6F, 1.75F, .14F}, blend(skin, cheek, .32F));
        brick(d, {x, 18.73F, -9.04F}, {5.44F, 1.61F, .31F}, shade(cheek, .91F));
        if (blink > .069F) {
            brick(d, {x, 17.84F, -9.19F}, {4.46F, 1.66F, .29F}, ivory);
            brick(d, {x - s * .16F, 17.99F, -9.46F}, {2.03F, 1.97F, .29F}, iris);
            brick(d, {x - s * .16F, 18.12F, -9.64F}, {1.33F, 1.52F, .16F}, lash);
            brick(d, {x - .42F, 18.3F, -9.79F}, {.42F, .41F, .2F}, ivory, true);
        }
        brick(d, {x, blink > .069F ? 18.78F : 17.51F, -9.49F}, {5.11F, .49F, .49F}, lash);
        const float browY = 21.19F + .15F * std::sin(t * 3.6F + s);
        brick(d, {x - .27F * s, browY, -9.27F}, {4.6F, .95F, .63F}, hair);
        brick(d, {x + 2.73F * s, browY - .44F, -9.27F}, {1.66F, .65F, .53F}, hair);
        brick(d, {s * 10.62F, 23, 1.5F}, {3.24F, 13.5F, 19}, hair);
        brick(d, {s * 10.95F, 14, 6}, {4.02F, 24, 10}, hair);
    }
    brick(d, {0, 31, 0}, {21.91F, 5.8F, 21.5F}, hair);
    brick(d, {-1, 34, 0}, {16.15F, 2, 15.41F}, lock);
    brick(d, {0, 19, 8}, {22, 28, 7}, hair);
    for (int i = 0; i < 6; ++i) {
        brick(d, {3.F - i * 2.16F, 29.F - .87F * i, -9.78F}, {5.54F, 3.42F, 3.2F},
              i % 3 == 0 ? lock : hair);
        brick(d, {5.6F + i * .92F, 29.51F - i * .77F, -8.8F}, {3.04F, 3.14F, 3}, hair);
    }
    const float nod = .023F * std::sin(3 * t) + .012F * std::sin(7.4F * t);
    pitch_parts(d, start, {0, 8, 0}, nod);
    transform(d, start, {0, breath, 0}, .048F * std::sin(2.05F * t), {1, 1, 1});
}
} // namespace studio

static void draw_news_studio(birch::DrawList &scene, birch::DrawList &, birch::CameraView &camera,
                             int tick, int line) {
    constexpr Vec3 origin{0, 1401.2F, 0};
    const float t = tick / 60.F;
    camera = {origin + Vec3{0, 0, -5.89F + .012F * t}, origin, 24.F, 18.F};
    camera.haze_scale = 0;
    camera.atmosphere = birch::sample_atmosphere(14.F, 1.F);
    camera.atmosphere.sun = {-.48F, .53F, -.70F, 1.F};
    camera.atmosphere.ambient = {.51F, .55F, .65F, 1.F};
    camera.atmosphere.key = {.70F, .62F, .52F, 1.F};
    camera.graphics.saturation = 1.F;
    camera.graphics.bloom = .14F;
    camera.selectedLights[0] = {origin + Vec3{.72F, .66F, .52F}, 1.86F, {.63F, 1.03F, 1.5F}, true};
    camera.selectedCount = 1;
    const auto begin = scene.vertices.size();
    studio::video_wall(scene, t);
    studio::presenter(scene, t, studio::opening(line, tick));
    brick(scene, {0, -23, -28}, {165, 3, 37}, studio::marine);
    brick(scene, {0, -21.65F, -28}, {165, .53F, 37}, steel);
    brick(scene, {0, -23, -46.52F}, {165, .48F, .35F}, studio::frost, true);
    brick(scene, {0, -37, -28}, {139, 26, 31}, studio::midnight);
    brick(scene, {0, -21.17F, -25}, {25, .43F, 17}, studio::ivory);
    for (int i = 0; i < 5; ++i)
        brick(scene, {-1, -20.88F, -29.F + i * 1.23F}, {15, .09F, .27F}, steel);
    transform(scene, begin, origin, 0, {.025F, .025F, .025F});
}
