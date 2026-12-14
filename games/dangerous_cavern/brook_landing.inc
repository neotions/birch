// Included in the Brook recipe after the common timber-frame builder.
// Coordinates are voxel cells. Deck elevations denote the first free cell.
constexpr std::array tradeHouses{
    House{1280,1296,865,879,113,122,Door::north,true,"Fishing hut"},
    House{1252,1271,897,915,113,122,Door::east,false,"Alden's timber shed"},
    House{1307,1325,906,926,123,135,Door::south,false,"Birch Hearth"},
    House{1308,1322,929,941,123,132,Door::south,true,"Mara's cookhouse"},
    House{1286,1298,928,942,113,123,Door::south,true,"Wheelhouse"},
    House{1257,1272,946,959,141,150,Door::south,false,"Blacksmith"},
    House{1294,1309,951,963,141,149,Door::south,true,"Apothecary"},
    House{1311,1325,965,977,144,153,Door::south,false,"Wren's farmhouse"}
};

constexpr bool upper_span(int x,int z) { return rect(x,z,1254,1317,938,944); }
constexpr bool dock(int x,int z) {
    return rect(x,z,1281,1299,879,890) || rect(x,z,1281,1292,891,894);
}
constexpr bool timber(int x,int z) { return rect(x,z,1251,1274,894,916); }
constexpr bool lower_bridge(int x,int z) { return rect(x,z,1251,1284,881,885); }
constexpr bool dock_approach(int x,int z) { return rect(x,z,1299,1315,883,887); }
constexpr bool west_stair(int x,int z) { return rect(x,z,1251,1256,913,945); }
constexpr bool east_stair(int x,int z) { return rect(x,z,1321,1326,884,904); }
constexpr bool gallery(int x,int z) {
    return rect(x,z,1307,1326,902,905) || rect(x,z,1308,1322,927,928);
}
constexpr bool east_bridge(int x,int z) { return rect(x,z,1325,1328,889,934); }
constexpr bool lower_exit(int x,int z) {
    return rect(x,z,1313,1319,944,951) || rect(x,z,1313,1328,947,951);
}
constexpr int lower_exit_floor(int x,int z) {
    return 113+std::clamp(std::max((z-943)/2,(x-1319)/2),0,3);
}
constexpr bool farm_lane(int x,int z) { return rect(x,z,1315,1320,943,964); }
constexpr bool mill_apron(int x,int z) {
    return rect(x,z,1287,1307,924,927) || rect(x,z,1304,1305,915,923);
}
constexpr int farm_floor(int z) { return 141+std::clamp((z-946)/2,0,3); }
constexpr int gallery_stair(int z) { return z>=902?123:113+std::clamp((z-883)/2,0,9); }
constexpr bool long_roof(const House &h) { return h.floor==123 || h.x0==1252; }
constexpr int roof_at(const House &h,int x,int z) {
    if (long_roof(h)) {
        const int mid=(h.z0+h.z1)/2;
        return h.eave+std::max(0,(h.z1-mid-std::abs(z-mid))/2);
    }
    const int mid=(h.x0+h.x1)/2;
    return h.eave+std::max(0,h.x1-mid-std::abs(x-mid));
}
MaterialId roof_material(const Palette &p,const House &h) {
    return h.x0==1286 || h.x0==1294 ? p.greenRoof : h.slate?p.slate:p.shingles;
}

int landing_walk(int x,int z,const Grade &g) {
    if(west_stair(x,z)) return smith_stair(z);
    if(upper_span(x,z)) return 141;
    if(farm_lane(x,z)) return farm_floor(z);
    if(east_stair(x,z)) return gallery_stair(z);
    if(rect(x,z,1305,1310,888,901)) return 113+std::clamp(z-891,0,10);
    if(brook_arch(x,z)) return 113;
    if(gallery(x,z)) return 123;
    if(mill_apron(x,z)) return 113;
    if(east_bridge(x,z)) return g.water ? 113 : std::max(113,g.y);
    if(lower_exit(x,z)) return lower_exit_floor(x,z);
    if(dock_approach(x,z)) return 113;
    if(dock(x,z)||timber(x,z)||lower_bridge(x,z)) return 113;
    if(rect(x,z,1306,1325,956,964)) return 144+((z-956)/3);
    for(const auto &h:tradeHouses)
        if(rect(x,z,h.x0,h.x1,h.z0,h.z1)) return h.floor;
    return g.y;
}

