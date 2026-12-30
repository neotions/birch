// +Z points through the ablative shield. The winch is on the +X side.
// Share the nozzle positions with both the hot core and its delayed wake.
constexpr std::array<Vec3, 3> escapeBells{Vec3{-1.14F, -.74F, -3.84F}, Vec3{1.14F, -.74F, -3.84F},
                                          Vec3{0, 1.15F, -3.84F}};

static void drop_pod_shell(birch::DrawList &scene, Vec3 latch, float seconds) {
    constexpr Color carbon{.046F, .062F, .084F}, tile{.115F, .15F, .19F},
        ceramic{.88F, .851F, .76F}, oxide{.86F, .207F, .065F}, bronze{.49F, .27F, .124F},
        nozzle{.018F, .026F, .04F};
    const auto panel = [&](Vec3 p, Vec3 size, Color c, bool lit = false) {
        brick(scene, latch + p, size, c, lit);
    };
    const auto beam = [&](Vec3 a, Vec3 b, float w, float h, Color c, bool lit = false) {
        strut(scene, latch + a, latch + b, w, h, c, lit);
    };
    const auto stroke = [](float q) {
        const float u = std::clamp(q, 0.F, 1.F);
        return u * u * (3 - 2 * u);
    };
    // A single solid centre band with three progressively shorter chords
    // above and below. The broad end is a stack of sacrificial carbon tiles.
    const auto slice = [&](float z, float r, float depth, Color c) {
        panel({0, 0, z}, {2 * r, .84F * r, depth}, c);
        for (float s : {-1.F, 1.F}) {
            panel({0, .55F * r * s, z}, {1.8F * r, .26F * r, depth}, c);
            panel({0, .77F * r * s, z}, {1.38F * r, .18F * r, depth}, c);
            panel({0, .93F * r * s, z}, {.84F * r, .14F * r, depth}, c);
        }
    };
    slice(-2.38F, 2.29F, .54F, carbon);
    slice(-2.04F, 2.49F, .27F, oxide);
    slice(-1.8F, 2.55F, .24F, ceramic);
    slice(1.86F, 2.95F, .38F, ceramic);
    slice(2.18F, 3.15F, .32F, oxide);
    slice(2.48F, 3.35F, .29F, carbon);
    for (int i = 0; i < 6; ++i) {
        const float n = float(i);
        slice(2.79F + .294F * n, 3.32F - .093F * n * n, .302F, i % 2 ? carbon : tile);
    }
    // Back of the pilot's chair and the port coolant tanks. Leave the
    // starboard side open for the pressure collar, its doors and window.
    panel({-1.26F, 0, 0}, {1.56F, 4.06F, 3.55F}, tile);
    panel({-2.29F, 0, 0}, {.65F, 3.31F, 3.47F}, ceramic);
    panel({-2.68F, 0, 0}, {.23F, 2.11F, 3.44F}, oxide);
    for (float s : {-1.F, 1.F}) {
        panel({0, s * 1.98F, 0}, {3.69F, .66F, 3.62F}, ceramic);
        panel({0, s * 2.37F, .16F}, {2.62F, .31F, 3.95F}, carbon);
        panel({0, s * 2.64F, .68F}, {1.69F, .28F, 3.04F}, oxide);
        panel({0, s * 2.79F, .76F}, {1.4F, .12F, 2.57F}, tile);
        for (int k = 0; k < 6; ++k)
            panel({0, s * 2.86F, -.25F + .397F * float(k)}, {1.1F, .093F, .178F}, steel);
        panel({-2.48F, s * .92F, 0}, {.74F, .62F, 3.23F}, iron);
        for (int i = 0; i < 6; ++i)
            panel({-2.89F, s * .92F, -1.22F + .49F * float(i)}, {.13F, .54F, .27F}, bronze);
        // Cold-gas steering jets on the shoulder of the heat shield.
        const float pulse =
            stroke((seconds - 1.94F) * 16.F) * (1 - stroke((seconds - 2.43F) * 9.F));
        for (float f : {-1.F, 1.F}) {
            const Vec3 jet{s * 3.05F, f * .77F, 2.03F};
            panel(jet, {.55F, .58F, .76F}, iron);
            panel(jet + Vec3{s * .3F, 0, 0}, {.11F, .37F, .43F}, nozzle);
            if (pulse > .01F)
                beam(jet + Vec3{s * .35F, 0, 0}, jet + Vec3{s * (.35F + pulse * 1.67F), 0, 0},
                     .19F * pulse, .19F * pulse, {.56F, 1.37F, 2.31F}, true);
        }
    }
    // Four hinged split flaps sit flush against the cone in the rack,
    // swing aft on separation and flare on approach to the atmosphere.
    const float deploy = stroke((seconds - .42F) / .82F);
    for (float s : {-1.F, 1.F})
        for (float f : {-1.F, 1.F}) {
            const Vec3 pivot{s * 1.98F, f * 1.91F, 1.92F};
            const Vec3 out{s * .724F, f * .69F, 0};
            const Vec3 across{-out.y, out.x, 0};
            const float sweep = -.174F + deploy * .622F;
            const Vec3 aft = out * std::sin(sweep) - Vec3{0, 0, std::cos(sweep)};
            const Vec3 normal = out * std::cos(sweep) + Vec3{0, 0, std::sin(sweep)};
            const auto firstPanel = scene.vertices.size();
            const auto flap = [&](float y, float z, float width, float h, float d, Color c,
                                  bool lit = false) {
                brick(scene, {0, y, z}, {width, h, d}, c, lit);
            };
            flap(0, 0, 1.95F, .54F, .45F, carbon);
            flap(0, 1.35F, 1.66F, .32F, 2.73F, iron);
            flap(.19F, 1.35F, 1.47F, .14F, 2.53F, ceramic);
            flap(.27F, .94F, 1.54F, .067F, .49F, oxide);
            flap(0, 3.43F, 1.29F, .33F, 1.58F, ceramic);
            flap(0, 4.39F, 1.02F, .34F, .43F, oxide);
            flap(0, 4.72F, .86F, .36F, .31F, carbon);
            flap(.173F, 3.51F, .49F, .098F, 1.26F, tile);
            flap(0, 4.9F, .53F, .14F, .081F,
                 s < 0 ? Color{2.1F, .06F, .04F} : Color{.13F, 1.83F, 1.23F}, true);
            const auto pose = [&](Vec3 p) { return across * p.x + normal * p.y + aft * p.z; };
            for (auto &v : std::span{scene.vertices}.subspan(firstPanel)) {
                v.position = latch + pivot + pose(v.position);
                if (v.normal != kEmissiveWorldNormal)
                    v.normal = pose(v.normal);
            }
            const Vec3 rod = pivot + out * .09F + aft * 3.87F;
            const Vec3 shoe{s * 1.45F, f * 1.51F, -1.94F};
            beam(shoe, shoe + (rod - shoe) * .54F, .29F, .31F, carbon);
            beam(shoe, rod, .13F, .14F, steel);
        }
    const float burn = stroke(seconds * 17.F) * (1 - stroke((seconds - 2.8F) / 1.14F));
    const float heat = stroke(seconds * 8.F) * std::exp(-1.92F * std::max(0.F, seconds - 3.91F));
    // Open octagonal bells with copper cooling jackets and dark gaps.
    for (const auto tip : escapeBells) {
        const auto rim = [&](float z, float r, float w, float thickness, Color c) {
            const auto at = [&](int i) {
                const float a = (float(i) + .5F) * std::numbers::pi_v<float> * .25F;
                return tip + Vec3{r * std::cos(a), r * std::sin(a), z};
            };
            for (int i = 0; i < 8; ++i)
                beam(at(i), at(i + 1), w, thickness, c);
        };
        panel(tip + Vec3{0, 0, 1.18F}, {1.45F, 1.45F, .19F}, nozzle);
        rim(1.04F, .91F, .25F, .21F, steel);
        rim(.85F, .73F, .21F, .26F, bronze);
        rim(.62F, .69F, .31F, .17F, iron);
        rim(.39F, .82F, .21F, .2F, blend(bronze, oxide, .52F * heat));
        rim(.23F, .92F, .15F, .16F, carbon);
        rim(.089F, .99F, .178F, .137F, steel);
        const Color glow = blend(nozzle, {2.67F, .46F, .054F}, heat);
        panel(tip + Vec3{0, 0, 1.02F}, {.91F, .91F, .092F}, glow, true);
        panel(tip + Vec3{0, 0, .93F}, {.54F, .54F, .095F}, blend(glow, {2.49F, 2.27F, 1.69F}, burn),
              true);
    }
}
