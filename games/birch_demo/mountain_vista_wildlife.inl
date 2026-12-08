// Authored wildlife for Mountain Vista. The engine streams these ordinary
// residents by home column; no animal update pass runs over the whole map.
constexpr Color kVistaDeerCoat{.51F,.33F,.19F,1.F};
constexpr Color kVistaHareCoat{.43F,.35F,.27F,1.F};
constexpr Color kVistaMooseCoat{.34F,.22F,.15F,1.F};
constexpr Color kVistaGrouseCoat{.35F,.34F,.28F,1.F};
constexpr Color kVistaLightFur{.71F,.64F,.51F,1.F};
constexpr Color kVistaEye{.08F,.09F,.08F,1.F};
constexpr std::array kVistaDeerModel{
    SceneBox{{0,.69F,0},{.39F,.42F,.94F},kVistaDeerCoat},
    SceneBox{{0,.94F,-.31F},{.22F,.51F,.28F},kVistaDeerCoat},
    SceneBox{{0,1.17F,-.46F},{.29F,.25F,.41F},kVistaDeerCoat},
    SceneBox{{0,1.10F,-.61F},{.23F,.14F,.17F},kVistaLightFur},
    SceneBox{{-.133F,1.20F,-.55F},{.032F,.042F,.039F},kVistaEye},
    SceneBox{{.133F,1.20F,-.55F},{.032F,.042F,.039F},kVistaEye},
    SceneBox{{-.10F,1.33F,-.34F},{.095F,.18F,.13F},kVistaDeerCoat},
    SceneBox{{.10F,1.33F,-.34F},{.095F,.18F,.13F},kVistaDeerCoat},
    SceneBox{{-.13F,.29F,-.33F},{.091F,.59F,.11F},kVistaDeerCoat,1},
    SceneBox{{.13F,.29F,-.33F},{.091F,.59F,.11F},kVistaDeerCoat,-1},
    SceneBox{{-.13F,.29F,.34F},{.103F,.59F,.12F},kVistaDeerCoat,-1},
    SceneBox{{.13F,.29F,.34F},{.103F,.59F,.12F},kVistaDeerCoat,1},
    SceneBox{{0,.70F,.47F},{.12F,.16F,.16F},kVistaLightFur},
};
constexpr std::array kVistaMooseModel{
    SceneBox{{0,1.04F,.04F},{.64F,.61F,1.45F},kVistaMooseCoat},
    SceneBox{{0,1.31F,-.35F},{.62F,.49F,.52F},kVistaMooseCoat},
    SceneBox{{0,1.46F,-.65F},{.39F,.64F,.49F},kVistaMooseCoat},
    SceneBox{{0,1.60F,-1.F},{.43F,.42F,.61F},kVistaMooseCoat},
    SceneBox{{0,1.52F,-1.29F},{.34F,.28F,.16F},{.27F,.22F,.19F,1.F}},
    SceneBox{{.201F,1.69F,-1.01F},{.046F,.046F,.053F},kVistaEye},
    SceneBox{{-.201F,1.69F,-1.01F},{.046F,.046F,.053F},kVistaEye},
    SceneBox{{.22F,1.85F,-.87F},{.23F,.12F,.17F},kVistaMooseCoat},
    SceneBox{{-.22F,1.85F,-.87F},{.23F,.12F,.17F},kVistaMooseCoat},
    SceneBox{{-.22F,.43F,-.48F},{.139F,.87F,.18F},kVistaMooseCoat,1},
    SceneBox{{.22F,.43F,-.48F},{.139F,.87F,.18F},kVistaMooseCoat,-1},
    SceneBox{{-.22F,.43F,.52F},{.15F,.87F,.19F},kVistaMooseCoat,-1},
    SceneBox{{.22F,.43F,.52F},{.15F,.87F,.19F},kVistaMooseCoat,1},
};
constexpr std::array kVistaHareModel{
    SceneBox{{0,.16F,0},{.23F,.24F,.41F},kVistaHareCoat},
    SceneBox{{0,.252F,-.15F},{.16F,.15F,.18F},kVistaHareCoat},
    SceneBox{{-.046F,.392F,-.103F},{.047F,.205F,.058F},kVistaHareCoat},
    SceneBox{{.046F,.405F,-.116F},{.045F,.211F,.052F},kVistaHareCoat},
    SceneBox{{0,.146F,.219F},{.105F,.10F,.10F},kVistaLightFur},
    SceneBox{{-.075F,.272F,-.17F},{.023F,.029F,.023F},kVistaEye},
    SceneBox{{.075F,.272F,-.17F},{.023F,.029F,.023F},kVistaEye},
    SceneBox{{-.086F,.051F,.082F},{.099F,.095F,.21F},kVistaHareCoat},
    SceneBox{{.086F,.051F,.082F},{.099F,.095F,.21F},kVistaHareCoat},
};
constexpr std::array kVistaSquirrelModel{
    SceneBox{{0,.11F,0},{.145F,.167F,.23F},{.61F,.32F,.14F,1.F}},
    SceneBox{{0,.185F,-.117F},{.138F,.141F,.148F},{.56F,.30F,.17F,1.F}},
    SceneBox{{0,.081F,-.065F},{.107F,.093F,.18F},kVistaLightFur},
    SceneBox{{0,.163F,.166F},{.099F,.18F,.15F},{.53F,.24F,.12F,1.F}},
    SceneBox{{0,.271F,.206F},{.154F,.189F,.16F},{.58F,.28F,.13F,1.F}},
    SceneBox{{-.045F,.27F,-.103F},{.035F,.092F,.04F},{.56F,.30F,.17F,1.F}},
    SceneBox{{.045F,.27F,-.103F},{.035F,.09F,.04F},{.56F,.30F,.17F,1.F}},
    SceneBox{{-.069F,.199F,-.15F},{.021F,.024F,.026F},kVistaEye},
    SceneBox{{.069F,.199F,-.15F},{.021F,.024F,.026F},kVistaEye},
};
constexpr std::array kVistaGrouseModel{
    SceneBox{{0,.21F,.02F},{.24F,.22F,.42F},kVistaGrouseCoat},
    SceneBox{{0,.30F,-.16F},{.14F,.21F,.17F},{.22F,.23F,.19F,1.F}},
    SceneBox{{0,.287F,-.267F},{.083F,.038F,.077F},{.11F,.12F,.1F,1.F}},
    SceneBox{{0,.32F,.20F},{.22F,.12F,.12F},{.26F,.23F,.18F,1.F}},
    SceneBox{{-.069F,.346F,-.205F},{.025F,.025F,.057F},{.70F,.17F,.11F,1.F}},
    SceneBox{{.069F,.346F,-.205F},{.025F,.025F,.057F},{.70F,.17F,.11F,1.F}},
    SceneBox{{-.063F,.071F,0},{.052F,.14F,.08F},{.33F,.25F,.16F,1.F},1},
    SceneBox{{.063F,.071F,0},{.052F,.14F,.08F},{.33F,.25F,.16F,1.F},-1},
};
constexpr std::array kVistaRavenModel{
    SceneBox{{0,.118F,.01F},{.18F,.18F,.37F},{.15F,.16F,.19F,1.F}},
    SceneBox{{0,.167F,-.224F},{.114F,.123F,.167F},kVistaEye},
    SceneBox{{0,.143F,-.32F},{.073F,.065F,.104F},kVistaEye},
    SceneBox{{0,.121F,.273F},{.12F,.045F,.29F},{.15F,.16F,.20F,1.F}},
    SceneBox{{-.249F,.144F,.018F},{.40F,.055F,.25F},{.12F,.13F,.16F,1.F}},
    SceneBox{{.249F,.144F,.018F},{.40F,.055F,.25F},{.12F,.13F,.16F,1.F}},
    SceneBox{{-.496F,.128F,.113F},{.19F,.04F,.14F},{.12F,.13F,.16F,1.F}},
    SceneBox{{.496F,.128F,.113F},{.19F,.04F,.14F},{.12F,.13F,.16F,1.F}},
};
constexpr std::array kVistaTroutModel{
    SceneBox{{0,.067F,0},{.104F,.114F,.34F},{.27F,.35F,.23F,1.F}},
    SceneBox{{0,.03F,-.041F},{.102F,.046F,.27F},{.83F,.57F,.36F,1.F}},
    SceneBox{{0,.072F,.21F},{.032F,.094F,.13F},{.33F,.36F,.25F,1.F}},
    SceneBox{{0,.144F,.046F},{.033F,.065F,.109F},{.39F,.40F,.27F,1.F}},
    SceneBox{{-.054F,.085F,-.108F},{.014F,.021F,.024F},kVistaEye},
    SceneBox{{.054F,.085F,-.108F},{.014F,.021F,.024F},kVistaEye},
};