void landing_house(Ray &ray,const Palette &p,const House &h,int x,int z,const Grade &g) {
    if(!rect(x,z,h.x0-2,h.x1+2,h.z0-2,h.z1+2)) return;
    const int roof=roof_at(h,x,z);
    const auto roofTile=roof_material(p,h);
    ray.set(roof,roof+1+static_cast<int>((x%7==0 && !long_roof(h)) ||
                                       (z%7==0 && long_roof(h))),roofTile);
    if(z==h.z0-2 || x==h.x1+2) ray.set(roof-1,roof,p.beam);

    if(!rect(x,z,h.x0,h.x1,h.z0,h.z1)) return;
    const auto midX=(h.x0+h.x1)/2;
    const auto midZ=(h.z0+h.z1)/2;
    const bool front=z==h.z0, back=z==h.z1, side=x==h.x0 || x==h.x1;
    const int panel=side?z-h.z0:x-h.x0;
    const bool pier=panel%6==0 || (side && (front||back));
    const auto deck=h.x0==1257?p.granite:p.plank;

    ray.set(h.floor,std::max(h.floor,std::min(g.y,roof)),{});
    ray.set(std::min(g.y,h.floor-1),h.floor-1,p.granite);
    ray.set(h.floor-1,h.floor,deck);
    if(front || back || side) {
        ray.set(h.floor,h.eave-1,pier?p.beam:p.plaster);
        ray.set(h.eave-1,h.eave,p.beam);
        ray.set(h.eave,roof,pier?p.beam:p.plaster);
        const bool door=(h.door==Door::east&&x==h.x1&&std::abs(z-midZ)<=2) ||
            (h.door==Door::west&&x==h.x0&&std::abs(z-midZ)<=2) ||
            (h.door==Door::north&&back&&std::abs(x-midX)<=2) ||
            (h.door==Door::south&&front&&std::abs(x-midX)<=2);
        if(door) ray.set(h.floor,h.floor+7,{});
        else if(!pier && panel%6!=5) {
            ray.set(h.floor+3,h.floor+4,p.beam);
            if(panel%6!=2 && panel%6!=4) ray.set(h.floor+4,h.floor+7,p.window);
            else ray.set(h.floor+4,h.floor+7,p.plank);
            ray.set(h.floor+7,h.floor+8,p.beam);
        }
    }

    if(x==h.x1-3 && z==h.z1-3) {
        ray.set(h.floor,h.floor+2,p.granite);
        ray.set(h.floor+2,roof+5,p.brick);
        ray.set(roof+5,roof+6,p.slate);
    }
}

