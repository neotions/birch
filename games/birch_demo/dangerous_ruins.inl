// A single abandoned hill settlement: the entry undercroft gives way to
// rooms cut into connected terraces. One ravine interrupts the rear cliff.
struct Waypoint { float x, z, y; };
struct Link {
    std::array<Waypoint,6> points;
    std::size_t length;
    std::uint8_t hue; // Navigation color only, not route paint.
};
constexpr Waypoint hub{128,128,44}, ribs{128,52,50}, mirror{202,109,30},
    orchard{177,193,36}, kiln{78,196,28}, husk{53,103,43};
constexpr std::array kLinks{
    Link{{hub,{134,120,44},{134,112,44},{128,105,44},{128,76,50},ribs},6,1},
    Link{{hub,{148,128,44},{166,121,39},{178,114,33},{181,113,30},mirror},6,2},
    Link{{hub,{144,142,44},{156,157,41},{170,171,36},{177,177,36},orchard},6,3},
    Link{{hub,{112,143,44},{101,157,37},{93,171,30},{88,177,28},kiln},6,4},
    Link{{hub,{106,126,44},{89,121,43},{72,111,43},husk},5,5},
    Link{{ribs,{149,53,50},{167,64,45},{184,77,36},{197,91,30},mirror},6,0},
    Link{{mirror,{205,128,30},{203,147,31},{196,168,35},{183,178,36},orchard},6,0},
    Link{{orchard,{155,195,36},{137,207,34},{115,213,30},{97,205,28},kiln},6,0},
    Link{{kiln,{67,178,28},{54,164,33},{48,150,38},{49,123,43},husk},6,0},
    Link{{husk,{61,86,43},{71,70,45},{84,58,48},{106,53,50},ribs},6,0},
};
struct Shelf { Waypoint center; float rx,rz; std::uint8_t hue; };
constexpr std::array kShelves{
    Shelf{hub,18,17,0}, Shelf{ribs,24,22,1}, Shelf{mirror,21,19,2},
    Shelf{orchard,23,25,3}, Shelf{kiln,23,21,4}, Shelf{husk,23,24,5},
};
struct Fixture { int x,y,z; float radius; Vec3 color; };
constexpr std::array kFixtures{
    Fixture{117,49,121,8.F,{1.10F,.78F,.45F}}, Fixture{137,49,115,8.F,{1.02F,.77F,.45F}},
    Fixture{136,49,108,8.F,{.83F,.91F,1.14F}},
    Fixture{121,54,46,9.F,{1.02F,1.10F,1.35F}}, Fixture{136,54,46,9.F,{.83F,.96F,1.19F}},
    Fixture{209,35,110,9.F,{.49F,1.04F,1.14F}}, Fixture{216,34,110,7.F,{.46F,.91F,1.10F}},
    Fixture{189,41,193,9.F,{1.43F,.75F,.30F}}, Fixture{176,42,213,9.F,{1.27F,.73F,.39F}},
    Fixture{78,33,201,8.F,{1.37F,.59F,.39F}}, Fixture{62,35,207,8.F,{1.24F,.52F,.37F}},
    Fixture{50,48,108,9.F,{.77F,.61F,1.16F}}, Fixture{41,48,108,8.F,{.65F,.55F,1.15F}},
};
// The game renders three locally appropriate colony silhouettes. Their
// ordinary passive identities are distinct from packed terrain blocks.
constexpr std::array kFungi{
    Vec3{117,50,44},Vec3{142,50,60},Vec3{41,43,96},Vec3{64,43,116},
    Vec3{194,30,96},Vec3{197,30,123},
    Vec3{176,36,182},Vec3{190,36,202},Vec3{70,28,206},Vec3{89,28,203}
};
// Small colonies use named resident entities, so the same model and handle
// are seen by the normal figure renderer and the world hover query.
constexpr Color opalStem{.31F,.37F,.43F,1.F},opalTip{.51F,.64F,.70F,1.F},
    reedGreen{.38F,.45F,.24F,1.F},reedHead{.68F,.59F,.38F,1.F},
    coralStem{.46F,.30F,.29F,1.F},coralTip{.68F,.43F,.35F,1.F};
