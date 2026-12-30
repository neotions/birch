void refuge(Block &b, float x, float y, float z, float side, Color color) {
    // Deep inset door, ribbed air seals, painted pressure markings and twin vents.
    auto panel = [&](float offset, float h, float w, float height, Color low, Color high,
                     float skin) {
        b.panel({x + side * skin, y + h, z + offset}, east * side, w, height, low, high);
    };
    for (float f : sides) {
        panel(f * 2.1F, .06F, 4.12F, 5.44F, iron, stone, .26F);
        panel(f * 1.84F, 2.47F, 2.5F, 1.4F, basalt, glass, .28F);
        panel(f * 1.84F, 2.47F, 2.5F, .11F, color, color, .31F);
        panel(f * 2.1F, .5F, 3.95F, .33F, basalt, iron, .3F);
        for (int i = 0; i < 9; ++i) {
            panel(f * 6.15F, 1.12F + i * .4F, 2.54F, .24F, basalt, iron, .26F);
            panel(f * 4.42F, .25F + i * .6F, .33F, .33F, brass, honey, .27F);
        }
    }
    b.box(x + side * .32F, y + 5.58F, z, .44F, .26F, 9, porcelain);
    b.bulb({x + side * .75F, y + 5.36F, z}, color, .28F, 7);
}

void texture_structure(birch::DrawList &mesh) {
    // Tile only large, unmarked faces. Keep trim, glazing, guide lights and
    // the distant habitat in vertex colour. Each Block quad has six vertices.
    auto &v = mesh.vertices;
    for (size_t i = 0; i + 2 < v.size(); i += 3) {
        const auto area =
            length(cross(v[i + 1].position - v[i].position, v[i + 2].position - v[i].position));
        const auto &n = v[i].normal;
        const auto c = v[i + 1].color;
        if (std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) > .20F || area < 2 || c.g > .8F ||
            c.r > .85F || c.g > c.r * 1.65F)
            continue;
        const unsigned material = n.y > .9F          ? (v[i].position.z > 47 ? 3u : 4u)
                                  : c.r > c.g * 1.4F ? 5u
                                  : c.r > .4F        ? 1u
                                                     : 3u;
        for (auto j = i; j < i + 3; ++j) {
            const auto color = v[j].color;
            const float gain =
                (color.r * .21F + color.g * .72F + color.b * .07F) / tileLuma[material];
            v[j].normal =
                birch::encode_voxel_face(v[j].normal, material, std::clamp(gain, .22F, 1.F));
        }
    }
}

// The tracks continue through the pressure collars into the neighbouring
// habitat segments. The links on the ruptured side have sheared off.
void axial_docks(Block &b, float side, Condition condition) {
    if (!b.draw)
        return;
    const auto paint = side < 0 ? azure : plum;
    const auto beacon = side < 0 ? ice : vermilion;
    const auto at = [=](float depth, float height, float lateral) {
        return Vec3{depth * side, height, lateral};
    };
    for (int j = -1; j <= 1; ++j) {
        const float z = j * 68.F;
        const float y = grade(z);
        const float size = j == 0 ? 32.F : 22.F;
        const auto node = [&](int i, float radius, float depth) {
            const float angle = i * std::numbers::pi_v<float> / 20.F;
            return at(depth, y + radius * std::sin(angle), z + radius * std::cos(angle));
        };
        for (int i = 0; i < 20; ++i) {
            if (condition == Condition::breached && j == 1 && i < (side < 0 ? 8 : 5))
                continue;
            for (float depth : {169.F, 185.F}) {
                b.bar(node(i, size, depth), node(i + 1, size, depth), 3.8F, iron);
                b.bar(node(i, size - 2, depth), node(i + 1, size - 2, depth), .65F, beacon);
                b.bar(node(i, size + 2, depth), node(i + 1, size + 2, depth), .86F, porcelain);
            }
            b.bar(node(i, size, 169), node(i + 1, size, 185), 1.15F, brass);
            b.bar(node(i, size, 167), node(i, size, 187), 1.7F, stone);
            if (!(i % 3))
                b.bar(node(i, size - 3, 165), node(i, size + 3, 165), 2.6F, paint);
        }
        if (condition == Condition::breached && j > 0)
            continue;
        // The glazed evacuation corridor and its shuttered tram doors.
        b.box(side * 193, y, z, 10, size - 4, size * 1.4F, basalt);
        for (int floor = 0; floor < (j ? 4 : 6); ++floor) {
            const float h = y + 1 + 4.F * floor;
            b.box(side * 187, h, z, 3, 1, size * 1.4F, porcelain);
            for (int k = -5; k <= 5; ++k) {
                const auto n = hash(33 * floor + k + 10);
                b.panel(at(187.9F, h + 1.3F, z + k * 2.6F), east * -side, 2.3F, 2.1F, glass,
                        n % 3 ? honey : ice);
            }
        }
        for (float f : sides) {
            const float tower = z + f * (size - 4);
            b.box(side * 164, y, tower, 7, 36, 5, iron);
            for (int k = 0; k < 6; ++k)
                b.box(side * 160, y + 27 + 1.33F * k, tower, 2, .81F, 5.5F, paint);
            b.box(side * 164, y + 36, tower, .42F, 9, .42F, stone);
            b.bulb(at(164, y + 45, tower), vermilion, .46F, 10, Block::Kind::beacon);
        }
    }
}