void landing_detail(Ray &ray,const Palette &p,int x,int z,const Grade &g) {
    const auto in=[&](int a,int b,int c,int d){return rect(x,z,a,b,c,d);};
    const auto post=[&](int at,int to){ray.set(at,to,p.beam);};
    if (g.water) ray.set(g.y-1,g.y,p.wetGranite);
    else if(g.y>118) {
        ray.set(111,g.y-1,hash(x/4,z/4)%3?p.granite:p.ridge);
        ray.set(g.y-1,g.y,(g.y>=141 || hash(x/4,z/4)%5==1)?p.turf:p.granite);
    }
    if (!g.water && (g.y<=118 || g.y>=141) && hash(x/4,z/4)%4==0)
        ray.set(g.y-1,g.y,p.moss);

    for(const auto &h:tradeHouses) landing_house(ray,p,h,x,z,g);
    if (dock(x,z)||timber(x,z)||lower_bridge(x,z)) {
        ray.set(112,113,p.plank);
        if (g.water && (x%7==2||z%7==3)) {
            const bool rim=x==1281||x==1299||z==894||z==890||z==881||z==885||x==1274;
            if(rim) post(g.y,113);
        }
    }
    if(dock_approach(x,z)) {
        ray.set(112,113,p.plank);
        if(g.water && (z==883 || z==887) && x%5==0) post(g.y,113);
    }

    // Fishing porch and the low timber roof under which the player can stand.
    if(in(1279,1287,879,885)){
        const int overhang=123-(z-879)/2;
        ray.set(overhang,overhang+1,p.plank);
        if(z==885) post(overhang-1,overhang);
        if((x==1280 || x==1282) && z==884) post(112,overhang);
    }
    if((x==1282||x==1299||x==1293) && z==890) post(106,115);
    if((x==1281 || x==1292) && z==894) post(105,115);
    // Low shed on the left bank, open on its water and dock sides.
    if((x==1271 && z>=898 && z<=914 && z%6!=1) || (z==897&&x>1252&&x<1271&&x%6!=2))
        ray.set(113,121,{});
    if(in(1258,1262,910,914))
        for(int y=113;y<117;++y) ray.set(y,y+1,(x+y)%3?p.plank:p.darkBark);
    if(in(1268,1270,900,902)) {post(113,115);ray.set(115,116,p.plank);}

    // The inn supports an inhabited upper floor and an open, two-sided lower lane.
    if(in(1306,1325,906,926)) {
        const int d=std::abs(x-1316);
        ray.set(111,122,p.granite);
        if(d<=5) {
            const int lip=122-std::max(0,d-2);
            ray.set(112,113,p.gravel);
            ray.set(113,lip,{});
            if((z<=907 || z>=925) && d>2) ray.set(lip,lip+1,p.ridge);
        }
        const int cross=std::abs(z-915);
        if(x<=1312 && cross<=6) {
            const int lintel=122-std::max(0,cross-3);
            ray.set(112,113,p.gravel);
            ray.set(113,lintel,{});
            if(x<=1307) ray.set(lintel,lintel+1,p.ridge);
        }
        if(x==1306 && (z<909 || z>921))
            for(int y=111;y<121;++y)
                ray.set(y,y+1,(z+2*y)%5==0?p.ridge:(z+y)%4==0?p.wetGranite:p.granite);
        if(z==926 && std::abs(x-1315)<=2) ray.set(123,130,{});
        if(z==906 && x>=1309 && x<=1313) {
            ray.set(126,131,{});ray.set(125,126,p.plank);
        }
    }
    // Extend the lower street under the kitchen. The interior stations sit
    // directly above it on the same floor as the inn's back door.
    if (brook_arch(x,z) && z>=927) {
        ray.set(112,113,p.gravel);
        ray.set(113,121,{});
    }
    if(gallery(x,z)) {
        ray.set(121,122,p.granite);ray.set(122,123,p.plank);
        if (z==902 && x<1321 && x%5==0) post(113,122);
    }
    // A shallow bank and a timber catwalk meet the wheelhouse threshold
    // through the west door of the lower arch.
    if(mill_apron(x,z)) {
        ray.set(112,113,p.plank);
        if(g.water && (x%5==2 || z==926)) post(g.y,112);
        if(z==924 && x<1303 && x>1294) {
            if(x%4==1) post(113,116);
            ray.set(115,116,p.beam);
        }
    }
    if(in(1307,1315,902,905)) ray.set(131+(z-902)/2,132+(z-902)/2,p.shingles);
    if(z==902 && (x==1307||x==1315)) post(123,131);
    if(z==902 && x>=1317 && x<=1319)
        ray.set(124,125,p.beam);

    if(east_stair(x,z) || in(1305,1310,888,901)) {
        const bool east=east_stair(x,z);
        const int stair=east?gallery_stair(z):113+std::clamp(z-891,0,10);
        ray.set(107,stair,p.granite);
        if(east && x==1321 && z>=891)
            for(int y=110;y<stair-1;++y) {
                if((z/3+y/2)%5==0) ray.set(y,y+1,p.ridge);
                else if((z+3*y)%13==0) ray.set(y,y+1,p.wetGranite);
            }
        ray.set(stair-1,stair,(z%3==1)?p.ridge:p.gravel);
        if((east && x==1326 && z>=890)||(!east && x==1305)) {
            if(z%4==0) post(stair,stair+3);
            ray.set(stair+2,stair+3,p.plank);
        }
    }
    // Stone approaches frame the suspended wooden span across the falls.
    if(upper_span(x,z) && !west_stair(x,z)) {
        ray.set(139,140,p.beam);ray.set(140,141,p.plank);
        if ((z==938 || z==944) && x>1260 && x<1313) {
            if(x%5==0) post(138,145);
            ray.set(143,144,p.plank);
        }
        if((x==1271||x==1288) && (z==938||z==944)) post(g.y,140);
    }
    if(west_stair(x,z)) {
        const int floor=smith_stair(z);
        ray.set(111,floor,p.granite);
        ray.set(floor,std::max(148,g.y),{});
        ray.set(floor-1,floor,z<=925?p.gravel:p.ridge);
    }
    if(farm_lane(x,z)) {
        const int floor=farm_floor(z);
        ray.set(134,floor,p.granite);
        ray.set(floor,std::max(floor,g.y),{});
        ray.set(floor-1,floor,p.gravel);
    }

    if(in(1259,1262,946,950)) {
        ray.set(141,143,p.granite);
        ray.set(143,145,p.window);
        ray.set(145,147,p.beam);
        if(z>=948) ray.set(147,158,p.brick);
    }
    if(z==946 && x>=1264 && x<=1269) ray.set(141,149,{});
    if(x==1257 && z==946) post(141,155);
    if(z==946 && x>=1257 && x<=1263) post(155,156);
    if(in(1296,1301,951,951)) {
        ray.set(143,147,{});ray.set(143,144,p.plank);ray.set(147,148,p.beam);
    }
    if(in(1306,1325,956,964) && !farm_lane(x,z)) {
        const int terrace=144+((z-956)/3);
        ray.set(141,terrace,p.loam);
        ray.set(terrace,terrace+4,{});
        if(x<1315 && z%2==0) ray.set(terrace,terrace+2,p.barley);
        if(z%3==2) ray.set(terrace-1,terrace,p.ridge);
    }

    if(east_bridge(x,z)) {
        const int floor=g.water?113:std::max(113,g.y);
        ray.set(floor-1,floor,p.plank);
        if(g.water && x==1328 && z%5==0) post(g.y,floor);
    }
    if (in(1313,1319,884,905) && !gallery(x,z)) ray.set(112,113,p.gravel);
    if (lower_exit(x,z)) {
        const int floor=lower_exit_floor(x,z);
        ray.set(112,floor,p.granite);
        ray.set(floor,floor+8,{});
        ray.set(floor-1,floor,p.gravel);
    }

    // Broken stone and turf along the water's edge leave the continuous
    // walking surfaces alone. Window boxes sit below the warm shutters.
    if(!g.water && !gallery(x,z) && !brook_arch(x,z) && !mill_apron(x,z) &&
       (in(1272,1276,918,932) || in(1299,1305,912,930) || in(1307,1312,919,924))) {
        const int rocks=int(hash(x/2,z/2)%3);
        ray.set(g.y,g.y+rocks,p.ridge);
        if(rocks) ray.set(g.y+rocks,g.y+rocks+1,p.turf);
    }
    if(!g.water && in(1305,1312,903,924) && !gallery(x,z) && x<1306) {
        if((x+z)%3!=0) ray.set(g.y-1,g.y,p.turf);
        if(hash(x,z)%5==0) ray.set(g.y,g.y+1,p.fern);
    }
    if((z==905 && x>=1307 && x<=1309) ||
       (z==927 && x>=1287 && x<=1289) || (z==950 && x>=1303 && x<=1306)) {
        const auto floor=z==905?123:z==927?113:141;
        ray.set(floor+2,floor+3,p.plank);
        ray.set(floor+3,floor+4,p.fern);
    }
}

