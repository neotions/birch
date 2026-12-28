// The ramp points along local +X, away from the cab. Match the contact
// boxes, radiator and muzzle to the same pivots used by the simulation.
enum class ConvoyFaction { eef, mra };

void draw_convoy(DrawList &d, DrawList &alpha, const Convoy &c, ConvoyFaction faction,
                 bool friendly) {
    constexpr Color tire{.048F, .054F, .064F, 1}, metal{.22F, .25F, .27F, 1},
        shell{.39F, .42F, .4F, 1}, glass{.055F, .14F, .18F, 1}, stripe{1, .65F, .13F, 1};
    // Paint and equipment follow the faction. Identification lights follow the viewer.
    const bool mars = faction == ConvoyFaction::mra;
    constexpr Color graphite{.115F, .15F, .19F, 1}, white{.85F, .89F, .91F, 1},
        basalt{.29F, .265F, .245F, 1}, brass{.92F, .58F, .23F, 1};
    const Color livery = mars ? Color{.79F, .235F, .105F, 1} : Color{.085F, .37F, .73F, 1};
    const Color ceramic = mars ? basalt : white;
    const Color coolant = mars ? Color{1.F, .68F, .26F, 1} : Color{.36F, .89F, 1.F, 1};
    const Color beacon = friendly ? Color{.09F, .64F, 1.F, 1} : Color{1, .105F, .045F, 1};
    const float yaw = c.heading() - 1.57079633F;
    const auto shadow = [&](Vec3 feet, float depth, float width) {
        soft_disc(alpha, feet + Vec3{0, .073F, 0}, c.forward * depth,
                  Vec3{-c.forward.z, 0, c.forward.x} * width, {.02F, .027F, .034F, .85F});
    };
    const auto wheel = [&](Vec3 at, float radius, float width, float phase, float side) {
        const Vec3 face{0, 0, side}, rim = at + face * (width * .5F);
        const auto spoke = [](float a) { return Vec3{std::cos(a), std::sin(a), 0}; };
        Vec3 previous = spoke(phase);
        for (int j = 1; j <= 12; ++j) {
            const auto next = spoke(phase + side * j * .52359878F);
            const auto a = rim + previous * radius, b = rim + next * radius;
            const auto normal = normalized(previous + next);
            const DrawVertex top{a, normal, tire}, end{b, normal, tire},
                innerA{a - face * width, normal, tire}, innerB{b - face * width, normal, tire};
            d.vertices.insert(d.vertices.end(), {top,
                                                 innerA,
                                                 innerB,
                                                 top,
                                                 innerB,
                                                 end,
                                                 {rim, face, tire},
                                                 {a, face, tire},
                                                 {b, face, tire}});
            const auto hub = rim + face * .012F;
            const Color spokeColor = j % 3 ? shell : metal;
            d.vertices.insert(d.vertices.end(),
                              {{hub, face, spokeColor},
                               {hub + previous * (.68F * radius), face, spokeColor},
                               {hub + next * (.68F * radius), face, spokeColor}});
            previous = next;
        }
        brick(d, rim + face * .03F, {radius * .55F, radius * .55F, .07F}, metal);
    };
    // Extrude a convex side profile between two planes in the vehicle's local frame.
    const auto plate = [&](float z, float width, Color finish,
                           std::initializer_list<Vec3> outline) {
        const auto *v = outline.begin();
        const Vec3 nearSide{0, 0, z - width * .5F}, farSide{0, 0, z + width * .5F};
        for (size_t i = 0; i < outline.size(); ++i) {
            const auto a = v[i], b = v[(i + 1) % outline.size()];
            const auto n = normalized(cross(b - a, Vec3{0, 0, 1}));
            for (auto p :
                 {a + nearSide, b + nearSide, b + farSide, a + nearSide, b + farSide, a + farSide})
                d.vertices.push_back({p, n, finish});
            if (i && i + 1 < outline.size()) {
                for (auto p : {v[0], a, b})
                    d.vertices.push_back({p + farSide, {0, 0, 1}, finish});
                for (auto p : {v[0], b, a})
                    d.vertices.push_back({p + nearSide, {0, 0, -1}, finish});
            }
        }
    };
    const auto piston = [&](Vec3 feet, float aim, float pitch, float camera, int reloadTicks,
                            int settle, float deployed) {
        const Color optic = settle ? stripe : beacon;
        auto first = d.vertices.size();
        const float kick = std::clamp(float(reloadTicks - 164) / 16, 0.F, 1.F);
        // Four independent track cassettes hang from the central spine. Leave the
        // drive links and open space under the nose visible from a pilot's height.
        brick(d, {-.19F, .7F, 0}, {2.44F, .39F, .83F}, graphite);
        plate(0, .85F, metal,
              {{-1.52F, .41F}, {-.85F, .41F}, {1.17F, .8F}, {.91F, 1.F}, {-1.52F, 1.F}});
        brick(d, {.99F, .84F, 0}, {.33F, .16F, .71F}, tire);
        brick(d, {1.16F, .85F, 0}, {.03F, .045F, .51F}, optic, true);
        const float spin = -dot(feet, c.forward) * 5.F;
        for (float s : {-1.F, 1.F}) {
            for (float end : {-1.F, 1.F}) {
                const auto track = d.vertices.size();
                plate(0, .43F, tire,
                      {{-.5F, .025F},
                       {.4F, .025F},
                       {.7F, .36F},
                       {.62F, .64F},
                       {-.57F, .64F},
                       {-.66F, .3F}});
                for (float x : {-.39F, .04F, .44F})
                    wheel({x, x > .4F ? .37F : .26F, 0}, .19F, .45F, spin * end, s * end);
                for (int j = 0; j < 4; ++j)
                    brick(d, {-.41F + .232F * j, .048F, 0}, {.135F, .095F, .48F}, graphite);
                for (int j = 0; j < 3; ++j)
                    brick(d, {.47F + .101F * j, .095F + .116F * j, 0}, {.115F, .085F, .48F}, metal);
                plate(0, .51F, graphite,
                      {{-.61F, .47F},
                       {.65F, .47F},
                       {.68F, .6F},
                       {.1F, .87F},
                       {-.39F, .87F},
                       {-.61F, .7F}});
                const float outside = s * end;
                if (mars) {
                    // Exposed cooling fins and bolt-on dust guards.
                    plate(0, .55F, livery,
                          {{-.51F, .58F},
                           {.72F, .58F},
                           {.7F, .91F},
                           {.54F, 1.005F},
                           {-.36F, 1.005F},
                           {-.51F, .84F}});
                    plate(outside * .285F, .052F, basalt,
                          {{-.57F, .38F}, {.32F, .38F}, {.57F, .56F}, {.54F, .72F}, {-.48F, .72F}});
                    for (int j = 0; j < 4; ++j)
                        brick(d, {-.29F + .164F * j, .972F, 0}, {.084F, .152F, .58F}, graphite);
                    for (float x : {-.4F, .29F})
                        brick(d, {x, .56F, outside * .315F}, {.09F, .09F, .03F}, brass);
                    brick(d, {.715F, .838F, 0}, {.05F, .077F, .51F}, tire);
                } else {
                    plate(0, .56F, white,
                          {{-.5F, .54F},
                           {.75F, .54F},
                           {.69F, .79F},
                           {-.14F, 1.087F},
                           {-.51F, 1.006F}});
                    plate(outside * .292F, .042F, livery,
                          {{-.58F, .31F},
                           {-.03F, .31F},
                           {.31F, .93F},
                           {-.13F, 1.088F},
                           {-.51F, 1.008F}});
                    for (int j = 0; j < 2; ++j)
                        strut(d, {-.32F + j * .135F, .55F, outside * .316F},
                              {-.21F + j * .135F, .76F, outside * .316F}, .02F, .068F, white);
                }
                brick(d, {.68F, .645F, 0}, {.16F, .13F, .42F}, tire);
                brick(d, {.768F, .66F, 0}, {.026F, .048F, .33F}, end > 0 ? coolant : optic, true);
                transform(d, track, {.835F * end, 0, s * .81F},
                          end > 0 ? 0.F : std::numbers::pi_v<float>, {1, 1, 1});
                strut(d, {0, .93F, s * .39F}, {.48F * end, .47F, s * .82F}, .17F, .18F, metal);
                strut(d, {0, .89F, s * .58F}, {.32F * end, .46F, s * .97F}, .08F, .085F, ceramic);
            }
            wheel({0, .84F, s * .69F}, .17F, .21F, 0, s);
            brick(d, {0, .84F, s * .83F}, {.11F, .11F, .034F}, livery);
            if (mars) {
                strut(d, {-1.12F, .94F, s * .58F}, {-1.34F, 1.31F, s * .58F}, .2F, .28F, basalt);
                brick(d, {-1.35F, 1.32F, s * .58F}, {.29F, .08F, .24F}, brass);
            } else {
                plate(s * .54F, .13F, white,
                      {{-1.43F, .91F}, {-.89F, .91F}, {-1.26F, 1.43F}, {-1.47F, 1.46F}});
                brick(d, {-1.375F, 1.425F, s * .54F}, {.235F, .061F, .145F}, livery);
            }
        }
        brick(d, {-1.56F, .7F, 0}, {.08F, .64F, 1.24F}, tire);
        for (int j = -2; j <= 2; ++j)
            brick(d, {-1.61F, .7F + .11F * j, 0}, {.04F, .047F, 1.16F}, stripe);
        transform(d, first, feet, yaw, {1, 1, 1});

        // A suspended breech between two open yokes. The rails telescope in
        // transit so the second Piston clears the first one's radiator.
        first = d.vertices.size();
        brick(d, {0, 1.015F, 0}, {.88F, .14F, 1.07F}, tire);
        for (float s : {-1.F, 1.F}) {
            strut(d, {.31F, 1.02F, s * .43F}, {-.17F, 1.48F, s * .43F}, .21F, .21F, graphite);
            strut(d, {-.62F, 1.F, s * .44F}, {-.18F, 1.46F, s * .44F}, .13F, .12F, steel);
            wheel({-.12F, 1.45F, s * .42F}, .235F, .27F, 0, s);
            if (mars) {
                plate(s * .57F, .12F, livery,
                      {{-.58F, 1.24F},
                       {.34F, 1.24F},
                       {.34F, 1.64F},
                       {.19F, 1.79F},
                       {-.49F, 1.79F},
                       {-.58F, 1.63F}});
                for (int i = 0; i < 3; ++i)
                    brick(d, {-.37F + i * .208F, 1.71F, s * .637F}, {.117F, .18F, .04F}, graphite);
            } else {
                plate(s * .57F, .12F, white,
                      {{-.5F, 1.29F}, {.02F, 1.18F}, {.54F, 1.55F}, {-.24F, 1.75F}, {-.5F, 1.53F}});
                strut(d, {-.33F, 1.65F, s * .635F}, {.39F, 1.54F, s * .635F}, .027F, .088F, livery);
            }
            brick(d, {-.12F, 1.44F, s * .64F}, {.33F, .103F, .042F}, tire);
            brick(d, {-.12F, 1.44F, s * .665F}, {.24F, .04F, .02F}, optic, true);
        }
        const auto barrel = d.vertices.size();
        const float slide = .86F * (1.F - deployed) + .34F * kick;
        plate(0, .68F, graphite,
              {{-.75F, 1.32F},
               {.5F, 1.22F},
               {.86F, 1.39F},
               {.86F, 1.61F},
               {.32F, 1.72F},
               {-.75F, 1.61F}});
        for (float s : {-1.F, 1.F}) {
            const float z = .206F * s;
            brick(d, {1.51F - slide, 1.46F, z}, {1.87F, .205F, .16F}, tire);
            brick(d, {1.54F - slide, 1.46F, s * .123F}, {1.71F, .067F, .025F},
                  settle >= 30 ? paper : coolant, true);
            if (mars) {
                brick(d, {1.63F - slide, 1.46F, z}, {1.29F, .23F, .198F}, basalt);
                for (int i = 0; i < 4; ++i)
                    brick(d, {1.16F - slide + i * .177F, 1.46F, z}, {.086F, .334F, .203F}, brass);
                plate(z, .209F, livery,
                      {{1.85F - slide, 1.29F},
                       {2.28F - slide, 1.29F},
                       {2.35F - slide, 1.62F},
                       {1.98F - slide, 1.62F}});
            } else {
                plate(z, .193F, white,
                      {{1.05F - slide, 1.32F},
                       {2.17F - slide, 1.32F},
                       {2.36F - slide, 1.43F},
                       {2.14F - slide, 1.59F},
                       {1.18F - slide, 1.59F},
                       {.94F - slide, 1.44F}});
            }
            const float railSide = s * (mars ? .317F : .309F);
            brick(d, {1.79F - slide, 1.46F, railSide}, {.62F, .07F, .028F}, graphite);
            const float charge = std::clamp(settle / 60.F, 0.F, 1.F);
            if (charge > 0)
                brick(d, {1.48F - slide + .31F * charge, 1.46F, railSide + s * .014F},
                      {.62F * charge, .033F, .014F}, stripe, true);
            brick(d, {2.38F - slide, 1.46F, z}, {.14F, .26F, .21F}, metal);
            brick(d, {2.455F - slide, 1.46F, z}, {.018F, .142F, .07F}, coolant, true);
            for (int j = 0; j < 3; ++j)
                brick(d, {.74F + j * .133F, 1.46F, z}, {.075F, .36F, .315F},
                      j == 0 ? livery : metal);
        }
        const Vec3 pivot{0, 1.46F, 0};
        const float co = std::cos(pitch), si = std::sin(pitch);
        const auto elevate = [&](Vec3 v) {
            return Vec3{co * v.x - si * v.y, si * v.x + co * v.y, v.z};
        };
        for (auto i = barrel; i < d.vertices.size(); ++i) {
            auto &v = d.vertices[i];
            v.position = pivot + elevate(v.position - pivot);
            if (v.normal != kEmissiveWorldNormal)
                v.normal = elevate(v.normal);
        }
        // The lift arms stay attached to the yoke while the scanner slews independently.
        const float eye = 1.87F + .31F * deployed;
        for (float s : {-1.F, 1.F}) {
            strut(d, {-.39F, 1.46F, s * .47F}, {-.38F, eye - .14F, s * .14F}, .098F, .14F,
                  graphite);
            strut(d, {-.29F, 1.53F, s * .44F}, {-.28F, eye - .14F, s * .14F}, .055F, .065F, steel);
        }
        brick(d, {-.33F, eye - .14F, 0}, {.33F, .139F, .4F}, metal);
        transform(d, first, feet, aim - 1.57079633F, {1, 1, 1});
        first = d.vertices.size();
        if (mars) {
            // A recessed monocular with a cage and a single blade antenna.
            plate(0, .55F, livery,
                  {{-.36F, eye - .18F},
                   {.22F, eye - .18F},
                   {.32F, eye + .17F},
                   {.18F, eye + .28F},
                   {-.35F, eye + .28F}});
            brick(d, {.25F, eye + .043F, 0}, {.25F, .39F, .41F}, graphite);
            brick(d, {.38F, eye + .043F, 0}, {.055F, .295F, .307F}, glass);
            brick(d, {.414F, eye + .043F, 0}, {.025F, .195F, .195F}, optic, true);
            strut(d, {-.25F, eye + .15F, -.195F}, {-.37F, eye + .32F + .28F * deployed, -.195F},
                  .058F, .081F, metal);
            for (float s : {-1.F, 1.F}) {
                brick(d, {.025F, eye + .03F, s * .292F}, {.42F, .27F, .075F}, basalt);
                brick(d, {.06F, eye + .03F, s * .335F}, {.072F, .169F, .023F}, optic, true);
            }
        } else {
            // Panoramic visor under an overhanging ceramic brow.
            plate(0, .91F, white,
                  {{-.41F, eye - .09F},
                   {.25F, eye - .09F},
                   {.37F, eye + .18F},
                   {-.22F, eye + .18F},
                   {-.41F, eye + .06F}});
            brick(d, {.18F, eye, 0}, {.36F, .205F, .935F}, tire);
            brick(d, {.365F, eye, 0}, {.026F, .065F, .817F}, optic, true);
            for (float s : {-1.F, 1.F})
                brick(d, {.21F, eye, s * .474F}, {.3F, .065F, .02F}, optic, true);
            brick(d, {.02F, eye + .18F, 0}, {.43F, .036F, .24F}, livery);
        }
        const Vec3 scanner = feet - Vec3{std::sin(aim), 0, -std::cos(aim)} * .33F;
        transform(d, first, scanner, camera - 1.57079633F, {1, 1, 1});
    };
    const auto &m = c.mule;
    if (m.active()) {
        shadow(m.position, 7.55F, 2.52F);
        const auto first = d.vertices.size();
        // Uncrewed electric prime mover. A sensor belt wraps the short wedge
        // between two battery towers. The load sits inside the side rails.
        brick(d, {0, .76F, 0}, {9.69F, .59F, 1.76F}, graphite);
        brick(d, {1.23F, 1.02F, 0}, {7.54F, .26F, 2.84F}, metal);
        for (float s : {-1.F, 1.F})
            brick(d, {1.23F, 1.15F, s * .83F}, {7.54F, .024F, .54F}, tire);
        if (mars) {
            // Paired traction housings protect the recessed cooling stack.
            plate(0, 2.31F, graphite,
                  {{-4.86F, .63F},
                   {-2.43F, .63F},
                   {-2.43F, 2.47F},
                   {-3.56F, 2.47F},
                   {-4.86F, 1.82F}});
            brick(d, {-4.86F, 1.28F, 0}, {.16F, 1.2F, 1.59F}, tire);
            for (int i = 0; i < 5; ++i)
                brick(d, {-4.96F, .86F + i * .175F, 0}, {.11F, .082F, 1.34F}, basalt);
            brick(d, {-4.97F, 1.82F, 0}, {.15F, .13F, 1.27F}, beacon, true);
            for (float s : {-1.F, 1.F}) {
                plate(s * 1.05F, .78F, livery,
                      {{-5.1F, 1.21F},
                       {-4.73F, .8F},
                       {-2.43F, 1.27F},
                       {-2.43F, 2.52F},
                       {-4.4F, 2.52F},
                       {-5.1F, 2.09F}});
                plate(s * 1.12F, .79F, basalt,
                      {{-3.63F, 1.62F},
                       {-2.42F, 1.62F},
                       {-2.42F, 2.85F},
                       {-2.65F, 3.04F},
                       {-3.44F, 3.04F},
                       {-3.63F, 2.73F}});
                for (int i = 0; i < 4; ++i)
                    brick(d, {-3.43F + i * .263F, 2.63F, s * 1.19F}, {.125F, .91F, .79F}, graphite);
                brick(d, {-3.04F, 2.12F, s * 1.529F}, {1.08F, .13F, .086F}, brass);
                for (int j = 0; j < 3; ++j)
                    strut(d, {-4.6F + j * .211F, 1.71F, s * 1.45F},
                          {-4.41F + j * .211F, 2.19F, s * 1.45F}, .038F, .111F, graphite);
                brick(d, {-4.25F, 1.55F, s * 1.455F}, {.81F, .077F, .04F}, beacon, true);
                brick(d, {-5.09F, 1.79F, s * 1.045F}, {.15F, .44F, .63F}, tire);
                for (float z : {.906F, 1.18F})
                    brick(d, {-5.178F, 1.79F, s * z}, {.025F, .236F, .153F}, coolant, true);
                plate(s * 1.02F, .92F, basalt,
                      {{-5.14F, .76F},
                       {-4.79F, .51F},
                       {-4.53F, .98F},
                       {-4.67F, 1.37F},
                       {-5.14F, 1.31F}});
                strut(d, {-4.52F, 1.998F, s * .4F}, {-3.41F, 2.56F, s * .4F}, .154F, .149F, brass);
            }
            brick(d, {-3.01F, 2.6F, 0}, {.91F, .42F, .91F}, livery);
            brick(d, {-3.49F, 2.64F, 0}, {.136F, .35F, .54F}, tire);
            brick(d, {-3.564F, 2.64F, 0}, {.044F, .235F, .235F}, beacon, true);
            strut(d, {-2.64F, 2.62F, -.38F}, {-2.46F, 3.39F, -.38F}, .09F, .127F, metal);
        } else {
            plate(0, 2.15F, graphite,
                  {{-5.F, .94F},
                   {-4.56F, .58F},
                   {-2.46F, .58F},
                   {-2.46F, 2.5F},
                   {-3.18F, 2.5F},
                   {-4.96F, 1.58F}});
            plate(0, 1.64F, white,
                  {{-4.98F, 1.42F},
                   {-2.86F, 1.73F},
                   {-2.56F, 2.51F},
                   {-3.22F, 2.51F},
                   {-4.98F, 1.69F}});
            brick(d, {-4.98F, 1.29F, 0}, {.13F, .38F, 1.94F}, tire);
            brick(d, {-5.055F, 1.35F, 0}, {.025F, .068F, 1.89F}, beacon, true);
            brick(d, {-5.04F, .85F, 0}, {.16F, .17F, 1.97F}, metal);
            strut(d, {-4.88F, 1.75F, 0}, {-3.21F, 2.53F, 0}, .54F, .07F, livery);
            // Panoramic scanner above the sloping equipment bay.
            brick(d, {-3.03F, 2.59F, 0}, {.78F, .25F, 1.36F}, tire);
            brick(d, {-3.43F, 2.6F, 0}, {.04F, .08F, .92F}, beacon, true);
            brick(d, {-2.98F, 2.75F, 0}, {.8F, .1F, 1.43F}, white);
            for (float s : {-1.F, 1.F}) {
                plate(s * 1.09F, .63F, graphite,
                      {{-4.91F, 1.22F},
                       {-2.43F, 1.22F},
                       {-2.43F, 3.F},
                       {-2.94F, 3.F},
                       {-4.91F, 1.8F}});
                plate(s * 1.12F, .69F, livery,
                      {{-4.71F, 1.77F},
                       {-3.01F, 1.77F},
                       {-2.51F, 2.94F},
                       {-3.01F, 2.94F},
                       {-4.71F, 1.89F}});
                plate(s * 1.15F, .71F, white,
                      {{-3.15F, 1.67F},
                       {-2.45F, 1.67F},
                       {-2.45F, 3.08F},
                       {-2.94F, 3.08F},
                       {-3.39F, 2.81F}});
                for (int j = 0; j < 4; ++j)
                    strut(d, {-3.06F, 1.98F + j * .19F, s * 1.515F},
                          {-2.59F, 2.09F + j * .19F, s * 1.515F}, .032F, .093F, tire);
                plate(s * 1.13F, .67F, white,
                      {{-5.08F, .81F},
                       {-4.66F, .7F},
                       {-4.38F, 1.43F},
                       {-4.83F, 1.89F},
                       {-5.08F, 1.7F}});
                brick(d, {-5.09F, 1.29F, s * 1.17F}, {.07F, .65F, .28F}, tire);
                brick(d, {-5.135F, 1.29F, s * 1.17F}, {.03F, .49F, .09F}, beacon, true);
                brick(d, {-4.02F, 1.56F, s * 1.416F}, {1.39F, .067F, .03F}, beacon, true);
                strut(d, {-4.84F, 1.77F, s * .51F}, {-3.27F, 2.501F, s * .51F}, .21F, .049F,
                      graphite);
                for (int j = 0; j < 4; ++j)
                    brick(d, {-4.48F + j * .197F, 1.972F + j * .092F, s * .51F},
                          {.105F, .06F, .17F}, metal);
                brick(d, {-5.025F, 1.062F, s * .52F}, {.15F, .13F, .51F}, graphite);
                brick(d, {-5.104F, 1.062F, s * .52F}, {.025F, .06F, .255F}, stripe, true);
            }
        }
        for (float s : {-1.F, 1.F}) {
            brick(d, {1.25F, 1.24F, s * 1.33F}, {7.5F, .31F, .29F}, graphite);
            brick(d, {.04F, .69F, s * .94F}, {3.25F, .48F, .44F}, tire);
            brick(d, {.04F, .515F, s * 1.15F}, {3.1F, .146F, .2F}, metal);
            if (mars) {
                for (int i = 0; i < 4; ++i) {
                    const float x = -1.36F + i * .7F;
                    strut(d, {x, .52F, s * 1.16F}, {x + .34F, 1.12F, s * 1.32F}, .18F, .29F,
                          basalt);
                }
            } else {
                plate(s * 1.313F, .24F, white,
                      {{-1.64F, .96F},
                       {-1.22F, .52F},
                       {.99F, .52F},
                       {1.38F, .96F},
                       {1.14F, 1.25F},
                       {-1.5F, 1.25F}});
                brick(d, {-.15F, .954F, s * 1.44F}, {2.66F, .143F, .023F}, livery);
            }
            for (float x : {-4.02F, -2.53F, 2.16F, 3.87F}) {
                wheel({x, .605F, s * 1.26F}, .605F, .59F, -dot(m.position, c.forward) / .605F, s);
                wheel({x, .605F, s * 1.56F}, .32F, .07F, 0, s);
                brick(d, {x, .61F, s * 1.64F}, {.18F, .18F, .045F}, livery);
                if (mars) {
                    brick(d, {x, 1.22F, s * 1.37F}, {1.33F, .26F, .51F}, basalt);
                    for (float sign : {-1.F, 1.F})
                        brick(d, {x + sign * .486F, 1.22F, s * 1.623F}, {.12F, .31F, .082F}, brass);
                } else {
                    plate(s * 1.37F, .52F, white,
                          {{x - .78F, 1.08F},
                           {x + .77F, 1.08F},
                           {x + .59F, 1.41F},
                           {x - .45F, 1.41F}});
                }
                brick(d, {x, 1.23F, s * 1.638F}, {.56F, .09F, .023F}, graphite);
                brick(d, {x, 1.23F, s * 1.653F}, {.38F, .045F, .014F}, beacon, true);
            }
            for (float x : {-1.7F, .07F, 1.53F, 3.8F}) {
                plate(s * 1.4F, .22F, livery,
                      {{x - .24F, 1.F}, {x + .22F, 1.F}, {x + .4F, 1.56F}, {x - .06F, 1.56F}});
                brick(d, {x + .15F, 1.56F, s * 1.4F}, {.45F, .06F, .23F}, steel);
            }
            const float angle = 1.42F - 1.73F * float(m.doors) / Convoy::ramp;
            const Vec3 hinge{5, 1.07F, s * .88F};
            const auto ramp = Vec3{std::cos(angle), std::sin(angle), 0} * 3.64F;
            strut(d, hinge, hinge + ramp, .86F, .16F, metal);
            strut(d, hinge + ramp * .9F, hinge + ramp, .87F, .18F, stripe);
            strut(d, hinge + ramp * .11F, hinge + ramp * .83F, .25F, .168F, livery);
            strut(d, {4, .6F, s * 1.16F}, hinge + ramp * .38F, .12F, .12F, shell);
        }
        transform(d, first, m.position, yaw, {1, 1, 1});
        for (int j = m.released; j < m.count; ++j) {
            const auto feet = c.load(j);
            const auto start = d.vertices.size();
            piston(feet, c.heading(), 0, c.heading(), 0, 0, c.roll(j));
            // Tilt the tracks with the ramp as each axle crosses the hinge.
            const float along = dot(feet - m.position, c.forward);
            const auto height = [](float x) {
                return 1.15F * std::clamp((8.5F - x) / 3.5F, 0.F, 1.F);
            };
            const float angle = std::atan2(height(along + 1.4F) - height(along - 1.4F), 2.8F);
            if (!angle)
                continue;
            const float rise =
                std::max(0.F, .5F * (height(along + 1.4F) + height(along - 1.4F)) - height(along));
            const float co = std::cos(angle), si = std::sin(angle);
            const auto tilt = [&](Vec3 v) {
                const float x = dot(v, c.forward);
                return v + c.forward * (x * (co - 1) - v.y * si) +
                       Vec3{0, x * si + v.y * (co - 1), 0};
            };
            for (auto i = start; i < d.vertices.size(); ++i) {
                auto &v = d.vertices[i];
                v.position = feet + Vec3{0, rise, 0} + tilt(v.position - feet);
                if (v.normal != kEmissiveWorldNormal)
                    v.normal = tilt(v.normal);
            }
        }
    }
    for (const auto &p : c.units)
        if (p.hull > 0) {
            shadow(p.feet, 2.5F, 1.7F);
            piston(p.feet, p.yaw, p.pitch, p.camera, p.reload, p.settle, 1.F);
        }
}
