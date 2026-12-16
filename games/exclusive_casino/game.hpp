#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace casino {
enum class Place {
    floor,
    slots,
    blackjack,
    roulette,
    craps,
    bar,
    club,
    lift,
    credit,
    tycoon,
    influencer,
    valet
};
inline constexpr std::array game_names{"Slots", "Blackjack", "Roulette", "Craps"};
inline constexpr unsigned all_stamps = (1U << game_names.size()) - 1U;
enum class Phase { ready, spin, deal, player, dealer, rolling, point, result };
enum class Action { none, back, first, second, third, lower, higher };
enum class Cue : std::uint16_t {
    silent,
    click,
    reel,
    wheel,
    card,
    win,
    loss,
    push,
    stamp,
    dice,
    bell,
    swish,
    thump
};
enum class LineResult { keepRolling, win, lose, push };
// Signed chance of keeping the better (+) or worse (-) of two legal draws.
inline constexpr std::array luck{0, 20, 45, -55, -90};
inline constexpr std::array buzzNames{"Sober", "Buzzed", "Feeling lucky", "Too drunk", "Last call"};
LineResult line_result(int point, int sum, bool dontPass);
using Hand = std::vector<int>;
int total(const Hand &hand);
int multiplier(std::array<int, 3> reels);
inline constexpr std::array wheel{0,  32, 15, 19, 4,  21, 2,  25, 17, 34, 6, 27, 13,
                                  36, 11, 30, 8,  23, 10, 5,  24, 16, 33, 1, 20, 14,
                                  31, 9,  22, 18, 29, 7,  28, 12, 35, 3,  26};
inline constexpr std::array colors{"Red", "Black", "Zero"};
constexpr int pocket_color(int index) {
    return index == 0 ? 2 : (index + 1) % 2;
}

// All amounts are fictional chips. A stake moves out of the wallet exactly
// once, and only a completed round can return it or issue a club stamp.
struct Game {
    explicit Game(unsigned seed) : random(seed) {}
    Place place{Place::floor};
    Phase phase{};
    std::int64_t chips{200};
    static constexpr int creditLimit = 500;
    int debt{};
    int available_credit() const;
    int payable() const;
    int stake{10}, wager{}, net{}, timer{}, duration{}, choice{}, pocket{};
    unsigned stamps{}, rounds{}, drinks{}, bailouts{};
    unsigned buzz{}, roundsLeft{};
    unsigned line{};
    bool vip{};
    std::string result, quip;
    std::array<int, 3> reels{0, 1, 2};
    std::array<int, 2> dice{3, 4};
    int point{};
    bool autoRoll{};
    Hand player, dealer;
    Cue cue{};
    bool busy() const;
    bool can_double() const;
    int bet_limit() const;
    void visit(Place destination);
    void step(Action input);

  private:
    std::mt19937 random;
    std::array<int, 52> deck{};
    int next{};
    void draw(Hand &hand);
    void start(int selection);
    void roll();
    void wait(Phase state, int ticks);
    void settle(int returned, std::string message);
    void advance();
    void leave();
    void borrow();
};
} // namespace casino
