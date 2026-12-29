// The stone cut, two pump galleries and five service shafts surround the
// live propellant transfer lane. Leave the gate pockets and shuttle sweep clear.
{
    using depot::cyan;
    using depot::glass;
    using depot::ivory;
    using depot::orange;
    using depot::petrol;
    using depot::freight::oxideRed;
    const Vec3 lower = a::center(2), upper = a::center(3);
    const auto hoist = a::feature("Elevator platform").bounds();
    auto trim = [&](float x, float h, float z, float w, float height, float d, Color c) {
        y.mesh.box({x - w / 2, h, z - d / 2}, {w, height, d}, c);
    };
    auto lamp = [&](float x, float h, float z, Color c) {
        lamps_.push_back({{x, h, z}, {}, c, .54F, .54F, 8.F, Lamp::Kind::bulb});
    };
    auto pallet = [&](float x, float h, float z, float w, float height, float d, Color c) {
        y.solid(x, h, z, w, height, d, c);
        trim(x, h, z, w + .12F, .24F, d + .12F, carbon);
        trim(x, h + height - .22F, z, w + .1F, .16F, d + .1F, light);
        for (float s : {-1.F, 1.F}) {
            trim(x + s * w * .36F, h, z, .22F, height + .035F, d + .1F, ink);
            trim(x + s * w * .22F, h + height - .6F, z, w * .12F, .21F, d + .06F,
                 s < 0 ? gold : ivory);
        }
    };
    // Recessed transit through the rock. The inner lintel is high enough for
    // the gate leaves and its right side opens into the fan bypass.
    y.solid(112, 957.2F, 156.5F, 32, 3.8F, 14, marine);
    y.solid(112, 957, 166.75F, 27, 4, 6.5F, blue);
    trim(112, 957, 170, 27, .52F, .45F, orange);
    for (int i = 0; i < 6; ++i)
        trim(102 + 4.F * i, 957.85F, 170, 3.1F, 2.4F, .35F, carbon);
    for (float z : {150.F, 155.5F, 162.F}) {
        trim(112, 957, z, 32, .48F, 1.36F, carbon);
        for (float s : {-1.F, 1.F})
            trim(112 + s * 9, 956.91F, z, 9, .12F, .52F, ivory);
    }
    for (float s : {-1.F, 1.F}) {
        trim(112 + s * 14.7F, 940, 155.5F, .5F, .04F, 20, gold);
        trim(112 + s * 5.5F, 940, 173, .17F, .03F, 52, ivory);
        for (int j = 0; j < 4; ++j)
            girder(y, {112 + s * 2, 940.035F, 155.F + 4 * j},
                   {112 + s * 4.5F, 940.035F, 153.F + 4 * j}, .5F, .04F, gold);
    }
    for (const auto &f : a::features()) {
        if (f.floor != 2 && f.floor != 3)
            continue;
        const auto box = f.bounds();
        const float x = f.center().x, z = f.center().z, h = f.floor == 2 ? lower.y : upper.y;
        const float w = box.max.x - box.min.x, d = box.max.z - box.min.z;
        const float s = x < lower.x ? -1.F : 1.F;
        if (f.name == "Blast baffle" || f.name == "Portal pier") {
            const bool outside = f.name == "Blast baffle";
            float height = outside ? 7.F : 17.F;
            y.solid(x, h - 1, z, w, height + 1, d, blue);
            for (float t : {-1.F, 1.F}) {
                trim(x + t * (w / 2 - .46F), h, z, .94F, height, d + .23F, light);
                trim(x + t * (w / 2 - .46F), h + 2, z, 1, 1.4F, d + .29F, orange);
            }
            trim(x, h + height - .95F, z, w + .27F, .95F, d + .32F, carbon);
            for (float i = 1; i < height - 1; i += 2)
                trim(x, h + i, z, w - 2.4F, .5F, d + .18F, slate);
            if (!outside) {
                trim(x, h + 5, box.max.z + .1F, 3.4F, .44F, .36F, ivory);
                lamp(x, h + 5, box.max.z + .4F, ivory);
            }
        } else if (f.name.ends_with("pump bank") || f.name == "Heat exchangers") {
            // Standpipes carry a continuous, walkable deck. Ground level has
            // a cross-cut between the two machines, with sight out to the aisle.
            const bool pumps = f.floor == 2;
            const float top = h + (pumps ? 6.F : 8.F);
            slab(x, top, z, w, d, petrol);
            const float radius = std::min(3.3F, d * .157F);
            for (float t : {-1.F, 1.F}) {
                float az = z + t * (d / 2 - radius - .5F);
                y.collide({{x - radius * .88F, h, az - radius * .88F},
                           {x + radius * .88F, top - 1, az + radius * .88F}});
                tank_section(y, {x, h, az}, radius, radius, top - h - 1, pumps ? ivory : blue);
                for (float i : {h + .22F, h + 1.8F, top - 1.75F})
                    tank_section(y, {x, i, az}, radius + .07F, radius + .07F, .43F,
                                 i == h + 1.8F ? orange : carbon);
                for (float u : {-1.F, 1.F}) {
                    float edge = x + u * (w / 2 - .53F);
                    y.solid(edge, h, az, 1, top - h - 1, 1.6F, marine);
                    trim(edge, h + .7F, az, 1.05F, 1.8F, 1.65F, gold);
                    trim(edge, top - 1, az, 1.17F, .42F, 2.2F, ivory);
                }
                trim(x + t * w / 2, top - .7F, z, .16F, .39F, d, orange);
            }
            trim(x, top - 1.16F, z, w - .5F, .2F, .58F, cyan);
            lamp(x, top - 1.37F, z, cyan);
            // Entrances stop short of the transverse fan and trolley routes.
            if (pumps)
                ramp({x, h, box.min.z - 14}, {x, top, box.min.z}, 7, slate);
            pallet(x + s * 2, top, z + s * d * .2F, w * .39F, 1.25F, 3.2F, oxideRed);
        } else if (f.name == "Winch room") {
            hall({x, h, z}, w, d, 10);
            trim(x, h + 9, box.min.z - .68F, w, .54F, .24F, orange);
            for (float t : {-1.F, 1.F}) {
                float u = x + t * w * .36F, v = z + t * d * .36F;
                trim(u, h + 3, v + t * d * .14F, w * .25F, 2.3F, .76F, glass);
                trim(u, h + 5.32F, v + t * d * .14F, w * .26F, .21F, .84F, cyan);
                pallet(u, h, v - t * 2.4F, 3.6F, 2.3F, 4, petrol);
            }
            trim(x, h + 9.8F, z, w, .2F, 1.5F, ivory);
            lamp(x, h + 8.7F, z, ivory);
        } else if (f.name == "Lift drive" || f.name == "Brake motor") {
            float height = f.floor == 2 ? 5.F : 3.2F;
            y.solid(x, h, z, w, height, d, marine);
            for (float i = 1; i < d - 1; i += 1.45F)
                trim(x, h + .42F, box.min.z + i, w + .24F, height - .87F, .42F, slate);
            trim(x, h + height - .5F, z, w + .3F, .33F, d + .18F, gold);
            for (float t : {-1.F, 1.F})
                trim(x, h + 1, z + t * d / 2, w * .7F, .4F, .28F, cyan);
        } else if (f.kind == "supply" && f.name != "Door override") {
            // Offset crates stop a straight shot through both doors. Their
            // low partners give a firing step facing the center of the room.
            pallet(x + s * w * .18F, h, z, .64F * w, 2.64F, .83F * d,
                   f.name == "Empty racks" ? blue : oxideRed);
            pallet(x - s * w * .34F, h, z - .12F * d, .29F * w, 1.17F, .6F * d, cream);
        }
    }
    // The shuttle owns the whole width of this crossing when it moves.
    const auto &track = a::feature("Tank shuttle track");
    const Vec3 middle = track.center();
    const float lengthX = track.bounds().max.x - track.bounds().min.x;
    for (float s : {-1.F, 1.F}) {
        trim(middle.x, lower.y, middle.z + s * 3.35F, lengthX, .037F, .87F, ink);
        trim(middle.x, lower.y + .037F, middle.z + s * 3.35F, lengthX, .021F, .29F, light);
        trim(middle.x, lower.y, middle.z + s * 5.24F, lengthX, .034F, .18F, gold);
        for (float x = track.bounds().min.x + 1; x < track.bounds().max.x - 1; x += 3)
            girder(y, {x, lower.y + .02F, middle.z + s * 5.44F},
                   {x + 1, lower.y + .02F, middle.z + s * 6.3F}, .71F, .04F, orange);
    }
    // Staggered staging loads break up the lower perimeter and protect the
    // ready-room exits. Leave the centre doors and shaft approaches open.
    const auto ready = a::feature("Resistance ready room").bounds();
    for (float z : {ready.min.z, ready.max.z})
        pallet(ready.max.x - 9, lower.y, z, 17, 3.7F, 2, petrol);
    pallet(72, 940, 263, 10, 1.33F, 5, oxideRed);
    pallet(82, 940, 276, 7, 3.6F, 8, blue);
    pallet(137, 940, 274, 13, 2.65F, 5, ivory);
    pallet(153, 940, 282, 10, 1.3F, 6, oxideRed);
    pallet(52, 940, 219, 8, 2.3F, 11, petrol);
    pallet(170, 940, 194, 11, 2.3F, 7, oxideRed);
    pallet(182, 940, 246, 7, 3.6F, 9, blue);
    pallet(70, 940, 176, 6, 1.3F, 5, cream);
    pallet(57, 1100, 257, 11, 2.65F, 6, blue);
    pallet(176, 1100, 205, 10, 3.6F, 7, oxideRed);
    // A colour stays with its shaft on both decks. Short returns at elbows
    // let pilots cut corners, while the centre stripe leads to the opening.
    for (const auto &f : a::features()) {
        if (f.kind != "passage" || (f.floor != 2 && f.floor != 3))
            continue;
        const bool base = f.floor == 2;
        const float h = base ? lower.y : upper.y;
        const char route = f.name.front();
        const Color paint = route == 'A'   ? cyan
                            : route == 'B' ? saffron
                            : route == 'C' ? orange
                            : route == 'D' ? mint
                                           : ivory;
        const auto tip = f.p[f.count - 1];
        for (int i = 1; i < f.count; ++i) {
            auto u = f.p[i - 1], v = f.p[i];
            const float run = std::hypot(v.x - u.x, v.z - u.z);
            const float begin = base && route == 'E' && i == 1 ? 1.1F : 0.F;
            const float end = run - (i == f.count - 1 ? 4.25F : 0.F);
            if (end <= begin)
                continue;
            const Vec3 forward{(v.x - u.x) / run, 0, (v.z - u.z) / run};
            const Vec3 across{forward.z, 0, -forward.x};
            const Vec3 start{u.x, h + .026F, u.z + (!base && route == 'E' ? .25F : 0.F)};
            girder(y, start + forward * begin, start + forward * end, .43F, .048F, paint);
            // The last bend is deliberately open. Dropping from an upper
            // ledge or stepping out of a moving cage must never catch a lintel.
            if ((u.x != v.x && u.z != v.z) || end < 10 || (base && route == 'D' && i == 1) ||
                (route == 'E' && (!base || i != 2)))
                continue;
            const bool crawl = base && route == 'E' && i == 2;
            const bool arch = crawl || i == 1 || (base && route == 'D' && i == 3) ||
                              (base && route == 'A' && i == 2);
            const float rise = crawl ? 1.43F : arch ? 5.4F : 2.45F;
            const float len = end - 7.5F;
            const Vec3 c = start + forward * (end / 2);
            const bool alongX = u.z == v.z;
            for (float s : {-1.F, 1.F}) {
                auto p = c + across * (s * 3.38F);
                float w = alongX ? len : .76F, d = alongX ? .76F : len;
                y.solid(p.x, h, p.z, w, rise, d, petrol);
                trim(p.x, h + rise - .34F, p.z, w + .09F, .24F, d + .09F, paint);
                auto jamb = p - forward * (len / 2);
                trim(jamb.x, h, jamb.z, alongX ? .18F : .8F, rise, alongX ? .8F : .18F, light);
                if (arch) {
                    auto strip = jamb - forward * .11F;
                    trim(strip.x, h + .27F, strip.z, alongX ? .09F : .43F, rise - .54F,
                         alongX ? .43F : .09F, paint);
                }
            }
            if (arch) {
                y.solid(c.x, h + rise, c.z, alongX ? len : 7.52F, .6F, alongX ? 7.52F : len,
                        marine);
                auto edge = c - forward * (len / 2);
                trim(edge.x, h + rise + .1F, edge.z, alongX ? .2F : 5.9F, .33F, alongX ? 5.9F : .2F,
                     paint);
                lamp(edge.x, h + rise - .26F, edge.z, paint);
            }
        }
        // The moving cages and fan have different entry directions. Corner
        // shoes support their steel liners without closing any of four faces.
        for (float s : {-1.F, 1.F}) {
            if (base) {
                float x = tip.x + s * 4.35F;
                for (float t : {-1.F, 1.F}) {
                    float z = tip.z + t * 3.28F;
                    y.solid(x, h, z, .8F, 7, .8F, marine);
                    trim(x, h + 1, z, .92F, 3.8F, .92F, paint);
                    trim(x, h, z, 1.06F, .84F, 1.06F, carbon);
                }
                trim(x, h + 6.5F, tip.z, .92F, .5F, 7.3F, paint);
                trim(x, h + 7, tip.z, .68F, 152, .56F, petrol);
            }
            trim(tip.x + s * 4.31F, h, tip.z, .48F, .065F, 8.96F, paint);
            trim(tip.x, h, tip.z + s * 4.31F, 8, .065F, .48F, paint);
        }
        if (base && route == 'B') {
            // Short alternating jumps, with a clear vertical grapple line
            // between the cantilever tips and a final step onto the deck.
            constexpr int ledgeCount = 50; // 3.2 m rise fits a pilot's double jump
            for (int j = 1; j < ledgeCount; ++j) {
                const float side = j % 2 ? -1.F : 1.F;
                const float top = h + (upper.y - lower.y) * j / ledgeCount;
                const float x = tip.x + side * 2.49F;
                y.solid(x, top - .42F, tip.z, 3.12F, .42F, 5.8F, blue);
                trim(x, top - .33F, tip.z, 3.2F, .28F, 5.94F, paint);
                for (float t : {-1.F, 1.F})
                    girder(y, {tip.x + side * 4.23F, top - 1.1F, tip.z + t * 2.45F},
                           {x - side, top - .33F, tip.z + t * 2.45F}, .22F, .26F, marine);
            }
        }
    }
    // Four pinned guides bracket the *outside* of the moving deck. Cross
    // girders terminate at the rock ribs and miss both neighbouring cages.
    constexpr float ceiling = 1134;
    for (float s : {-1.F, 1.F}) {
        const float edge = s < 0 ? hoist.min.x : hoist.max.x;
        const float guide = edge + s * 2.37F;
        const float rock = lower.x + s * 94.6F;
        for (float z : {hoist.min.z + 1.8F, hoist.max.z - 1.8F}) {
            y.solid(guide, lower.y, z, 2.8F, upper.y - lower.y - 1, 2.7F, petrol);
            trim(edge + s * .76F, lower.y, z, .48F, upper.y - lower.y - 1, 1.12F, light);
            trim(edge + s * .52F, lower.y, z, .13F, upper.y - lower.y - 1, .44F, carbon);
            for (int j = 0; j < 16; ++j) {
                const float h = lower.y + 3 + j * 10.F;
                trim(guide, h, z, 3.36F, 1.87F, 3.08F, carbon);
                trim(guide, h + .4F, z, 3.45F, 1.08F, 3.18F, j % 3 ? gold : ivory);
            }
            // Sheaves are hung directly over the cable sockets at the deck corners.
            float cableX = edge - s * .45F, cableZ = z + (z < lower.z ? -1.35F : 1.35F);
            y.solid(cableX, 1110, cableZ, 3.2F, ceiling - 1110, 4.2F, marine);
            trim(cableX, 1110, cableZ, 3.38F, 2.6F, 4.4F, orange);
            trim(cableX, 1112.6F, cableZ, 3.64F, .64F, 4.6F, carbon);
            for (int k = 0; k < 5; ++k) {
                const float h = 965 + 30.F * k;
                const float x = (guide + rock) / 2, width = std::abs(guide - rock);
                y.solid(x, h, z, width, 2.1F, 2.8F, marine);
                trim(x, h, z, width, .38F, 3.12F, carbon);
                trim(x, h - .24F, z, width * .86F, .26F, .53F, k % 2 ? ivory : orange);
                girder(y, {rock, h - 13, z}, {rock - s * 18, h, z}, 1.6F, 1.8F, slate);
                girder(y, {guide, h + 11, z}, {guide + s * 12, h + 2, z}, 1.3F, 1.6F, blue);
            }
        }
        for (int k = 0; k < 5; ++k) {
            const float h = 965 + 30.F * k;
            const float front = hoist.min.z + 1.8F, rear = hoist.max.z - 1.8F;
            y.solid(guide, h, lower.z, 2.7F, 2.1F, rear - front, carbon);
            trim(guide, h + .32F, lower.z, 3, .38F, rear - front, orange);
            girder(y, {guide, h - 18, k % 2 ? front : rear}, {guide, h, k % 2 ? rear : front}, 1.1F,
                   1.3F, blue);
            for (float t : {-1.F, 1.F}) {
                float z = lower.z + t * 9;
                trim(guide, h + 1, z, 3.16F, .79F, 4.5F, ivory);
                lamp(guide - s * 2, h + 1, z, ivory);
            }
        }
        for (float floor : {lower.y, upper.y}) {
            float z = s < 0 ? hoist.min.z : hoist.max.z;
            trim(lower.x, floor, z + s * 1, 32, .032F, 1.9F, ink);
            trim(lower.x, floor + .034F, z + s * .3F, 32, .026F, .26F, ivory);
            for (int k = -7; k < 8; ++k) {
                float x = lower.x + 2.F * k;
                girder(y, {x - .55F, floor + .055F, z + s * .58F},
                       {x + .55F, floor + .055F, z + s * 1.79F}, .51F, .03F, gold);
            }
            trim(edge + s * .26F, floor, lower.z, .47F, .04F, 30, orange);
        }
    }
    // The narrow inspection galleries give the crossing a middle distance.
    // Keep the rear inspection decks behind the cable riser. The front ducts
    // sit over the entry, with a clear view down the axis of the hoist.
    for (float s : {-1.F, 1.F}) {
        const float x = 112 + s * 47;
        y.solid(x, 940, 296, 6, 159, 6, blue);
        for (float t : {-1.F, 1.F}) {
            const float pipe = x + t * 1.4F;
            tank_section(y, {pipe, 940, 293}, 1.12F, 1.12F, 159, light);
            for (int j = 0; j < 8; ++j)
                tank_section(y, {pipe, 946 + 20.F * j, 293}, 1.3F, 1.3F, 1.05F, orange);
        }
        const float duct = 112 + s * 70;
        y.solid(duct, 966, 166, 11, 133, 6, petrol);
        for (int j = 0; j < 9; ++j)
            trim(duct, 968 + 15.F * j, 169, 11.45F, 1, .73F, gold);
    }
    for (int j = 0; j < 4; ++j) {
        const float h = 955 + j * 36.F;
        const float x = 112 + (j % 2 ? 14.F : -14.F);
        y.solid(112, h, 293, 94, 1.25F, 12, marine);
        trim(112, h, 287, 94, .42F, .36F, gold);
        y.solid(x, h + 1.25F, 295, 38, 6, 8, light);
        trim(x, h + 3, 291, 36, 2.85F, .25F, glass);
        trim(x, h + 5.87F, 290.84F, 36, .32F, .56F, j % 2 ? cyan : ivory);
        for (int i = -4; i <= 4; ++i)
            trim(x + 4.F * i, h + 3, 290.79F, .31F, 3.3F, .58F, petrol);
        for (float offset : {-35.F, -12.F, 12.F, 35.F})
            girder(y, {112 + offset, h - 8, 299}, {112 + offset, h, 288}, 1.1F, 1.1F, blue);
    }
    // Headworks, service winches and a continuous light trough above each bay.
    // Only the bridge mouth is exposed to the sky. Close the old 9 m void
    // between the back of the shaft and the underside of the upper landing.
    y.solid(112, 1090, 300, 190, 10, 2, basalt);
    y.solid(112, 1100, 162, 190, ceiling - 1100, 2, marine);
    y.solid(112, ceiling, 230, 190, 2, 142, slate);
    for (float s : {-1.F, 1.F}) {
        y.solid(112 + s * 96, 1100, 231, 2, ceiling - 1100, 140, marine);
        y.solid(112 + s * 54.5F, 1100, 300, 81, ceiling - 1100, 2, petrol);
        // Pinned wall liners and setbacks break the scale of the cavern.
        for (int j = 0; j < 6; ++j) {
            float x = 112 + s * 92, z = 175 + 22.F * j;
            y.solid(x, 940, z, 6, 159, 4, marine);
            y.solid(x, 1100, z, 6, ceiling - 1100, 4, blue);
            for (float floor : {lower.y, upper.y}) {
                trim(x, floor, z, 6.32F, 2, 4.42F, carbon);
                trim(x, floor + 2, z, 6.36F, .52F, 4.5F, gold);
                trim(x - s * 3, floor + 4, z, .26F, 6, 1, ivory);
            }
        }
    }
    for (float z : {175.F, 210.F, 240.F, 272.F}) {
        trim(112, ceiling - 3, z, 188, 3, 3, petrol);
        trim(112, ceiling - 3.24F, z, 188, .27F, 3.44F, carbon);
        for (float x : {48.F, 90.F, 134.F, 176.F})
            trim(x, ceiling - 3.55F, z, 32, .35F, .92F, ivory);
    }
    for (const auto &f : a::features()) {
        if (f.floor != 3 || f.kind != "passage" ||
            (f.name != "A03B" && f.name != "C03B" && f.name != "E03B"))
            continue;
        const auto tip = f.p[f.count - 1];
        y.solid(tip.x, 1110, tip.z, 8, ceiling - 1110, 8, blue);
        trim(tip.x, 1110, tip.z, 8.28F, 1.05F, 8.28F, orange);
        trim(tip.x, 1111.05F, tip.z, 8.32F, .45F, 8.32F, carbon);
        if (f.name == "E03B")
            girder(y, {tip.x, 1102.5F, tip.z}, {tip.x, 1110, tip.z}, .18F, .18F, light);
    }
    // Flush ramp walls keep riders out of the seam underneath the incline.
    // The light bars recede towards daylight, framing the canyon reveal.
    y.solid(112, ceiling, 307, 32, 2, 12, marine);
    for (float s : {-1.F, 1.F}) {
        float x = 112 + s * 15;
        y.solid(x, 1100, 298, 2, ceiling - 1100, 30, blue);
        trim(x, 1100, 283, 2, ceiling - 1100, .34F, light);
        trim(x, 1100, 282.75F, .68F, 17, .23F, gold);
        for (int j = 0; j < 5; ++j) {
            const float z = 286 + 6.F * j, h = 1102 + 4.F * j;
            trim(x - s, h, z, .18F, ceiling - h, 1.8F, marine);
            trim(x - s * 1.1F, h + 1, z, .14F, 5.65F, .48F, ivory);
            lamp(x - s * 1.4F, h + 4, z, ivory);
        }
    }
    for (float z : {284.F, 298.F, 312.F}) {
        trim(112, ceiling - 1.7F, z, 28, 1.7F, 1.6F, carbon);
        trim(112, ceiling - 1.87F, z, 23, .21F, .57F, ivory);
    }
}
