#include "ui.hpp"
#include "brawl.hpp"
#include <algorithm>
#include <cmath>

namespace casino {
namespace {
using birch::Color;
constexpr Color ink{.052F, .042F, .1F}, shade{.11F, .086F, .16F}, gold{1, .78F, .42F},
    muted{.77F, .72F, .78F}, paper{1, .961F, .873F}, teal{.21F, .94F, .82F}, pink{1, .35F, .54F},
    red{.84F, .1F, .25F}, baize{.025F, .265F, .233F}, black{.061F, .051F, .095F};
struct Canvas {
    birch::DrawList &out;
    float mouseX, mouseY;
    Action hovered{};
    void rect(float x, float y, float w, float h, Color color) {
        out.rect(x - w * .5F, y - h * .5F, w, h, color);
    }
    void label(float x, float y, const std::string &str, float size, Color color,
               float maxWidth = 790) {
        const float width = out.text_width(str, size / 8);
        const float scale = width > maxWidth ? maxWidth / width : 1.F;
        out.text(x - width * .5F * scale, y - size * .55F * scale, str, size * scale / 8, color);
    }
    void tri(Vec3 a, Vec3 b, Vec3 c, Color color) {
        for (auto p : {a, b, c})
            out.vertices.push_back({p, {0, 0, 1}, color});
    }
    void disc(float x, float y, float r, Color color, int n = 32, float angle = 0) {
        for (int i = 0; i < n; ++i) {
            auto p = [&](int j) {
                float a = angle + j * tau / n;
                return Vec3{x + r * std::cos(a), y + r * std::sin(a), 0};
            };
            tri({x, y, 0}, p(i), p(i + 1), color);
        }
    }
    void diamond(float x, float y, float r, Color color) {
        disc(x, y, r, color, 4);
    }
    void chip(float x, float y, float r, Color color) {
        disc(x, y, r, color);
        for (int i = 0; i < 8; ++i)
            disc(x + .823F * r * std::cos(pi * i / 4), y + .823F * r * std::sin(pi * i / 4),
                 r * .18F, ink, 4, pi / 4);
        disc(x, y, r * .63F, ink);
        diamond(x, y, r * .43F, color);
    }
    void ticket(float x, float y, float w, float h, float corner, Color color) {
        rect(x, y, w - 2 * corner, h, color);
        rect(x, y - corner * .5F, w, h - corner, color);
        for (float side : {-1.F, 1.F}) {
            float l = x + side * w * .5F;
            tri({l, y + h * .5F - corner, 0}, {l - side * corner, y + h * .5F, 0},
                {l - side * corner, y + h * .5F - corner, 0}, color);
        }
    }
    void button(float x, float y, float w, Action action, const std::string &str,
                Color color = gold) {
        bool over = std::abs(mouseX - x) < w * .5F && std::abs(mouseY - y) < 25;
        if (over)
            hovered = action;
        ticket(x, y, w, 50, 8, over ? paper : color);
        label(x, y, str, 21, ink, w - 15);
    }
    void suit(float x, float y, float r, int type) {
        const auto color = type < 2 ? red : ink;
        if (type == 0) {
            diamond(x, y, r, color);
            return;
        }
        if (type == 3) {
            disc(x, y - r * .48F, r * .47F, color);
            for (float s : {-1.F, 1.F})
                disc(x + s * r * .46F, y + .12F * r, r * .45F, color);
        } else {
            float sign = type == 1 ? 1.F : -1.F;
            tri({x - r * .93F, y - sign * .19F * r, 0}, {x + r * .93F, y - sign * .19F * r, 0},
                {x, y + sign * r, 0}, color);
            for (float s : {-1.F, 1.F})
                disc(x + s * r * .437F, y - sign * .31F * r, r * .51F, color);
        }
        if (type > 1)
            tri({x, y, 0}, {x - r * .39F, y + r, 0}, {x + r * .39F, y + r, 0}, color);
    }
    void card(float x, float y, int value, bool hidden = false) {
        ticket(x, y + 4, 72, 99, 6, ink);
        ticket(x, y, 72, 99, 6, paper);
        if (hidden) {
            rect(x, y, 64, 91, red);
            for (int j = -2; j <= 2; ++j)
                for (int i = -1; i <= 1; ++i)
                    diamond(x + 18 * i, y + 16 * j, 5, gold);
        } else {
            constexpr std::array ranks{"A", "2", "3",  "4", "5", "6", "7",
                                       "8", "9", "10", "J", "Q", "K"};
            label(x - 20, y - 31, ranks[value % 13], 22, value / 13 < 2 ? red : ink);
            suit(x, y + 6, 19, value / 13);
            suit(x + 22, y + 33, 7, value / 13);
        }
    }
};

void reel(Canvas &c, float x, int symbol) {
    constexpr float y = -68;
    c.ticket(x, y, 179, 178, 10, gold);
    c.ticket(x, y, 173, 172, 8, paper);
    if (symbol == 0) {
        c.label(x, y, "7", 144, red);
        c.rect(x - 5, y + 4, 48, 8, red);
    } else if (symbol <= 3)
        c.suit(x, y, 52, symbol - 1);
    else if (symbol == 4) {
        c.disc(x, y + 5, 53, ink);
        c.chip(x, y, 53, gold);
    } else {
        for (float s : {-1.F, 1.F}) {
            c.tri({x + s * 27, y + 19, 0}, {x + 12, y - 49, 0}, {x + 17, y - 45, 0}, baize);
            c.disc(x + s * 27, y + 20, 28, red);
            c.disc(x + s * 27 - 8, y + 12, 7, pink);
        }
        c.tri({x + 13, y - 44, 0}, {x - 28, y - 50, 0}, {x - 7, y - 26, 0}, baize);
    }
}
void slots(Canvas &c, const Game &g) {
    c.ticket(0, -68, 640, 233, 15, shade);
    for (int i = -7; i <= 7; ++i)
        for (float s : {-1.F, 1.F})
            c.disc(i * 40.F, -68 + s * 103, 4, i % 2 ? gold : pink, 10);
    for (int i = 0; i < 3; ++i) {
        const int remaining = g.timer - (2 - i) * 48;
        const int symbol =
            g.phase == Phase::spin && remaining > 0 ? (remaining / 6 + 3 * i) % 6 : g.reels[i];
        reel(c, (i - 1) * 198.F, symbol);
    }
    c.label(0, 76, "Pair  1x      /      Two 7s  3x      /      Triple  12x      /      777  24x",
            19, gold);
}
void blackjack(Canvas &c, const Game &g) {
    c.ticket(0, -65, 722, 262, 14, baize);
    auto hand = [&](const Hand &cards, float y, bool dealer) {
        const bool hidden = dealer && (g.phase == Phase::player || g.phase == Phase::deal);
        const bool sample = cards.empty() && g.phase == Phase::ready;
        c.label(-260, y - 18, dealer ? "DEALER" : "YOU", 18, paper);
        c.label(-260, y + 16,
                cards.empty() ? "-" : std::to_string(hidden ? total({cards[0]}) : total(cards)), 30,
                gold);
        if (sample) {
            c.card(32, y, dealer ? 8 : 0);
            c.card(114, y, 38, dealer);
        }
        const int count = static_cast<int>(cards.size());
        const float stride = std::min(82.F, 438.F / std::max(count - 1, 1));
        for (int i = 0; i < count; ++i)
            c.card(73 + (i - (count - 1) * .5F) * stride, y, cards[i], hidden && i == 1);
    };
    hand(g.dealer, -127, true);
    hand(g.player, -4, false);
    c.label(0, 87,
            "Blackjack pays 3 to 2    /    Dealer stands on all 17s    /    Ace counts as 1 or 11",
            18, muted);
}
void roulette(Canvas &c, const Game &g) {
    constexpr float x = -164, y = -54;
    const bool rolling = g.phase == Phase::spin, ready = g.phase == Phase::ready;
    const float remain = rolling ? float(g.timer) / g.duration : 0;
    const float offset = ready ? 0 : (1 - remain * remain) * (tau * 3 - g.pocket * tau / 37);
    c.disc(x, y, 146, gold, 96);
    c.disc(x, y, 141, ink, 96);
    auto polar = [&](float a, float r) {
        return Vec3{x + r * std::sin(a), y - r * std::cos(a), 0};
    };
    for (int i = 0; i < 37; ++i) {
        const float angle = offset + i * tau / 37;
        c.tri({x, y, 0}, polar(angle + .079F, 135), polar(angle - .079F, 135),
              i == 0  ? baize
              : i % 2 ? red
                      : shade);
        const auto pt = polar(angle, 117);
        c.label(pt.x, pt.y, std::to_string(wheel[i]), 14, paper);
    }
    c.disc(x, y, 96, gold, 80);
    c.disc(x, y, 93, ink, 80);
    c.disc(x, y, 73, shade, 64);
    c.disc(x, y, 63, ink, 64);
    c.chip(x, y, 43, gold);
    if (!ready) {
        auto point = polar(2 * tau * remain * remain, 84);
        c.disc(point.x, point.y, 8, paper);
    }
    c.tri({x - 10, y - 150, 0}, {x + 10, y - 150, 0}, {x, y - 132, 0}, paper);
    c.label(142, -136, "SINGLE ZERO", 17, gold);
    c.label(142, -85,
            ready     ? "Pick a pocket"
            : rolling ? std::string(colors[g.choice]) + " bet"
                      : std::to_string(wheel[g.pocket]),
            ready ? 31.F : 43.F, paper);
    c.label(142, -19, "Red or black pays 1 to 1", 21, muted);
    c.label(142, 13, "Zero pays 35 to 1", 21, muted);
    c.label(142, 57, "All bets lose to the rent.", 18, pink);
}
void dice_table(Canvas &c, const Game &g) {
    const bool rolling = g.phase == Phase::rolling;
    const float elapsed = rolling ? 1 - g.timer / 96.F : 1;
    c.ticket(0, -65, 720, 247, 14, baize);
    constexpr std::array numbers{4, 5, 6, 8, 9, 10};
    for (int i = 0; i < 6; ++i) {
        const float x = (i - 2.5F) * 99;
        const bool active = numbers[i] == g.point;
        c.rect(x, -156, 95, 41, active ? gold : ink);
        c.label(x, -156, std::to_string(numbers[i]), 23, active ? ink : paper);
    }
    for (int i = 0; i < 2; ++i) {
        const float side = i == 0 ? -1.F : 1.F;
        const float x = side * (68 + 111 * (1 - elapsed));
        const float bounce = std::abs(std::sin(elapsed * pi * (3 + i))) * (1 - elapsed) * 33;
        const float y = -46 - bounce;
        c.ticket(x, -39, 98, 97, 11, ink);
        c.ticket(x, y, 98, 97, 11, red);
        c.rect(x, y - 43, 79, 3, pink);
        const int face = rolling ? (g.timer / 6 + i * 3) % 6 + 1 : g.dice[i];
        if (face % 2)
            c.disc(x, y, 8, paper);
        for (float s : {-1.F, 1.F}) {
            if (face >= 2)
                c.disc(x + s * 27, y - s * 27, 8, paper);
            if (face >= 4)
                c.disc(x + s * 27, y + s * 27, 8, paper);
            if (face == 6)
                c.disc(x + s * 27, y, 8, paper);
        }
    }
    c.label(-239, -72, "POINT", 17, gold);
    c.label(-239, -29, g.point ? std::to_string(g.point) : "OFF", 31, paper);
    c.label(239, -72, "ROLL", 17, gold);
    c.label(239, -29,
            rolling || g.phase == Phase::ready ? "-" : std::to_string(g.dice[0] + g.dice[1]), 31,
            paper);
    c.label(0, 33,
            g.phase == Phase::ready ? "COME-OUT ROLL"
            : g.choice              ? "DON'T PASS"
                                    : "PASS LINE",
            20, paper);
    c.label(0, 85,
            "Pass wins on 7 or 11, loses on 2, 3 or 12. Don't Pass reverses it, except 12 pushes.",
            18, muted);
}
void play(Canvas &c, const Game &g) {
    const bool cards = g.place == Place::blackjack;
    const bool wheelBet = g.place == Place::roulette;
    const bool craps = g.place == Place::craps;
    const bool point = g.phase == Phase::point;
    if (cards)
        blackjack(c, g);
    else if (craps)
        dice_table(c, g);
    else if (wheelBet)
        roulette(c, g);
    else
        slots(c, g);
    const bool hand = g.phase == Phase::player, locked = hand || g.busy() || point;
    const bool broke = g.chips < 10 && !locked;
    if (g.phase == Phase::result) {
        auto delta =
            g.net == 0 ? "Even" : (g.net > 0 ? "+" : "") + std::to_string(g.net) + " chips";
        c.label(0, 128, g.result + "    /    " + delta, 26, g.net >= 0 ? teal : pink);
        c.label(0, 161, broke ? "Repay casino loans at House Credit beside the bar." : g.quip, 19,
                muted);
    } else if (craps) {
        const std::string target = std::to_string(g.point);
        c.label(0, 128,
                g.busy() ? "Rolling..."
                : point  ? (g.choice ? "Roll 7 before " + target : "Roll " + target + " before 7")
                         : "Pick a line. Both pay even money.",
                24, paper);
        c.label(0, 160,
                point ? "Your bet stays on the table. Other numbers roll again."
                      : "Any other come-out total sets the point.",
                18, muted);
    } else {
        const auto line = g.busy()   ? (cards ? "Dealing..." : "Spinning...")
                          : hand     ? "Your move"
                          : cards    ? "Beat the dealer without going over 21."
                          : wheelBet ? "Choose a color or bet on zero."
                                     : "Match any two to keep your stake.";
        c.label(0, 128, line, 24, paper);
        c.label(0, 160,
                g.quip.empty() ? "House policy   /   No refunds, no clocks, no windows that open."
                               : g.quip,
                18, muted);
    }
    if (!broke) {
        c.label(0, 206,
                std::string(locked ? "In play     " : "Bet     ") +
                    std::to_string(locked ? g.wager : g.stake),
                24, gold);
        if (!locked) {
            if (g.stake > 10)
                c.button(-102, 206, 48, Action::lower, "-", muted);
            if (g.stake < g.bet_limit())
                c.button(102, 206, 48, Action::higher, "+", muted);
        }
    }
    if (g.busy())
        return;
    if (hand) {
        c.button(-215, 266, 190, Action::first, "1   Hit");
        c.button(0, 266, 190, Action::second, "2   Stand", teal);
        if (g.can_double())
            c.button(215, 266, 190, Action::third, "3   Double", pink);
        else
            c.label(215, 266, "Double locked", 18, muted);
        c.label(0, 316, "Esc   /   Stand", 17, muted);
        return;
    }
    if (broke) {
        c.button(-172, 265, 313, Action::first, "1   Call Mom for 100 chips", teal);
        if (g.available_credit())
            c.button(172, 265, 313, Action::second,
                     "2   Borrow " + std::to_string(g.available_credit()) + " chips", pink);
        else
            c.label(172, 265, "Credit limit reached", 20, muted);
    } else if (craps) {
        c.button(-145, 266, 260, Action::first, point ? "1   Roll again" : "1   Pass Line");
        c.button(145, 266, 260, Action::second, point ? "2   Auto-roll" : "2   Don't Pass", teal);
        if (point)
            c.label(0, 316, "Esc   /   Auto-roll to settle", 17, muted);
    } else if (wheelBet) {
        c.button(-215, 266, 192, Action::first, "1   Red", pink);
        c.button(0, 266, 192, Action::second, "2   Black", paper);
        c.button(215, 266, 192, Action::third, "3   Zero", teal);
    } else
        c.button(0, 266, 314, Action::first, cards ? "1   Deal" : "1   Spin");
}
std::string luck_label(unsigned level) {
    return std::string(buzzNames[level]) + "   /   Luck " + (luck[level] > 0 ? "+" : "") +
           std::to_string(luck[level]);
}
void warning(Canvas &c, float w, float h, unsigned level, float seconds) {
    // A perimeter of feathered red light. Keep the centre clear for card faces.
    const float amount = level == 4 ? .62F : .37F;
    const float pulse = amount * (.86F + .14F * std::sin(seconds * 2.4F));
    const float depth = std::min(w, h) * (.11F + amount * .13F);
    for (float side : {-1.F, 1.F}) {
        for (bool vertical : {true, false}) {
            for (int i : {0, 1, 2, 2, 1, 3}) {
                const bool inner = i >= 2;
                const float along = (i % 2 == 0 ? -.5F : .5F);
                const float edge = side * ((vertical ? w : h) * .5F - (inner ? depth : 0.F));
                const Vec3 point = vertical ? Vec3{edge, h * along, 0} : Vec3{w * along, edge, 0};
                c.out.vertices.push_back(
                    {point, {0, 0, 1}, {.96F, .03F, .19F, inner ? 0.F : pulse}});
            }
        }
    }
}
void other(Canvas &c, const Game &g) {
    if (g.place == Place::credit) {
        c.label(0, -163, "CASINO GOONS    /    CREDIT DEPARTMENT", 19, gold);
        c.label(0, -97,
                std::to_string(g.debt) + "   /   " + std::to_string(Game::creditLimit) + " owed",
                34, g.debt ? pink : teal);
        c.rect(0, -50, 544, 13, shade);
        float width = 544.F * g.debt / Game::creditLimit;
        if (width > 0)
            c.rect((width - 544.F) * .5F, -50, width, 13, pink);
        c.label(0, 2, "Zero interest. Increasingly personal attention.", 24, paper);
        c.label(0, 43, "The more chips you owe, the longer the Casino Goons watch you.", 19, muted,
                712);
        c.label(0, 111,
                g.quip.empty() ? "No credit check. We already checked your pockets." : g.quip, 21,
                gold, 716);
        if (g.available_credit())
            c.button(-237, 216, 217, Action::first,
                     "1   Borrow " + std::to_string(g.available_credit()), pink);
        else
            c.label(-237, 216, "At limit", 21, muted);
        if (g.payable()) {
            c.button(0, 216, 217, Action::second,
                     "2   Repay " + std::to_string(std::min(100, g.payable())), teal);
            if (g.payable() > 100)
                c.button(237, 216, 217, Action::third, "3   Repay " + std::to_string(g.payable()),
                         gold);
        } else
            c.label(103, 216, g.debt ? "No chips to repay" : "Nothing to repay", 20, muted);
    } else if (g.place == Place::bar) {
        const Color accent = g.buzz > 2 ? pink : teal;
        c.tri({-100, -169, 0}, {100, -169, 0}, {0, -61, 0}, accent);
        c.tri({-79, -156, 0}, {79, -156, 0}, {0, -70, 0}, g.buzz > 2 ? red : baize);
        c.disc(33, -134, 15, gold);
        c.rect(0, -31, 7, 68, accent);
        c.rect(0, 3, 86, 6, accent);
        c.label(0, 48, luck_label(g.buzz), 25, accent);
        c.label(0, 92,
                g.quip.empty() ? "Free cocktails. Third one's on your credit report." : g.quip, 22,
                paper, 720);
        c.label(0, 134,
                "Drinks 1 and 2 boost luck. Drink 3 tanks it. One level fades every 2 rounds.", 19,
                muted, 745);
        if (g.buzz + 1 < luck.size()) {
            const int next = luck[g.buzz + 1];
            c.button(-158, 222, 355, Action::first,
                     std::string("1   Cocktail   /   Luck ") + (next > 0 ? "+" : "") +
                         std::to_string(next),
                     next < 0 ? pink : gold);
        } else
            c.label(-158, 222, "Bar tab frozen", 22, pink);
        c.button(193, 222, 287, Action::second, "2   Rest until sober", teal);
    } else if (g.place == Place::club) {
        for (unsigned i = 0; i < game_names.size(); ++i) {
            bool earned = (g.stamps & (1U << i)) != 0;
            float x = (i - 1.5F) * 177.F;
            c.chip(x, -99, 51, earned ? gold : shade);
            c.label(x, -14, game_names[i], 22, earned ? gold : muted);
        }
        c.label(0, 69,
                g.vip                    ? "VERY IMPORTANT PAYER"
                : g.stamps == all_stamps ? "Management has lowered its standards."
                                         : "Finish one round of each game.",
                28, gold);
        c.label(0, 115,
                g.vip ? "Your benefit is a sign on the rope, visible from either side."
                      : "Winning is optional. Participation is billable.",
                21, paper);
        c.button(0, 219, 337, Action::first,
                 g.stamps == all_stamps && !g.vip ? "1   Claim VIP status"
                                                  : "1   Back to the floor");
    } else {
        c.label(0, -156, "GUEST RECEIPT    /    FLOOR 88", 24, gold);
        c.label(0, -109, "Rounds played        " + std::to_string(g.rounds), 22, paper);
        c.label(0, -73, "Family bailouts        " + std::to_string(g.bailouts), 22, paper);
        c.label(0, -37, "Chips remaining        " + std::to_string(g.chips), 22, paper);
        c.label(0, -1, "House debt        " + std::to_string(g.debt), 22, g.debt ? pink : paper);
        c.rect(0, 48, 393, 1, gold);
        c.label(0, 87, "Cash value        $0.00", 29, teal);
        c.label(0, 141,
                g.debt ? "The Casino Goons will miss you. Mostly the " + std::to_string(g.debt) +
                             " chips."
                       : "Your parking has expired. Your membership never will.",
                21, muted);
        c.button(-153, 230, 277, Action::first, "1   Back to the floor");
        c.button(153, 230, 277, Action::second, "2   End the night", pink);
    }
}
void badge(Canvas &c, float rightEdge, float top, const Game &g) {
    float x = rightEdge - 136;
    c.ticket(x, top + 32, 240, 62, 10, {.05F, .035F, .09F, .93F});
    for (unsigned i = 0; i < game_names.size(); ++i)
        c.diamond(x - 99 + 23.F * i, top + 32, 8,
                  (g.stamps & (1U << i)) ? gold : Color{.35F, .3F, .4F});
    c.label(x + 47, top + 32,
            g.vip                    ? "VIP MEMBER"
            : g.stamps == all_stamps ? "CLAIM VIP"
                                     : "VIP PASS",
            18, gold);
}
void confrontation(Canvas &c, const Brawl &f, float y) {
    if (f.active()) {
        c.ticket(0, y, 818, 125, 10, ink);
        auto meter = [&](float x, const std::string &name, float value, Color color) {
            c.label(x, y - 37, name, 18, color);
            c.rect(x, y - 14, 231, 9, shade);
            c.rect(x - 115.5F + 115.5F * value, y - 14, 231 * value, 9, color);
        };
        meter(-265, "YOU", f.player_health() / 19.36F, teal);
        meter(0, "STAMINA   " + std::to_string(f.stamina()), f.stamina() / 100.F, gold);
        meter(265, "BRYCE   /   BOYFRIEND", f.rival_health() / 27.F, pink);
        const bool loading = f.state == Brawl::State::windup;
        c.label(0, y + 13,
                loading ? "He's winding up!   Move out of reach."
                : f.hit ? "Good hit!"
                        : "Face Bryce or leave the window lounge",
                19, loading ? pink : paper);
        c.label(0, y + 41,
                std::string("1   Punch        /        2   Special ") +
                    (f.ready() ? "ready" : "unavailable") + "        /        Shift   Run",
                17, muted);
        if (f.hit > 0) {
            for (float x : {-1.F, 1.F})
                for (float d : {-1.F, 1.F})
                    c.diamond(11 * x, 11 * d, 4, gold);
        }
    } else if (f.speech) {
        const auto text =
            f.outcome == Brawl::End::won    ? "Lana    /    That's my third boyfriend this quarter."
            : f.outcome == Brawl::End::lost ? "Bryce    /    Bro, I teach confidence on a yacht."
                                            : "Bryce    /    Yeah, go diversify your portfolio!";
        c.ticket(0, y, 730, 63, 8, ink);
        c.label(0, y, text, 22, gold, 680);
    } else {
        c.ticket(0, y, 728, 103, 9, ink);
        c.label(0, y - 28, "Lana    /    Bryce, this guy's watching me in landscape.", 21, paper,
                680);
        c.label(0, y + 4, "Look away before her boyfriend loses it", 19, pink);
        const float progress =
            float(f.stare - Brawl::warningAt) / (Brawl::stareLimit - Brawl::warningAt);
        c.rect(0, y + 31, 626, 8, shade);
        c.rect(-313.F + 313 * progress, y + 31, 626 * progress, 8, pink);
    }
}
void conversation(Canvas &c, const Game &g, float y) {
    constexpr std::array speakers{"CHIP   /   Property developer", "BRANDI   /   Lifestyle coach",
                                  "DENNIS   /   Valet"};
    constexpr const char *lines[][3] = {
        {"See that dark tower? I built 400 homes in there.",
         "Nobody lives there. They're investment properties.",
         "We do have one tenant. He turns the lights on for the brochure."},
        {"Could you look a little poorer? You're in the back of my shot.",
         "I'm filming a day in the life of someone who retired at 23.",
         "It's my fourth shift today."},
        {"Big night. Somebody tipped me a whole car.",
         "Well, technically he handed me the keys and a five.",
         "But the ticket says we accept no responsibility."}};
    const auto who = static_cast<unsigned>(g.place) - static_cast<unsigned>(Place::tycoon);
    c.ticket(0, y, 890, 184, 12, ink);
    c.label(0, y - 56, speakers[who], 21, gold);
    c.label(0, y - 9, lines[who][g.line], 26, paper, 825);
    c.button(0, y + 49, 225, Action::first, g.line == 2 ? "E   Goodbye" : "E   Continue");
}
} // namespace
Action interface_view(birch::DrawList &ui, const Game &g, const Input &input, Place nearby,
                      int width, int height, float seconds, const Brawl *fight) {
    if (input.photo && g.place == Place::floor)
        return Action::none;
    const float scale = std::max(.01F, std::min(width / 1050.F, height / 825.F));
    float w = width / scale, h = height / scale;
    ui.text_style = birch::DrawList::TextStyle::modern;
    Canvas c{ui, input.x / scale - w * .5F, input.y / scale - h * .5F};
    const bool modal = g.place != Place::floor;
    if (modal && g.place < Place::tycoon)
        c.rect(0, 0, w, h, {.015F, .009F, .055F, .64F});
    const float top = 20 - h * .5F;
    if (g.buzz > 2)
        warning(c, w, h, g.buzz, seconds);
    if (g.buzz) {
        const Color color = g.buzz > 2 ? pink : g.buzz == 2 ? gold : teal;
        c.ticket(0, top + 32, 416, 62, 10, ink);
        for (unsigned i = 0; i < 4; ++i)
            c.rect(-183 + 13.F * i, top + 32, 8, 30, i < g.buzz ? color : shade);
        c.label(29, top + 23, luck_label(g.buzz), 19, color, 318);
        c.label(29, top + 45,
                std::to_string(g.roundsLeft) + (g.roundsLeft == 1 ? " round" : " rounds") +
                    " until level drops",
                14, paper);
    }
    if (!input.stats.empty()) {
        c.ticket(0, h * .5F - 18, 490, 29, 4, ink);
        c.label(0, h * .5F - 18, input.stats, 16, muted, 467);
    }
    float wallet = g.debt ? 268.F : 188.F;
    c.ticket(20 + wallet * .5F - w * .5F, top + 32, wallet, 62, 10, {.05F, .035F, .09F, .93F});
    c.chip(53 - w * .5F, top + 32, 20, gold);
    c.label((g.debt ? 174.F : 133.F) - w * .5F, top + (g.debt ? 21 : 31),
            std::to_string(g.chips) + " chips", 22, paper, g.debt ? 190.F : 114.F);
    if (g.debt)
        c.label(174 - w * .5F, top + 46,
                "Debt " + std::to_string(g.debt) + "    /    " + std::to_string(input.watching) +
                    " watching",
                16, pink, 194);
    badge(c, w * .5F - 4, top, g);
    if (g.place >= Place::tycoon)
        conversation(c, g, h * .5F - 130);
    else if (modal) {
        c.ticket(0, 10, 832, 661, 22, gold);
        c.ticket(0, 10, 828, 657, 20, ink);
        for (float s : {-1.F, 1.F}) {
            c.rect(s * 220, -282, 243, 1, gold);
            c.diamond(s * 352, -282, 6, gold);
        }
        c.label(0, -281, "E X C L U S I V E", 17, gold);
        c.label(0, -236, name(g.place), 40, paper);
        if (g.place >= Place::bar)
            other(c, g);
        else
            play(c, g);
        if (!g.busy() && g.phase != Phase::player && g.phase != Phase::point) {
            const bool hover = std::abs(c.mouseX) < 112 && std::abs(c.mouseY - 315) < 19;
            if (hover)
                c.hovered = Action::back;
            c.label(0, 315, "Esc   /   Leave", 18, hover ? gold : muted);
        }
    } else {
        c.disc(0, 0, 3.8F, ink, 12);
        c.disc(0, 0, 2.4F, paper, 12);
        if (fight && fight->visible())
            confrontation(c, *fight, h * .5F - 108);
        else if (input.details && nearby != Place::floor) {
            c.ticket(0, h * .5F - 84, 350, 64, 9, ink);
            c.rect(-138, h * .5F - 84, 36, 36, gold);
            c.label(-138, h * .5F - 84, input.interact, 22, ink, 32);
            c.label(18, h * .5F - 84, name(nearby), 24, paper, 246);
        } else if (input.details && seconds >= 11 && seconds < 18 && g.stamps != all_stamps) {
            c.ticket(0, h * .5F - 65, 695, 46, 9, ink);
            c.label(0, h * .5F - 65,
                    "Need chips? House Credit is on the right, just before the bar.", 19, gold,
                    656);
        } else if (input.details && (seconds < 11 || (g.stamps == all_stamps && !g.vip))) {
            const std::string hint = g.stamps == all_stamps
                                         ? "Claim your membership at the VIP Lounge"
                                         : input.movement + "   Walk    /    " + input.sprint +
                                               "   Run    /    " + input.interact +
                                               "   Interact    /    Esc   Menu";
            c.ticket(0, h * .5F - 65, 625, 46, 9, {.05F, .035F, .09F, .88F});
            c.label(0, h * .5F - 65, hint, 19, paper, 585);
        }
    }
    for (auto &v : ui.vertices)
        v.position = v.position * scale + Vec3{width * .5F, height * .5F, 0};
    return c.hovered;
}
} // namespace casino
