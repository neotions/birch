// The older village faces the mill bridge. Voxel coordinates are in the
// same frame as the house footprints and walking grades in world.cpp.
void hillside_detail(Ray &ray,const Palette &p,int x,int z,const Grade &g) {
    const auto in=[&](int a,int b,int c,int d) { return rect(x,z,a,b,c,d); };
    const auto stone=hash(x/3,z/2)%5==0 ? p.ridge : p.granite;
    const auto rail=[&](int y, bool upright) {
        if (upright) ray.set(y,y+3,p.beam);
        ray.set(y+2,y+3,p.plank);
    };
    // Timber lacing, attic lights and deep window reveals on the old gables.
    for (const auto &h:houses) {
        if (!in(h.x0-1,h.x1+1,h.z0-1,h.z1+1)) continue;
        const int mid=(h.x0+h.x1)/2,dx=std::abs(x-mid);
        const bool gable=z==h.z0 || z==h.z1;
        if (gable && x>h.x0 && x<h.x1) {
            const int roof=h.eave+h.x1-mid+1-dx;
            if (dx==0 || dx==4) ray.set(h.eave,roof,p.beam);
            if (dx==1 || dx==2) ray.set(h.eave+1,h.eave+4,p.window);
            if (dx>=4 && roof>h.eave+1) ray.set(roof-2,roof-1,p.beam);
            if (h.eave-h.floor>12) {
                ray.set(h.floor+8,h.floor+9,p.beam);
                if (dx==4 || dx==5) ray.set(h.floor+10,h.floor+13,p.window);
            }
        }
        const bool end=(z==h.z0-1 || z==h.z1+1) && x>=h.x0 && x<=h.x1;
        const bool side=(x==h.x0-1 || x==h.x1+1) && z>=h.z0 && z<=h.z1;
        if (!end && !side) continue;
        const int offset=end?dx:std::abs(z-(h.z0+h.z1)/2);
        if (offset>=3 && offset<=6) {
            const int sill=h.floor+3;
            ray.set(sill,sill+1,p.beam);
            if (offset==3 || offset==6) ray.set(sill+1,sill+4,p.plank);
            ray.set(sill+4,sill+5,p.beam);
        }
    }

    // The two retaining walls recede at the ends of each garden bed.
    if (in(1377,1414,809,818)) {
        const int front=818-std::abs(x-1399)/6;
        if (z==front-1 || z==front-5) {
            const int ivy=static_cast<int>(hash(x/2,z)%5);
            ray.set(g.y-6,g.y-1,stone);
            ray.set(g.y-6,g.y-5,x%3==0?p.wetGranite:p.moss);
            if (ivy>1) ray.set(g.y-ivy,g.y-1,ivy==4?p.moss:p.turf);
            ray.set(g.y-1,g.y,ivy?p.deepGrass:p.ridge);
        } else if (z<front) {
            ray.set(g.y-1,g.y,z%2 ? p.loam : p.deepGrass);
        }
    }
    if (in(1388,1411,827,836) && (x<1396 || x>1403) && (z==831 || z==836)) {
        ray.set(g.y-4,g.y,stone);
        ray.set(g.y-1,g.y,p.moss);
    }
    if ((x==1395 || x==1404) && z>=826 && z<=840) {
        const int step=115+(842-z)/2;
        ray.set(std::max(g.y-4,114),step+1,stone);
        ray.set(step+1,step+2,p.ridge);
    }
    if (x==1422 && z>=808 && z<=819) {
        const int step=943-z;
        ray.set(std::max(g.y-4,121),step+1,stone);
        ray.set(step+1,step+2,p.ridge);
    }

    if ((x==1395 || x==1404) && (z==826 || z==840)) {
        const int foot=117+(842-z)/2;
        ray.set(foot,foot+4,p.beam);
    }
    // An open gallery over the top bed, with a clear turn from the stairs.
    if (in(1388,1412,804,809)) {
        ray.set(134,135,p.plank);
        if (z==809) rail(135,x%4==0);
        if (z==808 && (x==1389 || x==1396 || x==1404 || x==1411))
            ray.set(135,144,p.beam);
        const int roof=145-(z-804)/2;
        ray.set(roof,roof+1,p.greenRoof);
        if (z==808) ray.set(roof-1,roof,p.beam);
    }
    if (z==810 && x>=1388 && x<=1412) {
        if (x%4==0) ray.set(std::max(130,g.y-4),135,p.beam);
        ray.set(134,135,p.beam);
    }
    if (in(1392,1395,790,793)) {
        ray.set(135,138,p.brick);
        ray.set(138,139,p.slate);
    }
    if (in(1394,1395,791,792)) {
        ray.set(139,157,p.brick);
        ray.set(157,158,p.slate);
    }
    // A bench tucked against the western wall, away from the hearth.
    if (in(1390,1391,796,801)) {
        ray.set(135,137,p.plank);
        if (x==1390) ray.set(137,138,p.beam);
    }
    if (in(1424,1431,814,820) && (x==1424 || x==1431 || z==814))
        rail(g.y,x%4==0 || z%4==0);

    // A covered approach and handrail give the orchard its own silhouette.
    if (in(1465,1469,871,891)) {
        const int roof=139-(1470-x)/2;
        ray.set(129,130,p.plank);
        ray.set(roof,roof+1,p.shingles);
        if (x==1466) {
            ray.set(roof-1,roof,p.beam);
            if (z==872 || z==877 || z==885 || z==890) ray.set(130,roof,p.beam);
        }
    }
    if ((z==878 || z==886) && x>=1453 && x<=1465) {
        const int step=117+x-1452;
        ray.set(std::max(g.y-4,116),step,stone);
        rail(step,x%3==0);
    }
    // A timber porch breaks up the long blank eave opposite the starting house.
    if (in(1416,1420,852,871)) {
        const int roof=126-(1421-x)/2;
        ray.set(roof,roof+1,p.greenRoof);
        if (x==1417) {
            ray.set(roof-1,roof,p.beam);
            if (z==853 || z==857 || z==865 || z==870) ray.set(g.y,roof,p.beam);
        }
    }
}
