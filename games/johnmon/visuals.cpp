#include "visuals.hpp"
#include "sprites.hpp"
#include <cmath>

namespace johnmon {
namespace {
constexpr unsigned ink = 0x19233e, deep = 0x101930, slate = 0x303f62, ivory = 0xfff7db,
                   gold = 0xffcd57, mint = 0x77e6b4, mist = 0xb6cde2;
constexpr unsigned typeColors[]{0xff8659, 0x69cfff, 0x98df71, 0xe9af7e,
                                0xa9ece5, 0xffdd54, 0xa9c7ff, 0xdf9bfb};
constexpr birch::Color color(unsigned c) {
    return {float(c >> 16) / 255, float((c >> 8) & 255) / 255, float(c & 255) / 255};
}
struct Canvas {
    birch::DrawList &ui;
    float scale, left, top;
    unsigned time;
    void box(int x, int y, int w, int h, unsigned c) {
        ui.rect(left + float(x) * scale, top + float(y) * scale, float(w) * scale, float(h) * scale,
                color(c));
    }
    void label(int x, int y, const std::string &t, unsigned c = ivory, float size = 1.5F,
               int maxWidth = 488, bool center = false) {
        ui.text_style = birch::DrawList::TextStyle::modern;
        float width = ui.text_width(t, size);
        if (width > float(maxWidth)) {
            size *= float(maxWidth) / width;
            width = float(maxWidth);
        }
        ui.text(left + (float(x) - (center ? width / 2 : 0)) * scale, top + float(y) * scale, t,
                size * scale, color(c));
    }
    void middle(int x, int y, const std::string &t, unsigned c = ivory, float size = 1.5F,
                int limit = 160) {
        label(x, y, t, c, size, limit, true);
    }
    void panel(int x, int y, int w, int h, unsigned c = ink) {
        box(x + 3, y + 4, w, h, deep);
        box(x, y, w, h, c);
        box(x + 2, y, w - 4, 1, slate);
    }
    void shadow(int x, int y, int r, unsigned c) {
        box(x - r, y - 2, r * 2, 4, c);
        box(x - r + 4, y - 4, r * 2 - 8, 8, c);
    }
    void creature(int id, int x, int feet, int zoom, bool flip = false, bool flash = false) {
        const auto &p = plates[id - 1];
        const int h = int(std::count(p.pixels.begin(), p.pixels.end(), '\n'));
        int w = 0, row = 0;
        for (char ch : p.pixels) {
            if (ch == '\n')
                row = 0;
            else
                w = std::max(w, ++row);
        }
        feet -= int((time / unsigned(16 + id % 9)) % 2) * zoom / 2;
        const unsigned palette[]{p.a, p.b, p.c, p.d};
        // Run-length spans keep the outlined sprite in a single Birch UI batch.
        for (int edge : {1, 0}) {
            int y = feet - h * zoom;
            auto rest = p.pixels.substr(1);
            while (!rest.empty()) {
                const auto line = rest.substr(0, rest.find('\n'));
                for (int i = 0; i < int(line.size());) {
                    const auto ch = line[i];
                    int end = i + 1;
                    while (end < int(line.size()) &&
                           (edge ? ((line[end] == '.') == (ch == '.')) : line[end] == ch))
                        ++end;
                    if (ch != '.') {
                        const int px = x - w * zoom / 2 + (flip ? w - end : i) * zoom;
                        const unsigned tint = ch == 'w'   ? ivory
                                              : ch == 'k' ? deep
                                                          : palette[ch - 'a'];
                        const int pad = edge * std::max(1, zoom / 3);
                        box(px - pad, y - pad, (end - i) * zoom + 2 * pad, zoom + 2 * pad,
                            edge    ? deep
                            : flash ? ivory
                                    : tint);
                    }
                    i = end;
                }
                rest.remove_prefix(std::min(line.size() + 1, rest.size()));
                y += zoom;
            }
        }
    }
    void tree(int x, int y) {
        shadow(x + 12, y + 20, 12, 0x40916b);
        box(x + 8, y + 14, 8, 9, 0x634643);
        box(x + 9, y + 14, 3, 8, 0xac6945);
        box(x + 3, y, 18, 18, 0x235650);
        box(x + 1, y + 5, 22, 10, 0x235650);
        box(x + 2, y + 3, 20, 9, 0x258465);
        box(x + 5, y - 3, 14, 18, 0x258465);
        box(x + 6, y - 3, 11, 12, 0x49ab61);
        box(x + 3, y + 3, 16, 4, 0x62c368);
        box(x + 7, y - 2, 7, 3, 0xa2d860);
        box(x + 14, y + 10, 4, 3, 0x49ab61);
    }
    void person(int x, int y, unsigned coat, bool npc) {
        shadow(x + 12, y + 21, 9, 0x795959);
        box(x + 7, y + 15, 4, 7, ink);
        box(x + 13, y + 15, 4, 7, ink);
        box(x + 5, y + 8, 14, 10, ink);
        box(x + 6, y + 9, 12, 7, coat);
        box(x + 10, y + 9, 3, 8, ivory);
        box(x + 4, y - 4, 16, 14, ink);
        box(x + 6, y + 1, 12, 7, 0xffbd87);
        box(x + 8, y + 3, 2, 3, ink);
        box(x + 14, y + 3, 2, 3, ink);
        box(x + 5, y - 5, 14, 6, npc ? ivory : 0x613e45);
        box(x + 5, y, 3, 4, npc ? mist : 0x613e45);
        if (!npc) {
            box(x + 4, y - 7, 16, 6, 0xe55047);
            box(x + 1, y - 3, 17, 3, gold);
            box(x + 12, y - 6, 3, 3, ivory);
        }
    }
    void house(int door, unsigned roof, unsigned light, const char *title) {
        const int x = door * 24 + 12;
        box(x - 56, 72, 112, 74, 0x915457);
        box(x - 53, 74, 106, 66, 0xffd495);
        box(x - 53, 87, 106, 47, ivory);
        box(x + 29, 41, 13, 30, 0x774653);
        box(x + 27, 36, 17, 7, 0xe58b5a);
        for (int i = 0; i < 5; ++i) {
            const int r = 43 + i * 4;
            box(x - r, 42 + i * 8, 2 * r, 10, 0x653b50);
            box(x - r + 2, 42 + i * 8, 2 * r - 4, 7, roof);
            box(x - r + 3, 42 + i * 8, 2 * r - 6, 2, light);
            for (int t = -36; t <= 36; t += 12)
                box(x + t + i % 2 * 5, 44 + i * 8, 2, 4, light);
        }
        for (int side : {-36, 36}) {
            box(x + side - 10, 96, 20, 23, 0x935252);
            box(x + side - 8, 98, 16, 19, 0x4682aa);
            box(x + side - 8, 98, 16, 7, 0x93dbef);
            box(x + side - 1, 98, 2, 19, ivory);
            box(x + side - 12, 119, 24, 4, 0x61a651);
            for (int i = -8; i <= 8; i += 8)
                box(x + side + i, 116, 4, 5, 0xef5e60);
        }
        box(x - 11, 109, 22, 35, ink);
        box(x - 8, 112, 16, 29, 0x875056);
        box(x + 3, 128, 3, 3, gold);
        box(x - 27, 82, 54, 21, ink);
        middle(x, 83, title, ivory, 1.55F, 51);
        box(x - 13, 141, 26, 4, 0xd5b28a);
    }
    void world(const Journey &j) {
        const auto area = j.pos.area;
        const bool outside = outdoor(area);
        if (outside)
            box(0, 24, 504, 264, area==Area::cave?0x343753:area==Area::forest?0x5aae72:area==Area::trail?0xa8bc60:0x8acc63);
        else {
            box(136, 66, 232, 182, 0x754454);
            box(140, 71, 224, 171, 0xf2b979);
            for (int x : {157, 249, 317}) {
                box(x, 74, 25, 22, ink);
                box(x + 2, 76, 21, 18, 0x84d8e8);
                box(x + 11, 76, 3, 18, ivory);
                box(x + 2, 84, 21, 2, ivory);
            }
        }
        for (int r = 0; r < rows; ++r)
            for (int col = 0; col < columns; ++col) {
                const int x = 24 * col, y = 24 + 24 * r;
                const int n = (r * 17 + col * 23 + col * r * 3) % 13;
                switch (tile({area, col, r})) {
                case Tile::tree:
                    tree(x, y);
                    break;
                case Tile::path:
                case Tile::gate:
                    box(x, y, 24, 24, 0xebc886);
                    box(x + n, y + 4, 6, 3, 0xf6d996);
                    box(x + 16, y + 14, 3, 2, 0xcfaa74);
                    break;
                case Tile::lawn:
                    box(x + 4 + n, y + 7, 2, 3, 0x61ae57);
                    box(x + 7 + n, y + 5, 2, 4, 0x61ae57);
                    if (n % 3 == 0) {
                        box(x + 8, y + 15, 6, 6, 0x4f995a);
                        box(x + 6, y + 15, 8, 3, n ? ivory : 0xff8078);
                        box(x + 9, y + 13, 3, 7, gold);
                    }
                    break;
                case Tile::grass:
                    box(x, y, 24, 24, 0x45aa63);
                    for (int i = 0; i < 6; ++i) {
                        const int u = x + 2 + i % 3 * 8,
                                  v = y + 5 + i / 3 * 12 + int((time / 28 + unsigned(i)) % 2);
                        box(u, v, 6, 6, 0x247a60);
                        box(u, v - 2, 2, 6, 0xb4e85e);
                        box(u + 3, v - 4, 2, 8, 0x87cf55);
                    }
                    break;
                case Tile::pond:
                    box(x, y, 24, 24, 0x439ccc);
                    box(x + n, y + 6 + int(time / 30 % 2), 8, 2, 0x86e4ef);
                    box(x + 6, y + 17, 13, 2, 0x3189bb);
                    break;
                case Tile::rock:
                    box(x,y,24,24,0x151831);box(x+1,y+1,22,18,0x464574);box(x+3,y+1,18,5,0x676697);box(x+2,y+9,5,8,0x525484);break;
                case Tile::crystal:
                    shadow(x+12,y+19,10,deep);
                    for(int i=0;i<3;++i){const int u=x+2+7*i,v=y+(i==1?0:8);
                        box(u,v+3,6,y+18-v,0x5093c6);box(u+2,v,3,y+16-v,0x82e1ed);box(u+2,v,2,5,ivory);}
                    break;
                case Tile::gravel:
                    box(x+3,y+n,5,3,0x535377);box(x+16,y+17,3,2,0x69688a);break;
                case Tile::courier:
                    person(x,y,gold,true);box(x+8,y-17,8,10,ink);middle(x+12,y-20,"!",gold);break;
                case Tile::sign:
                    box(x + 10, y + 10, 4, 13, 0x754454);
                    box(x + 1, y + 2, 22, 13, 0x915457);
                    middle(x + 12, y, area == Area::town ? ">" : "<", gold);
                    break;
                case Tile::exit:
                    box(x, y, 24, 11, gold);
                    middle(x + 12, y, "v", ink);
                    break;
                case Tile::wall:
                case Tile::door:
                    break;
                default:
                    box(x, y, 24, 24, 0xc98962);
                    box(x, y, 23, 23, 0xe8b779);
                    box(x, y + 10, 24, 1, 0xd69f6d);
                    if (col >= 9 && col <= 11 && r >= 6) {
                        box(x, y, 24, 24, 0xb14c57);
                        box(x, y, 23, 22, 0xd26358);
                    }
                    break;
                }
            }
        if (area == Area::town) {
            house(4, 0xd8514b, 0xff9060, "Home");
            box(0,168,48,24,ink);middle(24,170,"< West",gold,1.35F,45);
            house(10, 0x3868a5, 0x59acd3, "Lab");
            house(16, 0x167e75, 0x42c5a8, "Center");
            box(448, 168, 56, 24, ink);
            middle(476, 170, "Rte 1 >", gold, 1.45F, 54);
        } else if(area==Area::plaza){
            house(4,0xbf623b,0xffbc51,"Market");house(10,0x574a85,0xb38acd,"Hall");house(16,0x3a6e8a,0x7cf1df,"Training");
            box(480,168,24,24,ink);middle(492,170,">",gold);
        } else if(wildArea(area)) {
            if(area!=Area::cave) {box(0,168,24,24,ink);middle(12,170,"<",gold);}
            if(area==Area::meadow || area==Area::forest) {box(480,168,24,24,ink);middle(492,170,">",gold);}
            else {box(210,24,84,22,ink);middle(252,25,area==Area::cave?"^   Trail":"^   Cave",gold);}
        } else if (area == Area::home) {
            box(216, 144, 24, 48, ink);
            box(218, 146, 20, 44, 0x5195bc);
            box(219, 147, 18, 12, ivory);
            box(218, 161, 20, 4, mist);
        }
        if (!outside) {
            for (int x = 6; x <= 14; ++x)
                for (int y : {3, 5})
                    if (tile({area, x, y}) == Tile::desk) {
                        box(x * 24, y * 24 + 24, 24, 24, 0x784353);
                        box(x * 24 + 1, y * 24 + 24, 22, 16, 0xb06a48);
                        box(x * 24 + 3, y * 24 + 22, 17, 10, ivory);
                        box(x * 24 + 5, y * 24 + 23, 13, 6, 0x4f98bc);
                    }
            if (area != Area::home) {
                person(240,144,area==Area::lab?ivory:area==Area::center?0xf37282:area==Area::training?mint:gold,true);
                box(218, 111, 68, 20, ink);
                middle(252,112,area==Area::lab?"Rowan":area==Area::center?"Nurse":area==Area::market?"Shop":area==Area::hall?"Clerk":"Coach",gold);
            }
        }
        person(24 * j.pos.x, 24 + 24 * j.pos.y, 0x4594d8, false);
    }
    void status(const Mon &m, int x, int y) {
        panel(x, y, 192, 58);
        label(x + 10, y + 3, m.kind().name, ivory, 1.8F, 119);
        label(x + 146, y + 6, "Lv " + std::to_string(m.level), gold);
        label(x + 10, y + 28, name(m.kind().type), typeColors[int(m.kind().type)]);
        label(x + 113, y + 28, std::to_string(m.hp) + " / " + std::to_string(m.maxHp()), ivory,
              1.45F);
        box(x + 10, y + 49, 172, 5, slate);
        box(x + 10, y + 49, 172 * m.hp / m.maxHp(), 5, m.hp * 3 <= m.maxHp() ? 0xff7561 : mint);
    }
    void duel(const Journey &j, const Fight &f, const std::string &text) {
        box(0, 0, 504, 214, 0x9ce2ee);
        box(0, 66, 504, 54, 0xd3f2dc);
        for (int i = 0; i < 3; ++i) {
            const int x = 224 + 104 * i, y = 35 - 12 * (i % 2);
            box(x, y, 58, 7, ivory);
            box(x + 8, y - 5, 36, 6, ivory);
            box(x + 18, y - 10, 15, 5, ivory);
        }
        for (int i = 0; i < 15; ++i) {
            int y = 75 + (i * 5 % 9) * 3;
            box(i * 36 - 6, y, 45, 70, 0x5ea67c);
            box(i * 36, y - 8, 30, 17, 0x74bc7a);
        }
        box(0, 122, 504, 100, 0x9bd56a);
        box(0, 169, 504, 53, 0x7fbe63);
        for (int i = 0; i < 32; ++i) {
            const int x = (i * 107) % 500, y = 124 + i * 13 % 85;
            box(x, y, 3, 5, 0x56a35c);
            box(x + 4, y - 2, 3, 5, 0x65af5f);
            if (i % 3 == 0) {
                box(x - 2, y - 2, 8, 3, ivory);
                box(x + 1, y - 4, 3, 7, gold);
            }
        }
        shadow(128, 201, 86, 0x4b9763);
        shadow(370, 139, 80, 0x4b9763);
        const int motion = std::min(30 - f.frames, f.frames);
        const bool hit = f.effect == Effect::playerHit, strike = f.effect == Effect::enemyHit;
        const bool blink = f.frames > 12 && f.frames % 8 < 4;
        creature(j.team[0].id,
                 128 + (strike ? motion
                        : hit  ? (f.frames % 6 - 3)
                               : 0),
                 199, 7, false, hit && blink);
        creature(f.enemy.id,
                 370 - (hit      ? motion
                        : strike ? (f.frames % 6 - 3)
                                 : 0),
                 137, 6, true, strike && blink);
        if ((hit || strike) && f.frames > 10) {
            // Radiate impact marks from the damaged side, not the attacker.
            const int x = hit ? 168 : 331, y = hit ? 157 : 103;
            const int radius = 8 + (30 - f.frames) * 2;
            for (int sign : {-1, 1}) {
                box(x + sign * radius - 4, y, 9, 3, gold);
                box(x, y + sign * radius - 4, 3, 9, ivory);
                box(x + sign * radius / 2, y + radius / 2, 4, 4, ivory);
                box(x + sign * radius / 2, y - radius / 2, 4, 4, gold);
            }
        }
        if (f.effect == Effect::device) {
            int x = 145 + (36 - f.frames) * 6,
                y = 120 - int(68 * std::sin(float(f.frames) * .08727F));
            box(x - 7, y - 7, 14, 14, ink);
            box(x - 5, y - 5, 10, 10, gold);
            box(x - 2, y - 2, 4, 4, ivory);
        }
        status(f.enemy, 16, 23);
        status(j.team[0], 294, 151);
        box(16, 2, 151, 21, ink);
        label(23, 3, f.rival ? "Alex   /   Rival" : f.practice?"Training Grounds":location(j.pos.area), gold,1.45F,138);
        label(14, 226, text, ivory, 1.65F, 475);
        for (int i = 0; i < 4; ++i) {
            const auto &move = j.team[0].move(i);
            const int x = 10 + i * 122;
            panel(x, 253, 115, 40, slate);
            label(x + 6, 254, std::to_string(i + 1) + "  " + move.name, ivory, 1.5F, 103);
            const int match = chart[int(move.type)][int(f.enemy.kind().type)];
            label(x + 7, 273,
                  std::string(name(move.type)) + (match > 0   ? "   +"
                                                  : match < 0 ? "   -"
                                                              : ""),
                  typeColors[int(move.type)], 1.3F);
        }
        label(15, 300,
              f.practice?"1 - 4   Move     +   Strong     -   Resisted     R   End practice":f.rival ? "1 - 4   Move      /      +   Strong      /      -   Resisted"
                      : "C   Capture  x" + std::to_string(j.devices) +
                            "        P   Party        B   Bag        R   Run",
              gold);
    }
    void book(const Journey &j, int id) {
        label(18, 13, "Field Guide   /   " + number(id), gold, 2.2F);
        label(287, 19,
              std::to_string(j.seen.count()) + " seen     /     " +
                  std::to_string(j.caught.count()) + " caught",
              mint);
        panel(18, 59, 207, 218, slate);
        const auto &s = species(id);
        if (j.seen[id]) {
            shadow(122, 229, 74, ink);
            creature(id, 122, 226, 9);
            middle(122, 242, j.caught[id] ? "CAUGHT" : "SEEN", j.caught[id] ? mint : ivory);
            label(248, 55, s.name, ivory, 2.65F);
            label(248, 92, name(s.type), typeColors[int(s.type)], 1.9F);
            label(248, 125, s.habitat, mist);
            label(248, 148,
                  s.id==25?"Thunder Stone   >   Voltrix":s.next ? "Lv " + std::to_string(s.evolveAt) + "   >   " + species(s.next).name
                         : "No further evolution here",
                  gold);
            label(248, 179,
                  "Base HP  " + std::to_string(s.hp) + "      Speed  " + std::to_string(s.speed));
            label(248, 200,
                  "Attack  " + std::to_string(s.attack) + "      Defense  " +
                      std::to_string(s.defense));
            for (int i = 0; i < 4; ++i) {
                auto &move = moves[s.skills[i]];
                label(248 + 119 * (i % 2), 232 + 22 * (i / 2), move.name,
                      typeColors[int(move.type)], 1.5F, 112);
            }
        } else {
            middle(122, 137, "?", mist, 5);
            label(248, 142, "Not yet seen", mist, 2);
        }
        label(18, 294, "Arrows   Browse          G / Esc   Close", gold);
    }
    void paint(const Game &game) {
        const auto &j = game.state();
        const auto &msg = game.message();
        const int sel = game.selection();
        box(0, 0, 504, 324, ink);
        switch (game.page()) {
        case Page::opening:
            ui.text_style = birch::DrawList::TextStyle::legacy;
            ui.text(left + 106 * scale, top + 24 * scale, "JOHNMON", 7 * scale, color(gold));
            middle(252, 81, "S U N P E T A L    T O W N", mint, 1.55F, 270);
            for (int i = 0; i < 3; ++i)
                creature(1 + i * 3, 134 + i * 118, 181, 5);
            middle(252, 194, "A message from Professor Rowan", gold, 1.7F, 460);
            middle(252, 219, "Rise and shine! Come by the lab to meet your first JohnMon.", ivory,
                   1.7F, 470);
            middle(252, 257,
                   game.canLoad() ? "F9   Continue        /        Enter   New visit"
                                  : "Enter   Wake up",
                   mint, 1.9F, 465);
            middle(252, 295,
                   msg.empty() ? "JOHNMON      /      MOONLIT MAIL      /      0.2" : msg,
                   mist, 1.3F, 470);
            break;
        case Page::field:
            world(j);
            box(0, 0, 504, 24, ink);
            label(10, 2, location(j.pos.area), gold, 1.65F);
            label(243, 3, "B  Bag    P  Party    G  Guide    F5  Save    F9  Load", ivory, 1.38F, 254);
            label(10, 295,
                  msg.empty()
                      ? (!j.starter
                             ? "Arrows / WASD   Move      Enter   Talk      Walk through doors"
                         : !j.cleared ? "Talk to Rowan to retry Alex's challenge."
                                      : "Prisms  x" + std::to_string(j.devices) + "      /      " +
                                            j.team.front().kind().name + "   HP " +
                                            std::to_string(j.team.front().hp) +
                                            "      /      "+std::to_string(j.coins)+" coins    B: Supplies")
                      : msg,
                  ivory, 1.55F, 484);
            break;
        case Page::bag:
        case Page::shop: {
            const bool shop=game.page()==Page::shop;
            label(20,14,shop?"JohnMon Market":"Field bag",gold,2.5F);
            label(338,20,std::to_string(j.coins)+" coins    /    "+std::to_string(j.devices)+" prisms",mint,1.55F,156);
            const auto &lead=j.team.front();
            label(20,54,std::string("Lead: ")+lead.kind().name+"     HP  "+std::to_string(lead.hp)+" / "+std::to_string(lead.maxHp()),mist);
            for(int i=0;i<(shop?3:2);++i) {
                const int item=shop?i:i*2,y=85+i*48;
                const int cost=item==0?tonicPrice:item==1?prismPrice:stonePrice;
                const int stock=item==0?j.tonics:item==1?j.devices:j.stones;
                panel(20,y,460,40,sel==i?0x41637a:slate);
                if(sel==i) box(20,y,4,40,gold);
                label(35,y+9,item==0?"Tonic  /  +20 HP":item==1?"Capture prism":"Thunder Stone",ivory,1.7F);
                label(233,y+10,"Owned: "+std::to_string(stock),mist);
                label(371,y+10,shop?std::to_string(cost)+" coins":"Use",gold);
            }
            if(!shop) label(20,192,j.mission==Mission::available?"Town Hall in West Square has a mission.":j.mission==Mission::searching?"Moonlit Mail: Find the courier in Moonlight Cave.":j.mission==Mission::returning?"Moonlit Mail: Return the mail to Town Hall.":"Moonlit Mail delivered!",mint);
            label(20,242,msg.empty()?"Prisms are used with C in a wild battle.":msg,ivory,1.6F,465);
            label(20,289,shop?"Arrows   Select       Enter   Buy one       Esc   Leave":"Arrows   Select       Enter   Use on lead       Esc   Back",gold);
            break;
        }
        case Page::choose:
            label(14, 20, msg, gold, 1.8F, 478);
            for (int i = 0; i < 3; ++i) {
                int x = 86 + i * 166, id = 1 + i * 3;
                panel(x - 75, 65, 150, 188, sel == i ? 0x426171 : slate);
                if (sel == i)
                    box(x - 75, 65, 150, 4, gold);
                creature(id, x, 178, 7);
                middle(x, 192, species(id).name, ivory, 2.1F);
                middle(x, 222, name(species(id).type), typeColors[i]);
            }
            middle(252, 278, "Arrows   Choose        Enter   Take partner        Esc   Back", mint,
                   1.6F, 480);
            break;
        case Page::challenge:
            person(240, 75, 0xec6b36, true);
            middle(252, 108, "ALEX", gold, 2);
            middle(252, 155, msg, ivory, 1.85F, 470);
            middle(252, 187, "Let's see what your new partner can do!", mist, 1.8F, 470);
            middle(252, 254, "Enter    Battle", mint, 2);
            break;
        case Page::battle:
            duel(j, *game.fight(), msg);
            break;
        case Page::guide:
            book(j, sel + 1);
            break;
        case Page::party:
            label(16, 8,
                  "Party   /   " + std::to_string(sel / 6 + 1) + " of " +
                      std::to_string((j.team.size() + 5) / 6),
                  gold, 2);
            label(211, 14, "Arrows   Browse     Enter   Lead     Esc   Back", mint, 1.4F, 280);
            for (int i = sel / 6 * 6; i < std::min(int(j.team.size()), sel / 6 * 6 + 6); ++i) {
                const int y = 43 + 40 * (i % 6);
                const auto &m = j.team[i];
                box(12, y, 480, 37, sel == i ? 0x41637a : slate);
                creature(m.id, 38, y + 34, 2);
                label(64, y + 8, m.kind().name, ivory, 1.65F);
                label(174, y + 8, "Lv " + std::to_string(m.level));
                label(242, y + 8, "HP " + std::to_string(m.hp) + " / " + std::to_string(m.maxHp()),
                      m.hp ? mint : gold);
                label(345, y + 8, "XP " + std::to_string(m.xp) + " / 10");
                label(427, y + 8, i == 0 ? "Lead" : i >= 6 ? "Reserve" : "", gold);
            }
            label(16, 293,
                  msg.empty() ? "First six travel with you. Swap reserves in the field." : msg,
                  mist);
            break;
        case Page::result:
            creature(j.team.front().id, 252, 152, 7);
            middle(252, 184, msg, ivory, 2, 470);
            middle(252, 235, "Enter   Continue", mint, 1.8F, 220);
            break;
        }
    }
};
} // namespace
void drawPlate(birch::Renderer &renderer, birch::DrawList &ui, int id) {
    Journey preview;
    preview.seen.set(id);
    ui.rect(0, 0, float(renderer.width()), float(renderer.height()), color(ink));
    Canvas{ui, 2, 0, 0, 0}.book(preview, id);
    renderer.draw({{0, 0, 1}, {0, 0, 0}}, {}, ui);
}
void draw(birch::Renderer &renderer, birch::DrawList &ui, const Game &game, unsigned ticks) {
    const float w = float(renderer.width()), h = float(renderer.height());
    float scale = std::min(w / 504, h / 324);
    if (scale >= 2)
        scale = std::floor(scale);
    ui.vertices.clear();
    ui.rect(0, 0, w, h, color(deep));
    Canvas{ui, scale, (w - 504 * scale) / 2, (h - 324 * scale) / 2, ticks}.paint(game);
    renderer.draw({{0, 0, 1}, {0, 0, 0}}, {}, ui);
}
} // namespace johnmon