constexpr std::array opalModel{
    SceneBox{{0.F,.18F,0.F},{.09F,.36F,.09F},opalStem},
    SceneBox{{-.14F,.22F,.04F},{.32F,.07F,.24F},opalTip},
    SceneBox{{.12F,.34F,-.06F},{.37F,.08F,.26F},opalTip},
    SceneBox{{-.04F,.46F,.05F},{.27F,.07F,.31F},opalStem},
    SceneBox{{.08F,.53F,.04F},{.23F,.06F,.27F},opalTip}
};
constexpr std::array reedModel{
    SceneBox{{-.19F,.37F,.13F},{.042F,.74F,.048F},reedGreen},
    SceneBox{{-.19F,.78F,.13F},{.076F,.18F,.064F},reedHead},
    SceneBox{{.14F,.48F,-.14F},{.05F,.96F,.044F},reedGreen},
    SceneBox{{.14F,.99F,-.14F},{.076F,.19F,.067F},reedHead},
    SceneBox{{.18F,.34F,.16F},{.048F,.68F,.051F},reedGreen},
    SceneBox{{.18F,.71F,.16F},{.073F,.18F,.066F},reedHead},
    SceneBox{{-.07F,.44F,-.18F},{.045F,.88F,.049F},reedGreen}
};
constexpr std::array coralModel{
    SceneBox{{0.F,.39F,0.F},{.11F,.78F,.12F},coralStem},
    SceneBox{{.11F,.53F,0.F},{.23F,.06F,.07F},coralStem},
    SceneBox{{.22F,.66F,0.F},{.07F,.28F,.08F},coralTip},
    SceneBox{{-.12F,.42F,0.F},{.26F,.066F,.075F},coralStem},
    SceneBox{{-.23F,.53F,0.F},{.083F,.23F,.08F},coralTip},
    SceneBox{{0.F,.78F,.03F},{.17F,.08F,.12F},coralTip},
    SceneBox{{0.F,.57F,.13F},{.07F,.07F,.25F},coralStem},
    SceneBox{{0.F,.65F,.24F},{.09F,.15F,.08F},coralTip}
};
constexpr auto kColonyResidents=[] {
    std::array<SceneResident,kFungi.size()> result{};
    for(std::size_t i=0;i<kFungi.size();++i){
        const auto at=kFungi[i];
        const auto home=CellCoord{static_cast<int>(at.x),static_cast<int>(at.y),static_cast<int>(at.z)};
        if(i<4U) result[i]={"Opal Shelf",home,{},.34F,.58F,opalModel,true};
        else if(i<6U) result[i]={"Mirror Reed",home,{},.29F,1.10F,reedModel,true};
        else result[i]={"Ember Coral",home,{},.31F,.85F,coralModel,true};
    }
    return result;
}();

struct OrchardRoot {int x,z; float skew,top;};
constexpr std::array kOrchardRoots{
    OrchardRoot{156,184,-5.F,72.F},OrchardRoot{169,213,7.F,78.F},
    OrchardRoot{188,217,-3.F,85.F},OrchardRoot{196,184,6.F,79.F}
};
struct OrchardShape {const OrchardRoot *root; float heightFraction;};
std::optional<OrchardShape> orchard_shape(int x,int y,int z,float noise) noexcept {
    if(x<146||x>209||z<163||z>232||y<27||y>92) return {};
    const auto fx=static_cast<float>(x),fy=static_cast<float>(y),fz=static_cast<float>(z);
    for(const auto &r:kOrchardRoots){
        if(fy>r.top) continue;
        const auto t=std::clamp((fy-31.F)/(r.top-31.F),0.F,1.F);
        const auto dx=fx-static_cast<float>(r.x)-r.skew*t,dz=fz-static_cast<float>(r.z)+4.F*t;
        const auto d=dx*dx+dz*dz;
        const auto width=3.6F+8.4F*std::max(0.F,(t-.40F)*2.F)+noise*11.F;
        if(d<width*width && fy+d*.10F<=r.top) return OrchardShape{&r,t};
    }
    return {};
}


