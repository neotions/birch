// The track frame is shared by the sleepers, rolling stock, platforms and
// their collision. A diagonal tank car must not close the lane beside it.
{
    using depot::cyan;
    using depot::glass;
    using depot::ivory;
    using depot::orange;
    using depot::petrol;
    using depot::freight::oxideRed;
    const Vec3 origin = a::center(1);
    const auto &arrival = a::feature("Arrival track");
    const auto &siding = a::feature("Tank siding");
    const auto endPoint = [](const a::Feature &f, int i) { return Vec3{f.p[i].x, 0, f.p[i].z}; };
    const auto along = normalized(endPoint(arrival, 1) - endPoint(arrival, 0));
    const Vec3 across{-along.z, 0, along.x};
    auto local = [&](Vec3 p) { return Vec3{dot(p - origin, along), 0, dot(p - origin, across)}; };
    auto at = [&](float u, float h, float v) {
        return origin + along * u + Vec3{0, h, 0} + across * v;
    };
    auto lamp = [&](float u, float h, float v, Color c, bool beacon = false) {
        lamps_.push_back(
            {at(u, h, v), {}, c, .47F, .47F, 7.F, beacon ? Lamp::Kind::beacon : Lamp::Kind::bulb});
    };
    auto face = [&](Vec3 p, Vec3 q, Vec3 r, Vec3 s, Color paint, bool solid, unsigned tile = 0) {
        constexpr unsigned order[] = {0, 1, 2, 0, 2, 3};
        const Vec3 corners[] = {p, q, r, s};
        if (solid) {
            const auto first = static_cast<unsigned>(mesh.collisionVertices.size());
            mesh.collisionVertices.insert(mesh.collisionVertices.end(), {p, q, r, s});
            for (auto i : order)
                mesh.collisionIndices.push_back(first + i);
        }
        const auto normal = birch::encode_voxel_face(normalized(cross(q - p, r - p)), tile, 1);
        for (auto i : order)
            y.mesh.vertices.push_back({corners[i], normal, paint});
    };
    // Coordinates are centre, bottom, centre in the track frame. Markings,
    // panel ribs and lamps use the same frame as the blocking pieces.
    auto piece = [&](float u, float h, float v, float w, float height, float depth, Color paint,
                     unsigned tile = 0) {
        const auto p = at(u - w / 2, h, v - depth / 2);
        const auto x = along * w, z = across * depth, up = Vec3{0, height, 0};
        face(p, p + up, p + up + x, p + x, paint, true, tile);
        face(p + z, p + x + z, p + x + z + up, p + z + up, paint, true, tile);
        face(p, p + z, p + z + up, p + up, paint, true, tile);
        face(p + x, p + x + up, p + x + up + z, p + x + z, paint, true, tile);
        face(p, p + x, p + x + z, p + z, paint, true, tile);
        face(p + up, p + up + z, p + up + z + x, p + up + x, paint, true, tile);
    };
    auto trim = [&](float u, float h, float v, float w, float height, float depth, Color paint) {
        girder(y, at(u - w / 2, h + height / 2, v), at(u + w / 2, h + height / 2, v), depth, height,
               paint);
    };
    auto brace = [&](Vec3 p, Vec3 q, float d, Color paint) {
        girder(y, at(p.x, p.y, p.z), at(q.x, q.y, q.z), d, d, paint);
    };
    const float low = local(arrival.center()).z, high = local(siding.center()).z;
    const float start = local(endPoint(arrival, 0)).x, end = local(endPoint(arrival, 1)).x;
    const auto &trestle = a::feature("Freight trestle");
    const float extentU = length(endPoint(trestle, 1) - endPoint(trestle, 0)) * .5F;
    const float extentV = length(endPoint(trestle, 2) - endPoint(trestle, 1)) * .5F;
    const auto bed = local(trestle.center());
    piece(bed.x, -1.8F, bed.z, 2 * extentU, 1.845F, 2 * extentV, slate, 4);
    // Expansion joints, flush crossing plates and the pedestrian strip
    // break up the apron into readable distances at pilot height.
    for (float u = -extentU + 6; u < extentU; u += 6) {
        trim(bed.x + u, .045F, bed.z, .055F, .016F, extentV * 2, ink);
        for (float side : {-1.F, 1.F}) {
            trim(bed.x + u - 1, .055F, bed.z + side * (extentV - .55F), 3, .023F, .32F, cream);
            trim(bed.x + u, .056F, bed.z + side * 7.1F, 2.3F, .025F, .22F, ivory);
        }
    }
    for (const auto &f : a::features()) {
        if (f.floor != 1 || f.kind != "rail")
            continue;
        const auto p = local(endPoint(f, 0)), q = local(endPoint(f, 1));
        const float u = (p.x + q.x) * .5F, v = (p.z + q.z) * .5F;
        const float run = std::abs(q.x - p.x);
        for (float i = .8F; i < run; i += 2.2F)
            trim(p.x + i, .055F, v, .44F, .066F, 7.3F, marine);
        for (float side : {-1.F, 1.F}) {
            trim(u, .12F, v + side * 2.65F, run, .13F, .38F, ink);
            trim(u, .25F, v + side * 2.65F, run, .04F, .21F, light);
            trim(u, .047F, v + side * 5.6F, run, .03F, .23F, gold);
            // The bump stops sit beyond the ends of the last cars.
            piece(q.x - .6F, 0, v + side * 2.65F, 1.2F, 1.9F, 1.3F, marine);
            trim(q.x - 1.24F, 1.13F, v + side * 2.65F, .3F, .7F, 1.42F, orange);
        }
    }
    // Diverging rails across the open end of the tanker siding. The switch
    // cabinet shields a pilot on the flank and the signal is visible uphill.
    for (float side : {-1.F, 1.F}) {
        float v = low + side * 2.65F;
        brace({end - 57, .22F, v}, {end - 47, .22F, v + 3}, .18F, light);
        brace({end - 47, .22F, v + 3}, {end - 12, .22F, high + side * 2.65F - 3}, .18F, light);
        brace({end - 12, .22F, high + side * 2.65F - 3}, {end - 2, .22F, high + side * 2.65F}, .18F,
              light);
    }
    for (float u : {start + 8, end - 12}) {
        const float v = u < 0 ? low + 7 : high - 8;
        piece(u, .04F, v, 2.7F, 1.6F, 2, petrol, 2);
        piece(u, 1.64F, v, .55F, 7, .55F, carbon);
        piece(u, 7.2F, v, .92F, 4.2F, 1.6F, ink);
        for (int i = 0; i < 3; ++i) {
            trim(u, 7.48F + 1.3F * i, v, 1.18F, .8F, .8F, i == 2 ? orange : slate);
            trim(u, 8.31F + 1.3F * i, v, 1.92F, .15F, 1.66F, carbon);
        }
        lamp(u, 10.44F, v - .53F, orange, true);
    }
    auto crate = [&](float u, float h, float v, float w, float d, float height, Color paint) {
        piece(u, h, v, w, height, d, paint, paint.r > .5F ? 5u : 6u);
        trim(u, h + height - .2F, v, w + .12F, .22F, d + .12F, cream);
        trim(u, h + .14F, v, w + .08F, .18F, d + .13F, marine);
        for (float t = -w / 2 + .22F; t < w / 2; t += 1.24F)
            trim(u + t, h + .25F, v, .13F, height - .45F, d + .18F, carbon);
        for (float side : {-1.F, 1.F}) {
            trim(u + side * w * .5F, h + .25F, v, .16F, height - .45F, .18F, ink);
            trim(u - w * .24F, h + height * .6F, v + side * (d / 2 + .12F), w * .32F, height * .19F,
                 .08F, ivory);
        }
    };
    auto chassis = [&](float u, float v, float w, float d) {
        piece(u, 1.45F, v, w, .65F, d, marine, 3);
        trim(u, 1.84F, v, w + .1F, .15F, d + .2F, orange);
        for (float side : {-1.F, 1.F}) {
            const float axle = u + side * (w * .5F - 3.4F);
            piece(axle, .23F, v, 5.7F, 1.22F, 5.9F, carbon);
            trim(u + side * w * .5F, 1.52F, v, 1.72F, .35F, .88F, ink);
            for (float dz : {-3.F, 3.F}) {
                for (float du : {-1.74F, 1.74F}) {
                    trim(axle + du, .21F, v + dz, 1.32F, 1.32F, .43F, ink);
                    trim(axle + du, .51F, v + dz, .72F, .72F, .55F, slate);
                    trim(axle + du, .72F, v + dz, .31F, .31F, .64F, gold);
                }
                trim(axle, .85F, v + dz, 2.2F, .47F, .5F, petrol);
            }
        }
    };
    // Faceted insulated tanks with a tapered end cap. The curved shell
    // itself stops fire, preserving the shot under each shoulder.
    auto tank = [&](float u, float v, float w, float d) {
        const float half = w * .39F, radius = d * .44F, axis = 2.14F + radius;
        auto courseRing = [&](float from, float to, float r0, float r1, Color tint, bool solid) {
            auto edge = [&](float du, float r, int i) {
                float angle = float(i % 12) * std::numbers::pi_v<float> / 6;
                return at(u + du, axis + r * std::cos(angle), v + r * std::sin(angle));
            };
            for (int i = 0; i < 12; ++i)
                face(edge(from, r0, i), edge(from, r0, i + 1), edge(to, r1, i + 1), edge(to, r1, i),
                     tint, solid);
        };
        courseRing(-half, half, radius, radius, ivory, true);
        courseRing(-half - 1.3F, -half, radius * .62F, radius, light, true);
        courseRing(half, half + 1.3F, radius, radius * .62F, light, true);
        for (float side : {-1.F, 1.F}) {
            const float cap = u + side * (half + 1.23F);
            piece(cap, axis - radius * .62F, v, .54F, radius * 1.24F, radius * 1.24F, petrol);
            trim(cap, axis - 1, v, .72F, 2, 2, orange);
            piece(u + side * half * .71F, 2.1F, v, 2, 1.51F, d * .84F, blue);
            trim(u, axis - .44F, v + side * radius, w * .42F, .88F, .14F, petrol);
            trim(u, axis - .12F, v + side * radius, w * .27F, .24F, .18F, cyan);
            for (float t : {.51F, .86F}) {
                const float x = side * t * half;
                courseRing(x - .29F, x + .29F, radius + .09F, radius + .09F, marine, false);
            }
        }
        piece(u, axis + radius - .2F, v, 4.6F, .72F, 2.4F, marine);
        piece(u, axis + radius + .52F, v, 2.2F, .71F, 1.6F, orange);
    };
    for (const auto &f : a::features()) {
        if (f.floor != 1 || f.count != 4)
            continue;
        const auto p = local(f.center());
        const float u = p.x, v = p.z;
        const float w = length(endPoint(f, 1) - endPoint(f, 0)),
                    d = length(endPoint(f, 2) - endPoint(f, 1));
        if (f.kind == "wagon") {
            chassis(u, v, w, d);
            if (f.name.starts_with("Insulated")) {
                tank(u, v, w, d);
                continue;
            }
            // Both side doors are open. A loaded end and staggered low
            // crates distinguish the through cars from the stacked flats.
            const bool open = std::abs(u) < 45;
            if (open) {
                piece(u, 7.4F, v, w, .54F, d, petrol, 2);
                for (float side : {-1.F, 1.F}) {
                    const float edge = v + side * (d / 2 - .24F);
                    for (float dx : {-1.F, 1.F}) {
                        const float post = u + dx * (w / 2 - .41F);
                        piece(post, 2.1F, edge, .82F, 5.3F, .48F, marine);
                        trim(post, 3.4F, edge, .88F, .79F, .59F, ivory);
                    }
                    trim(u, 7.1F, edge, w, .66F, .64F, orange);
                    trim(u, 7.21F, edge, 5.3F, .28F, .74F, cyan);
                    for (int i = 0; i < 6; ++i) {
                        const float z = v + side * (d / 2 + .29F + i * .58F);
                        const float h = 1.8F - i * .3F;
                        piece(u, .04F, z, 4.2F, h - .04F, .58F, marine);
                        trim(u, h, z, 4.2F, .045F, .14F, gold);
                    }
                    lamp(u, 6.92F, edge, cyan);
                }
            }
            for (float side : {-1.F, 1.F}) {
                const float dx = u + w * (open ? .314F : .242F) * side;
                const float span = w * (open ? .31F : .46F);
                crate(dx, 2.1F, v, span, d * .73F, 3.1F, side > 0 ? oxideRed : petrol);
                if (!open && ((u < 0) == (side < 0)))
                    crate(dx, 5.2F, v, span, d * .73F, 3.1F, petrol);
            }
        } else if (f.kind == "supply" && f.name == "Pallets") {
            crate(u - .24F * w, .04F, v, .46F * w, d, 2.9F, oxideRed);
            crate(u + .24F * w, .04F, v, .46F * w, d, 1.33F, petrol);
        } else if (f.name == "Maintenance walk") {
            // The outside edge drops away at the west end. Short retaining
            // walls give the approach cover without sealing off the flank.
            piece(u, -4, v, w, 4.035F, d, marine, 4);
            for (float du = -w / 2 + 5; du < w / 2; du += 13) {
                trim(u + du, .036F, v, 8, .02F, .2F, cream);
                if (std::abs(u + du) < 17)
                    continue;
                piece(u + du, .03F, v - d / 2 + .7F, 6, 1.47F, 1.4F, concrete, 1);
                trim(u + du, 1.28F, v - d / 2 + .7F, 6.06F, .19F, 1.53F, orange);
                trim(u + du, .36F, v - d / 2 + .7F, 2.65F, .25F, 1.53F, cream);
            }
        } else if (f.name == "Switch house" || f.name == "Incline loading shed") {
            // Loading doors on all four sides connect the centre crossing
            // to the uphill service road. The switch house has a radio loft.
            const bool tower = f.name == "Switch house";
            const float roof = tower ? 7.F : 11.F;
            for (float side : {-1.F, 1.F}) {
                const float edge = v + side * (d * .5F - .5F);
                for (float sign : {-1.F, 1.F}) {
                    const float x = u + sign * (w * .5F - .65F);
                    piece(x, 0, v + side * d * .37F, 1.3F, roof, d * .26F, petrol, 6);
                    piece(u + sign * w * .377F, 0, edge, w * .244F, roof, .86F, slate, 3);
                    trim(x, .16F, edge, 1.49F, roof - .16F, 1.24F, light);
                    trim(x, .44F, edge, 1.52F, 1.97F, 1.4F, orange);
                    for (int j = 0; j < 4; ++j)
                        trim(u + sign * (w * .275F + j * 1.04F), .21F, edge, .18F, roof - .28F, 1,
                             marine);
                }
                piece(u, roof - 1.64F, edge, w * .515F, 1.64F, 1, marine);
                trim(u, roof - 1.36F, edge, w * .51F, .73F, 1.18F, gold);
                trim(u, roof - 1.65F, edge, 5.3F, .22F, 1.32F, cyan);
                trim(u, .042F, edge, w * .52F, .035F, .45F, orange);
                lamp(u, roof - 1.91F, edge, cyan);
                crate(u + side * w * .32F, .03F, v - side * d * .26F, 4.7F, 3, 2.3F,
                      side < 0 ? oxideRed : petrol);
            }
            piece(u, roof, v, w + 2, .77F, d + 2, marine, 3);
            for (float t = -w / 2; t <= w / 2; t += 3.8F)
                trim(u + t, roof + .76F, v, .23F, .22F, d + 2.3F, cream);
            if (tower) {
                piece(u, roof + .77F, v, w * .63F, 9, d * .56F, petrol, 6);
                piece(u, roof + 9.77F, v, w * .85F, 1.6F, d * .78F, orange);
                piece(u, roof + 11.37F, v, w * .82F, 4.2F, d * .74F, glass);
                piece(u, roof + 15.57F, v, w * .9F, .76F, d * .81F, ivory);
                for (int i = -3; i <= 3; ++i)
                    trim(u + w * .128F * i, roof + 11.37F, v, .26F, 4.2F, d * .77F, cream);
                for (float side : {-1.F, 1.F}) {
                    const float h = side > 0 ? 13.F : 8.F;
                    const float post = u + side * 5.4F;
                    piece(post, roof + 16.33F, v, .68F, h, .72F, marine);
                    for (int i = 1; i < 5; ++i)
                        trim(post, roof + 15.5F + h - i, v, 5.8F - i, .25F, .41F, cream);
                    lamp(post, roof + 16.5F + h, v, orange, true);
                }
            } else {
                // Recessed skylight and a crane beam high enough for walkers.
                piece(u, roof + .77F, v, w * .67F, 2.8F, 7, petrol, 6);
                trim(u, roof + 1.28F, v, w * .65F, 1.86F, 7.18F, glass);
                trim(u, roof + 3.47F, v, w * .71F, .38F, 7.81F, ivory);
                piece(u, roof - 1.6F, v, w, 1.6F, .76F, orange);
                for (int i = -2; i <= 2; ++i)
                    trim(u + i * 4.F, roof - 1.64F, v, 1.5F, .26F, .88F, ivory);
            }
        }
    }
    // The tractor is coupled to the last arrival wagon. Its tall split
    // windscreen and downturned buffers face the end of the siding.
    const float nose = end - 11;
    chassis(nose, low, 16.7F, 8);
    piece(nose - 3.5F, 2.1F, low, 9.7F, 4.6F, 6.9F, petrol, 6);
    piece(nose + 4.7F, 2.1F, low, 6.7F, 2.2F, 7.4F, orange);
    piece(nose + 4.35F, 4.3F, low, 6, 2.8F, 7.18F, glass);
    piece(nose + 4.21F, 7.1F, low, 6.91F, .75F, 7.6F, ivory);
    trim(nose + 7.39F, 4.3F, low, .2F, 2.8F, .26F, cream);
    for (float side : {-1.F, 1.F}) {
        trim(nose + 4.67F, 4.27F, low + side * 3.58F, .18F, 2.89F, .31F, cream);
        trim(nose - 3.51F, 3.18F, low + side * 3.46F, 8.4F, 2.65F, .19F, ink);
        for (int j = 0; j < 10; ++j)
            trim(nose - 7.22F + j * .825F, 3.26F, low + side * 3.57F, .21F, 2.5F, .16F, slate);
        trim(nose + 8.1F, 3.19F, low + side * 2.6F, .26F, .64F, 1.1F, ivory);
        lamp(nose + 8.29F, 3.5F, low + side * 2.6F, ivory);
        piece(nose - 6.7F, 6.7F, low + side * 1.7F, 1.34F, 2.2F, 1.6F, ink);
    }
    // The orange bulk crane straddles both tracks. The suspended spreader
    // hangs over freight, leaving the central rail crossing unobstructed.
    const float crane = extentU * .53F;
    for (float side : {-1.F, 1.F}) {
        const float v = side * (extentV - .5F);
        for (float dx : {-7.F, 7.F}) {
            const float x = crane + dx;
            piece(x, .04F, v, 4.4F, 2.6F, 4.8F, marine, 3);
            piece(x, 2.64F, v, 2.36F, 20.36F, 2.65F, orange);
            trim(x, 5.13F, v, 2.52F, 1.56F, 2.79F, ivory);
            trim(x, 20.83F, v, 2.58F, 1.86F, 2.89F, carbon);
            brace({x, 14, v}, {x, 23, v - side * 10}, .84F, petrol);
            piece(x, 23, 0, 2.52F, 1.06F, extentV * 2 + 6, orange);
            piece(x, 26.7F, 0, 1.6F, .56F, extentV * 2 + 6, orange);
            if (side > 0)
                for (int j = 0; j < 16; ++j) {
                    const float a0 = -extentV + j * extentV / 8;
                    brace({x, j % 2 ? 26.78F : 23.86F, a0},
                          {x, j % 2 ? 23.86F : 26.78F, a0 + extentV / 8}, .42F, cream);
                }
        }
        piece(crane, 21.58F, v, 14, 1.42F, 2.4F, petrol);
        brace({crane - 7, 12, v}, {crane, 21.74F, v}, .62F, light);
        brace({crane + 7, 12, v}, {crane, 21.74F, v}, .62F, light);
        lamp(crane + 7, 27.87F, v, orange, true);
        for (float dv : {-2.8F, 2.8F})
            trim(crane + side * 5, 11.75F, low + dv, .18F, 15.55F, .18F, ink);
    }
    piece(crane, 27.26F, low, 16, 2.66F, 8.5F, petrol, 6);
    piece(crane, 11.19F, low, 13.7F, .8F, 6.77F, gold);
    piece(crane + 7, 18.9F, low, 4.4F, 3.13F, 4.2F, glass);
    trim(crane + 7, 18.61F, low, 4.7F, .59F, 4.53F, orange);
    trim(crane + 7, 22, low, 4.87F, .36F, 4.7F, ivory);
    lamp(crane + 7, 18.53F, low, cyan);
}
