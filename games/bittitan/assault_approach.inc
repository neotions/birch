// The crossing above Rail Yard and the pressurisation station at the last
// dogleg. The original hillside remains the floor through every shelter.
{
    using depot::cyan;
    using depot::ivory;
    using depot::orange;
    using depot::petrol;
    using depot::freight::oxideRed;
    auto trim = [&](float x, float h, float z, float w, float height, float d, Color c) {
        y.mesh.box({x - w / 2, h, z - d / 2}, {w, height, d}, c);
    };
    auto road = [](float z) {
        for (auto &f : a::features()) {
            if (f.kind != "road" || z < f.p[0].z || z > f.p[1].z)
                continue;
            return std::lerp(f.p[0].x, f.p[1].x, (z - f.p[0].z) / (f.p[1].z - f.p[0].z));
        }
        return 112.F;
    };
    auto footing = [&](float x, float z, float w, float d, float top, Color c) {
        const float base = a::surface(x, z) - 7;
        y.solid(x, base, z, w, top - base, d, c);
    };
    auto barrier = [&](float x, float z, float w, float d, float rise, Color c) {
        float top = a::surface(x, z) + rise;
        footing(x, z, w, d, top, c);
        trim(x, top - .21F, z, w + .11F, .21F, d + .11F, cream);
        for (float s : {-1.F, 1.F}) {
            trim(x + s * (w / 2 - .27F), top - .91F, z, .31F, .71F, d + .16F, carbon);
            trim(x + s * (w / 2 - .27F), top - .56F, z, .36F, .26F, d + .19F, orange);
        }
    };
    // Alternate the firing rests across the two verges. The 16 m centre
    // lane and the conduit crossings outside the rests stay open.
    int rest = 0;
    for (float z : {-264.F, -238.F, -218.F, -191.F, -165.F, -133.F, -110.F, -84.F, -55.F, -30.F,
                    -9.F, 10.F, 39.F, 63.F, 78.F}) {
        float s = rest % 2 ? -1.F : 1.F;
        barrier(road(z) + s * 10.1F, z, 4.1F, 2.5F, rest % 3 ? 1.4F : 2.9F,
                rest % 3 ? concrete : blue);
        ++rest;
    }
    // Offset revetments sit on the sampled grade. Both ends and the gaps
    // between cells open onto the shoulder. A splinter roof shelters a turn.
    auto trench = [&](float x, float z, float hand) {
        for (int j = 0; j < 5; ++j) {
            const float u = x + (j >= 3 ? hand * 2 : 0), v = z + j * 7.F;
            const float crest = std::max(a::surface(u - 4, v), a::surface(u + 4, v)) + 4.45F;
            for (float s : {-1.F, 1.F}) {
                if ((j == 1 && s == hand) || (j == 3 && s != hand))
                    continue;
                float edge = u + s * 4;
                if (j != 2)
                    barrier(edge, v, 1.4F, 6.8F, s == hand ? 2.7F : 1.63F, j % 2 ? rust : concrete);
                else {
                    footing(edge, v, 1.4F, 6.8F, crest, petrol);
                    for (float t : {-1.F, 1.F})
                        trim(edge, crest - 3.6F, v + t * 3.35F, 1.5F, 3.6F, .22F, light);
                }
            }
            if (j == 2) {
                slab(u, crest + 1, v, 10.2F, 7.4F, blue);
                trim(u, crest + .31F, v, 10.33F, .36F, 7.5F, orange);
                trim(u, crest - .12F, v, 7, .15F, .62F, ivory);
                for (int k = -2; k <= 2; ++k)
                    trim(u + k * 1.8F, crest + 1, v, .21F, .13F, 7.3F, slate);
            }
        }
        barrier(x + hand * 6, z - 4, 5.5F, 1.7F, 2.4F, slate);
        barrier(x - hand * 2, z + 32, 5, 1.7F, 1.4F, slate);
    };
    trench(90, -264, -1);
    trench(151, -160, 1);
    trench(57, -41, -1);
    trench(121, 39, 1);
    // Open lower galleries have high uphill exits and deep front embrasures.
    // The roof can be taken from behind via the service incline. Its toe
    // follows the actual ground across its width to avoid a lip on the bank.
    auto redoubt = [&](float x, float z, float w, float hand, float headroom, Color paint) {
        const float edge = w / 2;
        float top = a::surface(x, z);
        for (float u : {-edge, 0.F, edge})
            for (float v : {-8.F, 0.F, 8.F})
                top = std::max(top, a::surface(x + u, z + v));
        top += headroom;
        slab(x, top, z, w + 2, 18, paint);
        for (float s : {-1.F, 1.F}) {
            const float side = x + s * edge;
            for (float t : {-1.F, 1.F}) {
                const float u = side - s * w * .13F, v = z + t * 7.3F;
                footing(u, v, w * .26F, 1.45F, top - 1, concrete);
                footing(side, z + t * 5.68F, 1.4F, 4.64F, top - 1, paint);
                trim(u, top - 3.74F, v, w * .23F, 1.87F, 1.59F, carbon);
                for (int k = 0; k < 4; ++k)
                    trim(u, top - 3.62F + .45F * k, v, w * .2F, .18F, 1.74F, slate);
                trim(side, top - 5.1F, v, 1.55F, 4.16F, 1.74F, light);
                trim(side, top - 4.75F, v, 1.65F, 1.31F, 1.82F, orange);
            }
            trim(side, top - .73F, z, 2.15F, .4F, 18.12F, carbon);
            trim(x, top - .79F, z + s * 9, w, .47F, .18F, orange);
            trim(x, top - 1.12F, z + s * 7.38F, w * .37F, .13F, .54F, ivory);
            y.solid(x + s * edge * .61F, top, z - 8, w * .32F, 1.24F, 1.35F, carbon);
            trim(x + s * edge * .61F, top + 1, z - 8, w * .32F + .08F, .23F, 1.47F, light);
        }
        barrier(x + hand * w * .27F, z + 1, 3, 3.2F, 2.3F, blue);
        const float u = x + hand * (edge - 4);
        const float reach = std::max(16.F, 2.F * (top - a::surface(u, z + 25)));
        const float toe = z + 9 + reach;
        const Vec3 l{u - 3, top, z + 9}, r{u + 3, top, z + 9};
        const Vec3 p{u - 3, a::surface(u - 3, toe) - .18F, toe},
            q{u + 3, a::surface(u + 3, toe) - .18F, toe};
        tri(l, p, q, slate);
        tri(l, q, r, slate);
        for (float s : {-1.F, 1.F}) {
            const auto high = s < 0 ? l : r, low = s < 0 ? p : q;
            girder(y, high, low, .23F, .12F, gold);
            girder(y, high - Vec3{0, .38F, 0}, low - Vec3{0, .38F, 0}, .53F, .71F, carbon);
        }
        return top;
    };
    const float crossing = redoubt(96, -207, 22, -1, 7.6F, petrol);
    redoubt(51, -131, 21, -1, 5.4F, oxideRed);
    const float station = redoubt(121, -9, 23, 1, 5.6F, blue);
    // The paired pressure stacks mark the second bend from below. Leave the
    // road-facing side of the roof open between the stacks and the parapet.
    for (float s : {-1.F, 1.F}) {
        const float x = 114 + s * 2.3F, height = s > 0 ? 7.F : 10.F;
        y.collide({{x - 1.36F, station, -7.36F}, {x + 1.36F, station + height, -4.64F}});
        tank_section(y, {x, station, -6}, 1.62F, 1.62F, height - 1, ivory);
        tank_section(y, {x, station + height - 1, -6}, 1.7F, 1.12F, 1, carbon);
        for (float h : {1.F, height - 2})
            tank_section(y, {x, station + h, -6}, 1.69F, 1.69F, .63F, orange);
        for (int j = 0; j < 3; ++j)
            trim(x, station + 2 + j, -7.5F, .82F, .25F, .42F, petrol);
    }
    // A narrow, traversable fuel manifold above the first bend. It runs from
    // the western casemate to the pair of counterflow drums on the far bank.
    constexpr float west = 108, east = 151, line = -207;
    const float centerX = (east + west) / 2;
    slab(centerX, crossing, line, east - west, 5.6F, marine);
    for (float s : {-1.F, 1.F}) {
        const float z = line + s * 2.55F;
        trim(centerX, crossing - 1.44F, z, east - west, .61F, .87F, carbon);
        trim(centerX, crossing - .72F, z + s * .31F, east - west, .28F, .34F, gold);
        for (int j = 0; j < 8; ++j) {
            const float x = west + 2.7F + j * 5.35F;
            if ((j % 3 == 0) == (s > 0))
                continue;
            y.solid(x, crossing, z, 4.7F, 1.16F, .46F, blue);
            trim(x, crossing + .92F, z, 4.8F, .24F, .58F, ivory);
        }
        const float tankZ = line + s * 4.1F;
        const float base = a::surface(east, tankZ) - 2;
        const float height = crossing - base;
        y.collide({{east - 2.66F, base, tankZ - 2.66F}, {east + 2.66F, crossing, tankZ + 2.66F}});
        tank_section(y, {east, base, tankZ}, 3, 3, height, ivory);
        for (float k : {.19F, .46F, .76F, .93F})
            tank_section(y, {east, base + height * k, tankZ}, 3.09F, 3.09F, .56F,
                         k > .7F ? orange : carbon);
        girder(y, {east, crossing - 6, tankZ}, {east - 7, crossing - 1, z}, 1, 1, petrol);
    }
    slab(east + 2, crossing, line, 4, 13, blue);
    // The east observation bay faces down the reverse camber. A broken
    // parapet and a second, lower return leave it exposed to the west bluff.
    redoubt(138, -62, 19, 1, 5.3F, petrol);
    barrier(127, -78, 7, 2.8F, 1.65F, slate);
    barrier(118, -56, 5.5F, 4, 3.2F, oxideRed);
    barrier(73, -132, 7, 3, 1.34F, concrete);
    barrier(67, -148, 4.8F, 3, 2.74F, blue);
    barrier(146, -250, 7, 3.5F, 2.8F, blue);
    barrier(157, -262, 5.4F, 2, 1.37F, slate);
    barrier(64, 1, 4.4F, 3.2F, 1.33F, concrete);
    barrier(136, 16, 7.2F, 3.1F, 1.8F, oxideRed);
}
