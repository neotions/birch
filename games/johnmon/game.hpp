#pragma once
#include "birch/save_slot.hpp"
#include "roster.hpp"
#include <bitset>
#include <vector>

namespace johnmon {
// Area ordinals are persisted; the first five are from 0.1.
enum class Area {
    home,
    town,
    lab,
    center,
    meadow,
    plaza,
    market,
    hall,
    training,
    forest,
    trail,
    cave
};
enum class Mission { available, searching, returning, complete };
inline constexpr int maxDevices = 20, maxTonics = 10, tonicHp = 20, maxCoins = 9999;
inline constexpr int prismPrice = 5, tonicPrice = 10, stonePrice = 60;
inline constexpr int routeCount = 4;
inline constexpr std::array forestPool{31, 36, 23, 38, 32, 37, 39};
inline constexpr std::array trailPool{25, 20, 29, 24, 30};
inline constexpr std::array cavePool{21, 27, 34, 22, 28, 35};
constexpr bool wildArea(Area area) {
    return area == Area::meadow || area == Area::forest || area == Area::trail ||
           area == Area::cave;
}
constexpr bool outdoor(Area area) {
    return wildArea(area) || area == Area::town || area == Area::plaza;
}
enum class Tile {
    floor,
    wall,
    door,
    exit,
    tree,
    lawn,
    path,
    grass,
    pond,
    bed,
    desk,
    rowan,
    nurse,
    gate,
    sign,
    merchant,
    clerk,
    coach,
    courier,
    rock,
    crystal,
    gravel
};
struct Position {
    Area area = Area::home;
    int x = 10, y = 6;
    friend bool operator==(Position, Position) = default;
};
inline constexpr int columns = 21, rows = 11;
Tile tile(Position p);
bool walkable(Tile cell);
const char *location(Area area);
inline constexpr int partySize = 6, teamLimit = 30;
struct Journey {
    Position pos;
    int starter = 0, devices = 0;
    bool cleared = false;
    std::vector<Mon> team; // Active party first, followed by reserve in collection order.
    std::bitset<speciesCount + 1> seen, caught;
    unsigned randomState = 1;
    int grassSteps = 0, encounter = 0;
    int coins = 20, tonics = 0, stones = 0;
    Mission mission = Mission::available;
    std::array<int, routeCount - 1> visits{};
    void collect(Mon m);
    unsigned roll(unsigned range);
    void heal();
};
bool valid(const Journey &j);
std::string encode(const Journey &j);
std::optional<Journey> decode(const std::string &bytes);

enum class Page { opening, field, choose, challenge, battle, party, guide, result, shop, bag };
enum class Key {
    none,
    up,
    down,
    left,
    right,
    confirm,
    back,
    party,
    guide,
    catchMon,
    bag,
    run,
    save,
    load,
    one,
    two,
    three,
    four
};
enum class Effect { none, playerHit, enemyHit, device };
struct Fight {
    Mon enemy;
    bool rival;
    bool practice = false;
    int pendingPlayer = -1, pendingEnemy = -1;
    bool playerFirst = false;
    Effect effect = Effect::none;
    int frames = 0;
};
class Game {
  public:
    explicit Game(std::filesystem::path path, unsigned seed = 1);
    // One command per 60 Hz tick. Presentation borrows state between ticks.
    void tick(Key key);
    const Journey &state() const {
        return journey;
    }
    const std::optional<Fight> &fight() const {
        return battle;
    }
    Page page() const {
        return screen;
    }
    int selection() const {
        return cursor;
    }
    const std::string &message() const {
        return text;
    }
    bool canLoad() const {
        return previous.status == birch::SaveSlotStatus::ok;
    }

  private:
    Journey journey;
    Page screen = Page::opening;
    int cursor = 0;
    std::string text;
    std::optional<Fight> battle;
    birch::SaveSlot slot;
    birch::SaveSlotRead previous;
    bool loaded = false;
    void persist(Key key);
    void walk(int dx, int dy);
    void interact(Tile cell);
    void menu(Key key);
    void supplies(Key key);
    void startFight();
    void battleInput(Key key);
    void resolve();
    void finish(std::string result, int xp);
};
} // namespace johnmon