std::vector<SceneResident> vista_residents() {
    std::vector<SceneResident> out;
    // Sample the complete walking segment. Reject shoreline, excess grade and
    // tree trunks rather than drawing animals intersecting a column's geometry.
    const auto add = [&](CellCoord home, int dx, int dz, std::string_view name,
                         std::span<const SceneBox> model, float radius, float height,
                         unsigned travel, unsigned pause, float hop = 0.F) {
        const auto first = vista_profile(home.x, home.z);
        if (first.surface != ground || first.depth > 0 ||
            vista_airfield_margin(home.x,home.z) || vista_crossing_margin(home.x,home.z))
            return;
        home.y = first.height;
        CellCoord destination{home.x + dx, 0, home.z + dz};
        destination.y = vista_profile(destination.x,destination.z).height;
        if (std::abs(home.y - destination.y) > 3)
            return;
        const int steps = std::max(std::abs(dx), std::abs(dz));
        for (int i = 0; i <= steps; ++i) {
            const auto t = steps > 0 ? static_cast<float>(i) / static_cast<float>(steps) : 0.F;
            const auto x = home.x + std::lround(t * static_cast<float>(dx));
            const auto z = home.z + std::lround(t * static_cast<float>(dz));
            const auto site = vista_profile(x,z);
            const auto expected = std::lerp(static_cast<float>(home.y),static_cast<float>(destination.y),t);
            if (std::abs(static_cast<float>(site.height) - expected) > .75F || site.depth ||
                vista_tree(x,z,site).trunk || vista_airfield_margin(x,z) || vista_crossing_margin(x,z))
                return;
        }
        out.push_back({.name=name,.home=home,.destination=destination,.radius=radius,.height=height,
                       .model=model,.travelTicks=travel,.pauseTicks=pause,.hopHeight=hop,.strideTicks=69});
    };

    // Owning locations just beyond the deck and cabin give the first walk some
    // life. The rest live in appropriate habitat, not ringed around spawn.
    add({2205,0,2578}, -9, 0, "White-tailed deer", kVistaDeerModel, .66F, 1.5F, 480, 240);
    add({2193,0,2589}, -6, 0, "White-tailed deer", kVistaDeerModel, .66F, 1.5F, 390, 370);
    add({2172,0,2663}, 7, 0, "Red squirrel", kVistaSquirrelModel, .33F, .38F, 195, 186, .14F);
    add({2176,0,2545}, 8, 0, "Snowshoe hare", kVistaHareModel, .27F, .53F, 230, 170, .16F);
    for (int tz = 1; tz < 37; ++tz) {
        for (int tx = 1; tx < 37; ++tx) {
            const auto seed = lattice(tx,tz,835);
            if (seed < .37F)
                continue;
            const auto x = tx * 108 + 15 + static_cast<int>(lattice(tx,tz,837) * 72.F);
            const auto z = tz * 108 + 15 + static_cast<int>(lattice(tx,tz,839) * 72.F);
            const auto p = vista_profile(x,z);
            if (p.height < 52 || p.height > 325)
                continue;
            const int dx = seed > .66F ? 6 : -5;
            const unsigned delay = 100U + static_cast<unsigned>(seed * 315.F);
            if (p.spruce > .7F && seed < .68F)
                add({x,0,z}, dx, 2, "Spruce grouse", kVistaGrouseModel, .34F, .46F, 510, delay);
            else if (p.spruce > .4F || seed < .57F)
                add({x,0,z}, dx, 0, "Snowshoe hare", kVistaHareModel, .27F, .53F, 290, delay, .15F);
            else if (seed > .90F)
                add({x,0,z}, dx, 0, "White-tailed deer", kVistaDeerModel, .66F, 1.5F, 420, delay);
            else
                add({x,0,z}, dx, 1, "Red squirrel", kVistaSquirrelModel, .33F, .38F, 245, delay, .12F);
        }
    }
    for (int i = 0; i < 9; ++i) {
        const auto x = 2230 + (i % 3) * 36;
        const auto z = 3338 + (i / 3) * 43;
        const auto p = vista_profile(x,z);
        const auto q = vista_profile(x + 19,z);
        if (std::min(p.depth,q.depth) < 5 || p.height + p.depth != q.height + q.depth)
            continue;
        const auto y = p.height + p.depth - 4 - i % 2;
        out.push_back({.name="Brook trout",.home={x,y,z},.destination={x+19,y,z},
                       .radius=.29F,.height=.2F,.model=kVistaTroutModel,.travelTicks=570U + 31U * static_cast<unsigned>(i)});
    }
    for (const auto x : {1950,2010,2450,2520})
        for (const auto z : {3280,3360,3460,3560,3660})
            add({x,0,z}, 3, 4, "Moose", kVistaMooseModel, 1.45F, 1.94F, 680, 890);
    for (const auto site : {CellCoord{2226,323,2798}, CellCoord{2274,304,3130},
                            CellCoord{2430,424,2040}, CellCoord{1768,563,1662},
                            CellCoord{2603,333,2640}}) {
        const auto y = std::max({site.y, std::int64_t{vista_profile(site.x,site.z).height + 33},
                                  std::int64_t{vista_profile(site.x - 23,site.z + 25).height + 33},
                                  std::int64_t{vista_profile(site.x - 47,site.z + 50).height + 33}});
        out.push_back({.name="Common raven",.home={site.x,y,site.z},
                       .destination={site.x-47,y,site.z+50},.radius=.68F,.height=.27F,
                       .model=kVistaRavenModel,.travelTicks=635,.pauseTicks=20,.hopHeight=1.3F});
    }
    return out;
}

