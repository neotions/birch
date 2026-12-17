#include "game.hpp"
#include "sprites.hpp"
#include <chrono>
#include <gtest/gtest.h>
#include <set>

namespace johnmon {
namespace {
TEST(JohnMonRoster, NumberedArtAndMoves) {
    constexpr std::array names{"Emberfox", "Flarevix",   "Pyrodrake",   "Aquafin",    "Maritort",
                               "Tidalisk", "Thornbud",   "Briarhart",   "Elderbloom", "Nibblemouse",
                               "Gnawmaw",  "Cindermite", "Ashcrawler",  "Webblip",    "Silktalon",
                               "Peepwing", "Skyruffle",  "Stormplume",  "Puddlepop",  "Bubblisk",
                               "Pebblit",  "Craggle",    "Slitheroot",  "Thorncoil",  "Zappit",
                               "Voltrix",  "Dustrat",    "Burrowbeast", "Puffluff",   "Cloudoodle",
                               "Mosskip",  "Fernox",     "Bloomant",    "Embermole",  "Magmole",
                               "Glowbug",  "Lumimoth",   "Sporell",     "Mushmourn"};
    ASSERT_EQ(std::size(roster), names.size());
    ASSERT_EQ(std::size(plates), names.size());
    std::set<std::string_view> designs;
    std::set<Type> types;
    for (int id = 1; id <= speciesCount; ++id) {
        auto &s = species(id);
        EXPECT_EQ(id, s.id);
        EXPECT_STREQ(names[id - 1], s.name);
        auto &p = plates[id - 1];
        EXPECT_EQ(id, p.id);
        EXPECT_TRUE(designs.insert(p.pixels).second);
        EXPECT_TRUE(p.pixels.starts_with('\n'));
        EXPECT_EQ(p.pixels.find_first_not_of("abcdwk.\n"), std::string_view::npos);
        std::set<int> skills;
        for (int index : s.skills) {
            ASSERT_GE(index, 0);
            ASSERT_LT(index, int(std::size(moves)));
            EXPECT_TRUE(skills.insert(index).second);
            EXPECT_GT(moves[index].power, 0);
            types.insert(moves[index].type);
        }
    }
    EXPECT_EQ(types.size(), 8u);
    for (int i = 0; i < 8; ++i) {
        EXPECT_EQ(chart[i][i], -1);
        EXPECT_NE(std::ranges::find(chart[i], 1), std::end(chart[i]));
        for (int strength : chart[i])
            EXPECT_LE(std::abs(strength), 1);
    }
    EXPECT_GT(damage(create(1, 5), create(4, 3), moves[5]),
              damage(create(1, 5), create(4, 3), moves[0]));
}
TEST(JohnMonRoster, EveryEvolutionAndLevelCap) {
    constexpr int levels[]{16, 36, 0,  16, 36, 0,  16, 36, 0, 18, 0, 20, 0,
                           22, 0,  16, 34, 0,  18, 0,  20, 0, 24, 0, 0,  0,
                           22, 0,  25, 0,  16, 34, 0,  25, 0, 22, 0, 24, 0};
    static_assert(std::size(levels) == speciesCount);
    for (int id = 1; id <= speciesCount; ++id) {
        const int threshold = levels[id - 1];
        EXPECT_EQ(species(id).evolveAt, threshold);
        EXPECT_EQ(species(id).next, threshold || id == 25 ? id + 1 : 0);
        auto m = create(id, threshold ? threshold - 1 : 39);
        m.gain(9);
        EXPECT_EQ(m.id, id);
        m.gain(1);
        EXPECT_EQ(m.id, threshold ? id + 1 : id);
        EXPECT_EQ(m.hp, m.maxHp());
    }
    for (int id : {1, 4, 7}) {
        auto m = create(id, 5);
        for (int level = 6; level <= 41; ++level) {
            m.gain(10);
            EXPECT_EQ(m.level, std::min(level, 40));
            EXPECT_EQ(m.id, id + (level >= 36 ? 2 : level >= 16 ? 1 : 0));
        }
    }
}
class JohnMon : public testing::Test {
  protected:
    std::filesystem::path dir =
        std::filesystem::temp_directory_path() /
        ("birch-johnmon-" +
         std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::path file = dir / "test.sqlite";
    void SetUp() override {
        ASSERT_TRUE(std::filesystem::create_directory(dir));
    }
    void TearDown() override {
        std::filesystem::remove_all(dir);
    }
    static void press(Game &g, Key key, int count = 1) {
        for (int i = 0; i < count; ++i)
            g.tick(key);
    }
    static void turn(Game &g, Key key) {
        g.tick(key);
        press(g, Key::none, 70);
    }
    static void challenge(Game &g, int pick) {
        g.tick(Key::confirm);
        press(g, Key::down, 3);
        press(g, Key::right, 6);
        press(g, Key::up, 4);
        ASSERT_EQ(g.page(), Page::choose);
        press(g, Key::right, pick);
        press(g, Key::confirm, 2);
    }
    static Journey route() {
        Journey j;
        j.pos = {Area::meadow, 5, 6};
        j.starter = 1;
        j.cleared = true;
        j.devices = 5;
        j.collect(create(1, 6));
        j.seen.set(4);
        return j;
    }
    void load(Game &g, const Journey &j) {
        birch::SaveSlot slot(file);
        ASSERT_TRUE(valid(j));
        ASSERT_EQ(slot.replace(slot.read(1), {1, encode(j)}), birch::SaveSlotStatus::ok);
        g.tick(Key::load);
        ASSERT_EQ(g.page(), Page::field);
    }
};
TEST_F(JohnMon, CounterPicksAndRivalVictory) {
    for (int i = 0; i < 3; ++i) {
        Game g(file);
        challenge(g, i);
        ASSERT_TRUE(g.fight());
        auto &j = g.state();
        EXPECT_EQ(j.starter, 1 + 3 * i);
        EXPECT_EQ(g.fight()->enemy.id, 1 + 3 * ((i + 1) % 3));
        EXPECT_EQ(chart[int(g.fight()->enemy.kind().type)][int(j.team[0].kind().type)], 1);
        g.tick(Key::run);
        g.tick(Key::catchMon);
        ASSERT_EQ(g.page(), Page::battle);
        EXPECT_EQ(j.devices, 5);
        for (int n = 0; n < 4 && g.fight(); ++n)
            turn(g, Key::two);
        EXPECT_TRUE(j.cleared);
        EXPECT_EQ(j.team[0].level, 6);
        EXPECT_EQ(j.caught.count(), 1u);
        EXPECT_EQ(j.seen.count(), 2u);
    }
}
TEST_F(JohnMon, LockedGateLossAndRetry) {
    Game g(file);
    g.tick(Key::confirm);
    press(g, Key::down, 4);
    press(g, Key::right, 16);
    EXPECT_EQ(g.state().pos, (Position{Area::town, 19, 6}));
    press(g, Key::left, 9);
    press(g, Key::up, 5);
    press(g, Key::confirm, 2);
    for (int n = 0; n < 5 && g.fight(); ++n)
        turn(g, Key::one);
    ASSERT_EQ(g.page(), Page::result);
    EXPECT_FALSE(g.state().cleared);
    EXPECT_EQ(g.state().team[0].hp, g.state().team[0].maxHp());
    press(g, Key::confirm, 3);
    ASSERT_TRUE(g.fight());
    EXPECT_TRUE(g.fight()->rival);
    EXPECT_EQ(g.state().team.size(), 1u);
    EXPECT_EQ(g.state().devices, 5);
}
TEST_F(JohnMon, TenEncountersNoRerolls) {
    Game g(file);
    load(g, route());
    std::set<int> found;
    for (int i = 0; i < 10; ++i) {
        press(g, i % 2 ? Key::left : Key::right, 3);
        if (i == 0) {
            EXPECT_FALSE(g.fight());
            press(g, Key::up, 3);
        }
        ASSERT_TRUE(g.fight());
        found.insert(g.fight()->enemy.id);
        g.tick(Key::run);
        g.tick(Key::confirm);
        g.tick(Key::save);
        g = Game(file);
        g.tick(Key::load);
    }
    for (int id = 10; id <= 19; ++id) {
        EXPECT_TRUE(found.contains(id));
        EXPECT_TRUE(g.state().seen[id]);
        EXPECT_FALSE(g.state().caught[id]);
    }
}
TEST_F(JohnMon, LastPrismMissAndFreeRefill) {
    Game g(file);
    auto j = route();
    j.devices = 1;
    load(g, j);
    press(g, Key::up, 3);
    g.tick(Key::catchMon);
    ASSERT_TRUE(g.fight());
    EXPECT_EQ(g.fight()->effect, Effect::device);
    press(g, Key::catchMon, 20);
    press(g, Key::none, 50);
    ASSERT_TRUE(g.fight());
    EXPECT_EQ(g.state().devices, 0);
    EXPECT_LT(g.state().team[0].hp, j.team[0].hp);
    g.tick(Key::catchMon);
    EXPECT_EQ(g.state().devices, 0);
    EXPECT_EQ(g.state().team.size(), 1u);
    g.tick(Key::run);
    g.tick(Key::confirm);
    press(g, Key::down, 3);
    press(g, Key::left, 8);
    press(g, Key::up, 5);
    EXPECT_EQ(g.state().pos.area, Area::center);
    EXPECT_EQ(g.state().devices, 5);
    EXPECT_EQ(g.state().team[0].hp, j.team[0].hp);
}
TEST_F(JohnMon, WildKnockoutRecoversAtCenter) {
    Game g(file);
    auto j = route();
    j.team[0].hp = 1;
    load(g, j);
    press(g, Key::up, 3);
    turn(g, Key::four);
    EXPECT_EQ(g.state().pos, (Position{Area::center, 10, 6}));
    EXPECT_EQ(g.state().team[0].hp, j.team[0].maxHp());
    EXPECT_EQ(g.page(), Page::result);
}
TEST_F(JohnMon, WildWinEvolvesAndRecordsDiscovery) {
    Game g(file);
    auto j = route();
    j.team[0] = create(1, 15);
    load(g, j);
    press(g, Key::up, 3);
    for (int i = 0; i < 4 && g.fight(); ++i)
        turn(g, Key::one);
    EXPECT_EQ(g.state().team[0].id, 2);
    EXPECT_TRUE(g.state().caught[2]);
    EXPECT_TRUE(g.state().seen[2]);
    EXPECT_FALSE(g.state().caught[10]);
    EXPECT_TRUE(g.state().seen[10]);
}
TEST_F(JohnMon, SeventhCaptureReserveAndSlotRoundTrip) {
    Game g(file);
    auto j = route();
    j.encounter = 9;
    for (int id = 10; id < 15; ++id)
        j.collect(create(id, 4));
    load(g, j);
    press(g, Key::up, 3);
    turn(g, Key::two);
    turn(g, Key::catchMon);
    const auto &s = g.state();
    ASSERT_EQ(s.team.size(), 7u);
    EXPECT_EQ(s.team[6].id, 19);
    EXPECT_EQ(s.devices, 4);
    EXPECT_EQ(s.team[0].xp, 5);
    g.tick(Key::confirm);
    press(g, Key::right, 3);
    ASSERT_EQ(g.page(), Page::battle);
    g.tick(Key::party);
    g.tick(Key::up);
    g.tick(Key::confirm);
    EXPECT_EQ(g.page(), Page::party);
    EXPECT_EQ(s.team.front().id, 1);
    g.tick(Key::back);
    g.tick(Key::run);
    g.tick(Key::confirm);
    g.tick(Key::party);
    g.tick(Key::up);
    g.tick(Key::confirm);
    EXPECT_EQ(s.team.front().id, 19);
    EXPECT_EQ(s.team[6].id, 1);
    g.tick(Key::save);
    Game restored(file);
    restored.tick(Key::load);
    EXPECT_EQ(encode(restored.state()), encode(s));
    restored.tick(Key::guide);
    EXPECT_EQ(restored.selection(), 18);
    press(restored, Key::right, speciesCount - 18);
    EXPECT_EQ(restored.selection(), 0);
}
TEST_F(JohnMon, FullCollectionAndAutoSwitch) {
    Game g(file);
    auto j = route();
    j.team[0].hp = 1;
    while (j.team.size() < 30)
        j.collect(create(12, 4));
    load(g, j);
    press(g, Key::up, 3);
    g.tick(Key::catchMon);
    EXPECT_EQ(g.state().devices, 5);
    turn(g, Key::four);
    ASSERT_TRUE(g.fight());
    EXPECT_EQ(g.state().team[0].id, 12);
    EXPECT_EQ(g.state().team[1].hp, 0);
    g.tick(Key::party);
    g.tick(Key::down);
    g.tick(Key::confirm);
    EXPECT_EQ(g.page(), Page::party);
}
TEST_F(JohnMon, WestSquareMarketTrainingAndFieldUse) {
    Game g(file);
    auto j = route();
    j.team.front().hp = 1;
    load(g, j);
    press(g, Key::left, 25);
    ASSERT_EQ(g.state().pos, (Position{Area::plaza, 18, 6}));
    press(g, Key::left, 14);
    press(g, Key::up, 5);
    ASSERT_EQ(g.page(), Page::shop);
    g.tick(Key::confirm);
    g.tick(Key::down);
    press(g, Key::confirm, 3);
    EXPECT_EQ(g.state().coins, 0);
    EXPECT_EQ(g.state().devices, 7);
    EXPECT_EQ(g.state().tonics, 1);
    g.tick(Key::back);
    g.tick(Key::bag);
    g.tick(Key::confirm);
    EXPECT_EQ(g.state().team[0].hp, 21);
    EXPECT_EQ(g.state().tonics, 0);
    press(g, Key::down, 4);
    press(g, Key::right, 12);
    press(g, Key::up, 5);
    ASSERT_TRUE(g.fight());
    EXPECT_TRUE(g.fight()->practice);
    g.tick(Key::catchMon);
    EXPECT_EQ(g.state().devices, 7);
    g.tick(Key::run);
    EXPECT_EQ(g.state().team.front().hp, 34);
    EXPECT_EQ(g.state().coins, 0);
    EXPECT_EQ(g.state().team.front().level, 6);
}
TEST_F(JohnMon, TownHallCourierPaysOnlyOnce) {
    Game g(file);
    auto j = route();
    j.pos = {Area::hall, 10, 6};
    load(g, j);
    g.tick(Key::confirm);
    ASSERT_EQ(g.state().mission, Mission::searching);
    j = g.state();
    j.pos = {Area::cave, 16, 3};
    load(g, j);
    g.tick(Key::confirm);
    ASSERT_EQ(g.state().mission, Mission::returning);
    j = g.state();
    j.pos = {Area::hall, 10, 6};
    load(g, j);
    press(g, Key::confirm, 2);
    EXPECT_EQ(g.state().mission, Mission::complete);
    EXPECT_EQ(g.state().coins, 100);
    g.tick(Key::save);
    Game restored(file);
    restored.tick(Key::load);
    restored.tick(Key::confirm);
    EXPECT_EQ(restored.state().coins, 100);
}
TEST_F(JohnMon, OldSaveAndExtendedGuide) {
    const std::string legacy = "4 5 6 1 5 1 1 0 0 18 2 1\n1 6 34 0\n";
    auto original = decode(legacy);
    ASSERT_TRUE(original);
    EXPECT_EQ(encode(*original), encode(route()));
    auto j = *original;
    j.collect(create(39, 9));
    j.visits = {6, 4, 5};
    j.tonics = 3;
    j.stones = 1;
    auto saved = decode(encode(j));
    ASSERT_TRUE(saved);
    EXPECT_TRUE(saved->caught[39]);
    EXPECT_EQ(encode(*saved), encode(j));
    j.visits[2] = 6;
    EXPECT_FALSE(decode(encode(j)));
    EXPECT_FALSE(decode("JM2 " + legacy));
}
TEST_F(JohnMon, ThunderStoneOnlyEvolvesZappit) {
    Game g(file);
    auto j = route();
    j.collect(create(25, 7));
    j.stones = 1;
    load(g, j);
    g.tick(Key::bag);
    g.tick(Key::down);
    g.tick(Key::confirm);
    EXPECT_EQ(g.state().stones, 1);
    g.tick(Key::back);
    g.tick(Key::party);
    g.tick(Key::down);
    g.tick(Key::confirm);
    g.tick(Key::bag);
    g.tick(Key::down);
    g.tick(Key::confirm);
    EXPECT_EQ(g.state().stones, 0);
    EXPECT_EQ(g.state().team.front().id, 26);
    EXPECT_TRUE(g.state().caught[26]);
}
TEST_F(JohnMon, RouteEncountersAndCaveExit) {
    Game g(file);
    auto j = route();
    load(g, j);
    press(g, Key::right, 15);
    ASSERT_EQ(g.state().pos, (Position{Area::forest, 1, 6}));
    press(g, Key::right, 4);
    g.tick(Key::down);
    press(g, Key::right, 4);
    g.tick(Key::down);
    press(g, Key::right, 6);
    press(g, Key::up, 2);
    press(g, Key::right, 5);
    ASSERT_EQ(g.state().pos, (Position{Area::trail, 1, 6}));
    press(g, Key::right, 7);
    press(g, Key::up, 2);
    press(g, Key::right, 2);
    press(g, Key::up, 4);
    ASSERT_EQ(g.state().pos, (Position{Area::cave, 10, 1}));
    g.tick(Key::up);
    EXPECT_EQ(g.state().pos, (Position{Area::trail, 10, 1}));
    std::set<int> ids;
    for (Position pos : {Position{Area::forest, 2, 6}, Position{Area::trail, 3, 6},
                         Position{Area::cave, 10, 1}, Position{Area::forest, 19, 4}}) {
        for (int i = 0; i < 7; ++i) {
            j.pos = pos;
            j.grassSteps = pos.area == Area::cave ? 8 : 2;
            load(g, j);
            g.tick(pos.area == Area::cave ? Key::right : pos.x == 19 ? Key::up : Key::down);
            ASSERT_TRUE(g.fight());
            ids.insert(g.fight()->enemy.id);
            g.tick(Key::run);
            g.tick(Key::confirm);
            j = g.state();
        }
    }
    for (int id = 20; id <= 39; ++id)
        if (id != 26)
            EXPECT_TRUE(ids.contains(id)) << id;
}
TEST_F(JohnMon, InvalidOrChangedSavesNeverReplaceProgress) {
    Game first(file);
    auto j = route();
    load(first, j);
    Game other(file);
    other.tick(Key::confirm);
    other.tick(Key::save);
    other.tick(Key::load);
    ASSERT_EQ(encode(other.state()), encode(j));
    first.tick(Key::up);
    first.tick(Key::save);
    other.tick(Key::left);
    other.tick(Key::save);
    other.tick(Key::load);
    EXPECT_EQ(encode(first.state()), encode(other.state()));
    auto &m = j.team.front();
    m.hp = 999;
    EXPECT_FALSE(decode(encode(j)));
    m.id = 1234;
    EXPECT_FALSE(decode(encode(j)));
    EXPECT_FALSE(decode("4 10 10"));
    EXPECT_FALSE(decode(encode(route()) + " extra"));
    birch::SaveSlot slot(file);
    ASSERT_EQ(slot.replace(slot.read(1), {1, "corrupt"}), birch::SaveSlotStatus::ok);
    const auto before = encode(first.state());
    first.tick(Key::load);
    EXPECT_EQ(encode(first.state()), before);
}
} // namespace
} // namespace johnmon
