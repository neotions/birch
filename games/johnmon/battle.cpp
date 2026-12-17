#include "game.hpp"

namespace johnmon {
void Game::startFight() {
    auto &j = journey;
    const bool rival = !j.cleared;
    const bool practice = j.pos.area == Area::training;
    auto cycle = [&](const auto &pool, int slot) {
        int &index = j.visits[slot];
        const int id = pool[index];
        index = (index + 1) % int(pool.size());
        return id;
    };
    int id = 10;
    if (rival)
        id = (j.starter + 2) % 9 + 1;
    else if (!practice) {
        switch (j.pos.area) {
        case Area::forest:
            id = j.pos.x >= 17 && j.pos.y <= 3 ? 33 : cycle(forestPool, 0);
            break;
        case Area::trail:
            id = cycle(trailPool, 1);
            break;
        case Area::cave:
            id = cycle(cavePool, 2);
            break;
        default:
            id = 10 + j.encounter;
            j.encounter = (j.encounter + 3) % 10;
        }
    }
    const int floor = j.pos.area == Area::cave     ? 11
                      : j.pos.area == Area::trail  ? 9
                      : j.pos.area == Area::forest ? 7
                                                   : 2;
    const int level = rival ? 3 : practice ? 3 : std::max(floor, j.team.front().level - 2);
    battle = Fight{create(id, level), rival, practice};
    if (!practice)
        j.seen.set(id);
    screen = Page::battle;
    text = practice ? "Coach: Try a + move. Practice restores HP and costs nothing."
                    : std::string(rival ? "Alex sends out " : "Wild encounter: ") +
                          species(id).name + "!";
}
void Game::finish(std::string result, int xp) {
    if (battle->practice) {
        journey.heal();
        xp = 0;
        result = "Practice complete. Team restored. No XP or coins.";
    } else if (xp == 10) {
        journey.coins = std::min(maxCoins, journey.coins + 10);
        result += "   +10 coins";
    }
    auto &lead = journey.team.front();
    if (xp && lead.level < levelCap) {
        const int before = lead.id;
        lead.gain(xp);
        result += "   +" + std::to_string(xp) + " XP";
        if (before != lead.id) {
            journey.seen.set(lead.id);
            journey.caught.set(lead.id);
            result += "   Evolved into " + std::string(lead.kind().name) + "!";
        }
    }
    text = std::move(result);
    battle.reset();
    screen = Page::result;
}
void Game::battleInput(Key key) {
    auto &f = *battle;
    auto &j = journey;
    if (key == Key::bag) {
        if (f.practice) {
            text = "Save your supplies for the trail.";
            return;
        }
        screen = Page::bag;
        cursor = 0;
        text.clear();
        return;
    }
    if (key == Key::party) {
        screen = Page::party;
        cursor = 0;
        text.clear();
        return;
    }
    if (key == Key::run) {
        if (f.rival)
            text = "Finish Alex's challenge first.";
        else
            finish("You escaped into the meadow.", 0);
        return;
    }
    if (key == Key::catchMon) {
        if (f.rival || f.practice) {
            text = "Only wild JohnMon can be caught.";
            return;
        }
        if (!j.devices) {
            text = "No devices. Run and refill for free at the Center.";
            return;
        }
        if (int(j.team.size()) >= teamLimit) {
            text = "Party and reserve are full.";
            return;
        }
        --j.devices;
        f.effect = Effect::device;
        f.frames = 36;
        text = "Casting a capture prism...";
        return;
    }
    if (key < Key::one || key > Key::four)
        return;
    const auto &lead = j.team.front();
    f.pendingPlayer = int(key) - int(Key::one);
    f.pendingEnemy = f.rival ? 0 : int(j.roll(4));
    f.playerFirst = lead.kind().speed + lead.level >= f.enemy.kind().speed + f.enemy.level;
    resolve();
}
// Resolve at most one strike per animation boundary; a knockout cancels retaliation.
void Game::resolve() {
    auto &j = journey;
    auto &f = *battle;
    if (f.effect == Effect::device) {
        if (f.enemy.hp * 2 <= f.enemy.maxHp() || j.roll(100) < 55) {
            j.collect(f.enemy);
            finish(std::string("Caught ") + f.enemy.kind().name +
                       (int(j.team.size()) > partySize ? "! Sent to reserve." : "!"),
                   5);
            return;
        }
        f.pendingEnemy = int(j.roll(4));
    }
    auto &lead = j.team.front();
    if (f.enemy.hp == 0) {
        if (f.rival)
            j.cleared = true;
        finish(f.rival ? "Alex: Nice win! See you on Route 1." : "Wild JohnMon defeated!", 10);
        return;
    }
    if (lead.hp == 0) {
        auto end = j.team.begin() + std::min(int(j.team.size()), partySize);
        auto it = std::find_if(j.team.begin(), end, [](const Mon &m) { return m.hp > 0; });
        if (it == end) {
            j.heal();
            if (!f.rival && !f.practice)
                j.pos = {Area::center, 10, 6};
            finish(f.rival ? "Alex wins. Healed! Talk to Rowan to retry."
                           : "You fainted. The Center restored your party.",
                   0);
            return;
        }
        std::swap(lead, *it);
        f.pendingPlayer = -1;
        text = std::string("Your lead fainted. Go, ") + lead.kind().name + "!";
    }
    const bool missed = f.effect == Effect::device;
    f.effect = Effect::none;
    if (f.pendingPlayer < 0 && f.pendingEnemy < 0)
        return;
    const bool player = f.pendingEnemy < 0 || (f.pendingPlayer >= 0 && f.playerFirst);
    const auto &attacker = player ? lead : f.enemy;
    auto &target = player ? f.enemy : lead;
    int &index = player ? f.pendingPlayer : f.pendingEnemy;
    const Move &move = attacker.move(index);
    index = -1;
    const int hit = std::min(target.hp, damage(attacker, target, move));
    target.hp -= hit;
    const int power = chart[int(move.type)][int(target.kind().type)];
    text = std::string(missed ? "Broke free!   " : "") + attacker.kind().name + " used " +
           move.name + "   -" + std::to_string(hit) +
           (power > 0   ? "   Strong!"
            : power < 0 ? "   Resisted"
                        : "");
    f.effect = player ? Effect::enemyHit : Effect::playerHit;
    f.frames = 30;
}
} // namespace johnmon
