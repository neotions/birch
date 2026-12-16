#include "game.hpp"

#include <algorithm>
#include <numeric>

namespace casino {
namespace {
template <class Draw, class Score>
auto lucky_draw(std::mt19937 &rng, unsigned buzz, Draw draw, Score score) {
    auto first = draw();
    const int chance = luck[buzz];
    if (chance && std::uniform_int_distribution<int>(1, 100)(rng) <= std::abs(chance)) {
        auto second = draw();
        if (chance > 0 ? score(second) > score(first) : score(second) < score(first))
            return second;
    }
    return first;
}
} // namespace
int total(const Hand &hand) {
    int score = 0;
    bool ace = false;
    for (int card : hand) {
        int rank = card % 13 + 1;
        score += std::min(rank, 10);
        ace |= rank == 1;
    }
    return score + (ace && score <= 11 ? 10 : 0);
}
int multiplier(std::array<int, 3> reels) {
    const auto [a, b, c] = reels;
    if (a == b && b == c)
        return a == 0 ? 24 : 12;
    if (std::count(reels.begin(), reels.end(), 0) == 2)
        return 3;
    return (a == b || b == c || a == c) ? 1 : 0;
}
LineResult line_result(int point, int sum, bool dontPass) {
    if (point == 0 && sum == 12 && dontPass)
        return LineResult::push;
    const bool passWins = point ? sum == point : sum == 7 || sum == 11;
    const bool passLoses = point ? sum == 7 : sum == 2 || sum == 3 || sum == 12;
    if (!passWins && !passLoses)
        return LineResult::keepRolling;
    return passWins != dontPass ? LineResult::win : LineResult::lose;
}
bool Game::busy() const {
    return phase == Phase::spin || phase == Phase::dealer || phase == Phase::deal ||
           phase == Phase::rolling;
}
bool Game::can_double() const {
    return phase == Phase::player && player.size() == 2 && chips >= wager;
}
int Game::bet_limit() const {
    return static_cast<int>(std::min<std::int64_t>(chips / 10, 5)) * 10;
}
int Game::available_credit() const {
    return std::min(100, creditLimit - debt);
}
int Game::payable() const {
    return static_cast<int>(std::min<std::int64_t>(chips, debt));
}
void Game::borrow() {
    const int amount = available_credit();
    if (!amount)
        return;
    debt += amount;
    chips += amount;
    phase = Phase::ready;
    quip = debt == creditLimit ? "Your credit is maxed out. Your fan club is fully staffed."
           : debt >= 300       ? "Great news. Security just made you their lock screen."
                               : "You have been pre-approved for sustained eye contact.";
    cue = Cue::stamp;
}
void Game::visit(Place destination) {
    if (place != Place::floor || destination == Place::floor)
        return;
    place = destination;
    phase = Phase::ready;
    cue = Cue::click;
    line = 0;
    point = 0;
    player.clear();
    dealer.clear();
    result.clear();
    quip.clear();
}
void Game::leave() {
    place = Place::floor;
    phase = Phase::ready;
    cue = Cue::click;
}
void Game::wait(Phase state, int ticks) {
    phase = state;
    duration = timer = ticks;
}
void Game::draw(Hand &hand) {
    hand.push_back(deck.at(next++));
    cue = Cue::card;
}
void Game::roll() {
    std::uniform_int_distribution<int> die(1, 6);
    dice = lucky_draw(
        random, buzz, [&] { return std::array{die(random), die(random)}; },
        [&](auto pair) {
            auto result = line_result(point, pair[0] + pair[1], choice == 1);
            return result == LineResult::win ? 1 : result == LineResult::lose ? -1 : 0;
        });
    wait(Phase::rolling, 96);
    cue = Cue::dice;
}
void Game::start(int selection) {
    if (chips < stake || stake < 10)
        return;
    wager = stake;
    chips -= wager;
    choice = selection;
    if (place == Place::blackjack) {
        // Choose a complete deck before dealing. Hits, doubles and dealer play
        // all draw in order from that deck, without replacing any cards.
        deck = lucky_draw(
            random, buzz,
            [&] {
                std::array<int, 52> cards;
                std::iota(cards.begin(), cards.end(), 0);
                std::shuffle(cards.begin(), cards.end(), random);
                return cards;
            },
            [](const auto &cards) {
                auto strength = [](int a, int b) {
                    int value = total({a, b});
                    return value == 21 ? 40 : value;
                };
                return strength(cards[0], cards[2]) - strength(cards[1], cards[3]);
            });
        player.clear();
        dealer.clear();
        next = 0;
        draw(player);
        wait(Phase::deal, 18);
    } else if (place == Place::craps) {
        point = 0;
        autoRoll = false;
        roll();
    } else if (place == Place::roulette) {
        pocket = lucky_draw(
            random, buzz, [&] { return std::uniform_int_distribution<int>(0, 36)(random); },
            [&](int p) { return pocket_color(p) == choice; });
        wait(Phase::spin, 288);
        cue = Cue::wheel;
    } else {
        reels = lucky_draw(
            random, buzz,
            [&] {
                std::array<int, 3> symbols;
                for (auto &reel : symbols)
                    reel = std::uniform_int_distribution<int>(0, 5)(random);
                return symbols;
            },
            multiplier);
        wait(Phase::spin, 204);
        cue = Cue::reel;
    }
}
void Game::settle(int returned, std::string message) {
    chips += returned;
    net = returned - wager;
    ++rounds;
    if (buzz && --roundsLeft == 0) {
        --buzz;
        roundsLeft = buzz ? 2 : 0;
    }
    stamps |= 1U << (static_cast<unsigned>(place) - 1);
    phase = Phase::result;
    result = std::move(message);
    constexpr std::array wins{"Your financial advisor just got a tattoo of you.",
                              "Management has asked the cameras to zoom in.",
                              "Please keep this between us and your 11 followers.",
                              "Our accountant has gone for a little walk."};
    constexpr std::array losses{"You just paid for another inch of chandelier.",
                                "Thank you for sponsoring the owner's second divorce.",
                                "Good news. Your money got into the VIP section.",
                                "Our CEO can finally afford to be self-made."};
    quip = net > 0   ? wins[rounds % wins.size()]
           : net < 0 ? losses[rounds % losses.size()]
                     : "Your chips went on a little trip. They missed you.";
    cue = net > 0 ? Cue::win : net < 0 ? Cue::loss : Cue::push;
    stake = std::max(10, std::min(stake, bet_limit()));
}
void Game::advance() {
    if (phase == Phase::rolling) {
        const int sum = dice[0] + dice[1];
        const auto outcome = line_result(point, sum, choice == 1);
        if (outcome == LineResult::keepRolling) {
            if (!point)
                point = sum;
            if (autoRoll)
                roll();
            else
                phase = Phase::point;
            return;
        }
        const bool win = outcome == LineResult::win;
        const bool push = outcome == LineResult::push;
        const auto message = push    ? "Twelve pushes"
                             : point ? (sum == 7 ? "Seven out" : "Point made")
                                     : (sum == 7 || sum == 11 ? "Natural" : "Craps");
        settle(wager * (win    ? 2
                        : push ? 1
                               : 0),
               std::string(message) + "  /  " + std::to_string(sum));
    } else if (phase == Phase::spin) {
        if (place == Place::slots) {
            const int pay = multiplier(reels);
            settle(wager * pay, pay == 24   ? "Triple seven!"
                                : pay == 12 ? "Three of a kind"
                                : pay == 3  ? "Two sevens"
                                : pay == 1  ? "A pair"
                                            : "No match");
        } else {
            const int color = pocket_color(pocket);
            settle(color == choice ? wager * (color == 2 ? 36 : 2) : 0,
                   std::to_string(wheel[pocket]) + "  /  " + colors[color]);
        }
    } else if (phase == Phase::deal) {
        draw(next % 2 == 0 ? player : dealer);
        if (next < 4)
            wait(Phase::deal, 18);
        else if (total(dealer) == 21) {
            if (total(player) == 21)
                settle(wager, "Two naturals");
            else
                settle(0, "Dealer blackjack");
        } else if (total(player) == 21)
            settle(5 * wager / 2, "Blackjack!");
        else
            phase = Phase::player;
    } else if (phase == Phase::dealer) {
        if (total(dealer) < 17) {
            draw(dealer);
            wait(Phase::dealer, 55);
            return;
        }
        const int house = total(dealer), you = total(player);
        if (house > 21)
            settle(wager * 2, "Dealer busts");
        else if (house == you)
            settle(wager, "Push");
        else if (house < you)
            settle(wager * 2, "You win");
        else
            settle(0, "Dealer wins");
    }
}
void Game::step(Action input) {
    cue = Cue::silent;
    if (busy()) {
        if (--timer == 0)
            advance();
        return;
    }
    if (input == Action::none || place == Place::floor)
        return;
    if (phase == Phase::point) {
        // The original stake stays on the line until point or seven.
        if (input == Action::first || input == Action::back || input == Action::second) {
            autoRoll = input != Action::first;
            roll();
        }
        return;
    }
    if (phase == Phase::player) {
        // Leaving a live hand stands. The result remains until dismissed.
        if (input == Action::back || input == Action::second) {
            wait(Phase::dealer, 55);
            cue = Cue::card;
        } else if (input == Action::first || (input == Action::third && can_double())) {
            if (input == Action::third) {
                chips -= wager;
                wager *= 2;
            }
            draw(player);
            if (total(player) > 21)
                settle(0, "You bust");
            else if (total(player) == 21 || input == Action::third)
                wait(Phase::dealer, 55);
        }
        return;
    }
    if (input == Action::back) {
        leave();
        return;
    }
    if (place >= Place::tycoon) {
        if (input == Action::first) {
            if (++line == 3)
                leave();
            else
                cue = Cue::click;
        }
        return;
    }
    if (place == Place::lift) {
        if (input == Action::first)
            leave();
        return;
    }
    if (place == Place::credit) {
        if (input == Action::first)
            borrow();
        else if ((input == Action::second || input == Action::third) && payable()) {
            int payment = input == Action::second ? std::min(100, payable()) : payable();
            chips -= payment;
            debt -= payment;
            stake = std::max(10, std::min(stake, bet_limit()));
            quip = debt ? "One of the guys just blinked. That's progress."
                        : "Paid in full. You are now invisible to management.";
            cue = Cue::stamp;
        }
        return;
    }
    if (place == Place::bar) {
        if (input == Action::first && buzz + 1 < luck.size()) {
            constexpr std::array specials{"The Trust Fund. A small loan of one million limes.",
                                          "Peak luck. The next glass comes with a margin call.",
                                          "You just tipped your own reflection.",
                                          "Cut off. You tried to split a ten at the ATM."};
            quip = specials[buzz++];
            ++drinks;
            roundsLeft = 2;
        } else if (input == Action::second) {
            buzz = roundsLeft = 0;
            quip = "An hour passes. Even the ice has a resort fee.";
        } else
            return;
        cue = Cue::stamp;
        return;
    }
    if (place == Place::club) {
        if (input != Action::first)
            return;
        if (stamps == all_stamps && !vip) {
            vip = true;
        } else {
            leave();
            return;
        }
        cue = Cue::stamp;
        return;
    }
    if (chips < 10) {
        if (input == Action::second)
            borrow();
        else if (input == Action::first) {
            chips += 100;
            ++bailouts;
            phase = Phase::ready;
            quip = "100 chips courtesy of the Bank of Mom. She says call.";
            cue = Cue::stamp;
        }
        return;
    }
    if (input == Action::lower || input == Action::higher) {
        stake = std::clamp(stake + (input == Action::lower ? -10 : 10), 10, bet_limit());
        cue = Cue::click;
    } else if (input == Action::first || place == Place::roulette ||
               (place == Place::craps && input == Action::second))
        start(static_cast<int>(input) - static_cast<int>(Action::first));
}
} // namespace casino
