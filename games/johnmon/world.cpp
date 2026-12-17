#include "game.hpp"
#include <cstdlib>

namespace johnmon {
const char *location(Area area) {
    constexpr const char *names[]{"Home",
                                  "Sunpetal Town",
                                  "Professor's Lab",
                                  "JohnMon Center",
                                  "Route 1   /   Meadow Path",
                                  "Sunpetal   /   West Square",
                                  "JohnMon Market",
                                  "Town Hall",
                                  "Training Grounds",
                                  "Route 2   /   Whispering Forest",
                                  "Route 3   /   Briarwood Trail",
                                  "Moonlight Cave"};
    return names[int(area)];
}
namespace {
// The same cells drive navigation, interactions, encounters and rendering.
constexpr std::array<std::string_view, rows> forest{
    "#####################", "#..ggg###.gggg#..ggg#", "#..ggg#...g##g#.#ggg#",
    "###.###.###...#.#ggg#", "#gg.#...#..~~~..#ggg#", "#gg.S.###..~~~..###.#",
    "<=====###..~~~..====>", "#gggg=====.###.==ggg#", "#gggg.###======..ggg#",
    "#..ggg###.ggg...#ggg#", "#####################"};
constexpr std::array<std::string_view, rows> trail{
    "##########^##########", "#ggggg.#..=....#gggg#", "#ggggg.#..=.S..#gggg#",
    "#..###.#..=....#..gg#", "#..~~~...==..###..gg#", "#..~~~..==..#gggg...#",
    "<========...#gggg...#", "#..gggg....##...###.#", "#..gggg.##...gggggg.#",
    "#.......##...gggggg.#", "#####################"};
constexpr std::array<std::string_view, rows> cave{
    "##########v##########", "#*....#...=.#...*...#", "#..~~.#.###.#.#####.#",
    "#..~~.#.....#....C#.#", "#....####.#####..##.#", "###...........#...#.#",
    "#...###.#####.###.#.#", "#.#...#.....#.......#", "#.###.#####.###.##..#",
    "#.*.........*...##.*#", "#####################"};
constexpr bool fits(const auto &map) {
    return std::ranges::all_of(map, [](auto line) { return line.size() == columns; });
}
static_assert(fits(forest) && fits(trail) && fits(cave));
Tile routeTile(Position p) {
    const bool underground = p.area == Area::cave;
    const auto &map = underground ? cave : p.area == Area::forest ? forest : trail;
    switch (map[p.y][p.x]) {
    case '#':
        return underground ? Tile::rock : Tile::tree;
    case '*':
        return Tile::crystal;
    case '~':
        return Tile::pond;
    case '=':
        return Tile::path;
    case 'g':
        return Tile::grass;
    case '<':
    case '>':
    case '^':
    case 'v':
        return Tile::gate;
    case 'C':
        return Tile::courier;
    case 'S':
        return Tile::sign;
    default:
        return underground ? Tile::gravel : Tile::lawn;
    }
}
} // namespace
Tile tile(Position p) {
    const auto [area, x, y] = p;
    if (x < 0 || y < 0 || x >= columns || y >= rows)
        return Tile::wall;
    if (area == Area::forest || area == Area::trail || area == Area::cave)
        return routeTile(p);
    if (area == Area::town || area == Area::meadow || area == Area::plaza) {
        if (y == 6 && (x == 20 || (x == 0 && area != Area::plaza)))
            return Tile::gate;
        if (x == 0 || y == 0 || x == 20 || y == 10)
            return Tile::tree;
        if (area == Area::town || area == Area::plaza) {
            for (int door : {4, 10, 16}) {
                if (x == door && y == 4)
                    return Tile::door;
                if (std::abs(x - door) <= 2 && y <= 4)
                    return Tile::wall;
                if (x == door && y == 5)
                    return Tile::path;
            }
            if (y == 5 && x == 19)
                return Tile::sign;
            if (x >= 8 && x <= 12 && y >= 8)
                return Tile::pond;
            if (y == 9 && (x < 4 || x > 15))
                return Tile::tree;
        } else {
            if (y <= 2 && x >= 12 && x <= 16)
                return Tile::pond;
            if (x >= 5 && x <= 18 && y >= 3 && y != 6)
                return Tile::grass;
            if ((x == 3 && y == 4) || (x == 19 && y == 8) || (x > 5 && x < 10 && y == 1))
                return Tile::tree;
            if (x == 2 && y == 5)
                return Tile::sign;
        }
        return y == 6 ? Tile::path : Tile::lawn;
    }
    if (x == 10 && y == 9)
        return Tile::exit;
    if (x < 6 || x > 14 || y < 3 || y > 8)
        return Tile::wall;
    if (area == Area::home) {
        if (x == 9 && (y == 5 || y == 6))
            return Tile::bed;
        if (x >= 12 && y == 3)
            return Tile::desk;
    } else {
        if (y == 5 && x == 10) {
            if (area == Area::market)
                return Tile::merchant;
            if (area == Area::hall)
                return Tile::clerk;
            if (area == Area::training)
                return Tile::coach;
            return area == Area::lab ? Tile::rowan : Tile::nurse;
        }
        if (y == 5 && (x == 9 || x == 11))
            return Tile::desk;
        if (y == 3 && (x <= 7 || x >= 13))
            return Tile::desk;
    }
    return Tile::floor;
}
bool walkable(Tile t) {
    return t == Tile::floor || t == Tile::path || t == Tile::lawn || t == Tile::grass ||
           t == Tile::gravel;
}
void Journey::heal() {
    for (auto &m : team)
        m.hp = m.maxHp();
}
void Journey::collect(Mon m) {
    team.push_back(m);
    seen.set(m.id);
    caught.set(m.id);
}
unsigned Journey::roll(unsigned range) {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return randomState % range;
}
void Game::interact(Tile cell) {
    auto &j = journey;
    switch (cell) {
    case Tile::rowan:
        if (!j.starter) {
            screen = Page::choose;
            cursor = 0;
            text = "Rowan: JohnMon share our world. Who will explore it with you?";
        } else if (!j.cleared) {
            screen = Page::challenge;
            text = "Alex: One more round?";
        } else
            text = "Rowan: Try the tall grass on Meadow Path, east of town.";
        break;
    case Tile::nurse:
        if (!j.starter)
            text = "Nurse: Rowan is waiting in the lab next door.";
        else {
            j.heal();
            j.devices = std::max(j.devices, 5);
            text = "Nurse: Everyone is healthy! You have at least five prisms.";
        }
        break;
    case Tile::merchant:
        if (!j.starter) {
            text = "Meet Rowan first, then come back for supplies.";
            break;
        }
        screen = Page::shop;
        cursor = 0;
        text.clear();
        break;
    case Tile::coach:
        if (!j.cleared)
            text = "Coach: Finish Alex's challenge. A + marks a strong attack.";
        else
            startFight();
        break;
    case Tile::clerk:
        if (!j.cleared)
            text = "Clerk: Come back after Alex's challenge for your first assignment.";
        else if (j.mission == Mission::available || j.mission == Mission::searching) {
            j.mission = Mission::searching;
            text = "Find our courier in Moonlight Cave, north of Route 3. Bring back the mail!";
        } else if (j.mission == Mission::returning) {
            j.mission = Mission::complete;
            j.coins = std::min(maxCoins, j.coins + 80);
            text = "Mail delivered! The town awards you 80 coins.";
        } else
            text = "Clerk: Thanks for bringing the mail home.";
        break;
    case Tile::courier:
        if (j.mission == Mission::searching) {
            j.mission = Mission::returning;
            text = "Courier: Take this moonlit mail back to Town Hall in West Square.";
        } else
            text = j.mission == Mission::available
                       ? "Courier: Ask Town Hall in West Square about the mail."
                       : "Courier: Thanks for helping out!";
        break;
    case Tile::bed:
        j.heal();
        text = "A good rest restores the whole team.";
        break;
    case Tile::sign:
        if (j.pos.area == Area::forest)
            text = "Rumor: Bloomant hides beyond the trees in the northeast clearing.";
        else if (j.pos.area == Area::trail)
            text = "North: Moonlight Cave. Watch for wild JohnMon on the gravel.";
        else if (j.pos.area == Area::plaza)
            text = "East   >   Sunpetal Town";
        else
            text = j.pos.area == Area::town ? "West: Market, Hall and Training. East: Meadow Path."
                                            : "West: Sunpetal Town. East: Whispering Forest.";
        break;
    default:
        break;
    }
}
void Game::walk(int dx, int dy) {
    auto &j = journey;
    auto &p = j.pos;
    const Position next{p.area, p.x + dx, p.y + dy};
    const Tile cell = tile(next);
    text.clear();
    if (cell == Tile::exit) {
        const bool west =
            p.area == Area::market || p.area == Area::hall || p.area == Area::training;
        p = {west ? Area::plaza : Area::town,
             (p.area == Area::home || p.area == Area::market) ? 4
             : (p.area == Area::lab || p.area == Area::hall)  ? 10
                                                              : 16,
             5};
    } else if (cell == Tile::door) {
        const bool west = p.area == Area::plaza;
        p = {p.x == 4    ? (west ? Area::market : Area::home)
             : p.x == 10 ? (west ? Area::hall : Area::lab)
                         : (west ? Area::training : Area::center),
             10, 8};
    } else if (cell == Tile::gate) {
        if (p.area == Area::town && dx < 0)
            p = {Area::plaza, 19, 6};
        else if (p.area == Area::plaza)
            p = {Area::town, 1, 6};
        else if (!j.cleared)
            text = "Visit Rowan and finish Alex's challenge before leaving town.";
        else if (p.area == Area::town)
            p = {Area::meadow, 1, 6};
        else if (p.area == Area::meadow)
            p = dx < 0 ? Position{Area::town, 19, 6} : Position{Area::forest, 1, 6};
        else if (p.area == Area::forest)
            p = dx < 0 ? Position{Area::meadow, 19, 6} : Position{Area::trail, 1, 6};
        else if (p.area == Area::trail)
            p = dy < 0 ? Position{Area::cave, 10, 1} : Position{Area::forest, 19, 6};
        else
            p = {Area::trail, 10, 1};
    } else if (walkable(cell)) {
        p = next;
        if ((cell == Tile::grass || cell == Tile::gravel) &&
            ++j.grassSteps >= (cell == Tile::gravel ? 9 : 3)) {
            j.grassSteps = 0;
            startFight();
        }
    } else
        interact(cell);
}
void Game::menu(Key key) {
    const bool party = screen == Page::party;
    const int count = party ? int(journey.team.size()) : screen == Page::choose ? 3 : speciesCount;
    if (key == Key::left || key == Key::up)
        cursor = (cursor + count - 1) % count;
    if (key == Key::right || key == Key::down)
        cursor = (cursor + 1) % count;
    if (key == Key::back || (party && key == Key::party) ||
        (screen == Page::guide && key == Key::guide)) {
        screen = battle ? Page::battle : Page::field;
        text.clear();
    } else if (screen == Page::choose && key == Key::confirm) {
        journey.starter = 1 + 3 * cursor;
        journey.collect(create(journey.starter, 5));
        journey.devices = 5;
        screen = Page::challenge;
        text = "Rowan gives you five capture devices. Alex rushes in!";
    } else if (party && key == Key::confirm) {
        if (journey.team[cursor].hp == 0) {
            text = "That JohnMon needs healing.";
            return;
        }
        if (battle && cursor >= partySize) {
            text = "Reserves can only switch outside battle.";
            return;
        }
        std::swap(journey.team.front(), journey.team[cursor]);
        screen = battle ? Page::battle : Page::field;
        text = std::string("Leading: ") + journey.team.front().kind().name;
        if (battle && cursor != 0) {
            battle->pendingEnemy = int(journey.roll(4));
            resolve();
        }
    }
}
void Game::tick(Key key) {
    if (screen == Page::battle && battle->frames > 0) {
        if (--battle->frames == 0)
            resolve();
        return;
    }
    if (key == Key::none)
        return;
    if (screen == Page::opening) {
        if (key == Key::load)
            persist(key);
        if (key == Key::confirm) {
            screen = Page::field;
            text = "You wake up at home. The lab is just east of your house.";
        }
    } else if (screen == Page::field) {
        switch (key) {
        case Key::left:
            walk(-1, 0);
            break;
        case Key::right:
            walk(1, 0);
            break;
        case Key::up:
            walk(0, -1);
            break;
        case Key::down:
            walk(0, 1);
            break;
        case Key::confirm: {
            const auto p = journey.pos;
            for (auto [dx, dy] : {std::pair{0, -1}, {0, 1}, {-1, 0}, {1, 0}}) {
                const Tile cell = tile({p.area, p.x + dx, p.y + dy});
                if (cell == Tile::rowan || cell == Tile::nurse || cell == Tile::sign ||
                    cell == Tile::bed || cell == Tile::merchant || cell == Tile::clerk ||
                    cell == Tile::coach || cell == Tile::courier) {
                    interact(cell);
                    break;
                }
            }
            break;
        }
        case Key::bag:
            if (journey.starter) {
                screen = Page::bag;
                cursor = 0;
                text.clear();
            }
            break;
        case Key::party:
            if (!journey.team.empty()) {
                screen = Page::party;
                cursor = 0;
                text.clear();
            }
            break;
        case Key::guide:
            screen = Page::guide;
            cursor = journey.team.empty() ? 0 : journey.team.front().id - 1;
            text.clear();
            break;
        case Key::save:
        case Key::load:
            persist(key);
            break;
        default:
            break;
        }
    } else if (screen == Page::shop || screen == Page::bag)
        supplies(key);
    else if (screen == Page::challenge) {
        if (key == Key::confirm)
            startFight();
    } else if (screen == Page::battle)
        battleInput(key);
    else if (screen == Page::result) {
        if (key == Key::confirm) {
            screen = Page::field;
            text.clear();
        }
    } else
        menu(key);
}
} // namespace johnmon