constexpr std::array kFlightAnchors{
    Vec3{122,48,143},Vec3{186,23,110},Vec3{187,42,205},Vec3{52,49,112}
};
constexpr std::array kMapLandmarks{
    SceneLandmark{"Dangerous Realm","Junction",kDangerousSpawn,{}},
    SceneLandmark{"Dangerous Realm","Rib Vault",metres(128.F,50.F,52.F),{}},
    SceneLandmark{"Dangerous Realm","Mirror Basin",metres(202.F,30.F,109.F),{}},
    SceneLandmark{"Dangerous Realm","Amber Orchard",metres(177.F,36.F,193.F),{}},
    SceneLandmark{"Dangerous Realm","Silt Kiln",metres(78.F,28.F,196.F),{}},
    SceneLandmark{"Dangerous Realm","The Husk",metres(53.F,43.F,103.F),{}}
};
constexpr int kLakeLevel = 18;
constexpr std::array kShoreSound{
    SoundSource{0x464f4c440001ULL,metres(181.F,18.F,109.F),SoundCue::shore,.15F},
    SoundSource{0x464f4c440002ULL,metres(208.F,18.F,131.F),SoundCue::shore,.12F}
};

struct TerrainRay {
    int floor{}, grade{}; // Ground below, and highest usable surface.
    std::uint8_t hue{};
    bool lake{}, bridge{}, paving{}, shelf{}, edge{};
    float warp{}, grain{};
};

float lobe(float x, float z, float cx, float cz, float rx, float rz) noexcept {
    const auto u=(x-cx)/rx, v=(z-cz)/rz;
    return 1.F-u*u-v*v;
}

TerrainRay realm_column(int x,int z) noexcept {
    if(x<9||z<9||x>=247||z>=247) return {};
    const auto fx=static_cast<float>(x),fz=static_cast<float>(z);
    // Small mineral seams vary the stone, not the shape of the settlement.
    const float warp=std::sin(.078F*fx+std::sin(.107F*fz)*1.32F)+.53F*std::sin(.14F*fz-.09F*fx);
    const float grain=std::sin(.279F*fx+.202F*fz)*std::cos(.211F*fz-.078F*fx);
    const auto bench=[=](float minX,float maxX,float minZ,float maxZ,float falloff,int grade) {
        const auto d=std::max({minX-fx,fx-maxX,minZ-fz,fz-maxZ,0.F});
        return 7+static_cast<int>(std::lround(static_cast<float>(grade-7)*std::clamp(1.F-d/falloff,0.F,1.F)));
    };
    const auto backWall=218+std::abs(x-130)/12;
    const auto cliffStart=163+std::abs(x-126)/12;
    int ground=std::max({bench(38.F,87.F,80.F,146.F,22.F,38),
        bench(94.F,160.F,37.F,155.F,22.F,39),
        bench(50.F,202.F,static_cast<float>(cliffStart),238.F,14.F,31+(x-85)/16),
        bench(58.F,201.F,static_cast<float>(backWall),238.F,9.F,51+(x-100)/19)});
    const auto basin=lobe(fx,fz,193.F,111.F,39.F,31.F);
    const bool lake=basin>0.F;
    if(lake)
        ground=kLakeLevel-1-static_cast<int>(std::lround(std::clamp(basin*2.3F,0.F,1.F)*(8.F+grain)));
    else if(basin>-.18F)
        ground=std::max(ground,kLakeLevel+1);

    // One deep cut through the rear cliff, with continuous, steep banks.
    const auto ravineDistance=std::abs(x-(137+(z-207)/5));
    const bool ravine=z>=161 && z<=239 && ravineDistance<=6;
    if(ravine)
        ground=std::clamp(ground-24,5,15);
    else if(z>=161 && z<=239 && ravineDistance<=9)
        ground=std::max(ground,28+(z-168)/9);

    float closest=300.F,height=0.F;
    std::uint8_t hue=0;
    for(const auto &path:kLinks)
        for(std::size_t i=1;i<path.length;++i) {
            const auto a=path.points[i-1],b=path.points[i];
            if(fx<std::min(a.x,b.x)-17.F || fx>std::max(a.x,b.x)+17.F ||
               fz<std::min(a.z,b.z)-17.F || fz>std::max(a.z,b.z)+17.F) continue;
            const auto dx=b.x-a.x,dz=b.z-a.z;
            const auto t=std::clamp(((fx-a.x)*dx+(fz-a.z)*dz)/(dx*dx+dz*dz),0.F,1.F);
            const auto u=fx-a.x-t*dx,v=fz-a.z-t*dz,d=u*u+v*v;
            if(d<closest){closest=d;height=std::lerp(a.y,b.y,t);hue=path.hue;}
        }

    // Backfilled terraces. Slightly clipped corners avoid detached circular pads.
    if(!ravine)
        for(const auto &s:kShelves) {
            const auto u=std::abs(fx-s.center.x)/s.rx,v=std::abs(fz-s.center.z)/s.rz;
            if(std::max(u,v)<=1.F && u+v<1.77F) {
                const auto y=static_cast<int>(s.center.y);
                return {y,y,s.hue,lake,false,true,true,false,warp,grain};
            }
        }
    if(closest<36.F) {
        const auto grade=static_cast<int>(std::lround(height));
        return {ravine?ground:grade,grade,hue,lake,ravine,true,false,closest>24.F,warp,grain};
    }
    if(!ravine && !lake && closest<225.F) {
        const auto terrace=std::clamp((225.F-closest)/189.F,0.F,1.F);
        ground=std::max(ground,static_cast<int>(std::lround(std::lerp(static_cast<float>(ground),height-2.F,terrace))));
    }
    return {ground,ground,0,lake,false,false,false,false,warp,grain};
}

