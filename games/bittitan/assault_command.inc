// The Cold Plant's two transfer circuits run the length of the hangar
// and turn down into the removable core cassette at Flight Dispatch.
{
    Yard bay{y.mesh, y.physics, y.solids, y.navigationBlocks, {}};
    constexpr Color enamel{.84F, .86F, .79F}, petrol{.075F, .32F, .4F}, oxygen{.24F, .83F, .99F},
        fuel{1.F, .39F, .09F}, glass{.055F, .09F, .12F};
    const auto centre = command.center();
    const auto core = a::center(6);
    const float apronH = a::center(5).y;
    const float front = command.bounds().min.z;
    const float halfWidth = commandSize.x * .5F;
    auto lamp = [&](Vec3 p, Color color, float size, float reach) {
        lamps_.push_back({p, {}, color, size, size, reach, Lamp::Kind::bulb});
    };
    auto strip = [&](float x, float h, float z, float w, float height, Color color) {
        bay.art(x, h - height * .5F, z, w, height, .12F, color);
        lamps_.push_back({{x, h, z - .075F}, {0, 0, -1}, color, w, height, 0, Lamp::Kind::panel});
    };
    auto finishBay = [&](bool fine = false) {
        emit_surfaces(bay.mesh, bay.surfaces, fine);
        bay.surfaces.clear();
    };
    // The transfer road climbs between the two storage banks. Give the
    // vessels retaining plinths, access hatches and independent feed lines.
    // Leave the space between the banks open for both deployment points.
    const auto crossing = a::feature("Command bridge").bounds();
    const float abutment = a::surface(114, crossing.min.z);
    const float run = crossing.max.z - crossing.min.z;
    auto span = [&](float x, float z, float height) {
        return Vec3{x, std::lerp(abutment, apronH, (z - crossing.min.z) / run) + height, z};
    };
    const auto foundation = a::feature("Cold Plant").bounds();
    bay.solid(centre.x, apronH - 9, foundation.min.z + 5, commandSize.x + 128, 8, 10, concrete);
    bay.art(centre.x, apronH - 4.5F, foundation.min.z, commandSize.x + 128, .68F, .44F, petrol);
    for (float x : {77.F, 114.F}) {
        const float gap = x == 77 ? 3.F : 11.4F;
        for (float sign : {-1.F, 1.F}) {
            const float edge = x + sign * gap;
            girder(bay, span(edge, 785, -4), span(edge, 837, -4), 1.35F, 1.1F, petrol);
            for (int k = 0; k < 8; ++k) {
                const float z = 785 + 6.5F * k;
                girder(bay, span(edge, z, k % 2 ? -4 : -.4F),
                       span(edge, z + 6.5F, k % 2 ? -.4F : -4), .74F, .62F, light);
                girder(bay, span(edge, z, .047F), span(edge, z + 3, .047F), .36F, .061F, enamel);
                if (k % 2 == 0)
                    lamp(span(edge, z + 3, .17F), x == 77 ? oxygen : fuel, .31F, 5);
            }
        }
    }
    for (float sign : {-1.F, 1.F}) {
        const auto stripe = sign < 0 ? oxygen : fuel;
        const float bank = centre.x + 60 * sign;
        const float outer = bank + sign * 25;
        const float house = 103 + sign * 12;
        const float pump = a::surface(house, 742);
        // Skirting closes the downhill gap beneath the valve room's walls.
        bay.solid(103 + sign * 15, pump - 1.6F, 735.5F, .65F, 1.6F, 5, concrete);
        bay.solid(103 + sign * 10.8F, pump - 1.6F, 733, 8.4F, 1.6F, .65F, concrete);
        bay.solid(house, pump + 11, 742, 4.4F, 3.7F, 13, petrol);
        for (int i = 0; i < 7; ++i)
            bay.art(house, pump + 11.31F + i * .44F, 735.45F, 3.6F, .22F, .5F, glass);
        strip(house, pump + 7.65F, 732.58F, 5, .64F, stripe);
        bay.solid(house, pump - .9F, 739, 2.8F, 2.65F, 3.3F, carbon);
        strip(house, pump + 1.28F, 737.28F, 2, .26F, stripe);
        lamp({house, pump + 6, 735}, stripe, .47F, 10);
        for (float z : {722.F, 763.F}) {
            const float h = a::surface(bank, z);
            bay.solid(bank, h - 8, z, 30, 8, 31, marine);
            bay.collide({{bank - 9, h + 22, z - 9}, {bank + 9, h + 26, z + 9}});
            tank_section(bay, {bank, h + 26, z}, 6, 5, 2.45F, petrol);
            bay.collide({{bank - 4, h + 26, z - 4}, {bank + 4, h + 28.45F, z + 4}});
            tank_section(bay, {bank, h + 27.4F, z}, 5.52F, 5.52F, .41F, stripe);
            const float stack = bank + sign * 16.7F;
            bay.solid(stack, h - 2.35F, z, 2.88F, 29.4F, 3.1F, petrol);
            bay.solid(bank + sign * 10, h + 26.12F, z, 13, 1.74F, 2.1F, light);
            for (int i = 0; i < 6; ++i)
                bay.art(stack, h + 2 + 4.5F * i, z, 3.24F, .65F, 3.54F, stripe);
            for (float dx : {-3.F, 3.F}) {
                const float x = bank + dx;
                bay.solid(x, h - 1.9F, z - 16.2F, 1.2F, 21, 1.2F, blue);
                bay.art(x, h + 4, z - 16.84F, .58F, 14.4F, .24F, stripe);
                strip(x, h + 19.3F, z - 16.82F, 1, .48F, stripe);
            }
            bay.solid(bank, h + 10, z - 16.6F, 9.3F, .8F, 3.3F, slate);
            bay.art(bank, h + 10.74F, z - 18.25F, 9.6F, .32F, .27F, gold);
            lamp({bank, h + 9, z - 18}, stripe, .38F, 10);
            lamp({stack, h + 27.47F, z}, fuel, .64F, 6);
        }
        // The large manifolds are below the road bridge. An exposed top
        // ledge gives pilots a narrow alternate crossing with no rail.
        bay.solid(bank, abutment - 5.8F, 808, 4.4F, 4.4F, 58, petrol);
        bay.art(bank, abutment - 2.23F, 808, 4.6F, .52F, 58, stripe);
        for (int i = 0; i < 6; ++i)
            bay.art(bank, abutment - 6, 782 + i * 10.F, 4.95F, 4.55F, .64F, light);
        // Steps catch the outboard feed line just below the sill.
        for (int i = 0; i < 3; ++i)
            bay.solid(bank + sign * (4 + i * 2.F), abutment - 6, 834, 2, 6.F + 1.62F * i, 6, blue);
        for (float z : {698.F, 738.F, 782.F}) {
            const float h = a::surface(outer, z);
            depot::summit::pier(bay, outer, h - 1, z, a::relief_at(outer, z) - 9);
            bay.solid(outer, h - 2, z, 5, 4, 10, concrete);
            bay.art(outer, h + 1.5F, z, 5.08F, .51F, 10.22F, stripe);
        }
        girder(bay, {outer, 1153, 688}, {outer, abutment - 2, 785}, 5, 3, carbon);
        // Foundation and retaining columns descend to the actual rim.
        bay.solid(centre.x + 95 * sign, apronH - 9, 909, 12, 8, 124, slate);
        for (float z : {844.F, 889.F, 948.F}) {
            const float h = a::relief_at(outer, z) - 8;
            depot::summit::pier(bay, outer, apronH - 1, z, h);
            girder(bay, {outer, h + 2, z}, {bank, apronH - 1, z}, 4.5F, 4, petrol);
        }
        finishBay();
    }

    // The compressor banks frame the entrance like a pair of turbine halls.
    // Their maintenance galleries turn through the open side doors and
    // descend inside the hangar, leaving the cross aisle clear underneath.
    const float gallery = apronH + 8.5F;
    for (float sign : {-1.F, 1.F}) {
        const auto stripe = sign < 0 ? oxygen : fuel;
        const float bank = centre.x + sign * 60;
        const float outer = centre.x + sign * 91;
        const float entry = centre.x + sign * 23;
        ramp({outer, apronH, 839}, {outer, gallery, 859}, 7, petrol);
        bay.solid(outer, gallery - .8F, 881, 8, .8F, 44, slate);
        bay.solid((entry + outer) * .5F, gallery - .8F, 900, 60, .8F, 6, blue);
        bay.solid(entry, gallery - .8F, 900, 8, .8F, 6, blue);
        ramp({entry, gallery, 897}, {entry, apronH, 878}, 6.5F, petrol);
        for (float z : {862.F, 877.F, 892.F}) {
            bay.solid(outer + sign * 3, apronH, z, 1.9F, 7.7F, 2.6F, concrete);
            bay.solid(outer + sign * 3.66F, gallery, z + 2, .44F, 1.28F, 11, marine);
            bay.art(outer + sign * 3.66F, gallery + 1.21F, z + 2, .57F, .24F, 11.15F, stripe);
            girder(bay, {outer + sign * 3, apronH + 3, z}, {outer - sign * 3, gallery - .64F, z},
                   1.2F, 1.2F, petrol);
            lamp({outer, gallery - 1, z}, stripe, .36F, 8);
        }
        for (float offset : {45.F, 58.F, 71.F, 83.F}) {
            const float x = centre.x + sign * offset;
            bay.solid(x, gallery, 902.7F, 7, 1.11F, .48F, blue);
            bay.art(x, gallery + 1.05F, 902.7F, 7.3F, .18F, .55F, stripe);
            girder(bay, {x, apronH + 4.7F, 894.9F}, {x, gallery - .6F, 902}, .57F, .85F, slate);
        }
        // Partial-height side walls and open ends shelter the lower path.
        // A covered crossover connects the condenser steps to Operations.
        for (float z : {864.F, 886.F}) {
            bay.solid(outer + sign * 3.8F, apronH, z, .87F, 7.7F, 10, petrol);
            bay.art(outer + sign * 3.8F, apronH + 1.2F, z, .98F, .41F, 10.3F, enamel);
        }
        bay.solid(outer - sign * 1.8F, apronH, 876, 3.9F, 1.42F, 4, slate);
        bay.solid(bank, apronH + 9.5F, 912, 38, 1, 16, petrol);
        for (float offset : {-17.F, 17.F}) {
            const float x = bank + offset;
            bay.solid(x, apronH, 916, 1.84F, 9.5F, 3, concrete);
            bay.art(x, apronH + 3, 916, 1.99F, .85F, 3.2F, stripe);
            girder(bay, {x, apronH + 6, 916}, {x, apronH + 9.8F, 905}, .76F, .94F, marine);
            lamp({x, apronH + 8.9F, 910}, stripe, .52F, 11);
        }
        ramp({bank, apronH, 912}, {bank, apronH + 2.1F, 917.5F}, 9, concrete);
        for (float side : {-1.F, 1.F}) {
            const float x = bank + side * 10.5F;
            const float h = apronH + 2.1F;
            // Rows of vertical fins protect a walk-through maintenance room.
            bay.solid(x, h, 938, 7, 11, 30, blue);
            bay.art(x, h + 2, 938, 7.22F, 8.2F, 30.25F, glass);
            for (int i = 0; i < 12; ++i)
                bay.art(x, h + 2.2F, 924.25F + i * 2.5F, 7.5F, 7.6F, .53F, concrete);
            for (float z : {928.F, 938.F, 948.F}) {
                tank_section(bay, {x, h + 11, z}, 3.5F, 3.22F, 2.13F, petrol);
                tank_section(bay, {x, h + 12.9F, z}, 3.23F, 3.28F, .27F, enamel);
                tank_section(bay, {x, h + 13.17F, z}, 2.84F, 2.81F, .14F, ink);
                bay.collide({{x - 2.53F, h + 11, z - 2.53F}, {x + 2.53F, h + 13.31F, z + 2.53F}});
                lamp({x - side * 4, h + 5, z}, stripe, .31F, 6);
            }
        }
        for (float z : {925.F, 948.F}) {
            bay.solid(bank, apronH + 9.1F, z, 14, .8F, 8, petrol);
            bay.art(bank, apronH + 8.95F, z, 7, .2F, .73F, enamel);
        }
        // Each compressor has two recessed fan bays and a separate feed
        // casing. The axial geometry follows the actual front of its hull.
        for (float dx : {-11.F, 11.F}) {
            const float x = bank + dx;
            const float h = apronH + 8.3F;
            bay.solid(x, apronH + .75F, 866.5F, 18, 15, 1, blue);
            bay.art(x, apronH + 1.14F, 865.96F, 15.1F, 14.4F, .18F, glass);
            for (int j = 0; j < 16; ++j) {
                auto point = [&](float phase, float radius, float z) {
                    const float theta = phase * std::numbers::pi_v<float> / 8;
                    return Vec3{x + radius * std::cos(theta), h + radius * std::sin(theta), z};
                };
                girder(bay, point(float(j), 6.68F, 865.58F), point(j + 1.F, 6.68F, 865.58F), .57F,
                       .65F, j % 4 ? light : stripe);
                if (j % 2)
                    girder(bay, point(float(j), .8F, 865.54F), point(j + 1.45F, 6, 865.54F), .6F,
                           1.36F, marine);
            }
            bay.solid(x, h - 1.1F, 865.38F, 2.2F, 2.2F, 1.35F, petrol);
            strip(x, h, 864.63F, 1.41F, .58F, stripe);
            bay.solid(x, apronH + 17, 873, 7.2F, 4, 7.2F, light);
            for (int i = 0; i < 5; ++i)
                bay.art(x, apronH + 17.46F + i * .61F, 869.32F, 6.44F, .32F, .32F, glass);
        }
        for (float offset : {-21.F, 0.F, 21.F}) {
            bay.solid(bank + offset, apronH, 866, 2, 20, 3, petrol);
            strip(bank + offset, apronH + 15, 864.4F, 1.07F, 6.1F, stripe);
        }
        // Cover the cross-apron approaches in short staggered runs.
        for (float offset : {33.F, 66.F}) {
            const float x = centre.x + sign * offset;
            const float z = offset > 50 ? 844.F : 856.F;
            bay.solid(x, apronH, z, 10, 2.36F, 3.4F, petrol);
            bay.art(x, apronH + 2.19F, z, 10.12F, .23F, 3.53F, enamel);
            strip(x, apronH + 1.73F, z - 1.77F, 9, .28F, stripe);
            for (int i = -3; i <= 3; ++i)
                bay.art(x + i * 1.3F, apronH + .19F, z, .34F, 1.16F, 3.53F, blue);
        }
        finishBay();
    }
    // Tall portal frames leave the full middle aisle open for walkers.
    for (int i = 0; i < 5; ++i) {
        float z = front + 1 + i * 20.F;
        bay.solid(centre.x, apronH + 16.6F, z, commandSize.x, .75F, 1.3F, carbon);
        bay.art(centre.x, apronH + 20, z, commandSize.x, .8F, 1.3F, light);
        for (int j = -8; j < 8; ++j) {
            float x = centre.x + j * halfWidth / 8;
            girder(bay, {x, apronH + (j % 2 ? 20 : 17.3F), z},
                   {x + halfWidth / 8, apronH + (j % 2 ? 17.3F : 20), z}, .42F, .43F, blue);
        }
        for (float sign : {-1.F, 1.F}) {
            const float x = centre.x + sign * (halfWidth - 1.2F);
            bay.solid(x, apronH, z, 1.65F, 16.6F, 1.6F, petrol);
            bay.art(x, apronH + 5, z, 1.78F, .45F, 1.75F, enamel);
            girder(bay, {x, apronH + 10, z}, {x - sign * 7, apronH + 16.8F, z}, .98F, 1.2F, blue);
            const float rail = centre.x + sign * 14;
            bay.art(rail, apronH + 15.8F, z, 4, .8F, 2.8F, slate);
            bay.art(rail, apronH + 15.5F, z, 3.3F, .32F, 2.1F, enamel);
            lamp({rail, apronH + 15.3F, z}, {.71F, .85F, 1}, .55F, 22);
        }
    }
    for (float sign : {-1.F, 1.F}) {
        const auto stripe = sign < 0 ? oxygen : fuel;
        const float rail = centre.x + sign * 20;
        const float edge = centre.x + sign * (halfWidth - 3);
        // Clamped overhead feed pipes and maintenance rail, above the
        // bay door openings and short of the Flight Dispatch roof.
        bay.solid(rail, apronH + 14.9F, front + 33, 2.6F, .75F, 67, petrol);
        bay.art(rail, apronH + 14.65F, front + 33, 3.1F, .28F, 67, carbon);
        for (float dx : {-1.F, 1.F}) {
            float line = rail + dx * .78F;
            bay.art(line, apronH + 13.35F, front + 32, .87F, .91F, 65, dx < 0 ? enamel : stripe);
            girder(bay, {line, apronH + 13.78F, core.z + dx},
                   {core.x + sign * 5, apronH + 12, core.z + dx}, .83F, .83F,
                   dx < 0 ? enamel : stripe);
        }
        for (int i = 0; i < 9; ++i) {
            const float z = front + 1 + 7.75F * i;
            bay.art(rail, apronH + 13.1F, z, 3, 1.65F, .39F, carbon);
            bay.art(rail, apronH + 13.34F, z, 3.08F, .35F, .48F, stripe);
        }
        // The outer blast walls have projecting armour ribs and a bank
        // of recessed viewing ports on the upper storey.
        const float tower = centre.x + sign * 26;
        bay.solid(tower, apronH + 6, front + 2, 16, 9, 4, blue);
        bay.art(tower, apronH + 6, front - .28F, 17, .55F, .96F, enamel);
        bay.art(tower, apronH + 14, front - .28F, 17, .69F, 1, carbon);
        for (int j = -2; j <= 2; ++j) {
            const float x = tower + j * 3.12F;
            bay.art(x, apronH + 7, front - .43F, 2.8F, 4, .29F, glass);
            strip(x, apronH + 9.8F, front - .68F, 2.32F, .44F, stripe);
            bay.art(x, apronH + 11.7F, front - .44F, 2.65F, 1.6F, .76F, light);
            bay.art(x, apronH, front - .54F, .36F, 6, .53F, carbon);
        }
        // Landing guidance continues from the short bridge through the
        // hangar. Paint sits clear of the objective's capture perimeter.
        const float lane = centre.x + sign * 9;
        bay.art(lane, apronH + .014F, front + 3, .27F, .026F, 43, enamel);
        for (int j = 0; j < 10; ++j) {
            float z = front - 16 + j * 4;
            bay.art(lane + sign * .55F, apronH + .016F, z, .32F, .035F, 2, stripe);
        }
        // The service islands break the diagonal sightlines without
        // closing the central track or the entrances to Operations.
        for (int j = 0; j < 2; ++j) {
            const float x = j ? edge - sign * 5 : centre.x + sign * 15;
            const float z = centre.z + (j ? -10 : -18) + 4 * sign;
            const float h = j ? 2.4F : 1.23F;
            bay.solid(x, apronH, z, 6.2F, h, 2.2F, petrol);
            bay.art(x, apronH + h - .16F, z, 6.32F, .18F, 2.31F, light);
            for (float face : {-1.F, 1.F}) {
                const float lip = z + face * 1.12F;
                bay.art(x, apronH + .21F, lip, 5.76F, h - .6F, .1F, glass);
                for (int k = -3; k <= 3; ++k)
                    bay.art(x + k * .72F, apronH + .24F, lip + face * .06F, .14F, h - .68F, .1F,
                            slate);
                bay.art(x, apronH + h - .35F, lip, 5.8F, .11F, .09F, stripe);
            }
            lamp({x + sign * 2.5F, apronH + h + .08F, z}, stripe, .22F, 4);
        }
        // Two independent half-yokes cradle the cassette from the sides.
        // The clear opening is 18 m across by 9 m high. The target itself
        // remains exclusively in the combat simulation and can blow apart.
        const float upright = core.x + sign * 10;
        bay.solid(upright, apronH, core.z, 1.8F, 9.1F, 4.4F, blue);
        bay.art(upright, apronH + .15F, core.z, 2.45F, 1, 5.3F, carbon);
        bay.art(upright, apronH + 8, core.z, 2.4F, 1.1F, 4.9F, enamel);
        for (float dz : {-1.7F, 1.7F}) {
            girder(bay, {upright, apronH + 8.6F, core.z + dz},
                   {core.x + sign * 6, apronH + 12.3F, core.z + dz}, 1.4F, 1.45F, enamel);
            girder(bay, {core.x + sign * 6, apronH + 12.3F, core.z + dz},
                   {core.x, apronH + 12.3F, core.z + dz}, 1.42F, 1.45F, petrol);
        }
        for (int j = 0; j < 5; ++j)
            strip(upright, apronH + 2 + j * 1.21F, core.z - 2.26F, 1.11F, .42F, stripe);
        lamp({upright, apronH + 7.8F, core.z - 2.67F}, stripe, .5F, 12);
        for (float offset : {2.F, 4.F, 6.F}) {
            const float socket = core.x + sign * offset;
            bay.art(socket, apronH + 8.3F, core.z, .75F, 3.7F, .75F, carbon);
            bay.art(socket, apronH + 8.65F, core.z, 1.1F, .6F, 1.1F, stripe);
            bay.art(socket, apronH + 10.9F, core.z, 1.1F, .75F, 1.1F, slate);
        }
        // Exposed roof hardware silhouettes the command site from the bridge.
        const float roof = apronH + 22;
        const float mast = tower + sign * 2;
        const float height = sign < 0 ? 17.F : 11.F;
        bay.solid(mast, roof, front + 13, 2.2F, height, 2.2F, blue);
        for (float h = 2; h < height; h += 4)
            bay.art(mast, roof + h, front + 13, 2.32F, 1, 2.32F, enamel);
        bay.art(mast, roof + height, front + 13, 7, 1.2F, 1.1F, carbon);
        bay.art(mast, roof + height + 1, front + 13, .28F, 5, .28F, light);
        lamps_.push_back(
            {{mast, roof + height + 6, front + 13}, {}, fuel, .76F, .76F, 5, Lamp::Kind::beacon});
    }
    finishBay(true);
    // Dispatch coordinates tanker alignment from the two side consoles and
    // the bank behind the core. Keep the large rear doors open for relief.
    const auto dispatch = a::feature("Flight Dispatch").bounds();
    for (float sign : {-1.F, 1.F}) {
        const auto stripe = sign < 0 ? oxygen : fuel;
        const float podium = centre.x + sign * 21;
        const float bulkhead = dispatch.min.z - .49F;
        bay.solid(podium, apronH + 3.9F, bulkhead, 13.8F, 7.8F, .6F, petrol);
        bay.art(podium, apronH + 4.34F, bulkhead - .35F, 12.8F, 6.62F, .16F, glass);
        strip(podium, apronH + 10.48F, bulkhead - .48F, 11.82F, .19F, enamel);
        // Instrument tracks and paired pressure readouts are physical parts
        // of the faceplate, viewed through the core yokes.
        for (int j = -3; j <= 3; ++j) {
            const float x = podium + j * 1.57F;
            const float height = 1.31F + .44F * float((3 * (j + 3) + (sign > 0 ? 3 : 1)) % 7);
            bay.art(x, apronH + 5.5F, bulkhead - .46F, .78F, 4.45F, .08F, slate);
            bay.art(x, apronH + 5.5F, bulkhead - .54F, .68F, height, .12F, stripe);
            bay.art(x, apronH + 5, bulkhead - .48F, .98F, .12F, .12F, enamel);
        }
        for (float z : {922.F, 932.F, 950.F}) {
            const bool rear = z > dispatch.min.z;
            const float x = rear ? podium : centre.x + sign * 26;
            const float width = rear ? 11.F : 6.F;
            bay.solid(x, apronH, z, width, 1.18F, 1.56F, marine);
            bay.art(x, apronH + 1.08F, z, width + .12F, .14F, 1.74F, enamel);
            for (int j = -1; j <= 1; ++j) {
                const float u = x + j * width * .31F;
                bay.solid(u, apronH + 1.18F, z + .41F, width * .27F, .84F, .3F, carbon);
                strip(u, apronH + 1.72F, z + .21F, width * .21F, .19F, stripe);
                bay.art(u, apronH + 1.27F, z - .19F, width * .19F, .14F, .48F, slate);
            }
            bay.solid(x, apronH + 6.8F, z, width, .33F, 1.23F, glass);
            bay.art(x, apronH + 6.68F, z, width - .54F, .18F, .66F, enamel);
            for (float side : {-1.F, 1.F})
                girder(bay, {x + side * width * .41F, apronH + 7, z},
                       {x + side * width * .41F, apronH + (rear ? 13 : 10), z}, .17F, .18F, carbon);
            lamp({x, apronH + 6.5F, z}, enamel, .39F, 10);
        }
        // Thick blast-door pockets and retracted slats emphasize the size
        // of the front opening from both inside and out.
        const float jamb = centre.x + sign * 16.34F;
        bay.solid(jamb, apronH, front + 1.3F, 1.51F, 16.6F, 4.4F, carbon);
        for (int i = 0; i < 8; ++i) {
            const float h = apronH + .95F + 1.9F * i;
            bay.art(jamb, h, front - .94F, 1.22F, .81F, .27F, light);
            strip(jamb, h + .19F, front - 1.11F, 1.03F, .17F, stripe);
        }
        bay.solid(centre.x + sign * 15, apronH + 15, front, 30, 1.51F, 5.1F, petrol);
        for (float dz : {-2.F, -.8F, .4F, 1.6F})
            bay.art(centre.x + sign * 15, apronH + 14.7F, front + dz, 29.8F, .42F, .57F, light);
        for (float u : {5.F, 12.F, 20.F, 27.F})
            strip(centre.x + sign * u, apronH + 15.61F, front - 2.63F, 4, .36F, stripe);
    }
    // Suspended winding drum and a broken hazard circle on the apron.
    bay.solid(core.x, apronH + 12, core.z, 8, 4.5F, 3.8F, carbon);
    strip(core.x, apronH + 14.6F, core.z - 2, 6.8F, .36F, gold);
    for (int j = 0; j < 32; ++j) {
        auto edge = [&](float n) {
            float phase = n * std::numbers::pi_v<float> / 16;
            return Vec3{core.x + 12 * std::cos(phase), apronH + .053F,
                        core.z + 7 * std::sin(phase)};
        };
        girder(bay, edge(float(j)), edge(j + .81F), .54F, .052F, j % 4 ? gold : enamel);
    }
    emit_surfaces(bay.mesh, bay.surfaces);
}
