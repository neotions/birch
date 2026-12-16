#include "brawl.hpp"
#include "patrons.hpp"
#include <gtest/gtest.h>
#include <set>

namespace casino {
namespace {
void finish(Game &game) {
    for (int i = 0; i < 1000 && game.busy(); ++i)
        game.step(Action::none);
    ASSERT_FALSE(game.busy());
}
TEST(Casino, LookAwayAndFightAtWindows) {
    Floor floor;
    Brawl fight(floor.physics);
    auto feet = Brawl::date - Vec3{0, 0, 2.6F};
    auto eye = feet + Vec3{0, 1.63F, 0};
    const Vec3 gaze{0, 0, 1};
    auto step = [&](Vec3 aim, Action action = Action::none) {
        return fight.step(feet, eye, aim, true, action);
    };
    for (unsigned t = 0; t < Brawl::stareLimit - 1; ++t)
        step(gaze);
    EXPECT_FALSE(fight.active());
    EXPECT_TRUE(fight.visible());
    step(-gaze);
    ASSERT_EQ(fight.stare, 0U);
    for (unsigned t = 0; t < Brawl::stareLimit + 10; ++t)
        fight.step(feet, eye, gaze, false, Action::none);
    EXPECT_EQ(fight.stare, 0U);
    for (unsigned t = 0; t < Brawl::stareLimit; ++t)
        step(gaze);
    ASSERT_TRUE(fight.active());
    EXPECT_TRUE(fight.ready());
    step(-gaze, Action::first);
    EXPECT_EQ(fight.rival_health(), 27);
    for (unsigned t = 0; t < 360 && fight.state != Brawl::State::windup; ++t)
        step(gaze);
    ASSERT_EQ(fight.state, Brawl::State::windup);
    const auto target = normalized(fight.at - feet);
    step(target, Action::second);
    EXPECT_FALSE(fight.ready());
    EXPECT_EQ(fight.rival_health(), 17);
    EXPECT_EQ(fight.stamina(), 70U);
    const auto old = fight.player_health();
    for (int i = 0; i < 68; ++i)
        step(target);
    EXPECT_FLOAT_EQ(fight.player_health(), old - 4);
    EXPECT_EQ(fight.incoming.damage(), 4);
    EXPECT_EQ(fight.stamina(), 58U);
    for (int i = 0; i < 360 && fight.active(); ++i)
        step(target, Action::first);
    EXPECT_EQ(fight.outcome, Brawl::End::won);
    for (int i = 0; i < 540; ++i)
        step(-gaze);
    ASSERT_EQ(fight.state, Brawl::State::idle);
    for (unsigned t = 0; t < Brawl::stareLimit; ++t)
        step(gaze);
    ASSERT_TRUE(fight.active());
    fight.step(spawn, spawn + Vec3{0, 1.6F, 0}, gaze, true, Action::none);
    EXPECT_EQ(fight.outcome, Brawl::End::escaped);
}
TEST(Casino, BoyfriendBlocksGazeAndCanWin) {
    Floor floor;
    Brawl fight(floor.physics);
    Vec3 feet = Brawl::home + Vec3{1.15F, 0, 0};
    auto step = [&](Vec3 dir) {
        fight.step(feet, feet + Vec3{0, 1.55F, 0}, dir, true, Action::none);
    };
    for (unsigned i = 0; i < 600; ++i)
        step({-1, 0, 0});
    EXPECT_FALSE(fight.active());
    EXPECT_EQ(fight.stare, 0U);
    feet = Brawl::date - Vec3{0, 0, 2};
    for (int i = 0; i < 1800 && fight.outcome == Brawl::End::none; ++i)
        step({0, 0, 1});
    EXPECT_EQ(fight.outcome, Brawl::End::lost);
    EXPECT_EQ(fight.player_health(), 0);
}
TEST(Casino, CreditHasNoInterestAndRepaymentCannotOverdraw) {
    Game g(79);
    g.visit(Place::credit);
    for (int i = 0; i < 8; ++i)
        g.step(Action::first);
    ASSERT_EQ(g.debt, Game::creditLimit);
    EXPECT_EQ(g.chips, 700);
    EXPECT_EQ(g.rounds, 0U);
    EXPECT_EQ(g.stamps, 0U);
    g.step(Action::second);
    EXPECT_EQ(g.debt, 400);
    EXPECT_EQ(g.chips, 600);
    g.step(Action::back);
    g.visit(Place::roulette);
    g.step(Action::first);
    finish(g);
    EXPECT_EQ(g.debt, 400);
    g.step(Action::back);
    g.visit(Place::credit);
    g.chips = 35;
    g.stake = 50;
    g.step(Action::third);
    EXPECT_EQ(g.chips, 0);
    EXPECT_EQ(g.stake, 10);
    EXPECT_EQ(g.debt, 365);
    g.step(Action::second);
    EXPECT_EQ(g.debt, 365);
    g.step(Action::back);
    g.visit(Place::craps);
    g.step(Action::second);
    EXPECT_EQ(g.debt, 465);
    EXPECT_EQ(g.chips, 100);
    EXPECT_EQ(g.phase, Phase::ready);
    g.step(Action::back);
    g.visit(Place::credit);
    g.step(Action::first);
    EXPECT_EQ(g.chips, 135);
    EXPECT_EQ(g.debt, 500);
    g.chips = 550;
    g.step(Action::third);
    EXPECT_EQ(g.chips, 50);
    EXPECT_EQ(g.debt, 0);
}
TEST(Casino, GoonsWatchLongerWithDebtAndRespectObstructions) {
    Floor floor;
    auto &team = floor.goons;
    auto &guard = team.guards[0];
    const auto eye = creditDesk.local({0, 1.63F, -2.35F});
    unsigned previous = 0;
    for (int debt = 0; debt <= Game::creditLimit; debt += 100) {
        unsigned attention = 0;
        for (unsigned tick = 0; tick < 720; ++tick) {
            team.step(floor.physics, eye, tick, debt);
            attention += team.watching;
        }
        if (debt)
            EXPECT_GT(attention, previous);
        else
            EXPECT_EQ(attention, 0U);
        previous = attention;
    }
    EXPECT_EQ(guard.attention, 1);
    const Vec3 direction{-std::sin(guard.head), 0, -std::cos(guard.head)};
    EXPECT_GT(
        dot(direction, normalized(Vec3{eye.x - guard.position.x, 0, eye.z - guard.position.z})),
        .999F);
    {
        Vec3 mid = (eye + guard.position) * .5F;
        birch::SolidBox screen(floor.physics, {mid - Vec3{.2F, 0, .2F}, mid + Vec3{.2F, 2, .2F}});
        for (unsigned i = 0; i < 120; ++i)
            team.step(floor.physics, eye, i, 500);
        EXPECT_EQ(guard.attention, 0);
    }
    for (unsigned i = 0; i < 220; ++i)
        team.step(floor.physics, eye, i, 0);
    EXPECT_EQ(team.watching, 0U);
    for (auto &g : team.guards) {
        EXPECT_EQ(g.attention, 0);
        EXPECT_NEAR(std::remainder(g.head - g.rest, tau), 0.F, .001F);
    }
}
TEST(Casino, PayTable) {
    EXPECT_EQ(total({0, 13, 8}), 21);
    EXPECT_EQ(total({0, 13, 8, 12}), 21);
    EXPECT_EQ(total({0, 12}), 21);
    EXPECT_EQ(multiplier({0, 0, 0}), 24);
    EXPECT_EQ(multiplier({2, 2, 2}), 12);
    EXPECT_EQ(multiplier({0, 4, 0}), 3);
    EXPECT_EQ(multiplier({1, 4, 4}), 1);
    EXPECT_EQ(multiplier({0, 4, 5}), 0);
    EXPECT_EQ((std::set<int>(wheel.begin(), wheel.end()).size()), 37U);
    EXPECT_EQ(pocket_color(0), 2);
    EXPECT_EQ(pocket_color(1), 0);
    EXPECT_EQ(pocket_color(36), 1);
}
TEST(Casino, SpinsCommitOnceAndIgnoreExit) {
    for (auto place : {Place::slots, Place::roulette}) {
        Game g(123);
        g.visit(place);
        g.step(Action::higher);
        g.step(Action::first);
        EXPECT_EQ(g.chips, 180);
        g.visit(Place::bar);
        g.step(Action::back);
        EXPECT_EQ(g.place, place);
        EXPECT_EQ(g.rounds, 0U);
        finish(g);
        EXPECT_EQ(g.chips, 180 + 20 * (place == Place::slots         ? multiplier(g.reels)
                                       : pocket_color(g.pocket) == 0 ? 2
                                                                     : 0));
        EXPECT_EQ(g.rounds, 1U);
        g.step(Action::none);
        EXPECT_EQ(g.rounds, 1U);
        g.step(Action::back);
        EXPECT_EQ(g.place, Place::floor);
    }
}
TEST(Casino, RealDeckAndSettlement) {
    unsigned doubles = 0, naturals = 0;
    for (unsigned seed = 0; seed < 250; ++seed) {
        Game g(seed);
        g.visit(Place::blackjack);
        g.step(Action::first);
        finish(g);
        if (g.phase == Phase::player) {
            if (seed % 3 == 0) {
                g.step(Action::third);
                ++doubles;
                EXPECT_EQ(g.wager, 20);
                EXPECT_EQ(g.player.size(), 3U);
            } else if (seed % 3 == 1) {
                g.step(Action::first);
                EXPECT_FALSE(g.can_double());
                if (g.phase == Phase::player)
                    g.step(Action::back);
            } else
                g.step(Action::second);
            finish(g);
        }
        std::set<int> cards(g.player.begin(), g.player.end());
        cards.insert(g.dealer.begin(), g.dealer.end());
        EXPECT_EQ(cards.size(), g.player.size() + g.dealer.size());
        EXPECT_EQ(g.phase, Phase::result);
        const int p = total(g.player), d = total(g.dealer);
        const bool natural = p == 21 && g.player.size() == 2;
        if (natural)
            ++naturals;
        const int payment = p > 21            ? -g.wager
                            : p == d          ? 0
                            : natural         ? 15
                            : d > 21 || p > d ? g.wager
                                              : -g.wager;
        EXPECT_EQ(g.chips, 200 + payment);
    }
    EXPECT_GT(doubles, 0U);
    EXPECT_GT(naturals, 0U);
}
TEST(Casino, BailoutAndMembership) {
    Game g(45);
    g.visit(Place::club);
    g.step(Action::first);
    EXPECT_FALSE(g.vip);
    g.chips = 5;
    for (auto place : {Place::slots, Place::roulette, Place::blackjack, Place::craps}) {
        g.visit(place);
        if (g.chips < 10) {
            g.step(Action::first);
            EXPECT_EQ(g.chips, 105);
            EXPECT_EQ(g.stamps, 0U);
        }
        g.step(Action::first);
        finish(g);
        if (g.phase == Phase::player) {
            g.step(Action::second);
            finish(g);
        }
        while (g.phase == Phase::point) {
            g.step(Action::first);
            finish(g);
        }
        g.step(Action::back);
    }
    g.visit(Place::club);
    g.step(Action::first);
    EXPECT_TRUE(g.vip);
    EXPECT_EQ(g.stamps, all_stamps);
}
TEST(Casino, CrapsComeOutAndPoint) {
    for (int n = 2; n <= 12; ++n) {
        const bool natural = n == 7 || n == 11;
        const bool craps = n == 2 || n == 3 || n == 12;
        EXPECT_EQ(line_result(0, n, false), natural ? LineResult::win
                                            : craps ? LineResult::lose
                                                    : LineResult::keepRolling);
        EXPECT_EQ(line_result(0, n, true), natural   ? LineResult::lose
                                           : n == 12 ? LineResult::push
                                           : craps   ? LineResult::win
                                                     : LineResult::keepRolling);
        for (int point : {4, 5, 6, 8, 9, 10}) {
            EXPECT_EQ(line_result(point, n, false), n == point ? LineResult::win
                                                    : n == 7   ? LineResult::lose
                                                               : LineResult::keepRolling);
            EXPECT_EQ(line_result(point, n, true), n == point ? LineResult::lose
                                                   : n == 7   ? LineResult::win
                                                              : LineResult::keepRolling);
        }
    }
}
TEST(Casino, CrapsOneStakeAcrossRolls) {
    int points = 0;
    for (unsigned seed = 0; seed < 80; ++seed) {
        Game g(seed);
        g.chips = 10;
        g.visit(Place::craps);
        const bool dontPass = seed % 2 == 1;
        g.step(dontPass ? Action::second : Action::first);
        EXPECT_EQ(g.chips, 0);
        EXPECT_EQ(g.cue, Cue::dice);
        finish(g);
        if (g.phase == Phase::point) {
            ++points;
            EXPECT_EQ(g.rounds, 0U);
            EXPECT_EQ(g.stamps, 0U);
            g.step(Action::higher);
            EXPECT_EQ(g.wager, 10);
            EXPECT_EQ(g.chips, 0);
            g.step(Action::first);
            finish(g);
            if (g.phase == Phase::point)
                g.step(Action::back);
            for (int i = 0; i < 12000 && g.busy(); ++i)
                g.step(Action::none);
        }
        ASSERT_EQ(g.phase, Phase::result);
        for (int die : g.dice) {
            EXPECT_GE(die, 1);
            EXPECT_LE(die, 6);
        }
        const auto outcome = line_result(g.point, g.dice[0] + g.dice[1], dontPass);
        EXPECT_EQ(g.chips, outcome == LineResult::win ? 20 : outcome == LineResult::push ? 10 : 0);
        EXPECT_EQ(g.rounds, 1U);
        EXPECT_EQ(g.stamps, 8U);
    }
    EXPECT_GT(points, 0);
}
TEST(Casino, WalkableFloorAndReach) {
    Floor floor;
    auto &player = *floor.motor;
    EXPECT_EQ(floor.nearby({0, 0, 1}), Place::floor);
    EXPECT_EQ(floor.nearby({0, 0, -1}), Place::lift);
    for (int i = 0; i < 780; ++i)
        player.fixed_step({{0, 0, 1}});
    EXPECT_GT(player.position().z, 11);
    EXPECT_LT(player.position().z, 11.7F);
    for (auto station : floor.stations) {
        auto point = station.local({0, .03F, -2.12F});
        ASSERT_TRUE(player.teleport(point)) << name(station.kind);
        const Vec3 toward = station.position - station.local({0, 0, -1});
        EXPECT_EQ(floor.nearby(toward), station.kind) << name(station.kind);
        EXPECT_NE(floor.nearby(-toward), station.kind);
        for (int i = 0; i < 130; ++i)
            player.fixed_step({toward});
        EXPECT_GT(length(player.position() - station.position), .4F);
    }
}
TEST(Casino, GuestAndBarDoNotChargeOrAwardStamps) {
    Game g(37);
    for (auto place : {Place::valet, Place::tycoon, Place::influencer}) {
        g.visit(place);
        for (unsigned i = 0; i < 3; ++i) {
            EXPECT_EQ(g.line, i);
            g.step(Action::first);
        }
        EXPECT_EQ(g.place, Place::floor);
    }
    g.visit(Place::bar);
    g.step(Action::first);
    EXPECT_FALSE(g.quip.empty());
    EXPECT_EQ(g.chips, 200);
    EXPECT_EQ(g.stamps, 0U);
}
TEST(Casino, DrinksWearOffOnlyWhenBetsSettle) {
    Game g(17);
    g.visit(Place::bar);
    for (int i = 0; i < 7; ++i)
        g.step(Action::first);
    ASSERT_EQ(g.drinks, 4U);
    ASSERT_EQ(g.buzz, 4U);
    EXPECT_LT(luck[g.buzz], 0);
    g.step(Action::back);
    g.visit(Place::slots);
    for (unsigned i = 0; i < 8; ++i) {
        g.step(Action::first);
        EXPECT_EQ(g.buzz, 4 - i / 2);
        finish(g);
        EXPECT_EQ(g.buzz, 4 - (i + 1) / 2);
    }
    EXPECT_EQ(g.roundsLeft, 0U);
    g.step(Action::back);
    g.visit(Place::bar);
    g.step(Action::first);
    EXPECT_GT(luck[g.buzz], 0);
    g.step(Action::second);
    EXPECT_EQ(g.buzz, 0U);
    EXPECT_EQ(g.roundsLeft, 0U);
}
TEST(Casino, LuckChangesTheOddsAcrossTheFloor) {
    for (auto [place, bet] : {std::pair{Place::slots, Action::first},
                              {Place::roulette, Action::first},
                              {Place::blackjack, Action::first},
                              {Place::craps, Action::first},
                              {Place::craps, Action::second}}) {
        SCOPED_TRACE(static_cast<int>(place));
        auto wins = [&](unsigned drinks) {
            int count = 0;
            for (unsigned seed = 0; seed < 1500; ++seed) {
                Game g(seed);
                g.visit(Place::bar);
                for (unsigned d = 0; d < drinks; ++d)
                    g.step(Action::first);
                g.step(Action::back);
                g.visit(place);
                g.step(bet);
                finish(g);
                if (g.phase == Phase::player || g.phase == Phase::point) {
                    g.step(Action::second);
                    for (int i = 0; i < 12000 && g.busy(); ++i)
                        g.step(Action::none);
                }
                EXPECT_EQ(g.phase, Phase::result);
                EXPECT_EQ(g.roundsLeft, drinks ? 1U : 0U);
                if (place == Place::slots)
                    EXPECT_EQ(g.net, 10 * (multiplier(g.reels) - 1));
                if (place == Place::blackjack) {
                    std::set<int> cards(g.player.begin(), g.player.end());
                    cards.insert(g.dealer.begin(), g.dealer.end());
                    EXPECT_EQ(cards.size(), g.player.size() + g.dealer.size());
                }
                count += g.net > 0;
            }
            return count;
        };
        int normal = wins(0);
        EXPECT_GT(wins(2), normal);
        EXPECT_LT(wins(3), normal);
    }
}
TEST(Casino, SprintJumpAndSlide) {
    Floor floor;
    auto &m = *floor.motor;
    const Vec3 ahead{0, 0, 1};
    for (int i = 0; i < 40; ++i)
        m.fixed_step({ahead});
    float walking = m.velocity().z;
    for (int i = 0; i < 40; ++i)
        m.fixed_step({ahead, false, true});
    EXPECT_GT(m.velocity().z, walking);
    m.fixed_step({.direction = ahead, .sprint = true, .slide_pressed = true});
    EXPECT_TRUE(m.sliding());
    for (int i = 0; i < 120; ++i)
        m.fixed_step({});
    EXPECT_FALSE(m.lowered());
    m.fixed_step({.jump_pressed = true});
    EXPECT_GT(m.velocity().y, 0.F);
    for (int i = 0; i < 120; ++i)
        m.fixed_step({});
    EXPECT_TRUE(m.grounded());
}
TEST(Casino, PatronsCirculatePlayAndYield) {
    Floor floor;
    Patrons crowd(floor.physics);
    std::array<unsigned, 8> visits{};
    std::array<unsigned, 8> played{};
    std::array<Vec3, 8> previous{};
    unsigned frames = 0;
    for (int tick = 0; tick < 120 * 300; ++tick) {
        crowd.step(floor.motor->position());
        unsigned seats = 0;
        for (auto &p : crowd.people()) {
            const auto id = p.id.index;
            const auto pos = crowd.position(p);
            if (tick > 0)
                ASSERT_LT(length(pos - previous[id]), .016F);
            previous[id] = pos;
            ASSERT_NEAR((p.body->bounds().min.x + p.body->bounds().max.x) * .5F, pos.x, .001F);
            ASSERT_NEAR((p.body->bounds().min.z + p.body->bounds().max.z) * .5F, pos.z, .001F);
            for (auto &other : crowd.people())
                if (other.id != p.id)
                    ASSERT_GT(length(crowd.position(other) - pos), .79F);
            if (p.activity != Activity::walking) {
                ASSERT_EQ(seats & (1U << p.node), 0U);
                seats |= 1U << p.node;
            }
            if (p.activity == Activity::playing) {
                ASSERT_EQ(p.seated, 1.F);
                visits[id] |= 1U << static_cast<unsigned>(p.game.place);
                if (p.game.rounds > played[id])
                    ++frames;
                played[id] = p.game.rounds;
            }
            if (tick % 20 == 0) {
                for (auto &obstacle : floor.solids) {
                    auto b = obstacle->bounds();
                    if (b.max.y < 1)
                        continue;
                    b.min -= Vec3{.25F, 0, .25F};
                    b.max += Vec3{.25F, 0, .25F};
                    ASSERT_FALSE(b.contains(pos));
                }
            }
        }
    }
    for (auto &p : crowd.people()) {
        EXPECT_EQ(visits[p.id.index], 28U) << p.id.index << " stopped at " << p.node;
        EXPECT_GT(p.game.rounds, 12U)
            << p.id.index << " activity " << static_cast<int>(p.activity) << " node " << p.node
            << " x " << crowd.position(p).x << " z " << crowd.position(p).z;
    }
    EXPECT_GT(frames, 84U);
}
TEST(Casino, WalkingGuestWaitsForThePlayer) {
    Floor floor;
    Patrons crowd(floor.physics);
    ASSERT_TRUE(floor.motor->teleport({0, .03F, .24F}));
    for (int tick = 0; tick < 490; ++tick) {
        crowd.step(floor.motor->position());
        for (auto &p : crowd.people())
            ASSERT_GT(length(crowd.position(p) - floor.motor->position()), .57F);
    }
    const auto &guest = crowd.people()[3];
    EXPECT_LT(crowd.position(guest).x, 0);
    ASSERT_TRUE(floor.motor->teleport(spawn));
    for (int tick = 0; tick < 130; ++tick)
        crowd.step(floor.motor->position());
    EXPECT_GT(crowd.position(guest).x, 0);
}
} // namespace
} // namespace casino
