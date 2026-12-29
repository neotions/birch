// The shoulder of the mountain below the pump works. The cuts between the
// long beds climb along the grain, with short overlooks across the ascent.
{
    constexpr Color shale{.45F, .161F, .092F}, enamel{.155F, .30F, .31F}, amber{1.F, .39F, .072F};
    // Tilted beds emerge from the slope at one end. Both the sloping crown
    // and the exposed strata use the same triangles for footing and fire.
    auto bed = [&](float x, float z, float run, float depth, float rise, float angle) {
        constexpr a::Point edge[] = {{-1, -.22F}, {-.67F, -.89F}, {.19F, -.81F},
                                     {.68F, -1}, {1, -.45F}, {.91F, .65F},
                                     {.35F, 1}, {-.22F, .75F}, {-.86F, .89F}};
        constexpr float scale[] = {1.F, .94F, .82F, .79F, .68F};
        constexpr float lift[] = {0, .41F, .53F, .61F, 1};
        constexpr Color iron{.255F, .099F, .061F}, ochre{.73F, .345F, .171F};
        constexpr Color layer[] = {iron, shale, ochre, basalt};
        const Vec3 along{std::cos(angle), 0, std::sin(angle)};
        const Vec3 across{-along.z, 0, along.x};
        const auto point = [&](a::Point e, int courseIndex) {
            const auto offset = (along * (e.x * run) + across * (e.z * depth)) *
                                (.5F * scale[courseIndex]);
            const float u = x + offset.x, v = z + offset.z;
            const float crest = rise * (.56F + .5F * e.x + .045F * e.z);
            return Vec3{u, a::surface(u, v) + std::lerp(-2.F, crest, lift[courseIndex]), v};
        };
        const auto peak = point({0, 0}, 4);
        auto prev = edge[std::size(edge) - 1];
        for (const auto &e : edge) {
            for (int i = 0; i < 4; ++i) {
                const auto lo = point(prev, i), hi = point(prev, i + 1);
                tri(lo, hi, point(e, i), layer[i]);
                tri(hi, point(e, i + 1), point(e, i), layer[i]);
            }
            tri(peak, point(prev, 4), point(e, 4), e.z > 0 ? clay : shale);
            prev = e;
        }
    };
    // Break the two exits from the drop rim at different distances. From
    // the west, the low end of the fin gives a view into the first hollow.
    bed(-46, -1106, 21, 8, 5.8F, .84F);
    bed(20, -1113, 13, 7, 3.1F, 2.4F);
    bed(-21, -1072, 15, 7, 2.8F, -.36F);
    bed(9, -1054, 13, 8, 3.6F, .45F);
    bed(-13, -1037, 10, 6, 2.1F, 2.96F);
    bed(60, -1051, 23, 11, 6.2F, -1.16F);
    bed(-43, -1009, 20, 9, 5.4F, -.63F);
    bed(18, -1021, 12, 6, 2.5F, .26F);
    // Beyond the radio crest, use alternating shelves rather than a single
    // cross-slope wall. The central wash stays open to the heavy column.
    bed(5, -959, 23, 9, 4.9F, 2.46F);
    bed(39, -917, 17, 9, 4.4F, .68F);
    bed(99, -903, 29, 12, 8.7F, -1.3F);
    bed(35, -883, 16, 7, 2.8F, 2.54F);
    bed(85, -865, 17, 8, 4.1F, -.85F);
    // The western flank runs up the back of the long fin, through the gap
    // at Needle saddle. The shorter bed looks back down the central wash.
    bed(23, -831, 33, 10, 8.1F, 1.21F);
    bed(43, -842, 22, 9, 4.7F, .83F);
    bed(12, -777, 28, 14, 7.5F, 2.42F);
    bed(68, -777, 16, 8, 3.4F, 2.64F);
    bed(136, -815, 30, 11, 7.6F, .38F);
    bed(44, -753, 18, 10, 5.1F, -1.13F);
    bed(81, -741, 12, 6, 2.9F, -.42F);
    flush();

    // Buried revetments alternate a low firing rest and a high armoured
    // cheek. The break between each pair is a crossing, not a dead end.
    auto breastwork = [&](float x, float z, float sign) {
        for (int i = 0; i < 3; ++i) {
            const float u = x + sign * i * 2.49F, v = z + (i == 2 ? .94F : 0);
            const float h = a::surface(u, v) + (i == 2 ? 2.57F : 1.14F);
            y.solid(u, h - 5, v, 2.5F, 5, 1.64F, i == 2 ? enamel : concrete);
            y.art(u, h - .16F, v, 2.53F, .18F, 1.78F, carbon);
            for (float s : {-1.F, 1.F}) {
                y.art(u + s * .99F, h - 1.62F, v, .21F, 1.51F, 1.77F, marine);
                y.art(u + s * .99F, h - .49F, v, .23F, .19F, 1.8F, saffron);
            }
        }
    };
    breastwork(-16, -1051, -1);
    breastwork(23, -1067, 1);
    breastwork(6, -968, -1);
    breastwork(74, -915, 1);
    breastwork(54, -852, -1);
    breastwork(76, -835, 1);
    breastwork(56, -822, -1);
    breastwork(88, -790, 1);
    breastwork(39, -710, -1);

    // The vent house is cut into the east bank. All four approaches meet
    // inside. Take the open western embrasure to the cap, slip out behind
    // the ore seam, or climb the service roof from the uphill side.
    constexpr float x = 100, z = -814;
    const float roof = std::max(a::surface(x - 8, z + 11), a::surface(x + 8, z + 11)) + 4.7F;
    slab(x, roof, z, 18, 22, marine);
    for (float s : {-1.F, 1.F}) {
        const float u = x + s * 7.3F;
        for (float t : {-1.F, 1.F}) {
            const float v = z + t * 7.2F;
            const float base = a::surface(u, v) - 4;
            y.solid(u, base, v, 2.6F, roof - base, 7.4F, enamel);
            y.solid(u, base, v + t * 2.45F, 3.7F, roof - base - 1, 1.6F, concrete);
            y.art(u, roof - 2.6F, v + t * 2.45F, 3.85F, .46F, 1.79F, amber);
            for (int j = 0; j < 5; ++j)
                y.art(u + s * 1.31F, roof - 3.35F + j * .42F, v - t, .24F, .2F, 4.5F, carbon);
        }
        y.art(x, roof - .88F, z + s * 11, 18.2F, .61F, .32F, cream);
        y.art(u, roof - 1.12F, z, 1.2F, .13F, 6.9F, gold);
        y.art(x + s * 3, roof - 1.13F, z, .67F, .2F, 19.8F, carbon);
        for (float v : {z - 6, z, z + 6})
            y.art(x + s * 3, roof - 1.18F, v, .38F, .11F, 2.4F, light);
    }
    const float lip = a::surface(x - 7, z + 2) + 1.1F;
    y.solid(x - 7, lip - 3, z + 2, 1.8F, 3, 3, slate);
    y.art(x - 7, lip - .21F, z + 2, 1.9F, .23F, 3.1F, cream);
    ramp({x + 2, a::surface(x + 2, z + 31) - .2F, z + 31},
         {x + 2, roof, z + 11}, 5.8F, slate);
    // Paired insulated exhausts make the position identifiable from below.
    for (int i = 0; i < 2; ++i) {
        const float u = x - 5, v = z - 6 + i * 6.F, h = i ? 5.F : 8.5F;
        y.solid(u, roof, v, 4.4F, 1.35F, 4.4F, carbon);
        y.collide({{u - 1.47F, roof + 1, v - 1.47F}, {u + 1.47F, roof + h, v + 1.47F}});
        tank_section(y, {u, roof + 1, v}, 2.14F, 1.61F, 1.4F, enamel);
        tank_section(y, {u, roof + 2.4F, v}, 1.61F, 1.61F, h - 2.4F, cream);
        for (float off : {2.53F, h - 1.48F, h - .25F})
            tank_section(y, {u, roof + off, v}, 1.77F, 1.77F, .26F, off < 3 ? carbon : amber);
        tank_section(y, {u, roof + h, v}, 1.28F, 1.28F, .03F, carbon);
    }
}