class DangerousScene final : public WorldSceneProvider {
  public:
    DangerousScene() {
        base_=palette_.add({"danger:purple-basalt",{.275F,.244F,.319F,1.F}});
        skin_=palette_.add({"danger:weathered-rind",{.364F,.323F,.384F,1.F}});
        ash_=palette_.add({"danger:cut-ash",{.475F,.459F,.493F,1.F}});
        bone_=palette_.add({"danger:rib-chalk",{.66F,.655F,.639F,1.F}});
        chrome_=palette_.add({"danger:waterglass",{.40F,.76F,.77F,1.F}});
        copper_=palette_.add({"danger:amber-copper",{.75F,.492F,.258F,1.F}});
        clay_=palette_.add({"danger:oxidized-brick",{.50F,.293F,.294F,1.F}});
        violet_=palette_.add({"danger:violet-glass",{.63F,.48F,.75F,1.F}});
        bark_=palette_.add({"danger:charcoal-root",{.28F,.219F,.25F,1.F}});
        silt_=palette_.add({"danger:basin-silt",{.305F,.406F,.42F,1.F}});
        water_=palette_.add({"danger:reservoir-water",{.133F,.385F,.54F,.66F},false,true,true});
        treeBark_=palette_.add({"danger:orchard-bark",palette_[bark_].color});
        treeLeaf_=palette_.add({"danger:orchard-leaf",palette_[clay_].color});
        treeAmber_=palette_.add({"danger:orchard-bloom",palette_[copper_].color});
        palette_.set_texture(treeBark_,VoxelTexture::bark);
        hues_={ash_,bone_,chrome_,copper_,clay_,violet_};
        palette_.set_texture(base_,VoxelTexture::grotto);
        palette_.set_texture(skin_,VoxelTexture::grotto);
        palette_.set_texture(ash_,VoxelTexture::stone);
        palette_.set_texture(bark_,VoxelTexture::bark);
    }
    [[nodiscard]] WorldBounds bounds() const noexcept override {return kDangerousRealmBounds;}
    [[nodiscard]] SceneBiome biome() const noexcept override {return {"dangerous","Dangerous Realm"};}
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override {return palette_;}
    [[nodiscard]] Vec3 spawn() const noexcept override {return kDangerousSpawn;}
    [[nodiscard]] TerrainPresentation terrain_presentation() const noexcept override {return {kSide,false};}
    [[nodiscard]] bool show_weather_hud() const noexcept override {return false;}
    [[nodiscard]] std::optional<float> fixed_solar_hour() const noexcept override {return 19.3F;}
    [[nodiscard]] AtmosphereLighting atmosphere_lighting() const noexcept override {return {.75F,.61F,.92F};}
    [[nodiscard]] MaterialId deep_material() const noexcept override {return base_;}
    [[nodiscard]] std::size_t plant_capacity() const noexcept override {return kOrchardRoots.size();}
    [[nodiscard]] std::span<const SceneResident> residents() const noexcept override {return kColonyResidents;}
    [[nodiscard]] std::optional<CellCoord> plant_owner(CellCoord at, MaterialId materialId) const override {
        if(materialId!=treeBark_ && materialId!=treeLeaf_ && materialId!=treeAmber_) return {};
        if(!bounds().contains(at)) return {};
        const auto x=static_cast<int>(at.x),y=static_cast<int>(at.y),z=static_cast<int>(at.z);
        const auto p=realm_column(x,z);
        if(const auto part=orchard_shape(x,y,z,p.warp*.051F+p.grain*.047F)) {
            const auto &root=*part->root;
            return CellCoord{root.x,realm_column(root.x,root.z).floor,root.z};
        }
        return {};
    }
    [[nodiscard]] std::span<const SceneLandmark> landmarks() const noexcept override {return kMapLandmarks;}
    [[nodiscard]] std::span<const SoundSource> shore_sounds() const noexcept override {return kShoreSound;}
    [[nodiscard]] int pond_depth(std::int64_t x,std::int64_t z) const noexcept override {
        if(!bounds().contains({x,0,z})) return 0;
        const auto p=realm_column(static_cast<int>(x),static_cast<int>(z));
        return p.lake && p.floor<kLakeLevel ? kLakeLevel-p.floor : 0;
    }
    [[nodiscard]] SoundCue step_sound(MaterialId material) const noexcept override {
        return material==water_ ? SoundCue::wet :
               (material==bark_||material==treeBark_) ? SoundCue::wood : material ? SoundCue::gravel : SoundCue::none;
    }
    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x,std::int64_t z,
                                                   std::span<MaterialId> cells) const override {
        if(!bounds().contains({x,0,z})) return {};
        const auto cx=static_cast<int>(x),cz=static_cast<int>(z);
        const auto p=realm_column(cx,cz);
        const auto n=std::min(cells.size(),static_cast<std::size_t>(kHeight));
        for(std::size_t y=0;y<n;++y)
            cells[y]=cell(cx,static_cast<int>(y),cz,p);
        for(const auto &root:kOrchardRoots)
            if(cx==root.x && cz==root.z)
                return {kHeight,ScenePlant{{root.x,p.floor,root.z},"Amber Tree"}};
        return {kHeight};
    }
    [[nodiscard]] MaterialId material(CellCoord at) const override {
        if(!bounds().contains(at)) return {};
        const auto x=static_cast<int>(at.x), z=static_cast<int>(at.z);
        return cell(x,static_cast<int>(at.y),z,realm_column(x,z));
    }
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t x,std::int64_t z) const override {
        if(!bounds().contains({x,0,z})) return {};
        const auto p=realm_column(static_cast<int>(x),static_cast<int>(z));
        if(p.lake && p.grade<kLakeLevel)
            return {kLakeLevel,palette_[water_].color};
        return {p.grade,palette_[p.paving ? hues_[p.hue] : skin_].color};
    }
    [[nodiscard]] DistantSurface exterior_surface(std::int64_t x,std::int64_t z) const override {
        if(!bounds().contains({x,0,z})) return {};
        const auto cx=static_cast<int>(x), cz=static_cast<int>(z);
        const auto p=realm_column(cx,cz);
        for(int y=kHeight-1;y>=std::max(p.floor-1,0);--y)
            if(const auto id=cell(cx,y,cz,p))
                return {y+1,palette_[id].color};
        return {};
    }
  private:
    [[nodiscard]] MaterialId cell(int x,int y,int z,TerrainRay p) const noexcept {
        if(!p.floor) return {};
        const auto layer=y+(x+2*z)/5;
        if(y<p.floor) {
            if(y<p.floor-3) return base_;
            if(p.paving) return y==p.floor-1 && (x/4+z/7)%11 != 0 ? ash_ : base_;
            return p.lake ? silt_ : y%11<=1 ? base_ : skin_;
        }
        if(p.bridge) {
            if(y==p.grade-1 || y==p.grade-2) return ash_;
            // Stone corbels meet the two actual cliff walls.
            const auto bank=std::abs(x-(137+(z-207)/5));
            if(bank>=5 && y<p.grade-2 && y>=p.grade-(bank+2)) return base_;
            if(p.edge && y==p.grade && z<207) return base_;
        }

        const auto span=[=](int xa,int xb,int za,int zb,int ya,int yb) {
            return x>=xa&&x<=xb&&z>=za&&z<=zb&&y>=ya&&y<=yb;
        };
        const auto stone=[&] {return layer%6==0 ? skin_ : ash_;};

        // Entry undercroft. Turn right around the front baffle, then left
        // past the jamb; there is no straight sightline from spawn to the vault.
        if(span(115,142,110,133,52,56) && !(x>=121&&x<=127&&z>=127&&y>=54))
            return layer%7<=1 ? base_ : stone();
        if(span(108,130,114,116,7,56) || span(138,148,114,116,7,56) ||
           span(135,146,109,110,7,54))
            return stone();
        if((span(115,116,111,133,7,53) || span(141,142,111,133,7,53)) &&
           !(z>=123&&z<=131))
            return layer%4==0 ? base_ : stone();
        if(span(131,137,114,116,51,55)) return layer%3==0 ? bone_ : ash_;

        // Roofed recess cut into the north vault. The side entries and
        // open central aisle leave the objective and guard lanes accessible.
        if(span(119,138,36,49,50,65)) {
            const bool roof=y>=62 && (x<126||x>130||z<42||z>47);
            const bool side=(x<=121||x>=136)&&(z<=42||z>=47);
            const bool rear=z<=37&&(x<=125||x>=132||y>=58);
            if(roof||side||rear) return layer%11<2 ? ash_ : bone_;
        }

        // Flood stair and surviving sluice. Its openings look over actual water.
        if(span(197,221,111,112,30,44)) {
            const bool doorway=(x>=199&&x<=204)||(x>=211&&x<=214);
            if(!doorway||y>=39) return y%7<=1 ? skin_ : ash_;
        }
        if(span(222,224,88,136,4,49) &&
           (z<=93||z>=128||(z%10>=6&&y<=40)||(y>=41&&y<=45)))
            return layer%9==0 ? chrome_ : stone();

        // The same southern cliff supports both inhabited terraces. A
        // recessed porch looks out from its upper fold into the Orchard.
        if(span(181,191,191,197,36,49)) {
            const bool side=(x>=190||x<=182)&&z>=192;
            const bool roof=y>=45&&!(x>=184&&x<=186&&z>=195);
            const bool back=z>=196&&(x<=184||y>=42);
            if(side||roof||back) return layer%8<=1 ? clay_ : stone();
        }
        if(span(155,204,214,216,36,54)) {
            const bool opening=(x>=165&&x<=172)||(x>=182&&x<=185)||(x>=196&&x<=199);
            if(!opening||y>=47||(x>188&&y>=44)) return y%11<2 ? base_ : skin_;
        }
        if(span(59,104,208,210,28,49)) {
            const bool wideDoor=x>=79&&x<=85;
            const bool slit=((x>=65&&x<=67)||(x>=93&&x<=97))&&y>=35&&y<=42;
            if(!(wideDoor&&y<41)&&!slit) return y%7<=1 ? clay_ : base_;
        }
        if(span(78,85,202,204,28,42)&&(x==78||x==85||y>=39)) return y%9<=1 ? clay_ : stone();

        // The Husk keeps a low airy opening through its dark inner wall.
        if(span(34,40,87,116,43,60)&&(z<=94||z>=107||y>=53))
            return y%10<2 ? skin_ : base_;
        if(span(41,61,109,110,43,62)) {
            const bool doorway=(x>=43&&x<=47)||(x>=53&&x<=58);
            if(!doorway||y>=53) return layer%9<2 ? skin_ : base_;
        }

        // Sconce bodies sit against existing masonry, without lamp posts.
        if(y>=p.grade && y<=55)
            for(const auto &f:kFixtures)
                if(x==f.x&&z==f.z&&(y==f.y||y==f.y-1))
                    return y==f.y ? (f.color.x>f.color.z ? copper_ : chrome_) : ash_;


        // Preserve low traversal clearance except at the small, known root
        // footprints on the room perimeter. Cutting the full shelf would
        // visibly disconnect the Orchard's trunks from the ground.
        const auto rootBase=[=](int cx,int cz) {
            const auto u=x-cx, v=z-cz;
            return u*u+v*v<=22;
        };
        const bool orchardRoot=p.shelf && p.hue==3U &&
            (rootBase(156,184)||rootBase(169,213)||rootBase(188,217)||rootBase(196,184));
        const bool ribFoot=p.shelf && p.hue==1U && std::abs(x-128)>=21;
        if(p.paving && y<p.grade+8 && !orchardRoot && !ribFoot)
            return p.lake && y<kLakeLevel ? water_ : MaterialId{};

        const auto fx=static_cast<float>(x), fy=static_cast<float>(y), fz=static_cast<float>(z);
        const auto noise=p.warp*.051F+p.grain*.047F;
        // Rib Vault: tilted chalk arcs leave a long nave open at the bottom.
        // Light peeks between the ribs; it is not a uniformly roofed box.
        if(x>=98 && x<=156 && z>=29 && z<=81 && y>=38 && y<=90) {
            const auto u=(fx-128.F+(fz-52.F)*.16F)/25.F;
            const auto v=(fy-50.F)/35.F;
            const auto ring=u*u+v*v;
            if(std::abs(ring-1.F+noise)<.19F && (z+2*(y-36)/7)%12<4 &&
               (y>=58 || std::abs(u)>.85F))
                return layer%9==0 ? ash_ : bone_;
        }
        // Flooded abutments are embedded in the bed and form one broken gate.
        if(x>=166&&x<=194&&z>=92&&z<=98&&y>=7&&y<=48) {
            const auto d=std::abs(x-180);
            if(d>=10||(y>=38&&(d>=4||y>=44))) return y%6==0 ? chrome_ : base_;
        }

        // Amber Orchard: tall lopsided roots hold open, scalloped canopies.
        // Each mass is volumetric and anchored in the island, not billboards.
        if(const auto part=orchard_shape(x,y,z,noise))
            return part->heightFraction>.60F ? (layer%9<2 ? treeAmber_ : treeLeaf_)
                                            : (layer%13<2 ? treeLeaf_ : treeBark_);

        // Silt Kiln: an asymmetric amphitheater pocked with hollow chimneys.
        // Rims alternate ember and iron. Road mouths physically notch it.
        if(x>=39 && x<=110 && z>=168 && z<=231 && y>=23 && y<=68) {
            const auto u=(fx-78.F+.13F*(fy-29.F))/27.F, v=(fz-198.F)/25.F;
            const auto ring=u*u+v*v;
            const auto crown=38.F+14.F*std::max(0.F,-u)+12.F*std::max(0.F,v)+4.F*p.warp;
            if(ring>.92F+noise && ring<1.42F+noise && fy<crown)
                return (y%8==0 || y%8==1) ? clay_ : bark_;
            const auto hx=(fx-57.F+.13F*(fy-34.F))/8.F, hz=(fz-210.F)/8.F;
            const auto chimney=hx*hx+hz*hz;
            if(fy<66.F+3.F*p.warp && chimney>.52F+noise && chimney<1.08F+noise)
                return layer%7<2 ? copper_ : clay_;
        }
        // The Husk: approach through the split of a shadowy hollow seed.
        // Height-dependent warping leaves the lapped, partly open shell.
        if(x>=18 && x<=86 && z>=73 && z<=135 && y>=18 && y<=94) {
            const auto u=(fx-48.F-(fy-60.F)*.19F)/30.F;
            const auto v=(fy-49.F)/38.F;
            const auto w=(fz-104.F+(fy-49.F)*.23F)/26.F;
            const auto shell=u*u+v*v+w*w;
            const bool fracture=u>.12F && w<.18F+noise*2.F && w>-.37F-noise*2.F;
            const auto crease=.03F*std::sin(fy*.315F+fx*.109F);
            if(shell>.76F+noise && shell<1.15F+noise+crease && !fracture && (fy>48.F || u<-.7F))
                return layer%17<2 ? violet_ : (layer%11==0 ? skin_ : bark_);
        }
        return p.lake && y<kLakeLevel ? water_ : MaterialId{};
    }
    MaterialRegistry palette_;
    std::array<MaterialId,6> hues_{};
    MaterialId base_{},skin_{},ash_{},bone_{},chrome_{},copper_{},clay_{},violet_{},bark_{},silt_{},water_{},treeBark_{},treeLeaf_{},treeAmber_{};
};