constexpr std::array landingBirches{
    Waypoint{1254,113,888},Waypoint{1269,113,919},Waypoint{1268,141,963},
    Waypoint{1290,145,970},Waypoint{1327,113,887},Waypoint{1326,117,955},
    Waypoint{1305,113,912}
};
constexpr std::array landingHemlocks{
    Waypoint{1252,148,979},Waypoint{1263,151,974},Waypoint{1277,145,978},
    Waypoint{1299,147,978},Waypoint{1308,146,979},Waypoint{1323,145,980}
};
template<class Paint>
std::optional<ScenePlant> landing_trees(const Palette &p,int x,int z,const Grade &g,Paint paint) {
    std::optional<ScenePlant> root;
    for(const auto &t:landingBirches) {
        const int dx=x-t.x,dz=z-t.z;
        const int r=std::abs(dx)+std::abs(dz);
        if(r>9) continue;
        const CellCoord anchor{t.x,terrain_at(t.x,t.z).y,t.z};
        const int base=t.y+17;
        if(r==0) {
            paint(g.y,base+6,p.shell,anchor);
            root=ScenePlant{anchor,"Golden birch"};
        }
        const int shift=static_cast<int>(hash(t.x,t.z)%3)-1;
        const int crown=std::abs(dx-shift)+std::abs(dz+shift);
        if(crown<8) {
            const int tip=std::max(2,7-crown/2);
            const auto foliage=(hash(x/2,z/2)%7==0)?p.birchLeaves:p.yellow;
            paint(base-tip/2,base+tip,foliage,anchor);
        }
    }
    for(const auto &t:landingHemlocks) {
        const int r=std::max(std::abs(x-t.x),std::abs(z-t.z));
        if(r>6) continue;
        const CellCoord anchor{t.x,terrain_at(t.x,t.z).y,t.z};
        const int top=t.y+25+static_cast<int>(hash(t.x,t.z)%7);
        if(r==0) {
            paint(g.y,top,p.darkBark,anchor);
            root=ScenePlant{anchor,"Hemlock"};
        }
        for(int layer=0;layer<5;++layer)
            if(r<=6-layer)
                paint(top-20+5*layer,top-16+5*layer-r/2,p.hemlockLeaves,anchor);
    }
    return root;
}
