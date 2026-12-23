// Petrel's open boarding ends lead through the rescue ward and the boarding bay.
namespace {
namespace fjord {

void build_petrel_corvette(Block &b) {
    const float y0 = shipY;
    const float z0 = shipZ;

    // Authoritative walkable interior spine deck (x = -64..+64 m, z = -53..-39 m, 14 m wide).
    b.box(0.F, y0 - 2.0F, z0, 128.F, 2.0F, 15.6F, hullGraphite, true);
    // Solid side hull walls framing the walkable interior corridor (open boarding ends at x =
    // +-64).
    for (float s : sides) {
        b.box(0.F, y0, z0 + s * 8.2F, 122.F, 5.2F, 1.1F, concreteLight, true);
        b.box(0.F, y0 + 5.2F, z0 + s * 8.2F, 122.F, 3.2F, 1.1F, hullIvory, true);
        for (int i = -5; i <= 5; ++i)
            b.box(float(i) * 11.5F, y0, z0 + s * 7.8F, 1.35F, 8.4F, 1.7F, gunmetal, true);
    }
    b.box(0.F, y0 + 8.4F, z0, 114.F, 2.0F, 15.2F, hullIvory, true);
    b.box(-10.F, y0 + 10.4F, z0, 38.F, 4.6F, 10.8F, hullGraphite, true);
    b.box(-6.F, y0 + 15.0F, z0, 20.F, 3.6F, 7.6F, hullIvory, true);

    {
        // Cross sections define both the armor and the corresponding collision triangles.
        struct Station {
            float x, bm, bt, bk, yk, yc, yb, yd;
        };
        constexpr std::array<Station, 10> hull{{
            {-64.F, 9.F, 7.6F, 5.F, -5.8F, -2.8F, 3.4F, 8.4F},
            {-61.F, 10.4F, 8.4F, 6.2F, -7.8F, -3.4F, 4.6F, 9.2F},
            {-52.F, 11.6F, 9.2F, 7.0F, -9.2F, -3.6F, 5.4F, 10.2F},
            {-34.F, 12.2F, 9.6F, 7.4F, -9.6F, -3.6F, 5.6F, 10.5F},
            {-16.F, 12.4F, 9.8F, 7.6F, -9.6F, -3.6F, 5.8F, 10.6F},
            {4.F, 12.2F, 9.6F, 7.4F, -9.4F, -3.6F, 5.6F, 10.5F},
            {24.F, 11.5F, 9.0F, 6.8F, -8.8F, -3.4F, 5.2F, 10.2F},
            {42.F, 10.4F, 7.8F, 5.8F, -7.8F, -3.0F, 4.6F, 9.6F},
            {56.F, 8.8F, 6.4F, 4.6F, -6.6F, -2.5F, 3.8F, 8.6F},
            {64.F, 8.6F, 7.5F, 4.6F, -5.6F, -2.4F, 3.9F, 8.4F},
        }};

        for (size_t i = 0; i + 1 < hull.size(); ++i) {
            const auto &a = hull[i], &c = hull[i + 1];
            const bool ivoryBay = (i % 3 != 1) || i >= 8;
            const Color upperPlate = ivoryBay ? hullIvory : hullGraphite;
            const Color lowerPlate = (i % 2 == 0) ? hullGraphite : wetSlate;
            const Color deckPlate = hullIvory;

            for (float s : sides) {
                const Vec3 aK{a.x, y0 + a.yk, z0 + s * a.bk};
                const Vec3 cK{c.x, y0 + c.yk, z0 + s * c.bk};
                const Vec3 aC{a.x, y0 + a.yc, z0 + s * a.bm};
                const Vec3 cC{c.x, y0 + c.yc, z0 + s * c.bm};
                const Vec3 aB{a.x, y0 + a.yb, z0 + s * a.bm};
                const Vec3 cB{c.x, y0 + c.yb, z0 + s * c.bm};
                const Vec3 aD{a.x, y0 + a.yd, z0 + s * a.bt};
                const Vec3 cD{c.x, y0 + c.yd, z0 + s * c.bt};

                if (s > 0.F) {
                    b.quad(aK, cK, cC, aC, wetSlate, lowerPlate, true);
                    b.quad(aC, cC, cB, aB, lowerPlate, upperPlate, true);
                    b.quad(aB, cB, cD, aD, upperPlate, deckPlate, true);
                } else {
                    b.quad(cK, aK, aC, cC, wetSlate, lowerPlate, true);
                    b.quad(cC, aC, aB, cB, lowerPlate, upperPlate, true);
                    b.quad(cB, aB, aD, cD, upperPlate, deckPlate, true);
                }

                if (i >= 1 && i <= 9) {
                    b.bar(aK, aC, .32F, gunmetal);
                    b.bar(aC, aB, .38F, (i % 2) ? hullGraphite : gunmetal);
                    b.bar(aB, aD, .32F, gunmetal);
                }
                // Follow the changing beam so the waterline and portholes stay flush.
                auto belt = [&](float t, float y, float depth) {
                    return Vec3{std::lerp(a.x, c.x, t), y0 + y,
                                z0 + s * (std::lerp(a.bm, c.bm, t) + depth)};
                };
                const bool rescue = i == 3 || i == 7;
                const auto face = rescue ? safetyOrange : navySteel;
                b.bar(belt(.01F, .48F, .12F), belt(.99F, .48F, .12F), .57F,
                      rescue ? hullIvory : safetyOrange);
                b.bar(belt(.01F, -1.72F, .11F), belt(.99F, -1.72F, .11F), .34F, gunmetal);
                if (i == 0)
                    continue;
                b.bar(belt(.02F, 2.45F, -.81F), belt(.98F, 2.45F, -.81F), 2.45F, face, true);
                const int ports = int((c.x - a.x) / 2.F);
                for (int j = 0; j < ports; ++j) {
                    float t = (float(j) + .5F) / ports;
                    auto p = belt(t, 2.42F, .46F);
                    b.box(p.x, p.y - .85F, p.z, 1.68F, 1.72F, .22F, gunmetal);
                    if (i == 1 || i == 6) {
                        for (int f = -2; f <= 2; ++f)
                            b.box(p.x, p.y + f * .32F, p.z + s * .17F, 1.34F, .14F, .26F,
                                  concreteLight);
                    } else {
                        Color tint = (i + j) % 4 == 0 ? glass : (rescue ? glacierIce : warmWindow);
                        b.box(p.x, p.y - .54F, p.z + s * .14F, 1.21F, .98F, .17F, tint);
                        b.box(p.x, p.y + .48F, p.z + s * .15F, 1.46F, .12F, .32F, hullIvory);
                    }
                }
                // Reinforced inclined deck plates and raised longitudinal rub rails.
                for (float t : {.09F, .91F})
                    b.bar(aB + (cB - aB) * t, aD + (cD - aD) * t, .52F,
                          rescue ? safetyOrange : gunmetal);
                b.bar(aD, cD, .39F, navySteel);
            }
            b.quad({a.x, y0 + a.yk, z0 + a.bk}, {a.x, y0 + a.yk, z0 - a.bk},
                   {c.x, y0 + c.yk, z0 - c.bk}, {c.x, y0 + c.yk, z0 + c.bk}, wetSlate, wetSlate,
                   true);
            {
                b.quad({a.x, y0 + a.yd, z0 + a.bt}, {c.x, y0 + c.yd, z0 + c.bt},
                       {c.x, y0 + c.yd, z0 - c.bt}, {a.x, y0 + a.yd, z0 - a.bt}, deckPlate,
                       deckPlate, true);
            }
        }

        // A pressure door surrounds each gangway. The old closed transom and
        // tapering nose crossed the playable corridor at pilot eye height.
        for (float end : sides) {
            const float x = 63.F * end;
            b.box(x, y0 + 4.8F, z0, 2, 3.6F, 15.2F, hullIvory, true);
            b.box(x, y0 - 4, z0, 2, 4, 12, navySteel, true);
            for (float side : sides) {
                b.box(x, y0, z0 + side * 5.1F, 2, 4.8F, 5.4F, navySteel, true);
                b.box(x + end * 1.04F, y0, z0 + side * 2.66F, .16F, 4.8F, .48F, safetyOrange);
                duct(b, {x, y0 + 2.6F, z0 + side * 5.7F},
                     {x + end * 6, y0 + 2.6F, z0 + side * 5.7F}, 2.1F, hullGraphite, true, 12,
                     true);
                duct(b, {x + end * 6, y0 + 2.6F, z0 + side * 5.7F},
                     {x + end * 6.2F, y0 + 2.6F, z0 + side * 5.7F}, 1.55F, glacierIce, false, 12,
                     true);
            }
        }
        for (float s : sides) {
            b.quad({8.F, y0 + 10.4F, z0 + s * 5.2F}, {22.F, y0 + 10.4F, z0 + s * 3.8F},
                   {14.F, y0 + 14.2F, z0 + s * 3.4F}, {8.F, y0 + 15.0F, z0 + s * 5.0F}, hullIvory,
                   snowBright, true);
            // Outboard turbine pods flank the boarding deck, leaving both doors clear.
            Vec3 stern{-61, y0 + 6.1F, z0 + s * 12.5F};
            duct(b, stern, stern + east * 22.F, 3.12F, navySteel, true, 12, true);
            for (int j = 0; j < 5; ++j) {
                auto cuff = stern + east * (1 + j * 4.75F);
                duct(b, cuff, cuff + east * 1.18F, 3.34F, j == 1 ? safetyOrange : hullIvory, true,
                     12, true);
            }
            duct(b, stern - east * 2.F, stern, 2.85F, gunmetal, true, 12, true);
            duct(b, stern - east * 2.2F, stern - east * 2.F, 2.36F, glacierIce, false, 12, true);
            duct(b, stern - east * 2.3F, stern - east * 2.2F, 1.91F, coal, false, 12, true);
            b.bar(stern + east * 19.F, {-24, y0 + 10.92F, z0 + s * 6.4F}, 2.45F, hullIvory, true);
            b.box(-50, y0 + 8.4F, z0 + s * 11.74F, 15, 1.76F, 3.42F, gunmetal, true);
            for (int j = 0; j < 10; ++j)
                b.box(-56.F + 1.42F * j, y0 + 10.14F, z0 + s * 11.74F, .72F, .28F, 3.12F,
                      concreteLight);
            b.bulb(stern - east * 2.5F, glacierIce, .72F, 12);
            // Raised forward coaming and a stepped, armored equipment bay.
            b.bar({12, y0 + 11, z0 + s * 4.8F}, {46, y0 + 9.75F, z0 + s * 4.8F}, 1.35F, gunmetal,
                  true);
            b.box(37, y0 + 9.F, z0 + s * 5.F, 6.2F, 3.4F, 2.5F, safetyOrange, true);
            for (int j = 0; j < 6; ++j)
                b.box(35 + j * .8F, y0 + 9.8F, z0 + s * 6.3F, .4F, 1.92F, .24F, gunmetal);
            // Wrap-around glowing amber command bridge visor windows.
            b.panel({-6.F, y0 + 16.0F, z0 + s * 3.88F}, north * s, 16.F, 1.55F, glass, amberGlow);
            b.glow({-6.F, y0 + 16.75F, z0 + s * 3.96F}, north * s, 15.F, 1.35F, amberGlow,
                   Block::Kind::window);
            // Twin armored hull sponson antennas & docking cleats on the dorsal deck.
            b.box(26.F, y0 + 10.2F, z0 + s * 5.2F, 12.F, 1.8F, 2.2F, gunmetal, true);
            b.box(-38.F, y0 + 10.2F, z0 + s * 5.6F, 14.F, 2.2F, 2.4F, hullGraphite, true);
        }
        // Forward bridge visor facing east (+X).
        b.panel({4.12F, y0 + 16.0F, z0}, east, 6.8F, 1.55F, glass, warmWindow);
        // Lattice naval mast, rotating radar bar, comms yardarms & red/amber aircraft beacons.
        b.box(-14.F, y0 + 18.6F, z0, 1.6F, 6.2F, 1.6F, gunmetal, true);
        b.box(-14.F, y0 + 20.6F, z0, 2.2F, 1.2F, 2.2F, safetyOrange, true);
        b.bar({-14.F, y0 + 23.2F, z0 - 4.2F}, {-14.F, y0 + 23.2F, z0 + 4.2F}, .26F, hullIvory);
        b.bar({-18.F, y0 + 22.0F, z0}, {-10.F, y0 + 22.0F, z0}, .28F, hullIvory);
        b.bulb({-14.F, y0 + 25.1F, z0}, beaconRed, .55F, 12.F, Block::Kind::beacon);
        b.bulb({64.F, y0 + 5.4F, z0}, amberGlow, .62F, 12.F, Block::Kind::beacon);
        b.bulb({-64.F, y0 + 5.2F, z0}, beaconRed, .52F, 10.F, Block::Kind::beacon);
    }

    for (float s : sides)
        b.box(0.F, y0, z0 + s * 5.1F, 1.5F, 8.4F, 5.4F, gunmetal, true);
    b.box(0.F, y0 + 5.2F, z0, 1.7F, 3.2F, 6.4F, safetyOrange, true);
    {
        // Continuous deck utility rails & overhead cable trays running the length of the ship.
        for (float rz : {-2.6F, 2.6F})
            b.box(0.F, y0 + .03F, z0 + rz, 120.F, .09F, .26F, gunmetal);
        for (int rib = -5; rib <= 5; ++rib) {
            const float rx = float(rib) * 11.5F;
            b.box(rx, y0 + 7.8F, z0, .85F, .65F, 14.8F, gunmetal, true);
            b.box(rx, y0 + 7.65F, z0, .35F, .18F, 6.5F, rib < 0 ? warmWindow : amberGlow);
        }
    }
    // West half: rows of empty rescue medical berths with overhead vitals displays & oxygen racks.
    for (int i = 0; i < 4; ++i) {
        const float bx = -50.F + float(i) * 11.5F;
        for (float s : sides) {
            const float bz = z0 + s * 5.1F;
            b.box(bx, y0, bz, 4.8F, 1.05F, 2.3F, hullIvory, true);
            {
                b.box(bx, y0 + 1.05F, bz, 4.3F, .24F, 1.9F, snowBright, true);
                b.box(bx - 1.6F, y0 + 1.29F, bz, .95F, .14F, 1.45F, safetyOrange);
                b.box(bx + 1.1F, y0 + 1.29F, bz, 1.8F, .08F, 1.65F, glacierIce);
                // Medical telemetry console & dual oxygen bottles beside each berth.
                b.box(bx + 2.7F, y0, bz, .95F, 2.2F, 1.65F, concreteWet, true);
                b.box(bx + 2.7F, y0 + 1.55F, bz - s * .86F, .74F, .46F, .08F, glacierIce);
                b.drum({bx - 2.6F, y0, bz}, .24F, 1.45F, hullIvory, false, 8);
                b.drum({bx - 2.6F, y0 + 1.25F, bz}, .25F, .22F, safetyOrange, false, 8);
            }
        }

        b.bulb({bx, y0 + 7.5F, z0}, warmWindow, .62F, 14.F);
    }
    for (int i = 0; i < 4; ++i) {
        const float bx = 12.F + float(i) * 11.5F;
        for (float s : sides) {
            const float bz = z0 + s * 4.9F;
            b.box(bx, y0, bz, 4.4F, 1.9F, 2.5F, gunmetal, true);
            b.box(bx, y0 + 1.9F, bz, 3.4F, 1.0F, 1.9F, navySteel, true);
            {
                b.box(bx, y0 + 1.35F, bz - s * 1.28F, 3.8F, .42F, .14F, safetyOrange);
                b.bar({bx - 1.5F, y0 + 2.9F, bz}, {bx + 1.5F, y0 + 4.4F, bz}, .36F, safetyOrange);
                b.bar({bx + 1.5F, y0 + 2.9F, bz}, {bx - 1.5F, y0 + 4.4F, bz}, .26F, gunmetal);
                b.box(bx, y0 + 4.2F, bz, 1.4F, .65F, 1.2F, rustOrange);
            }
        }

        b.bulb({bx, y0 + 7.5F, z0}, amberGlow, .62F, 14.F);
    }

    const float cradleY = y0 - 12.2F;
    for (float s : sides) {
        const float cz = z0 + s * 12.6F;
        b.box(0.F, cradleY, cz, 114.F, 1.65F, 1.85F, safetyOrange, true);
        b.box(0.F, cradleY + 3.6F, cz, 114.F, 1.35F, 1.65F, safetyOrange, true);
        {
            for (int bay = -7; bay < 7; ++bay) {
                const float x0 = float(bay) * 7.8F;
                b.bar({x0, cradleY + .8F, cz}, {x0 + 3.9F, cradleY + 4.1F, cz}, .48F, rustOrange);
                b.bar({x0 + 3.9F, cradleY + 4.1F, cz}, {x0 + 7.8F, cradleY + .8F, cz}, .48F,
                      rustOrange);
                b.box(x0, cradleY + .8F, cz, .65F, 3.6F, 1.9F, safetyOrange, true);
            }
        }
        for (float cx : {-46.F, 46.F}) {
            b.box(cx, cradleY, cz + s * .8F, 3.2F, 18.5F, 2.8F, safetyOrange, true);
            {
                // Hydraulic keel-clamping jaws gripping the hull chines.
                b.bar({cx, cradleY + 6.F, cz}, {cx, cradleY + 9.F, z0 + s * 10.2F}, 1.2F, gunmetal,
                      true);
                b.bar({cx, cradleY + 13.F, cz}, {cx, cradleY + 14.F, z0 + s * 10.0F}, 1.1F,
                      gunmetal, true);
                // Pulley sheave block housing on top of each corner pylon.
                b.box(cx, cradleY + 16.5F, cz + s * .8F, 4.2F, 2.8F, 3.6F, gunmetal, true);
                b.drum({cx - .9F, cradleY + 18.0F, cz + s * .8F}, 1.25F, 1.1F, safetyOrange, true,
                       10);
                b.drum({cx + .9F, cradleY + 18.0F, cz + s * .8F}, 1.25F, 1.1F, safetyOrange, true,
                       10);
                b.bulb({cx, cradleY + 19.6F, cz + s * .8F}, amberGlow, .62F, 14.F);
            }
            for (float ox : {-1.1F, -.35F, .35F, 1.1F})
                b.bar({cx + ox, cradleY + 18.5F, cz + s * .8F}, {cx + ox, midY - 1.F, cz + s * .8F},
                      .24F, cableBlack);
        }
    }
    // Transverse cradle keel-support trusses underneath the ship.
    for (float cx : {-46.F, -30.F, -14.F, 2.F, 18.F, 34.F, 46.F}) {
        b.box(cx, cradleY, z0, 2.0F, 2.2F, 26.8F, safetyOrange, true);

        b.box(cx, cradleY + 2.2F, z0, 2.4F, .85F, 14.5F, gunmetal, true);
    }

    for (float s : sides) {
        b.box(s * 77.F, y0 - .6F, z0, 28.F, .6F, 5.2F, gunmetal, true);
        b.box(s * 86.F, y0 - .6F, -39.5F, 8.4F, .6F, 17.F, gunmetal, true);
        railing(b, {s * 64.F, y0, z0 - 2.4F}, {s * 90.F, y0, z0 - 2.4F}, 6, safetyOrange);
        railing(b, {s * 64.F, y0, z0 + 2.4F}, {s * 82.F, y0, z0 + 2.4F}, 5, safetyOrange);
        railing(b, {s * 90.F, y0, z0 - 2.4F}, {s * 90.F, y0, Cage::towerZ - 6.8F}, 4, safetyOrange);
        {
            // Diagonal steel suspension cables holding up the catwalks from the bridge abutments.
            b.bar({s * 77.F, y0 + 1.2F, z0 - 2.4F}, {s * 96.F, y0 + 24.F, z0 - 2.4F}, .20F,
                  cableBlack);
            b.bar({s * 77.F, y0 + 1.2F, z0 + 2.4F}, {s * 96.F, y0 + 24.F, z0 + 2.4F}, .20F,
                  cableBlack);
            b.bulb({s * 77.F, y0 + 3.2F, z0}, amberGlow, .48F, 12.F);
            b.bulb({s * 86.F, y0 + 3.2F, -39.5F}, amberGlow, .48F, 12.F);
        }
    }
}
} // namespace fjord
} // namespace
