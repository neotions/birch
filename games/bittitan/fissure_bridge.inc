// C Crosshead heavy naval double-deck Warren truss bridge, articulated safety-orange jib cranes,
// chamfered cable-drum winch housings, walkable undertruss corridor, Falls Gallery behind the
// waterfall, protected rail inclines, and vertical steel hoist cage towers.
namespace {
namespace fjord {

// Articulated industrial safety-orange bridge gantry crane (truss jib, operator cab, counterweight,
// hoist trolley, boom luffing cables & beacon).
void bridge_crane(Block &b, float x, float y, float z, float inwardSign) {
    // Heavy steel portal pedestal straddling the bridge curb.
    b.box(x, y, z, 6.2F, 9.2F, 5.4F, safetyOrange, true);
    b.box(x, y + 9.2F, z, 7.2F, 3.4F, 6.2F, gunmetal, true);
    for (float ox : {-2.6F, 2.6F})
        b.box(x + ox, y, z, .75F, 9.4F, 5.8F, rustOrange, true);
    b.drum({x, y + 9.0F, z}, 3.1F, .85F, concreteDark, true, 12);
    b.box(x + inwardSign * 2.2F, y + 9.6F, z + 2.4F, 3.6F, 2.8F, 2.6F, safetyOrange, true);
    b.panel({x + inwardSign * 2.2F, y + 10.1F, z + 3.74F}, north, 3.0F, 1.7F, glass, warmWindow);
    b.glow({x + inwardSign * 2.2F, y + 10.95F, z + 3.80F}, north, 2.8F, 1.5F, warmWindow,
           Block::Kind::window);
    // Tall A-frame mast peak above the machinery house.
    const Vec3 mastTop{x, y + 20.5F, z};
    for (float oz : {-1.8F, 1.8F}) {
        b.bar({x - inwardSign * 2.2F, y + 12.4F, z + oz}, mastTop + north * (oz * .5F), .58F,
              safetyOrange);
        b.bar({x + inwardSign * 2.2F, y + 12.4F, z + oz}, mastTop + north * (oz * .5F), .58F,
              safetyOrange);
    }
    // Lattice steel jib projecting inward over the bridge deck & abyss.
    const Vec3 pivot{x + inwardSign * 1.5F, y + 12.4F, z};
    const Vec3 tip{x + inwardSign * 24.5F, y + 25.2F, z + 2.2F};
    for (float oz : {-.95F, .95F})
        b.bar(pivot + north * oz, tip + north * (oz * .55F), .55F, safetyOrange, true);
    b.bar(pivot + up * 1.4F, tip + up * 1.0F, .48F, rustOrange);
    for (int seg = 0; seg < 7; ++seg) {
        const float t0 = float(seg) / 7.F, t1 = float(seg + 1) / 7.F;
        const Vec3 p0 = pivot + (tip - pivot) * t0;
        const Vec3 p1 = pivot + (tip - pivot) * t1;
        b.bar(p0 - north * .8F, p1 + up * 1.1F, .24F, rustOrange);
        b.bar(p0 + north * .8F, p1 + up * 1.1F, .24F, rustOrange);
    }
    b.bar(mastTop, tip + up * 1.0F, .18F, cableBlack);
    b.bar(tip, tip - up * 8.5F, .16F, cableBlack);
    b.box(tip.x, tip.y - 9.4F, tip.z, 1.35F, 1.4F, .95F, safetyOrange, true);
    // Rear counter-jib & massive concrete counterweight slabs.
    const Vec3 rear{x - inwardSign * 11.5F, y + 12.8F, z};
    b.bar(pivot, rear, .82F, safetyOrange, true);
    b.bar(mastTop, rear + up * 1.F, .18F, cableBlack);
    b.box(rear.x, y + 10.6F, z, 4.6F, 3.4F, 4.8F, concreteWet, true);
    b.box(rear.x, y + 11.8F, z, 4.75F, .45F, 4.95F, safetyOrange);
    b.bulb(tip + up * 1.4F, beaconRed, .58F, 12.F, Block::Kind::beacon);
}

void build_crosshead_bridge(Block &b) {
    // Solid road deck spanning x = -126..+126 m, z = -18..+18 m (open hatches at x = +-68, z =
    // -16).
    b.box(0.F, midY - 1.6F, 2.F, 252.F, 1.6F, 32.F, concreteWet, true);
    b.box(0.F, midY - 1.6F, -16.F, 128.F, 1.6F, 4.F, concreteWet, true);
    for (float s : sides)
        b.box(s * 99.F, midY - 1.6F, -16.F, 54.F, 1.6F, 4.F, concreteWet, true);

    // Rich asphalt roadway inlay, expansion plates, shoulder safety curbs & painted lane markings.
    {
        b.plane(0.F, midY + .02F, 0.F, 250.F, 28.F, asphalt);
        for (int j = -9; j <= 9; ++j)
            b.plane(float(j) * 13.F, midY + .032F, 0.F, .48F, 34.5F, gunmetal);
        for (float sz : {-13.6F, 13.6F}) {
            b.plane(0.F, midY + .035F, sz, 248.F, .42F, safetyOrange);
            b.plane(0.F, midY + .038F, sz - std::copysign(.72F, sz), 248.F, .22F, hullIvory);
        }
        for (int k = -10; k <= 10; ++k)
            if (std::abs(k) > 1)
                b.plane(float(k) * 11.F, midY + .038F, 0.F, 5.2F, .28F, hullIvory);
        // Center C capture ring inlay with crisp safety-orange corner ticks.
        ring_band(b, {0.F, midY + .042F, 0.F}, 11.6F, 12.2F, 0.F, tau, safetyOrange, 48);
        ring_band(b, {0.F, midY + .045F, 0.F}, 10.6F, 11.0F, 0.F, tau, hullIvory, 48);
    }

    for (float sz : sides) {
        b.box(0.F, midY, sz * 17.6F, 76.F, 1.35F, .9F, gunmetal, true);
        for (float sx : sides)
            for (auto part : {std::pair{67.F, 26.F}, std::pair{109.F, 34.F}}) {
                b.box(sx * part.first, midY, sz * 17.6F, part.second, 1.35F, .9F, gunmetal, true);
                b.box(sx * part.first, midY + 1.35F, sz * 17.6F, part.second, .24F, 1.F,
                      safetyOrange, true);
            }
        b.box(0.F, midY + 1.35F, sz * 17.6F, 76.F, .24F, 1.0F, safetyOrange, true);
        if (sz > 0)
            for (float sx : sides)
                b.box(sx * 86.F, midY, 17.6F, 12, 1.59F, .9F, gunmetal, true);
    }

    for (float s : sides) {
        const float wx = s * 32.F, wz = s * 6.8F;
        b.box(wx, midY, wz, 14.4F, 7.2F, 9.8F, gunmetal, true);
        b.box(wx, midY + 7.2F, wz, 15.2F, .75F, 10.6F, concreteWet, true);

        {
            // Heavy vertical steel buttress ribs, ventilation louvers, armored doors & warm lit
            // windows.
            for (float rx : {-6.2F, -2.0F, 2.0F, 6.2F})
                b.box(wx + rx, midY, wz, .72F, 7.4F, 10.2F, concreteDark, true);
            b.box(wx, midY + 2.8F, wz - s * 4.98F, 12.6F, .52F, .18F, safetyOrange);
            b.panel({wx, midY + 4.1F, wz - s * 4.98F}, north * -s, 8.6F, 1.9F, glass, amberGlow);
            b.glow({wx, midY + 5.05F, wz - s * 5.06F}, north * -s, 8.2F, 1.7F, amberGlow,
                   Block::Kind::window);
            b.bulb({wx, midY + 12.2F, wz}, amberGlow, .64F, 20.F);
        }
        b.box(s * 12.F, midY, -s * 14.2F, 6.4F, 1.55F, 2.1F, concreteWet, true);
        b.box(s * 12.F, midY + 1.55F, -s * 14.2F, 6.6F, .26F, 2.2F, safetyOrange, true);
    }

    bridge_crane(b, -78.F, midY, -15.5F, 1.F);
    bridge_crane(b, 78.F, midY, -15.5F, -1.F);

    // North-projecting heavy steel hoist cantilevers anchoring the Petrel's 16 suspension cables (x
    // = +-46).
    for (float hx : {-46.F, 46.F}) {
        b.box(hx, midY - 2.6F, -40.F, 4.2F, 2.6F, 46.F, gunmetal, true);
        {
            b.box(hx, midY - .2F, -59.4F, 5.2F, 3.0F, 4.8F, safetyOrange, true);
            b.box(hx, midY - .2F, -32.6F, 5.2F, 3.0F, 4.8F, safetyOrange, true);
            b.bar({hx, midY - 10.F, -18.F}, {hx, midY - 2.2F, -50.F}, 1.05F, gunmetal, true);
            b.bar({hx - 1.8F, midY - 10.F, -18.F}, {hx - 1.8F, midY - 2.2F, -38.F}, .65F,
                  safetyOrange, true);
            b.bar({hx + 1.8F, midY - 10.F, -18.F}, {hx + 1.8F, midY - 2.2F, -38.F}, .65F,
                  safetyOrange, true);
        }
    }

    b.box(0.F, undertrussY - 1.2F, -9.F, 240.F, 1.2F, 12.F, gunmetal, true);
    for (float wz : {-14.55F, -3.45F}) {
        for (int i = -7; i <= 7; ++i) {
            const float wx = float(i) * 15.F;
            b.box(wx, undertrussY, wz, 9.6F, 8.4F, .85F, gunmetal, true);

            b.box(wx, undertrussY + 3.8F, wz + (wz < -9.F ? .48F : -.48F), 9.0F, .38F, .12F,
                  safetyOrange);
        }
    }
    // Overhead utility pipe ducts & steel floor cross-girders inside the undertruss.
    {
        duct(b, {-118.F, undertrussY + 7.6F, -4.2F}, {118.F, undertrussY + 7.6F, -4.2F}, .45F,
             concreteWet);
        duct(b, {-118.F, undertrussY + 7.6F, -12.8F}, {118.F, undertrussY + 7.6F, -12.8F}, .36F,
             safetyOrange);
    }
    for (float sz : sides) {
        const float tz = sz * 17.6F;
        b.box(0.F, undertrussY - 1.35F, tz, 252.F, 1.5F, 1.65F, gunmetal, true);
        b.box(0.F, midY - 1.8F, tz, 252.F, 1.2F, 1.65F, gunmetal, true);
        for (int bay = -10; bay < 10; ++bay) {
            const float x0 = float(bay) * 12.F;
            const float x1 = x0 + 6.F;
            const float x2 = x0 + 12.F;
            b.bar({x0, midY - 1.0F, tz}, {x1, undertrussY - .4F, tz}, .88F, gunmetal, true);
            b.bar({x1, undertrussY - .4F, tz}, {x2, midY - 1.0F, tz}, .88F, gunmetal, true);
            b.bar({x0, midY - 1.0F, tz}, {x0, undertrussY - .4F, tz}, .62F, concreteDark, true);
            if ((bay & 1) == 0 && std::abs(std::abs(x1) - 86.F) > 6.F) {
                b.box(x1, undertrussY - .6F, tz, 1.9F, 1.8F, 1.8F, concreteDark, true);
                b.box(x1, undertrussY + 7.4F, tz - sz * 1.4F, 2.2F, .26F, .85F, amberGlow);
                b.bulb({x1, undertrussY + 7.0F, tz - sz * 1.4F}, amberGlow, .62F, 18.F);
                b.box(x1, midY + 1.35F, tz, .42F, 4.4F, .42F, gunmetal, true);
                b.box(x1, midY + 5.7F, tz - sz * .6F, .65F, .26F, 1.5F, gunmetal);
                b.bulb({x1, midY + 5.5F, tz - sz * 1.0F}, warmWindow, .54F, 16.F);
            }
        }
    }
    for (float s : sides) {
        // Begin at the opening between the two side panels. Keep headroom
        // under the road until the stairs reach the open hatch at |x| = 64.
        b.box(s * 52.5F, undertrussY - 1.2F, -15.85F, 6, 1.2F, 1.7F, gunmetal, true);
        steel_stairs(b, {s * 52.F, undertrussY, -15.55F}, {s * 72, midY, -15.55F}, 2.7F);
        container(b, s * 24.F, undertrussY, -9.F, 4.8F, 2.2F, 3.2F, rustOrange, true);
        b.box(s * 96.F, undertrussY, -9.F, 4.6F, 2.2F, 3.4F, concreteWet, true);
    }
}

void build_falls_gallery(Block &b) {
    b.box(0.F, fallsY - 2.F, fallsZ, 196.F, 2.F, 11.F, wetSlate, true);
    b.box(0.F, fallsY + 6.5F, fallsZ, 192.F, 3.5F, 11.8F, darkBasalt, true);
    b.box(0.F, fallsY, fallsZ + 5.1F, 186.F, 1.25F, .85F, foldedRock, true);
    for (int i = -6; i <= 6; ++i) {
        const float px = float(i) * 14.F;
        b.box(px, fallsY, fallsZ + 4.8F, 2.4F, 6.6F, 1.8F, darkBasalt, true);
        {
            b.box(px, fallsY + 5.6F, fallsZ + 2.5F, 1.2F, .28F, .55F, amberGlow);
            b.bulb({px, fallsY + 5.3F, fallsZ + 2.5F}, amberGlow, .52F, 15.F);
        }
    }
    {
        duct(b, {-92.F, fallsY + 5.2F, fallsZ - 4.7F}, {92.F, fallsY + 5.2F, fallsZ - 4.7F}, .34F,
             safetyOrange);
        duct(b, {-92.F, fallsY + 4.3F, fallsZ - 4.7F}, {92.F, fallsY + 4.3F, fallsZ - 4.7F}, .26F,
             concreteWet);
    }
    for (float s : sides) {
        b.box(s * 86.F, fallsY - 2.F, -50.F, 10.F, 2.F, 34.F, gunmetal, true);
        railing(b, {s * 81.2F, fallsY, -62.F}, {s * 81.2F, fallsY, -37.2F}, 6, safetyOrange);
    }
}

void build_transports(Block &b) {
    for (int idx = 0; idx < 4; ++idx) {
        const Incline inc(0, idx);
        const Vec3 a = inc.mid_pos(), c = inc.dest_pos();
        // Keep the twin steel rails and support structure strictly outside the
        // full swept envelope of the 15 m platform and heavy walkers on the 50-degree grade.
        const Vec3 rail{0, -1.6F, 0};
        for (float side : sides) {
            Vec3 bias = rail + north * (side * 8.6F);
            auto last = a + bias;
            for (float u : {.145F, .855F, 1.F}) {
                const auto end = inc.sample(u) + bias;
                b.bar(last, end, 1.15F, gunmetal, true);
                b.bar(lift(last, .66F), lift(end, .66F), .27F, safetyOrange);
                last = end;
            }
        }
        for (int bay = 2; bay <= 14; ++bay) {
            const auto p = inc.sample(bay / 16.F);
            // Cross-ties sit well below the steepest swept car deck at this X so neither
            // the platform nor a rider on the uphill half can clip a tie beam.
            b.box(p.x, p.y - 12.2F, p.z, 1.8F, 1.1F, 19.6F, navySteel, true);
            for (float side : sides) {
                const float z = p.z + side * 9.3F;
                b.box(p.x, p.y - 11.8F, z, 1.4F, bay % 3 ? 11.4F : 31.2F, 1.2F, gunmetal, true);
                b.box(p.x, p.y - .3F, z, 1.45F, .62F, 1.25F, safetyOrange);
            }
            if (bay % 3 == 0) {
                b.box(p.x, p.y + 19.0F, p.z, 1.5F, 1.2F, 19.8F, concreteLight, true);
                b.box(p.x, p.y + 18.7F, p.z, 1.6F, .32F, 19.2F, safetyOrange);
                b.bulb(lift(p, 18.3F), amberGlow, .54F, 13.F);
            }
        }
        for (const Vec3 &pad : {a, c}) {
            b.box(pad.x, pad.y - 1.4F, pad.z, 20.F, 1.4F, 20.F, concreteWet, true);
            b.box(pad.x, pad.y + 13.8F, pad.z, 20.F, 1.4F, 20.F, gunmetal, true);
            for (float px : {-9.2F, 9.2F})
                for (float pz : {-9.2F, 9.2F}) {
                    b.box(pad.x + px, pad.y, pad.z + pz, 1.4F, 13.8F, 1.4F, gunmetal, true);

                    b.box(pad.x + px, pad.y + 1.2F, pad.z + pz, 1.52F, .95F, 1.52F, safetyOrange,
                          true);
                }
            {
                b.plane(pad.x, pad.y + .02F, pad.z, 15.6F, 15.6F, asphalt);
                for (float f : sides) {
                    b.plane(pad.x + f * 7.6F, pad.y + .035F, pad.z, .55F, 15.6F, safetyOrange);
                    b.plane(pad.x, pad.y + .035F, pad.z + f * 7.6F, 15.6F, .55F, safetyOrange);
                }
                b.bulb({pad.x, pad.y + 13.1F, pad.z}, inc.upper() ? glacierIce : amberGlow, .82F,
                       22.F);
            }
        }
    }

    // Two tall exposed steel lattice vertical hoist cage towers at the bridge abutments (x = +-100,
    // z = -30). Columns sit cleanly outside both the waiting pad and the 10.4 m moving platform.
    for (float s : sides) {
        const float tx = s * Cage::towerX;
        const float tz = Cage::towerZ;
        for (float ox : {-6.6F, 6.6F})
            for (float oz : {-6.6F, 6.6F})
                b.box(tx + ox, 0.F, tz + oz, 1.15F, crownY + 13.F, 1.15F, gunmetal, true);
        for (float oz : {-2.4F, 2.4F})
            b.box(tx + s * 8.4F, 0.F, tz + oz, .85F, crownY + 13.F, .85F, gunmetal, true);
        // Heavy safety-orange crown hoist machinery house at y = 232 m.
        b.box(tx, crownY + 12.5F, tz, 16.4F, 6.0F, 15.2F, safetyOrange, true);
        {
            b.box(tx, crownY + 18.5F, tz, 15.0F, 1.2F, 13.8F, gunmetal, true);
            b.bulb({tx, crownY + 20.2F, tz}, beaconRed, .68F, 16.F, Block::Kind::beacon);
            for (float hy = 6.F; hy < crownY + 8.F; hy += 14.F) {
                b.box(tx, hy, tz - 6.6F, 13.8F, .55F, .55F, gunmetal, true);
                b.box(tx + s * 6.6F, hy, tz, .55F, .55F, 13.8F, gunmetal, true);
                b.bar({tx - 6.6F, hy, tz - 6.6F}, {tx + 6.6F, hy + 14.F, tz - 6.6F}, .32F,
                      concreteDark);
                b.bar({tx + 6.6F, hy, tz - 6.6F}, {tx - 6.6F, hy + 14.F, tz - 6.6F}, .32F,
                      concreteDark);
                b.bar({tx + s * 6.6F, hy, tz - 6.6F}, {tx + s * 6.6F, hy + 14.F, tz + 6.6F}, .32F,
                      concreteDark);
                if (int(hy) % 28 == 6)
                    b.bulb({tx, hy + 1.2F, tz + 6.6F}, amberGlow, .48F, 14.F);
            }
        }
        // One supported waiting platform per level. Never put a floor in
        // the moving shaft. An inward passage meets the span below the crane.
        float x = s * Cage::landingX;
        b.box(x, midY - 1.25F, -21.5F, 12, 1.25F, 12, concreteWet, true);
        for (float sy : cageStops) {
            b.box(x, sy - 1.2F, tz, 12, 1.2F, 12, gunmetal, true);
            b.plane(x, sy + .02F, tz, 10.6F, 10.6F, asphalt);
            for (float sign : sides) {
                b.plane(x, sy + .035F, tz + sign * 5.1F, 10.6F, .32F, safetyOrange);
                b.plane(x + sign * 5.1F, sy + .035F, tz, .32F, 10.6F, safetyOrange);
            }
            b.bulb({tx, sy + 9.2F, tz}, amberGlow, .58F, 16.F);
        }
    }
}
} // namespace fjord
} // namespace
