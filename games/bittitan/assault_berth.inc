// Freight is unloaded across the cliff, at right angles to the ascent. Both
// sides of the customs shed, the inspection trench and the crane walk connect
// back to the dispatch lane beneath the travelling hoist.
{
    using depot::cyan;
    using depot::glass;
    using depot::ivory;
    using depot::orange;
    using depot::petrol;
    Yard dock{y.mesh, y.physics, y.solids, y.navigationBlocks, {}};
    // Assault batches the mountain as one section. Keep the original port
    // builders' local face batches without submitting their sections twice.
    std::vector<Section> portSections;
    depot::Port port{dock, portSections, lamps_, dock.mesh.vertices.size(), true};
    const float h = a::center(4).y;
    const auto pit = a::feature("Inspection pit").bounds();
    const auto trench = (pit.max + pit.min) * .5F;
    const float pitW = pit.max.x - pit.min.x;
    const auto bayBounds = a::feature("Loading bay").bounds();
    const auto berth = a::feature("Freight berth").bounds();
    const auto coupling = a::feature("Docking collar").center();
    const auto arm = a::feature("Transfer arm").bounds();
    auto floorPlate = [&](float left, float right, float start, float end, Color paint) {
        dock.solid((left + right) * .5F, h - 4.6F, (start + end) * .5F, right - left, 4.6F,
                   end - start, paint);
    };
    // Split the two overlapping rectangles at the lip. No second floor
    // closes the trench or flickers underneath the freight apron.
    floorPlate(70, pit.min.x, 590, 688, concrete);
    floorPlate(pit.min.x, 202, 590, bayBounds.min.z, concrete);
    floorPlate(bayBounds.min.x, pit.min.x, 688, bayBounds.max.z, blue);
    floorPlate(pit.min.x, pit.max.x, bayBounds.min.z, pit.min.z, blue);
    floorPlate(pit.min.x, pit.max.x, pit.max.z, bayBounds.max.z, blue);
    floorPlate(pit.max.x, bayBounds.max.x, bayBounds.min.z, bayBounds.max.z, blue);
    floorPlate(bayBounds.max.x, berth.max.x, berth.min.z, berth.max.z, slate);
    for (const auto &f : a::features()) {
        if (f.floor != 4 || f.kind != "span" || f.name == "Loading bay")
            continue;
        auto p = f.center(), size = f.bounds().max - f.bounds().min;
        if (f.name == "Service lane")
            slab(p.x, h, p.z, size.x, size.z, slate);
        else if (p.x >= 202)
            slab(p.x, h, 593, size.x, 6, slate);
    }
    const float low = h - 4.2F;
    for (float sign : {-1.F, 1.F}) {
        const float end = sign < 0 ? pit.min.z : pit.max.z;
        ramp({trench.x, h, end}, {trench.x, low, trench.z + sign * 5}, pitW, slate);
        const float x = trench.x + sign * pitW * .5F;
        dock.art(x, low + .5F, trench.z, .16F, .25F, 12, orange);
        dock.art(x, low + 2.5F, trench.z, .18F, .22F, 18, cyan);
        for (int i = -6; i <= 6; ++i)
            dock.art(x + sign * .45F, h + .016F, trench.z + i * 2, .52F, .034F, 1, gold);
        port.lamp(x - sign * .35F, low + 2.7F, trench.z, cyan, .23F);
    }
    dock.solid(trench.x, low - 1, trench.z, pitW, 1, 10, marine);
    dock.solid(trench.x, h - .43F, trench.z, pitW, .43F, 10, ink);
    for (int i = -9; i <= 9; ++i)
        dock.art(trench.x, h, trench.z + i * .52F, pitW, .045F, .31F, concrete);

    // Box girders and a fan of compression struts run back into the cliff.
    // The apron sits on concrete sockets, not the thin service walk.
    for (float z : {608.F, 644.F, 680.F}) {
        for (float x : {79.F, 133.F, 185.F, 234.F}) {
            const float foot = a::relief_at(x, z) - 9;
            depot::summit::pier(dock, x, h - 4.6F, z, foot);
            girder(dock, {x, foot + 2, z}, {x + 26, h - 5, z}, 3, 3, petrol);
        }
        dock.solid(289, h - 9, z, 147, 4.4F, 5, carbon);
        girder(dock, {185, h - 82, z}, {359, h - 8, z}, 4, 5, petrol);
        for (int i = 0; i < 8; ++i) {
            const float x = 198 + 20.F * i;
            const float drop = (359 - x) * .425F;
            girder(dock, {x, h - 8 - drop, z}, {x + 10, h - 7, z}, 1.8F, 2, slate);
            girder(dock, {x, h - 8 - drop, z}, {x - 10, h - 7, z}, 1.8F, 2, blue);
        }
    }
    for (int i = 0; i < 6; ++i) {
        const float x = 182 + i * 18.F;
        dock.solid(x, h - 3, 590, 1, 2, 16, marine);
        dock.solid(x, h, 582.55F, 11, 1.13F, .75F, petrol);
        dock.art(x, h + 1, 582.55F, 11.1F, .17F, .87F, orange);
        port.lamp(x, h + 1.32F, 582.5F, orange, .27F);
    }
    port.finish(false);

    // A walkable survey bridge links the covered receiving office to the
    // roof of the loading shed. The ground lane under it has 10 m clearance.
    const float roof = h + 11;
    ramp({87, h, 591}, {87, roof, 616}, 8, petrol);
    dock.solid(87, h + 10, 636, 24, 1, 40, blue);
    dock.solid(117.25F, h + 10, 620, 36.5F, 1, 8, petrol);
    ramp({184.5F, roof, 618}, {208, h, 618}, 7, concrete);
    for (float side : {-1.F, 1.F}) {
        const float x = 87 + side * 11.5F;
        for (float z : {621.F, 651.F}) {
            dock.solid(x, h, z, 1, 10, 10, petrol);
            dock.solid(87 + side * 8, h, z < 630 ? 616.5F : 655.5F, 6, 10, 1, concrete);
            dock.art(x, h + 1, z, 1.12F, .44F, 10.2F, orange);
        }
        const float z = 620 + side * 3.8F;
        dock.solid(117, roof, z, 36, .95F, .36F, blue);
        dock.art(117, roof + .95F, z, 36, .12F, .43F, gold);
        for (int i = 0; i < 6; ++i) {
            const float u = 99 + i * 6.F;
            girder(dock, {u, roof - .5F, z}, {u + 6, roof + 1, z}, .23F, .24F, light);
        }
        for (float u : {103.F, 131.F}) {
            girder(dock, {u, h + 10, z}, {u + (u < 117 ? -5.F : 5.F), h + 6, z}, 1, 1, marine);
            port.lamp(u, h + 9.8F, z, ivory);
        }
        // Door rails, corrugated shutters and the luminous lintels make the
        // loading shed's four open passageways legible from either height.
        const float faceZ = 618 + side * 12.42F;
        dock.art(160, h + 8.3F, faceZ, 22, .48F, .48F, cyan);
        for (float u : {143.F, 177.F}) {
            dock.art(u, h + .45F, faceZ, 12, 7.25F, .28F, marine);
            for (int i = 0; i < 8; ++i)
                dock.art(u - 5.25F + i * 1.5F, h + .8F, faceZ + side * .15F, .24F, 6.6F, .27F,
                         blue);
            dock.art(u, h + 6.8F, faceZ + side * .21F, 11.5F, .18F, .19F, orange);
            dock.art(u, h + 2, faceZ + side * .22F, 9, 1.2F, .23F, glass);
        }
        port.lamp(160, h + 8, faceZ, cyan);
        const float upperZ = 618 + side * 8.8F;
        dock.solid(160, h + 5, upperZ, 22, .53F, 5, petrol);
        ramp({160 + side * 22.6F, h, upperZ}, {160 + side * 11, h + 5.53F, upperZ}, 5, slate);
        dock.solid(160, h + 5.53F, upperZ - side * 2.25F, 13, .96F, .5F, marine);
        dock.art(160, h + 6.49F, upperZ - side * 2.25F, 13, .11F, .54F, gold);
        for (float u : {149.5F, 170.5F})
            dock.solid(u, h, upperZ + side, .85F, 5, 1, carbon);
        port.crate(160 + side * 12, roof, upperZ, side < 0 ? petrol : rust);
    }
    depot::summit::valve(port, 81, h, 651, orange);
    depot::summit::valve(port, 93, h, 651, cyan);
    port.crate(81, h, 629, blue);
    port.crate(91, h, 640, rust);
    port.crate(97, h, 667, petrol);
    port.crate(92, h, 665, cream);
    port.crate(92, h + 3, 665, rust);
    for (float x : {127.F, 141.F, 162.F, 191.F, 218.F, 239.F, 262.F})
        for (float z : {637.F, 655.F}) {
            dock.art(x, h + .012F, z, 8, .026F, .34F, ivory);
            dock.art(x + 4, h + .013F, z, .25F, .031F, 1.6F, gold);
        }
    port.finish();

    // The working side of the gantry. A climb from the tug and a second
    // descent to the collar create a high route into the capture volume.
    const float railH = h + 8.5F;
    ramp({237, h, 607}, {237, railH, 627}, 6, petrol);
    dock.solid(235, railH - .8F, 630, 41, .8F, 6, petrol);
    dock.solid(235, railH - .8F, 661, 41, .8F, 6, petrol);
    dock.solid(251, railH - .8F, 645.5F, 7, .8F, 25, petrol);
    ramp({234, railH, 664}, {234, h, 685}, 7, concrete);
    for (float x : {211.F, 259.F}) {
        for (float z : {630.F, 661.F}) {
            for (float height : {.75F, 7.12F, 18.F, 22.5F})
                dock.art(x, h + height, z, 7.28F, .7F, 8.25F, height < 8 ? orange : ivory);
            for (float sign : {-1.F, 1.F}) {
                dock.art(x + sign * 2.95F, h, z, .67F, 25, 8.35F, petrol);
                dock.art(x + sign * 3.55F, h + 1.53F, z, .31F, 4.9F, .53F, cyan);
                girder(dock, {x, h + 14, z}, {x + sign * 9, h + 24, z}, .84F, 1.02F, orange);
            }
            port.lamp(x, h + 6, z + (z < 644 ? 4.35F : -4.35F), cyan);
        }
    }
    for (float z : {630.F, 661.F}) {
        for (float x : {221.F, 246.F}) {
            const float edge = z + (z < 644 ? 2.72F : -2.72F);
            dock.solid(x, railH, edge, 9, 1.13F, .47F, marine);
            dock.art(x, railH + 1, edge, 9.1F, .16F, .51F, gold);
            girder(dock, {x, railH - .5F, z}, {x, h + 26, z}, .35F, .38F, carbon);
        }
    }
    // The hanging spreader leaves the entire truck lane clear for Titans.
    dock.solid(232, h + 24, 645, 7, 3, 37, orange);
    dock.solid(232, h + 15, 645, 10, 1.75F, 13, petrol);
    dock.art(232, h + 15.1F, 645, 10.2F, .46F, 13.2F, orange);
    for (float x : {229.5F, 234.5F})
        for (float z : {640.F, 650.F}) {
            girder(dock, {x, h + 16.5F, z}, {x, h + 24, z}, .29F, .36F, ink);
            port.lamp(x, h + 14.94F, z, ivory, .51F);
        }
    // Flank cover is deliberately staggered. One can shoot across the
    // length of the dispatch lane or push down either shelter's blind side.
    port.crate(130, h, 628, rust);
    port.crate(151, h, 659, blue);
    port.crate(155, h, 662.2F, cream);
    port.crate(155, h + 3, 662.2F, petrol);
    port.crate(193, h, 633, blue);
    port.crate(221, h, 635, rust);
    port.crate(245, h, 653, concrete);
    port.crate(253, h, 619, petrol);
    depot::summit::valve(port, 217, h, 656, cyan);
    depot::summit::valve(port, 250, h, 635, orange);
    for (float x : {203.F, 207.F, 211.F}) {
        tank_section(dock, {x, h + 2.1F, 675}, 1.85F, 1.85F, 2, ivory);
        dock.collide({{x - 1.55F, h + 2.1F, 673.45F}, {x + 1.55F, h + 4.1F, 676.55F}});
        tank_section(dock, {x, h + 4, 675}, 1.9F, 1.9F, .29F, orange);
    }
    // The cargo tug uses the existing chassis collider and adds a shielded
    // cab, independently ranked wheel bogies and tow sockets on the tail.
    const auto tug = a::feature("Cargo tug").center();
    dock.solid(tug.x, h + 6, tug.z + 5, 10, 3.6F, 7, petrol);
    dock.art(tug.x, h + 7, tug.z + 5, 10.23F, 1.6F, 7.24F, glass);
    dock.art(tug.x, h + 9.2F, tug.z + 5, 10.62F, .44F, 7.72F, orange);
    for (float sign : {-1.F, 1.F}) {
        for (int i = 0; i < 4; ++i) {
            const float z = tug.z + i * 5 - 7.5F;
            dock.solid(tug.x + sign * 6, h, z, 1.55F, 3.5F, 3.9F, ink);
            dock.art(tug.x + sign * 6.8F, h + .55F, z, .26F, 2.35F, 2.4F, slate);
            dock.art(tug.x + sign * 6.94F, h + 1.1F, z, .17F, 1.2F, 1.2F, orange);
        }
        dock.art(tug.x + sign * 3, h + 3.3F, tug.z + 11, 3, 1.3F, .39F, ivory);
        port.lamp(tug.x + sign * 3, h + 4, tug.z + 11.3F, ivory, .47F);
    }
    port.finish();

    // The refuelling berth. Four clamping shoes engage the ship below the
    // fins. A pair of service ramps lead up to the transfer arm, with a
    // continuous route beneath and a clear firing angle back into the crane.
    depot::cradle::tanker(port, {coupling.x, h, coupling.z});
    const float landing = h + 10;
    dock.solid((arm.min.x + arm.max.x) * .5F, landing - 1, coupling.z, arm.max.x - arm.min.x, 1,
               arm.max.z - arm.min.z, petrol);
    dock.solid(coupling.x - 15.8F, landing - 1, coupling.z, 4.4F, 1, 33, slate);
    for (float sign : {-1.F, 1.F}) {
        const float elbow = coupling.z + sign * 16;
        const float outer = coupling.z + sign * 38;
        ramp({278, h, outer}, {278, landing, elbow}, 7, blue);
        dock.solid(278, landing - 1, coupling.z + sign * 10, 10, 1, 12, petrol);
        dock.solid(274, h, coupling.z + sign * 10, 2, 9, 3.2F, marine);
        for (int i = 0; i < 4; ++i) {
            const float x = 282 + 6.F * i;
            const float z = coupling.z + sign * 3.65F;
            dock.solid(x, landing, z, 5.9F, 1, .45F, carbon);
            dock.art(x, landing + 1, z, 6.F, .15F, .51F, orange);
            girder(dock, {x - 3, landing - 1, z}, {x + 3, landing - 4, z}, .5F, .5F, petrol);
            girder(dock, {x + 3, landing - 4, z}, {x + 3, landing - 1, z}, .4F, .4F, ivory);
        }
        for (float side : {-1.F, 1.F}) {
            const float x = coupling.x + side * 15.5F, z = coupling.z + sign * 12;
            dock.solid(x, h, z, 3.2F, 9, 4.8F, blue);
            dock.art(x, h + 7.1F, z, 3.4F, 1.2F, 4.9F, orange);
            girder(dock, {x, h + 6, z}, {coupling.x + side * 7, h + 8, coupling.z + sign * 6}, 2.1F,
                   2.4F, carbon);
            port.lamp(x, h + 8.6F, z + sign * 2.8F, orange, .44F);
        }
        const float mast = coupling.x + 18;
        const float z = coupling.z + sign * 9;
        dock.solid(mast, h, z, 4, 54, 4, petrol);
        for (int j = 0; j < 6; ++j) {
            const float top = h + 9.F * j;
            dock.art(mast, top + 6, z, 4.2F, 1.22F, 4.2F, ivory);
            girder(dock, {mast, top, z}, {mast, top + 9, coupling.z - sign * 9}, .8F, 1, orange);
        }
        dock.solid(mast - 5, h + 44, z, 11, 2.8F, 3, carbon);
        port.lamp(mast, h + 54.4F, z, orange, .72F, true);
        for (int i = -4; i <= 4; ++i) {
            const float x = coupling.x + 9.F * i;
            dock.art(x, h + .04F, coupling.z + sign * 40.1F, 5, .04F, .64F, ivory);
            port.lamp(x, h + .35F, coupling.z + sign * 41.25F, cyan, .37F);
        }
    }
    port.finish(false);
}
