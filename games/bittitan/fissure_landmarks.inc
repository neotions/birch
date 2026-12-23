// The four outer objectives and their approaches.
namespace {
namespace fjord {

void hangar_portal_arch(Block &b, float cx, float baseY, float z, float clearHalfW, float wallThick,
                        float kneeH, float crownH, float depth, Color bodyCol, Color trimCol) {
    const float z0 = z - depth * .5F, z1 = z + depth * .5F;
    const float ix = clearHalfW;
    const float ox = clearHalfW + wallThick;
    const float topW = clearHalfW - (crownH - kneeH) * .72F;
    const float outerTopW = topW + wallThick * 1.15F;

    for (float s : sides) {
        const Vec3 iKnee0{cx + s * ix, baseY + kneeH, z0};
        const Vec3 iKnee1{cx + s * ix, baseY + kneeH, z1};
        const Vec3 iTop0{cx + s * topW, baseY + crownH, z0};
        const Vec3 iTop1{cx + s * topW, baseY + crownH, z1};
        const Vec3 oKnee0{cx + s * ox, baseY + kneeH + 1.2F, z0};
        const Vec3 oKnee1{cx + s * ox, baseY + kneeH + 1.2F, z1};
        const Vec3 oTop0{cx + s * outerTopW, baseY + crownH + 2.8F, z0};
        const Vec3 oTop1{cx + s * outerTopW, baseY + crownH + 2.8F, z1};

        // Front & back chamfered haunch faces.
        if (s > 0.F) {
            b.quad(iKnee1, oKnee1, oTop1, iTop1, bodyCol, tint(bodyCol, 1.06F), true);
            b.quad(oKnee0, iKnee0, iTop0, oTop0, bodyCol, tint(bodyCol, 1.06F), true);
            b.quad(iKnee0, iKnee1, iTop1, iTop0, trimCol, tint(trimCol, .92F), true);
            b.quad(oKnee1, oKnee0, oTop0, oTop1, tint(bodyCol, .94F), bodyCol, true);
        } else {
            b.quad(oKnee1, iKnee1, iTop1, oTop1, bodyCol, tint(bodyCol, 1.06F), true);
            b.quad(iKnee0, oKnee0, oTop0, iTop0, bodyCol, tint(bodyCol, 1.06F), true);
            b.quad(iKnee1, iKnee0, iTop0, iTop1, trimCol, tint(trimCol, .92F), true);
            b.quad(oKnee0, oKnee1, oTop1, oTop0, tint(bodyCol, .94F), bodyCol, true);
        }
        b.bar(iKnee1, iTop1, .62F, safetyOrange, true);
        b.bar(iKnee0, iTop0, .62F, safetyOrange, true);
        b.bar({cx + s * ix, baseY, z1}, iKnee1, .68F, gunmetal, true);
        b.bar({cx + s * ix, baseY, z0}, iKnee0, .68F, gunmetal, true);
    }
    // Horizontal lintel crown slab & safety-orange header stripe across both portal mouths.
    b.box(cx, baseY + crownH, z, outerTopW * 2.F, 2.8F, depth, bodyCol, true);
    b.box(cx, baseY + crownH - .25F, z1 - .4F, topW * 2.08F, .85F, 1.1F, safetyOrange);
    b.box(cx, baseY + crownH - .25F, z0 + .4F, topW * 2.08F, .85F, 1.1F, safetyOrange);
}

void build_intake_facility(Block &b) {
    // Wide concrete intake deck (x = -246..-126, z = -54..+54 at y = 112 m).
    b.plane(-186.F, midY + .03F, 0.F, 120.F, 88.F, concreteWet);
    {
        // Paved approach lane from staging bunker through A toward Crosshead bridge.
        b.plane(-186.F, midY + .038F, 0.F, 118.F, 18.F, asphalt);
        for (float sz : {-8.8F, 8.8F})
            b.plane(-186.F, midY + .046F, sz, 116.F, .38F, safetyOrange);
        // Capture ring inlay & steel drainage grates around the A Intake flag (-188, 112, 0).
        ring_band(b, {-188.F, midY + .050F, 0.F}, 11.4F, 12.1F, 0.F, tau, safetyOrange, 48);
        ring_band(b, {-188.F, midY + .052F, 0.F}, 10.4F, 10.8F, 0.F, tau, glacierIce, 48);
        for (int g = -3; g <= 3; ++g)
            b.plane(-188.F + float(g) * 6.5F, midY + .045F, 0.F, .55F, 14.F, gunmetal);
    }

    // Rock-cut concrete intake dam headwall flanking the split penstocks behind A (clear of grunt
    // spawns).
    for (float sz : sides) {
        b.box(-237.F, midY, sz * 35.F, 12.F, 24.F, 18.F, concreteWet, true);
        {
            for (int r = -1; r <= 1; ++r)
                b.box(-230.8F, midY, sz * (35.F + float(r) * 5.8F), 1.4F, 24.F, 1.4F, concreteDark,
                      true);
            b.box(-231.F, midY + 23.2F, sz * 35.F, 12.8F, 1.1F, 18.8F, gunmetal, true);
            b.box(-230.7F, midY + 18.F, sz * 35.F, .35F, .85F, 16.F, safetyOrange);
        }
    }

    for (float sz : sides) {
        const float dz = sz * 15.5F;
        b.box(-188.F, midY, dz, 16.5F, 6.4F, 7.6F, gunmetal, true);
        b.box(-188.F, midY + 6.4F, dz, 14.2F, 2.0F, 6.6F, concreteWet, true);

        const Vec3 pTop{-228.F, midY + 18.5F, dz + sz * 5.8F};
        const Vec3 pBot{-195.F, midY + 4.4F, dz};
        // Return the exposed pipe cleanly into its pump house above the exit.
        b.box(-231.F, midY + 15.F, pTop.z, 6.2F, 7.8F, 7.4F, navySteel, true);
        duct(b, {-232.F, pTop.y, pTop.z}, pTop, 2.75F, rustOrange, true, 12, true);
        duct(b, pTop, pBot, 2.25F, gunmetal, true, 12, true);
        {
            for (int r = 1; r <= 4; ++r) {
                const float t = float(r) * .20F;
                const Vec3 fp = pTop + (pBot - pTop) * t;
                duct(b, fp - normalized(pBot - pTop) * .45F, fp + normalized(pBot - pTop) * .45F,
                     2.65F, (r & 1) ? safetyOrange : concreteDark, false, 12);
                if (r >= 2)
                    b.box(fp.x, midY, fp.z, 2.6F, std::max(1.2F, fp.y - midY - 2.35F), 4.0F,
                          concreteDark, true);
            }
            // Twin pressure-relief bypass ducts curving alongside the main penstock.
            duct(b, {-229.F, midY + 15.5F, pTop.z}, {-195.F, midY + 3.0F, dz + sz * 3.0F}, .48F,
                 rustOrange, true, 8, true);
            b.drum({-188.F, midY + 8.4F, dz}, 2.85F, 2.2F, navySteel, true, 16);
            b.drum({-188.F, midY + 10.6F, dz}, 2.45F, .85F, safetyOrange, true, 16);
            b.drum({-188.F, midY + 11.45F, dz}, 1.35F, 1.1F, gunmetal, true, 12);
            for (int f = 0; f < 6; ++f) {
                const float ox = -194.F + float(f) * 2.4F;
                b.box(ox, midY + 1.2F, dz - sz * 3.88F, .45F, 4.8F, .35F, concreteDark);
            }
            b.box(-188.F, midY + 5.6F, dz - sz * 3.86F, 15.8F, .55F, .18F, safetyOrange);
            b.panel({-188.F, midY + 2.2F, dz - sz * 3.86F}, north * -sz, 5.2F, 1.8F, glass,
                    glacierIce);
            b.glow({-188.F, midY + 3.1F, dz - sz * 3.92F}, north * -sz, 4.8F, 1.5F, glacierIce,
                   Block::Kind::window);
            b.bulb({-188.F, midY + 13.0F, dz}, warmWindow, .64F, 18.F);
        }
    }

    const float catY = midY + 9.5F;
    b.box(-188.F, catY, 0.F, 5.4F, .58F, 36.F, gunmetal, true);
    {
        for (float sz : sides)
            b.box(-188.F, catY + .12F, sz * 17.5F, 5.6F, .72F, .65F, safetyOrange, true);
        for (int k = -8; k <= 8; ++k)
            b.box(-188.F, catY + .58F, float(k) * 2.1F, 4.8F, .08F, .26F, concreteLight);
    }
    railing(b, {-190.5F, catY + .58F, -17.F}, {-190.5F, catY + .58F, 17.F}, 8, safetyOrange);
    railing(b, {-185.5F, catY + .58F, -17.F}, {-185.5F, catY + .58F, 17.F}, 8, safetyOrange);

    // Industrial steel stairs rising cleanly from the intake deck up onto the catwalk.
    steel_stairs(b, {-203.F, midY, -21.8F}, {-190.5F, catY, -21.8F}, 3.2F, true);
    steel_stairs(b, {-172.F, midY, 19.8F}, {-185.F, catY, 19.8F}, 3.4F, true);

    b.box(-188.F, midY, -32.F, 19.F, 9.6F, 10.F, concreteWet, true);
    b.box(-188.F, midY + 9.6F, -32.F, 20.2F, .85F, 11.2F, gunmetal, true);
    {
        for (float px : {-197.F, -191.F, -185.F, -179.F})
            b.box(px, midY, -26.9F, .75F, 9.6F, .55F, concreteDark);
        b.box(-188.F, midY + 8.6F, -26.85F, 18.6F, .65F, .24F, safetyOrange);
        b.panel({-188.F, midY + 3.4F, -26.9F}, north, 14.F, 3.2F, glass, warmWindow);
        b.glow({-188.F, midY + 5.0F, -26.82F}, north, 13.F, 2.8F, warmWindow, Block::Kind::window);
        // Rooftop transformer bank & telemetry mast.
        b.box(-192.F, midY + 10.45F, -32.F, 4.6F, 2.6F, 3.8F, navySteel, true);
        b.drum({-184.F, midY + 10.45F, -32.F}, 1.4F, 2.4F, concreteDark, true, 10);
        // Outdoor technician maintenance station & console along the apron edge.
        console_desk(b, -174.F, midY, -25.F, 0.F, glacierIce);
        gear_rack(b, -203.F, midY, -25.F, 0.F, safetyOrange);
    }

    container(b, -162.F, midY, 13.5F, 8.2F, 3.4F, 3.4F, rustOrange, true);
    container(b, -162.F, midY, -14.5F, 7.6F, 3.2F, 3.4F, navySteel, true);
    container(b, -231.F, midY, 22.F, 7.2F, 3.2F, 3.4F, gunmetal, false);
    {
        shipyard_mast(b, -154.F, midY, -25.F, 14.5F, amberGlow);
        shipyard_mast(b, -154.F, midY, 25.F, 14.5F, amberGlow);
        shipyard_mast(b, -241.F, midY, -26.F, 14.F, glacierIce);
    }

    // Protected Earth staging bunker (x = -296..-246) with architectural blast baffle & wide exits.
    b.box(-246.F, midY, 0.F, 6.2F, 12.F, 18.F, concreteWet, true);
    b.box(-264.F, midY, -29.F, 28.F, 12.F, 4.F, gunmetal, true);
    b.box(-264.F, midY, 29.F, 28.F, 12.F, 4.F, gunmetal, true);
    b.box(-272.F, midY + 12.F, 0.F, 50.F, 2.4F, 60.F, concreteDark, true);
    {
        for (float sz : sides)
            b.box(-246.F, midY, sz * 8.8F, 6.8F, 12.2F, 1.2F, concreteDark, true);
        b.box(-242.8F, midY + 5.8F, 0.F, .42F, 1.0F, 16.4F, glacierIce);
        b.box(-242.8F, midY + 7.2F, 0.F, .42F, .42F, 16.4F, hullIvory);
        for (int rib = 0; rib < 4; ++rib)
            b.box(-250.F - float(rib) * 11.F, midY + 14.4F, 0.F, 1.8F, 1.4F, 58.F, gunmetal, true);
        b.bulb({-242.F, midY + 9.5F, 0.F}, glacierIce, .75F, 24.F);
        b.bulb({-264.F, midY + 10.8F, 0.F}, warmWindow, .78F, 24.F);
    }
}

// Detailed multi-part captured civilian rescue tug (modeled at New Eden salvage_rover craft
// density: 6 spoked cylindrical tires, wheel arches, bullbar, radiator grille, raked glass cab,
// winch & crane).
void rescue_tug_vehicle(Block &b, float x, float y, float z, float yaw) {
    place(b, {x, y, z}, yaw, 0.F, 0.F, [&] {
        // Authoritative hull collision bounding body.
        b.box(0.F, .85F, 0.F, 11.6F, 2.15F, 5.1F, hullIvory, true);
        b.box(1.5F, 3.0F, 0.F, 5.0F, 2.35F, 4.35F, safetyOrange, true);

        // Lower armored steel chassis frame rails & front/rear heavy steel bumpers + tow shackles.
        b.box(0.F, .55F, 0.F, 11.9F, .45F, 4.4F, navySteel, true);
        b.box(-6.05F, .78F, 0.F, .62F, 1.05F, 5.35F, gunmetal, true);
        b.box(6.05F, .78F, 0.F, .62F, 1.05F, 5.35F, gunmetal, true);
        b.box(-6.2F, 1.05F, 0.F, .42F, .38F, 4.2F, safetyOrange);
        for (float wx : {-3.85F, -.15F, 3.75F}) {
            for (float sz : sides) {
                const float zIn = sz * 1.98F, zOut = sz * 2.68F;
                duct(b, {wx, .86F, zIn}, {wx, .86F, zOut}, .86F, cableBlack, true, 12, true);
                duct(b, {wx, .86F, zOut - sz * .06F}, {wx, .86F, zOut + sz * .06F}, .44F,
                     concreteLight, false, 10, true);
                duct(b, {wx, .86F, zOut + sz * .04F}, {wx, .86F, zOut + sz * .10F}, .18F,
                     safetyOrange, false, 8, true);
                // Flared dark rubber mudguard arch over each wheel.
                b.box(wx, 1.78F, sz * 2.55F, 2.15F, .26F, .55F, gunmetal);
            }
        }
        for (float sz : sides) {
            b.box(0.F, 1.62F, sz * 2.58F, 11.2F, .54F, .14F, safetyOrange);
            b.box(0.F, 1.24F, sz * 2.58F, 11.2F, .18F, .12F, navySteel);
            b.box(1.5F, .92F, sz * 2.64F, 1.6F, .18F, .32F, concreteLight);
            // Side tinted cab windows + exterior wing mirror brackets.
            b.panel({1.6F, 3.38F, sz * 2.22F}, north * sz, 3.8F, 1.42F, glass, warmWindow);
            b.bar({3.8F, 3.7F, sz * 2.22F}, {4.1F, 3.9F, sz * 2.75F}, .10F, gunmetal);
            b.box(4.1F, 3.55F, sz * 2.75F, .20F, .65F, .24F, gunmetal);
        }
        b.box(4.95F, 2.65F, 0.F, 2.1F, .55F, 4.4F, hullIvory);
        for (int s = 0; s < 4; ++s)
            b.box(5.86F, 1.35F + float(s) * .32F, 0.F, .14F, .14F, 3.0F, cableBlack);
        for (float sz : {-1.85F, 1.85F}) {
            b.box(5.88F, 1.65F, sz, .20F, .42F, .58F, amberGlow);
            b.bulb({6.18F, 1.85F, sz}, warmWindow, .42F, 10.F);
        }
        const Vec3 wBL{4.08F, 3.25F, -1.92F}, wBR{4.08F, 3.25F, 1.92F};
        const Vec3 wTL{3.58F, 4.92F, -1.84F}, wTR{3.58F, 4.92F, 1.84F};
        pane(b, wBL, wBR, wTR, wTL, {.24F, .42F, .54F, .82F});
        b.box(1.45F, 5.32F, 0.F, 5.2F, .36F, 4.52F, hullIvory);
        b.box(2.9F, 5.68F, 0.F, .65F, .38F, 2.4F, safetyOrange);
        b.bulb({2.9F, 6.08F, 0.F}, amberGlow, .50F, 12.F, Block::Kind::beacon);
        b.bar({-.4F, 5.65F, -1.8F}, {-.7F, 7.8F, -1.8F}, .07F, concreteLight);
        b.box(-3.2F, 3.0F, 0.F, 4.6F, .22F, 4.6F, gunmetal);
        duct(b, {-3.4F, 3.85F, -1.35F}, {-3.4F, 3.85F, 1.35F}, .82F, concreteDark, false, 12);
        duct(b, {-3.4F, 3.85F, -1.10F}, {-3.4F, 3.85F, 1.10F}, .88F, rustOrange, false, 12);
        for (float sz : {-1.45F, 1.45F}) {
            b.box(-3.4F, 3.1F, sz, 1.2F, 1.45F, .28F, safetyOrange);
            b.bar({-1.8F, 3.1F, sz}, {-5.4F, 5.4F, sz * .45F}, .26F, safetyOrange);
        }
        b.bar({-5.4F, 5.4F, -.65F}, {-5.4F, 5.4F, .65F}, .32F, gunmetal);
        b.bar({-5.4F, 5.4F, 0.F}, {-5.4F, 3.9F, 0.F}, .11F, cableBlack);
    });
}

void build_dispatch_hangar(Block &b) {
    b.plane(186.F, midY + .03F, 0.F, 120.F, 88.F, concreteWet);
    {
        b.plane(186.F, midY + .038F, 0.F, 118.F, 18.F, asphalt);
        for (float sz : {-8.8F, 8.8F})
            b.plane(186.F, midY + .046F, sz, 116.F, .38F, safetyOrange);
        ring_band(b, {188.F, midY + .050F, 0.F}, 11.4F, 12.1F, 0.F, tau, safetyOrange, 48);
        ring_band(b, {188.F, midY + .052F, 0.F}, 10.4F, 10.8F, 0.F, tau, beaconRed, 48);
    }

    for (float sz : sides) {
        b.box(188.F, midY, sz * 21.5F, 44.F, 15.2F, 3.2F, gunmetal, true);
        {
            for (int c = -3; c <= 3; ++c) {
                const float rx = 188.F + float(c) * 6.8F;
                b.box(rx, midY, sz * 19.7F, 1.15F, 15.2F, .95F, concreteDark, true);
                b.box(rx, midY, sz * 23.2F, 1.15F, 15.2F, .95F, concreteDark, true);
            }
            b.box(188.F, midY + 7.8F, sz * 19.7F, 42.F, .85F, .24F, safetyOrange);
            b.box(188.F, midY + 7.8F, sz * 23.2F, 42.F, .85F, .24F, safetyOrange);
            b.panel({188.F, midY + 9.8F, sz * 19.7F}, north * -sz, 34.F, 3.2F, glass, warmWindow);
            b.glow({188.F, midY + 11.4F, sz * 19.6F}, north * -sz, 32.F, 2.8F, warmWindow,
                   Block::Kind::window);
            b.panel({188.F, midY + 9.8F, sz * 23.2F}, north * sz, 34.F, 3.2F, glass, warmWindow);
        }
    }
    for (int rib = -3; rib <= 3; ++rib) {
        const float rx = 188.F + float(rib) * 6.8F;
        b.box(rx, midY + 15.2F, 0.F, 1.55F, 1.8F, 46.5F, gunmetal, true);
        {
            b.bar({rx, midY + 14.8F, -21.F}, {rx, midY + 18.8F, -11.F}, .95F, concreteDark, true);
            b.bar({rx, midY + 14.8F, 21.F}, {rx, midY + 18.8F, 11.F}, .95F, concreteDark, true);
            b.box(rx, midY + 18.4F, 0.F, 1.4F, 1.2F, 23.F, safetyOrange, true);
            if (rib % 2 == 0) {
                b.box(rx, midY + 14.6F, 0.F, 3.2F, .38F, 1.4F, warmWindow);
                b.bulb({rx, midY + 14.0F, 0.F}, warmWindow, .82F, 24.F);
            }
        }
    }
    b.box(188.F, midY + 17.0F, 0.F, 45.5F, 1.2F, 46.F, concreteWet, true);
    {
        b.box(188.F, midY + 18.2F, 0.F, 42.F, 2.2F, 18.F, gunmetal, true);
        b.box(188.F, midY + 20.4F, 0.F, 40.F, .85F, 16.5F, snowBright, true);
        b.box(184.F, midY + 13.0F, 0.F, 2.2F, 1.35F, 38.F, safetyOrange, true);
        b.box(184.F, midY + 12.2F, 5.5F, 3.2F, 1.2F, 3.4F, gunmetal, true);
        b.bar({184.F, midY + 12.2F, 5.5F}, {184.F, midY + 8.6F, 5.5F}, .14F, cableBlack);
        b.box(184.F, midY + 7.9F, 5.5F, 1.1F, .9F, .85F, safetyOrange);
    }

    b.box(188.F, midY, 0.F, 14.8F, 2.3F, 4.6F, safetyOrange, true);
    {
        b.box(188.F, midY + 2.3F, 0.F, 13.2F, .95F, 3.2F, hullIvory, true);
        b.box(188.F, midY + 3.25F, -.6F, 11.8F, .45F, 1.4F, concreteLight, true);
        for (float wx : {182.2F, 185.8F, 190.2F, 193.8F}) {
            b.box(wx, midY, 0.F, .72F, 4.5F, 5.2F, gunmetal, true);
            b.box(wx, midY + 4.35F, 0.F, .95F, .38F, 5.4F, safetyOrange);
        }
        b.bar({181.8F, midY + 4.55F, 0.F}, {194.2F, midY + 4.55F, 0.F}, .36F, safetyOrange);
        // Rolling tool cabinet & oxygen bottle cart parked beside the jig.
        b.box(195.8F, midY, -2.6F, 1.8F, 1.35F, 1.1F, beaconRed, true);
        b.drum({196.2F, midY, 2.2F}, .26F, 1.65F, glacierIce, false, 8);
        b.drum({196.8F, midY, 2.2F}, .26F, 1.65F, glacierIce, false, 8);
    }

    b.box(188.F, midY + 6.2F, -16.5F, 23.F, .72F, 6.4F, concreteWet, true);
    railing(b, {176.6F, midY + 6.92F, -13.4F}, {199.4F, midY + 6.92F, -13.4F}, 6, safetyOrange);
    {
        for (float px : {177.5F, 188.F, 198.5F})
            b.box(px, midY, -13.6F, .75F, 6.2F, .75F, gunmetal, true);
        console_desk(b, 182.5F, midY + 6.92F, -17.0F, 0.F, beaconRed);
        console_desk(b, 191.5F, midY + 6.92F, -17.0F, 0.F, amberGlow);
        gear_rack(b, 197.0F, midY + 6.92F, -17.8F, 0.F, safetyOrange);
    }
    // Ribbed baggage conveyor ramp leading up to the crew mezzanine.
    steel_stairs(b, {168.5F, midY, -16.5F}, {176.5F, midY + 6.2F, -16.5F}, 3.4F, true);

    rescue_tug_vehicle(b, 156.F, midY, 10.5F, .34F);
    container(b, 155.F, midY, -11.5F, 7.8F, 3.2F, 3.4F, rustOrange, true);
    container(b, 231.F, midY, 22.F, 7.2F, 3.2F, 3.4F, navySteel, false);

    // Protected Mars staging bunker (x = +246..+296).
    b.box(246.F, midY, 0.F, 6.2F, 12.F, 18.F, concreteWet, true);
    b.box(264.F, midY, -29.F, 28.F, 12.F, 4.F, gunmetal, true);
    b.box(264.F, midY, 29.F, 28.F, 12.F, 4.F, gunmetal, true);
    b.box(272.F, midY + 12.F, 0.F, 50.F, 2.4F, 60.F, concreteDark, true);
    {
        for (float sz : sides)
            b.box(246.F, midY, sz * 8.8F, 6.8F, 12.2F, 1.2F, concreteDark, true);
        b.box(242.8F, midY + 5.8F, 0.F, .42F, 1.0F, 16.4F, beaconRed);
        b.box(242.8F, midY + 7.2F, 0.F, .42F, .42F, 16.4F, safetyOrange);
        for (int rib = 0; rib < 4; ++rib)
            b.box(250.F + float(rib) * 11.F, midY + 14.4F, 0.F, 1.8F, 1.4F, 58.F, gunmetal, true);
        b.bulb({242.F, midY + 9.5F, 0.F}, beaconRed, .75F, 24.F);
        b.bulb({264.F, midY + 10.8F, 0.F}, warmWindow, .78F, 24.F);
        shipyard_mast(b, 154.F, midY, -25.F, 14.5F, amberGlow);
        shipyard_mast(b, 154.F, midY, 25.F, 14.5F, amberGlow);
        shipyard_mast(b, 241.F, midY, -26.F, 14.F, beaconRed);
    }
}

void build_crown_summit(Block &b) {
    // Solid snowy summit plateau (x = -114..+114 m, z = -116..-34 m at y = 220 m).
    // Side wings stop cleanly at z = -36 and |x| = 93 so they support both Crown incline
    // pads and Cage waiting decks without encroaching on the vertical hoist shafts (|x| = 100).
    b.box(0.F, crownY - 6.F, -75.F, 158.F, 6.F, 82.F, darkBasalt, true);
    for (float side : sides) {
        b.box(side * 86.F, crownY - 2.F, -64.F, 14.F, 2.F, 56.F, snowShade, true);
        b.plane(side * 86.F, crownY + .03F, -64.F, 14.F, 54.F, snowBright);
    }
    {
        b.plane(0.F, crownY + .03F, -75.F, 158.F, 78.F, snowBright);
        // Cleared metal-and-asphalt heli/dish service pad around B Crown capture ring (0, 220,
        // -82).
        b.plane(0.F, crownY + .048F, -82.F, 28.F, 28.F, asphalt);
        ring_band(b, {0.F, crownY + .056F, -82.F}, 11.4F, 12.2F, 0.F, tau, safetyOrange, 48);
        ring_band(b, {0.F, crownY + .058F, -82.F}, 10.4F, 10.8F, 0.F, tau, snowBright, 48);
        // Illuminated cleared approach track stripes connecting the dive beams & incline pads.
        for (float s : sides)
            b.plane(s * diveX, crownY + .052F, -54.F, 5.2F, 40.F, gunmetal);
    }

    {
        for (int i = -4; i <= 4; ++i) {
            const float cx = float(i) * 16.F;
            if (std::abs(std::abs(cx) - diveX) < 9.5F)
                continue;
            const unsigned h = hash(7300u + unsigned(i + 12) * 43u);
            basalt_formation(b, {cx, crownY - 1.4F, -35.5F}, 11.F, 4.8F, 4.2F + rand01(h) * 1.8F, h,
                             true, 3, true, false);
        }
    }

    {
        for (int k = 0; k < 5; ++k) {
            const float bx = -64.F + float(k) * 9.5F;
            const unsigned hk = hash(7400u + unsigned(k) * 29u);
            basalt_formation(b, {bx, crownY - .5F, -68.F}, 7.8F, 3.8F, 4.4F + rand01(hk) * 1.1F, hk,
                             true, 3, true, false);
            basalt_formation(b, {bx, crownY - .5F, -96.F}, 8.0F, 4.0F,
                             5.0F + rand01(hk + 3u) * 1.2F, hk + 7u, true, 3, true, false);
        }
        basalt_formation(b, {-26.F, crownY - .4F, -82.F}, 3.2F, 7.2F, 3.8F, 7489u, true, 3, true,
                         false);
        shipyard_mast(b, -68.F, crownY, -64.F, 10.5F, amberGlow);
    }

    for (float sz : sides) {
        b.box(50.F, crownY, -82.F + sz * 11.8F, 40.F, 11.8F, 2.2F, gunmetal, true);
        {
            for (int r = -3; r <= 3; ++r)
                b.box(50.F + float(r) * 6.F, crownY, -82.F + sz * 10.6F, .85F, 11.8F, .65F,
                      concreteDark, true);
            b.box(50.F, crownY + 6.4F, -82.F + sz * 10.6F, 39.F, .72F, .22F, safetyOrange);
            b.panel({50.F, crownY + 7.8F, -82.F + sz * 13.0F}, north * sz, 26.F, 2.4F, glass,
                    warmWindow);
            b.glow({50.F, crownY + 9.0F, -82.F + sz * 13.06F}, north * sz, 24.F, 2.1F, warmWindow,
                   Block::Kind::window);
        }
    }
    b.box(50.F, crownY + 11.8F, -82.F, 42.5F, 1.4F, 26.8F, concreteWet, true);
    {
        b.box(50.F, crownY + 13.2F, -82.F, 41.F, 1.35F, 25.4F, snowBright, true);
        b.box(40.F, crownY + 14.5F, -86.F, 6.2F, 2.8F, 5.2F, gunmetal, true);
        b.drum({40.F, crownY + 17.3F, -86.F}, 1.2F, 2.2F, concreteLight, true, 10);
        b.box(60.F, crownY + 14.5F, -78.F, 5.4F, 2.4F, 4.6F, navySteel, true);
        duct(b, {43.F, crownY + 15.8F, -86.F}, {57.5F, crownY + 15.8F, -78.F}, .58F, concreteLight,
             true, 8, true);
        for (int k = -1; k <= 1; ++k) {
            const float lx = 50.F + float(k) * 12.F;
            b.box(lx, crownY + 11.2F, -82.F, 3.8F, .42F, 1.4F, amberGlow);
            b.bulb({lx, crownY + 10.6F, -82.F}, amberGlow, .78F, 22.F);
        }
        gear_rack(b, 42.F, crownY, -91.5F, 0.F, safetyOrange);
        gear_rack(b, 58.F, crownY, -91.5F, 0.F, amberGlow);
    }

    const Vec3 dishBase{12.F, crownY, -114.F};
    b.box(dishBase.x, crownY, dishBase.z, 25.F, 9.2F, 19.F, concreteWet, true);
    b.box(dishBase.x, crownY + 9.2F, dishBase.z, 13.5F, 11.5F, 13.5F, gunmetal, true);
    b.box(-24.F, crownY, -110.F, 27.F, 8.6F, 14.5F, gunmetal, true);
    b.box(-24.F, crownY + 8.6F, -110.F, 28.2F, 1.1F, 15.6F, concreteWet, true);
    {
        b.box(-24.F, crownY + 9.7F, -110.F, 26.8F, .95F, 14.2F, snowBright, true);
        b.box(dishBase.x, crownY + 8.6F, dishBase.z, 25.6F, .65F, 19.6F, safetyOrange, true);
        for (float px : {dishBase.x - 11.5F, dishBase.x, dishBase.x + 11.5F})
            b.box(px, crownY, dishBase.z + 9.65F, 1.2F, 9.2F, .65F, concreteDark, true);
        b.panel({-24.F, crownY + 3.2F, -102.6F}, north, 20.F, 2.8F, glass, warmWindow);
        b.glow({-24.F, crownY + 4.6F, -102.52F}, north, 19.F, 2.5F, warmWindow,
               Block::Kind::window);
        console_desk(b, -24.F, crownY, -100.8F, 0.F, glacierIce);
        shipyard_mast(b, -42.F, crownY, -110.F, 28.F, beaconRed, true);
        shipyard_mast(b, 48.F, crownY, -110.F, 24.F, beaconRed, true);

        b.drum({dishBase.x, crownY + 20.4F, dishBase.z}, 7.6F, 2.4F, concreteDark, true, 20);
        b.drum({dishBase.x, crownY + 22.8F, dishBase.z}, 6.8F, .95F, safetyOrange, true, 20);
        for (float s : sides) {
            b.bar({dishBase.x + s * 4.8F, crownY + 23.F, dishBase.z},
                  {dishBase.x + s * 8.2F, crownY + 32.F, dishBase.z + 1.5F}, 1.6F, gunmetal, true);
            b.bar({dishBase.x + s * 4.8F, crownY + 23.F, dishBase.z - 2.F},
                  {dishBase.x + s * 8.2F, crownY + 32.F, dishBase.z + 1.5F}, 1.1F, concreteDark,
                  true);
        }
        duct(b, {dishBase.x - 9.F, crownY + 32.F, dishBase.z + 1.5F},
             {dishBase.x + 9.F, crownY + 32.F, dishBase.z + 1.5F}, 1.35F, safetyOrange, true, 12,
             true);

        place(b, {dishBase.x, crownY + 33.5F, dishBase.z + 2.2F}, -.22F, -.60F, 0.F, [&] {
            constexpr int segs = 36;
            constexpr float r1 = 6.2F, r2 = 13.0F, r3 = 19.2F, r4 = 23.4F;
            constexpr float z1 = .8F, z2 = 3.2F, z3 = 6.8F, z4 = 10.6F;
            auto pt = [](float a, float r, float depth) {
                return Vec3{std::cos(a) * r, std::sin(a) * r, depth};
            };
            // Central hub drum & rear circular structural ring frame.
            b.drum({0.F, 0.F, -2.4F}, 6.4F, 2.8F, gunmetal, true, 18);
            for (int i = 0; i < segs; ++i) {
                const float a0 = float(i) * (tau / float(segs));
                const float a1 = float(i + 1) * (tau / float(segs));
                const Color p1 = (i & 1) ? hullIvory : snowBright;
                const Color p2 = (i & 1) ? snowBright : mix(hullIvory, snowShade, .14F);
                const Color backCol = mix(concreteLight, hullIvory, .45F);
                facet(b, {0.F, 0.F, 0.F}, pt(a0, r1, z1), pt(a1, r1, z1), p1, true);
                b.quad(pt(a0, r1, z1), pt(a0, r2, z2), pt(a1, r2, z2), pt(a1, r1, z1), p1, p2,
                       true);
                b.quad(pt(a0, r2, z2), pt(a0, r3, z3), pt(a1, r3, z3), pt(a1, r2, z2), p2, p1,
                       true);
                b.quad(pt(a0, r3, z3), pt(a0, r4, z4), pt(a1, r4, z4), pt(a1, r3, z3), p1, snowSun,
                       true);
                facet(b, {0.F, 0.F, -.28F}, pt(a1, r1, z1 - .28F), pt(a0, r1, z1 - .28F), backCol,
                      true);
                b.quad(pt(a1, r1, z1 - .28F), pt(a1, r2, z2 - .28F), pt(a0, r2, z2 - .28F),
                       pt(a0, r1, z1 - .28F), backCol, concreteLight, true);
                b.quad(pt(a1, r2, z2 - .28F), pt(a1, r3, z3 - .28F), pt(a0, r3, z3 - .28F),
                       pt(a0, r2, z2 - .28F), concreteLight, backCol, true);
                b.quad(pt(a1, r3, z3 - .28F), pt(a1, r4, z4 - .28F), pt(a0, r4, z4 - .28F),
                       pt(a0, r3, z3 - .28F), backCol, hullIvory, true);
                b.bar(pt(a0, r4, z4 - .45F), pt(a1, r4, z4 - .45F), .78F,
                      (i % 9 == 0) ? safetyOrange : gunmetal);
                if (i % 2 == 0) {
                    b.bar({0.F, 0.F, -2.2F}, pt(a0, r4, z4 - .65F), .38F, gunmetal);
                    b.bar(pt(a0, r2, z2 - 1.6F), pt(a0, r4, z4 - .65F), .30F, concreteDark);
                }
                b.bar(pt(a0, r2, z2 - 1.6F), pt(a1, r2, z2 - 1.6F), .34F, concreteDark);
            }
            const Vec3 feed{0.F, 0.F, 19.6F};
            for (int leg = 0; leg < 3; ++leg) {
                const float a = float(leg) * (tau / 3.F) + .45F;
                const Vec3 foot = pt(a, 14.8F, 4.2F);
                b.bar(foot, feed, .56F, gunmetal);
                b.bar(foot + Vec3{0.F, 0.F, -.7F}, feed + Vec3{0.F, 0.F, -.6F}, .26F, safetyOrange);
            }
            duct(b, {0.F, 0.F, 16.8F}, {0.F, 0.F, 21.4F}, 1.45F, safetyOrange, true, 12);
            duct(b, {0.F, 0.F, 15.6F}, {0.F, 0.F, 16.9F}, 1.95F, gunmetal, true, 12);
            b.bulb(feed + north * 2.2F, beaconRed, .78F, 16.F, Block::Kind::beacon);
        });
    }

    for (float s : sides) {
        const float dx = s * diveX;
        b.box(dx, crownY - .27F, -20.5F, 5.4F, .27F, 31.F, navySteel, true);
        b.box(dx - s * 5.2F, crownY - 1.4F, -25.F, 4.4F, 1.4F, 22.F, gunmetal, true);
        {
            for (float ox : {-2.45F, 2.45F}) {
                b.box(dx + ox, crownY - 1.25F, -20.5F, .62F, 1.32F, 31.4F, safetyOrange, true);
                b.box(dx + ox, crownY - 1.30F, -20.5F, .74F, .22F, 31.6F, rustOrange);
                b.box(dx + ox, crownY - .12F, -20.5F, .74F, .22F, 31.6F, safetyOrange);
            }
            for (float gx : {-1.65F, -.82F, 0.F, .82F, 1.65F})
                b.box(dx + gx, crownY - .24F, -20.5F, .16F, .22F, 30.8F, gunmetal);
            for (int k = 0; k < 26; ++k) {
                const float gz = -35.4F + float(k) * 1.22F;
                b.box(dx, crownY - .14F, gz, 4.6F, .17F, .22F,
                      (k % 4 == 0) ? concreteLight : gunmetal);
            }
            b.box(dx, crownY - 1.25F, diveTipZ, 5.6F, 1.25F, .68F, safetyOrange, true);
            b.box(dx, crownY - .06F, diveTipZ - .45F, 4.8F, .12F, .55F, amberGlow);

            for (float ox : {-2.2F, 2.2F}) {
                b.bar({dx + ox, crownY - 16.5F, -36.5F}, {dx + ox, crownY - 1.1F, diveTipZ - .8F},
                      .92F, safetyOrange, true);
                b.bar({dx + ox, crownY - 8.2F, -36.0F}, {dx + ox, crownY - 1.1F, -18.5F}, .68F,
                      rustOrange, true);
                // Vertical web posts linking the diagonal boom up to the deck girder.
                for (float wz : {-28.F, -21.F, -14.F}) {
                    const float t = (wz + 36.5F) / (diveTipZ + 35.7F);
                    const float strutY = std::lerp(crownY - 16.5F, crownY - 1.1F, t);
                    b.bar({dx + ox, strutY, wz}, {dx + ox, crownY - 1.1F, wz}, .44F, gunmetal);
                }
            }
            // Diagonal cross-bracing beneath the grate between left and right orange girders.
            for (int bay = 0; bay < 4; ++bay) {
                const float zA = -33.F + float(bay) * 6.8F;
                const float zB = zA + 6.8F;
                b.bar({dx - 2.2F, crownY - 1.0F, zA}, {dx + 2.2F, crownY - 1.0F, zB}, .28F,
                      gunmetal);
                b.bar({dx + 2.2F, crownY - 1.0F, zA}, {dx - 2.2F, crownY - 1.0F, zB}, .28F,
                      gunmetal);
            }

            duct(b, {dx - s * 2.85F, crownY + .18F, -40.F},
                 {dx - s * 2.85F, crownY + .18F, diveTipZ - .8F}, .17F, safetyOrange, false, 8);
            duct(b, {dx - s * 3.15F, crownY + .14F, -40.F},
                 {dx - s * 3.15F, crownY + .14F, diveTipZ - 1.2F}, .13F, cableBlack, false, 8);
            for (int clip = 0; clip < 8; ++clip)
                b.box(dx - s * 2.95F, crownY + .06F, -36.F + float(clip) * 4.2F, .55F, .32F, .22F,
                      gunmetal);

            railing(b, {dx - 2.55F, crownY, -35.F}, {dx - 2.55F, crownY, diveTipZ - 1.6F}, 10,
                    snowBright);
            railing(b, {dx + 2.55F, crownY, -35.F}, {dx + 2.55F, crownY, diveTipZ - 1.6F}, 10,
                    snowBright);
            b.box(dx - s * 5.2F, crownY + .04F, -25.F, 3.8F, .28F, 20.F, snowBright);
            b.box(dx - s * 2.55F, crownY, diveTipZ - 1.4F, .46F, 2.3F, .46F, safetyOrange, true);
            b.box(dx - s * 2.55F, crownY + 1.8F, diveTipZ - 1.4F, .78F, .22F, .78F, gunmetal);
            b.bulb({dx - s * 2.55F, crownY + 2.55F, diveTipZ - 1.4F}, beaconRed, .64F, 16.F,
                   Block::Kind::beacon);
        }
        // Two grapple catches hang from the gallery and the bridge.
        for (int tier = 0; tier < 2; ++tier) {
            const float y = tier ? 78.F : 148.F, z = tier ? -24.F : -12.F;
            const float x = s * (tier ? 66.F : 62.F);
            b.box(x, y, z, 16, 1.4F, 2.2F, safetyOrange, true);
            for (float end : sides) {
                const float anchor = x + end * 6.8F;
                b.box(anchor, y - .4F, z, 1.3F, 2.4F, 2.5F, gunmetal, true);
                b.bar({anchor, y + 1, z}, {anchor, tier ? 110.F : 148.F, tier ? -12.F : fallsZ},
                      .55F, navySteel, true);
                if (!tier) {
                    b.bar({anchor, y, fallsZ}, {anchor, fallsY - 1, fallsZ}, .9F, gunmetal, true);
                    b.bar({anchor, y + 1, z}, {anchor, fallsY - 1, fallsZ}, .48F, gunmetal, true);
                }
                b.bulb({anchor, y + 2, z}, amberGlow, .45F, 12.F, Block::Kind::beacon);
            }
        }
    }
}

void build_tide_dock(Block &b) {
    // Dry concrete central pier & open-sky dive catch apron (x = -60..+60, z = +26..+102, y = 4 m).
    b.box(0.F, -2.F, 64.F, 120.F, 6.F, 76.F, concreteWet, true);
    {
        b.box(0.F, -.2F, 102.2F, 120.4F, 1.65F, .35F, wetSlate);
        b.box(0.F, -.2F, 25.8F, 120.4F, 1.65F, .35F, wetSlate);
        b.box(0.F, dockY - .45F, 102.15F, 120.4F, .55F, .48F, safetyOrange);
        b.box(0.F, dockY - .45F, 25.85F, 120.4F, .55F, .48F, safetyOrange);

        b.plane(0.F, dockY + .032F, 42.F, 108.F, 28.F, asphalt);
        for (int s = -4; s <= 4; ++s)
            b.plane(float(s) * 12.F, dockY + .040F, 64.F, .38F, 74.F, concreteDark);
        for (float sz : {28.5F, 54.5F})
            b.plane(0.F, dockY + .045F, sz, 106.F, .52F, safetyOrange);
        ring_band(b, {0.F, dockY + .048F, 76.F}, 11.4F, 12.2F, 0.F, tau, safetyOrange, 48);
        ring_band(b, {0.F, dockY + .050F, 76.F}, 10.4F, 10.8F, 0.F, tau, amberGlow, 48);
        for (float rz : {74.6F, 77.4F})
            b.plane(0.F, dockY + .052F, rz, 48.F, .36F, gunmetal);
    }

    // Twin projecting seaward mooring finger piers framing the fjord dock basin (z = 102..126).
    for (float s : sides) {
        b.box(s * 48.F, -2.F, 114.F, 16.5F, 6.F, 24.F, concreteWet, true);
        {
            b.box(s * 48.F, -.2F, 126.15F, 16.8F, 1.65F, .35F, wetSlate);
            b.box(s * 48.F, dockY - .45F, 126.15F, 16.8F, .55F, .48F, safetyOrange);
        }
        shipyard_mast(b, s * 52.F, dockY, 122.F, 10.5F, amberGlow);
        mooring_bollard(b, s * 44.F, dockY, 118.F, true, s < 0.F);
        mooring_bollard(b, s * 44.F, dockY, 106.F, false, false);
    }

    b.box(0.F, dockY, 76.F, 12.6F, 4.8F, 2.2F, gunmetal, true);
    {
        for (float sz : sides) {
            b.box(0.F, dockY + 2.4F, 76.F + sz * 1.15F, 12.0F, .68F, .16F, safetyOrange);
            b.box(0.F, dockY + 4.2F, 76.F + sz * 1.15F, 12.4F, .42F, .22F, concreteDark);
            for (float bx : {-4.8F, -1.6F, 1.6F, 4.8F})
                b.box(bx, dockY, 76.F + sz * 1.14F, .52F, 4.8F, .26F, concreteDark);
        }
        b.bulb({0.F, dockY + 5.2F, 76.F}, amberGlow, .52F, 12.F, Block::Kind::beacon);
    }

    for (float sx : {-38.F, -16.F, 16.F, 38.F}) {
        b.box(sx, dockY, 56.F, 8.2F, 2.1F, 3.2F, concreteWet, true);
        {
            b.box(sx, dockY + 1.55F, 57.65F, 7.8F, .38F, .16F, safetyOrange);
            b.box(sx, dockY + 2.1F, 56.F, 8.4F, .22F, 3.4F, gunmetal);
            b.box(sx - 2.8F, dockY + 2.3F, 56.F, 1.6F, .85F, 1.8F, navySteel, true);
        }
    }
    b.box(-26.F, dockY, 44.F, 11.2F, 2.1F, 4.8F, hullIvory, true);
    {
        b.box(-26.F, dockY + 1.25F, 46.46F, 10.8F, .58F, .14F, safetyOrange);
        b.box(-26.F, dockY + 1.25F, 41.54F, 10.8F, .58F, .14F, safetyOrange);
        for (float kx : {-30.F, -26.F, -22.F})
            b.box(kx, dockY, 44.F, .85F, 2.4F, 5.4F, gunmetal, true);
        b.box(-26.F, dockY + 2.1F, 44.F, 7.4F, .65F, 3.6F, hullGraphite, true);
        b.drum({26.F, dockY, 44.F}, 1.35F, 1.65F, gunmetal, true, 12);
        b.drum({26.F, dockY + 1.65F, 44.F}, 1.55F, .38F, safetyOrange, true, 12);
    }

    for (float s : sides) {
        const float hx = s * 36.F;
        for (float pz : {62.0F, 90.0F}) {
            b.box(hx + s * 16.2F, dockY, pz, 5.8F, 20.5F, 8.8F, concreteWet, true);
            b.box(hx - s * 16.2F, dockY, pz, 4.6F, 20.5F, 8.2F, concreteWet, true);
        }
        b.box(hx + s * 16.2F, dockY + 14.5F, 76.F, 5.8F, 6.0F, 36.F, concreteWet, true);
        b.box(hx - s * 16.2F, dockY + 14.5F, 76.F, 4.6F, 6.0F, 36.F, concreteWet, true);
        b.box(hx, dockY + 20.5F, 76.F, 38.F, 3.2F, 36.F, gunmetal, true);
        b.box(hx, dockY + 23.7F, 76.F, 27.F, 2.8F, 32.F, concreteWet, true);

        hangar_portal_arch(b, hx, dockY, 76.F, 13.4F, 5.4F, 14.5F, 20.5F, 36.8F, concreteWet,
                           concreteDark);

        {
            for (float faceZ : {57.6F, 94.4F}) {
                for (float px : {hx - s * 16.2F, hx + s * 16.2F}) {
                    b.box(px, dockY, faceZ, 2.4F, 16.8F, 1.8F, concreteDark, true);
                    b.box(px, dockY + 1.2F, faceZ + (faceZ > 76.F ? .95F : -.95F), 2.5F, 1.4F, .18F,
                          safetyOrange);
                }
            }
            b.box(hx + s * 19.2F, dockY + 14.3F, 76.F, .45F, .85F, 20.5F, safetyOrange);
            b.box(hx - s * 18.6F, dockY + 14.3F, 76.F, .45F, .85F, 20.5F, safetyOrange);
            b.box(hx, dockY + 16.8F, 76.F, 26.F, 1.15F, 1.8F, safetyOrange, true);
            for (int rib = -2; rib <= 2; ++rib) {
                const float rz = 76.F + float(rib) * 7.2F;
                b.box(hx, dockY + 19.6F, rz, 27.F, 1.1F, 1.1F, gunmetal, true);
            }
            for (int row = -2; row <= 2; ++row)
                for (int col = -1; col <= 1; ++col) {
                    const float lx = hx + float(col) * 8.2F;
                    const float lz = 76.F + float(row) * 7.4F;
                    b.box(lx, dockY + 19.8F, lz, 3.8F, .42F, 1.45F, amberGlow);
                    if (row % 2 == 0)
                        b.bulb({lx, dockY + 19.1F, lz}, amberGlow, 1.05F, 30.F);
                }
            for (float pz : {61.F, 91.F}) {
                b.box(hx + s * 12.8F, dockY + 9.2F, pz, .45F, 1.6F, 2.2F, amberGlow);
                b.bulb({hx + s * 12.0F, dockY + 9.2F, pz}, amberGlow, .75F, 22.F);
            }
            b.box(hx, dockY + 26.5F, 76.F, 12.F, 2.2F, 14.F, gunmetal, true);
            shipyard_mast(b, hx - s * 14.5F, dockY + 23.7F, 92.F, 7.5F, amberGlow, true);
            shipyard_mast(b, hx + s * 14.5F, dockY + 23.7F, 92.F, 7.5F, amberGlow, true);
        }
        container(b, hx + s * 8.5F, dockY, 63.5F, 6.2F, 3.2F, 3.4F, rustOrange, true);
        container(b, hx + s * 8.5F, dockY, 88.5F, 5.8F, 3.0F, 3.4F, navySteel, true);
    }

    // Dock-level concrete link bridges from inner vertical hoist cage towers (x = +-98, z = -30, y
    // = 4) to D.
    for (float s : sides) {
        b.box(s * 86.F, -2.F, 23.F, 14.F, 6.F, 116.F, concreteWet, true);
        railing(b, {s * 79.2F, dockY, -26.F}, {s * 79.2F, dockY, 26.F}, 12, safetyOrange);
        {
            b.box(s * 78.85F, -.2F, 24.F, .32F, 1.65F, 114.F, wetSlate);
            for (float lz : {-18.F, 0.F, 18.F, 36.F}) {
                b.box(s * 83.F, dockY, lz, .45F, 4.8F, .45F, gunmetal, true);
                b.bulb({s * 83.F, dockY + 5.1F, lz}, amberGlow, .58F, 16.F);
            }
        }
    }
}
} // namespace fjord
} // namespace
