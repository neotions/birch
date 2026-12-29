// Liquefaction line between the red ridge and the rail fan. A walker can
// follow the drainage cut under both crosses. Infantry can switch banks
// on the low bridge or take the pump galleries to the high pipe route.
{
    const auto &channel = a::feature("Haul cut");
    const auto middle = channel.center();
    const float bed = a::surface(middle.x, middle.z);
    const float bank = a::surface(channel.bounds().min.x - 24, middle.z);
    constexpr Color enamel{.17F, .36F, .4F}, oxide{.56F, .19F, .095F}, alloy{.48F, .52F, .48F},
        petrol{.064F, .135F, .165F}, frost{.64F, .81F, .81F}, signalOrange{.9F, .30F, .037F};
    auto pipe = [&](Vec3 p, Vec3 q, float r, Color coating) {
        const auto axis = normalized(q - p);
        const auto tangent =
            normalized(cross(axis, std::abs(axis.y) > .96F ? Vec3{1, 0, 0} : Vec3{0, 1, 0}));
        const auto up = cross(axis, tangent);
        auto skin = [&](Vec3 u, Vec3 v, float radius, Color col) {
            auto edge = [&](int j) {
                float t = .523598776F * j;
                return tangent * (radius * std::cos(t)) + up * (radius * std::sin(t));
            };
            for (int j = 0; j < 12; j++) {
                Vec3 r0 = edge(j), r1 = edge(j + 1);
                facet(y, u + r0, u + r1, v + r1, col);
                facet(y, u + r0, v + r1, v + r0, col);
            }
        };
        skin(p, q, r, coating);
        const int count = std::max(1, int(length(q - p) / 7.F));
        for (int k = 0; k < count; k++) {
            auto pt = birch::lerp(p, q, (k + .5F) / count);
            skin(pt - axis * .19F, pt + axis * .19F, r * 1.09F, k % 3 ? alloy : signalOrange);
        }
    };
    auto lamp = [&](float x, float h, float z) {
        y.art(x, h, z, .45F, .34F, 2.12F, carbon);
        y.art(x, h - .08F, z, .29F, .16F, 1.91F, frost);
        lamps_.push_back({{x, h - .12F, z}, {}, frost, .28F, .28F, 6.F, Lamp::Kind::bulb});
    };
    // Both galleries are open through their long axis. The ramp is sheltered
    // between the building and the edge of the channel. Its landing feeds the
    // upper pipe crossing, with a second way down through each pump house.
    for (float sign : {-1.F, 1.F}) {
        const auto &site = a::feature(sign < 0 ? "West pump gallery" : "East manifold");
        const auto b = site.bounds();
        const float x = site.center().x, z = site.center().z, w = b.max.x - b.min.x,
                    d = b.max.z - b.min.z;
        const float inner = x - sign * w * .5F, outer = x + sign * w * .5F;
        const float road = sign < 0 ? 71.F : 145.F;
        const float high = bank + 10;
        for (int i = 0; i <= 6; i++) {
            float v = b.min.z + d * i / 6;
            for (float u : {inner, outer}) {
                y.solid(u, bank - 3, v, 1.7F, 22, 1.84F, petrol);
                y.solid(u, bank - 2, v, 3.1F, 4, 3.1F, slate);
                y.art(u, bank + 2, v, 1.94F, .56F, 2.01F, signalOrange);
                y.art(u, bank + 14, v, 2.23F, .62F, 2.2F, light);
                if (i < 6) {
                    girder(y, {u, bank + 12, v}, {u, bank + 18, v + d / 6}, .41F, .48F, alloy);
                    girder(y, {u, bank + 18, v}, {u, bank + 12, v + d / 6}, .42F, .48F, alloy);
                    y.art(u, bank + 16.9F, v + d / 12, 1, 1.5F, d / 6, oxide);
                }
            }
            y.solid(x, bank + 18, v, w + 3, 1.7F, 1.31F, petrol);
            if (i % 2 == 0)
                lamp(inner + sign * 2.5F, bank + 17.7F, v);
            if (i < 6) {
                for (float e : {-1.F, 1.F}) {
                    const float awning = w * .39F;
                    slab(x + e * (w - awning) * .5F, bank + 20, v + d / 12, awning, d / 6, slate);
                    y.art(x + e * (w * .5F + .7F), bank + 19, v + d / 12, 1.6F, 1.24F, d / 6,
                          cream);
                }
                if (i == 1 || i == 4) {
                    y.solid(outer, bank - 2, v + d / 12, 1.37F, 14, d / 6, blue);
                    for (int j = 0; j < 9; j++)
                        y.art(outer, bank + 4 + .81F * j, v + d / 12, 1.78F, .29F, d / 6 - .41F,
                              carbon);
                }
            }
        }
        for (float off : {-1.F, 1.F}) {
            float u = x + sign * 5, v = z + off * d * .26F;
            // Pressure vessels with stepped shoulders and an insulated line
            // leading to the pipe bridge. Keep the flanks open for traversing.
            y.collide({{u - 4.1F, bank - 1, v - 4.1F}, {u + 4.1F, bank + 1.8F, v + 4.1F}});
            tank_section(y, {u, bank - 1, v}, 5.3F, 5.3F, 2.8F, petrol);
            auto &siteTank = crossingTanks_.emplace_back();
            siteTank.pos = {u, bank + 8.8F, v};
            Yard vessel{siteTank.shell, physics_, solids_, ignored, {}};
            tank_section(vessel, {u, bank + 1.8F, v}, 5, 5, 10.2F, off < 0 ? enamel : cream);
            for (int i = 0; i < 4; i++)
                tank_section(vessel, {u, bank + 2.45F + i * 2.59F, v}, 5.08F, 5.08F, .29F,
                             i == 3 ? signalOrange : carbon);
            tank_section(vessel, {u, bank + 12, v}, 5, 2.12F, 1.57F, slate);
            tank_section(vessel, {u, bank + 13.57F, v}, 2.12F, 2.12F, 1.45F, signalOrange);
            pipe({u, bank + 14.8F, v}, {u, bank + 16.6F, v}, 1.14F, alloy);
            pipe({u, bank + 16.6F, v}, {inner, bank + 16.6F, v}, 1.14F, alloy);
            // The finned backup compressor breaks the sightline at ankle
            // level and offers a stepping stone to the maintenance balcony.
            float px = x - sign * 6.1F, pv = v + off * 4;
            y.solid(px, bank - .7F, pv, 5.6F, 3.34F, 3.75F, petrol);
            y.art(px, bank + 2.61F, pv, 5.81F, .23F, 4, oxide);
            for (int i = -4; i <= 4; i++)
                y.art(px + i * .54F, bank + .46F, pv, .23F, 1.84F, 3.91F, alloy);
        }
        const float crossZ = a::feature("Ridge crossing").center().z;
        ramp({road, bank + .03F, crossZ - 39}, {road, high, crossZ - 7}, 7.4F, blue);
        slab(road, high, crossZ, 8, 14, blue);
        slab(inner + sign * 3.87F, high, crossZ, 8.1F, 14, slate);
        ramp({inner + sign * 4, bank + .05F, crossZ - 38}, {inner + sign * 4, high, crossZ - 7}, 7,
             slate);
        for (int k = 0; k < 3; k++) {
            float v = crossZ - 31 + 11.F * k;
            y.solid(road, bank - 2, v, 1.55F, 4.4F + 3.4F * k, 1.87F, carbon);
        }
        // A broken parapet gives infantry cover in the recessed channel.
        for (int k = 0; k < 7; ++k) {
            float v = middle.z - 46 + 15.F * k, u = middle.x + sign * (k % 3 == 1 ? 8.4F : 12.F);
            float h = a::surface(u, v);
            y.solid(u, h - 1.4F, v, 2.9F, k % 3 == 1 ? 3.F : 4.9F, 7, slate);
            y.art(u, h + (k % 3 == 1 ? 1.48F : 3.38F), v, 3.09F, .21F, 7.21F, oxide);
            for (int i = -1; i <= 1; i++)
                y.art(u - sign * 1.5F, h + .57F, v + i * 2.F, .22F, .53F, .54F, gold);
        }
        // The vent towers share one silhouette but vary in height and colour.
        const float tower = outer + sign * 7;
        for (int j = 0; j < 2; j++) {
            float h = sign > 0 ? 44.F : 33.F;
            float top = bank + h - 9 * j, v = z + j * 8;
            y.solid(tower, bank - 14, v, 4.9F, top - bank + 14, 5.F, petrol);
            tank_section(y, {tower, bank - 12, v}, 3.5F, 3.5F, top - bank + 12, enamel);
            for (int k = 0; k < 6; k++)
                tank_section(y, {tower, top - 1 - 4.F * k, v}, 3.72F, 3.72F, k < 2 ? 1.95F : .44F,
                             k % 2 ? light : signalOrange);
            tank_section(y, {tower, top, v}, 3.72F, 3.05F, 1.92F, carbon);
            y.art(tower, top + 2, v, .86F, .64F, .86F, signalOrange);
            lamps_.push_back(
                {{tower, top + 2.6F, v}, {}, signalOrange, .36F, .36F, 7.F, Lamp::Kind::beacon});
        }
    }
    for (auto name : {"Pipe crossing", "Ridge crossing"}) {
        const auto &span = a::feature(name);
        const auto bounds = span.bounds();
        const bool high = span.name == "Ridge crossing";
        const float x = span.center().x, z = span.center().z, w = bounds.max.x - bounds.min.x;
        float top = high ? bank + 10 : bank + .07F;
        slab(x, top, z, w, 7, blue);
        for (float sign : {-1.F, 1.F}) {
            float v = z + sign * 3.4F;
            pipe({bounds.min.x, top - 1.88F, v}, {bounds.max.x, top - 1.88F, v}, .94F,
                 high ? gold : alloy);
            for (int k = 0; k < 10; k++) {
                float u = bounds.min.x + (k + .5F) * w / 10;
                y.art(u, top - 2.95F, v, .42F, 3.F, 2.34F, petrol);
                if (k % 3 != 1)
                    y.solid(u, top, v, w / 10 - .2F, 1.17F, .61F, k % 2 ? carbon : blue);
                y.art(u, top + .015F, z + sign * 2.42F, w / 10 - .45F, .045F, .28F, cream);
            }
            for (float u : {86.F, 134.F}) {
                y.solid(u, bed - 3, v, 1.51F, top - bed + 2.9F, 2.28F, petrol);
                girder(y, {u, top - 6, v}, {u - sign * 6, top - 1, v}, .73F, 1.12F, alloy);
                lamp(u, top - 2.F, z);
            }
        }
    }
    flush();
}
