#pragma once
#include <algorithm>
#include <array>
#include <string>

namespace johnmon {
enum class Type { flame, tide, grove, stone, gale, volt, frost, shade };
inline constexpr std::array typeNames{"Flame", "Tide", "Grove", "Stone",
                                      "Gale",  "Volt", "Frost", "Shade"};
constexpr const char *name(Type type) {
    return typeNames[int(type)];
}
// Rows attack columns. +1 = 150%, -1 = 75%, 0 = neutral.
inline constexpr int chart[8][8]{{-1, -1, 1, -1, 0, 0, 1, 0}, {1, -1, -1, 1, 0, 0, 0, 0},
                                 {-1, 1, -1, 1, -1, 0, 0, 0}, {1, 0, -1, -1, 1, 1, 0, 0},
                                 {0, 0, 1, -1, -1, -1, 0, 1}, {0, 1, 0, -1, 1, -1, 0, 0},
                                 {-1, -1, 1, 0, 1, 0, -1, 0}, {0, 0, 0, 0, 0, 1, 1, -1}};
struct Move {
    const char *name;
    Type type;
    int power;
};
inline constexpr Move moves[]{
    {"Coal kick", Type::flame, 12}, {"Riptide", Type::tide, 12},    {"Leaf lance", Type::grove, 12},
    {"Rock roll", Type::stone, 12}, {"Tailwind", Type::gale, 12},   {"Spark", Type::volt, 12},
    {"Cold snap", Type::frost, 12}, {"Dusk bite", Type::shade, 12}, {"Pebble", Type::stone, 6},
    {"Breeze", Type::gale, 8},      {"Glint", Type::volt, 8},       {"Shade tap", Type::shade, 5}};
struct Species {
    int id;
    const char *name;
    Type type;
    int hp, attack, defense, speed;
    std::array<int, 4> skills;
    int evolveAt = 0, next = 0;
    const char *habitat = "Meadow Path";
};
inline constexpr Species roster[]{
    {1, "Emberfox", Type::flame, 22, 12, 8, 13, {0, 5, 9, 11}, 16, 2, "Rowan's lab"},
    {2, "Flarevix", Type::flame, 31, 16, 10, 16, {0, 3, 4, 11}, 36, 3, "Evolution"},
    {3, "Pyrodrake", Type::flame, 42, 21, 15, 18, {0, 3, 4, 7}, 0, 0, "Evolution"},
    {4, "Aquafin", Type::tide, 26, 10, 13, 7, {1, 6, 8, 11}, 16, 5, "Rowan's lab"},
    {5, "Maritort", Type::tide, 35, 13, 17, 9, {1, 6, 3, 11}, 36, 6, "Evolution"},
    {6, "Tidalisk", Type::tide, 47, 17, 22, 12, {1, 6, 3, 5}, 0, 0, "Evolution"},
    {7, "Thornbud", Type::grove, 24, 11, 10, 11, {2, 3, 8, 11}, 16, 8, "Rowan's lab"},
    {8, "Briarhart", Type::grove, 34, 15, 14, 14, {2, 4, 3, 11}, 36, 9, "Evolution"},
    {9, "Elderbloom", Type::grove, 45, 19, 18, 17, {2, 4, 3, 5}, 0, 0, "Evolution"},
    {10, "Nibblemouse", Type::grove, 16, 8, 6, 10, {2, 8, 9, 11}, 18, 11},
    {11, "Gnawmaw", Type::stone, 23, 10, 12, 6, {3, 2, 9, 11}},
    {12, "Cindermite", Type::flame, 14, 10, 7, 8, {0, 8, 9, 11}, 20, 13},
    {13, "Ashcrawler", Type::flame, 23, 10, 12, 5, {0, 3, 10, 11}},
    {14, "Webblip", Type::shade, 16, 7, 8, 9, {7, 8, 10, 9}, 22, 15},
    {15, "Silktalon", Type::shade, 20, 10, 9, 12, {7, 4, 10, 8}},
    {16, "Peepwing", Type::gale, 14, 8, 6, 12, {4, 8, 10, 11}, 16, 17},
    {17, "Skyruffle", Type::gale, 18, 9, 8, 14, {4, 5, 8, 11}, 34, 18},
    {18, "Stormplume", Type::volt, 24, 12, 10, 15, {5, 4, 6, 11}},
    {19, "Puddlepop", Type::tide, 20, 8, 9, 6, {1, 8, 9, 11}, 18, 20},
    {20, "Bubblisk", Type::tide, 29, 12, 12, 10, {1, 6, 4, 11}, 0, 0, "Briarwood Trail"},
    {21, "Pebblit", Type::stone, 20, 8, 14, 4, {3, 8, 9, 11}, 20, 22, "Moonlight Cave"},
    {22, "Craggle", Type::stone, 33, 14, 19, 6, {3, 0, 8, 11}, 0, 0, "Moonlight Cave"},
    {23, "Slitheroot", Type::grove, 21, 9, 8, 13, {2, 7, 10, 8}, 24, 24, "Whispering Forest"},
    {24, "Thorncoil", Type::grove, 31, 14, 13, 15, {2, 7, 3, 10}, 0, 0, "Briarwood Trail"},
    {25, "Zappit", Type::volt, 18, 10, 7, 14, {5, 10, 9, 11}, 0, 26, "Briarwood Trail"},
    {26, "Voltrix", Type::volt, 28, 15, 10, 19, {5, 4, 7, 10}, 0, 0, "Thunder Stone"},
    {27, "Dustrat", Type::stone, 18, 8, 9, 11, {3, 8, 7, 9}, 22, 28, "Moonlight Cave"},
    {28, "Burrowbeast", Type::stone, 32, 15, 16, 8, {3, 7, 0, 8}, 0, 0, "Moonlight Cave"},
    {29, "Puffluff", Type::gale, 20, 8, 8, 12, {4, 6, 9, 11}, 25, 30, "Briarwood Trail"},
    {30, "Cloudoodle", Type::gale, 34, 14, 11, 15, {4, 6, 5, 9}, 0, 0, "Briarwood Trail"},
    {31, "Mosskip", Type::grove, 19, 9, 9, 10, {2, 1, 8, 9}, 16, 32, "Whispering Forest"},
    {32, "Fernox", Type::grove, 26, 13, 13, 12, {2, 1, 3, 9}, 34, 33, "Whispering Forest"},
    {33, "Bloomant", Type::grove, 39, 18, 16, 14, {2, 1, 3, 4}, 0, 0, "Forest clearing"},
    {34, "Embermole", Type::flame, 21, 11, 8, 9, {0, 3, 8, 11}, 25, 35, "Moonlight Cave"},
    {35, "Magmole", Type::flame, 34, 16, 15, 9, {0, 3, 7, 8}, 0, 0, "Moonlight Cave"},
    {36, "Glowbug", Type::volt, 16, 9, 6, 14, {5, 10, 9, 11}, 22, 37, "Whispering Forest"},
    {37, "Lumimoth", Type::volt, 26, 14, 10, 17, {5, 4, 7, 10}, 0, 0, "Whispering Forest"},
    {38, "Sporell", Type::grove, 23, 8, 12, 5, {2, 7, 8, 11}, 24, 39, "Whispering Forest"},
    {39, "Mushmourn", Type::shade, 33, 14, 15, 8, {7, 2, 3, 11}, 0, 0, "Whispering Forest"}};
inline constexpr int speciesCount = int(std::size(roster));
constexpr const Species &species(int id) {
    return roster[id - 1];
}
inline std::string number(int id) {
    return std::to_string(1000 + id).substr(1);
}
inline constexpr int levelCap = 40, xpPerLevel = 10;
struct Mon {
    int id, level, hp, xp = 0;
    const Species &kind() const {
        return species(id);
    }
    int maxHp() const {
        return kind().hp + level * 2;
    }
    const Move &move(int index) const {
        return moves[kind().skills[index]];
    }
    void gain(int amount) {
        if (level == levelCap)
            return;
        xp += amount;
        while (xp >= xpPerLevel && level < levelCap) {
            const int previous = maxHp();
            ++level;
            xp -= xpPerLevel;
            if (kind().evolveAt && level >= kind().evolveAt)
                id = kind().next;
            hp += maxHp() - previous;
        }
        if (level == levelCap)
            xp = 0;
    }
};
inline Mon create(int id, int level) {
    Mon m{id, level, 0};
    m.hp = m.maxHp();
    return m;
}
inline int damage(const Mon &from, const Mon &to, const Move &move) {
    const int factor = chart[int(move.type)][int(to.kind().type)];
    const int base =
        move.power * (from.kind().attack + from.level * 2) / (to.kind().defense + to.level + 9);
    return std::max(1, base * (factor > 0 ? 6 : factor < 0 ? 3 : 4) / 4);
}
} // namespace johnmon
