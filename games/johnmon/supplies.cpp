#include "game.hpp"

namespace johnmon {
void Game::supplies(Key key) {
    auto &j = journey;
    const bool shop = screen == Page::shop;
    const int count = shop ? 3 : 2;
    if (key == Key::back || key == Key::bag) {
        screen = battle ? Page::battle : Page::field;
        text.clear();
        return;
    }
    if (key == Key::up || key == Key::left || key == Key::down || key == Key::right) {
        cursor = (cursor + (key == Key::up || key == Key::left ? count - 1 : 1)) % count;
        text.clear();
        return;
    }
    if (key != Key::confirm)
        return;
    if (shop) {
        const int price = cursor == 0 ? tonicPrice : cursor == 1 ? prismPrice : stonePrice;
        int &quantity = cursor == 0 ? j.tonics : cursor == 1 ? j.devices : j.stones;
        if (quantity >= (cursor == 1 ? maxDevices : maxTonics)) {
            text = "No space for another one.";
            return;
        }
        if (j.coins < price) {
            text = "Not enough coins. Win a wild battle to earn more.";
            return;
        }
        j.coins -= price;
        ++quantity;
        text = "Added to your bag.";
        return;
    }
    auto &lead = j.team.front();
    if (cursor == 0) {
        if (!j.tonics) {
            text = "Out of tonics. Visit the Market in West Square.";
            return;
        }
        if (lead.hp == lead.maxHp()) {
            text = "Your lead is already healthy.";
            return;
        }
        --j.tonics;
        lead.hp = std::min(lead.maxHp(), lead.hp + tonicHp);
        text = std::string(lead.kind().name) + " drank a tonic.";
    } else {
        if (battle) {
            text = "Use stones outside battle.";
            return;
        }
        if (lead.id != 25) {
            text = "Choose Zappit as your lead to use this stone.";
            return;
        }
        if (!j.stones) {
            text = "Buy a Thunder Stone at the Market.";
            return;
        }
        const int oldMax = lead.maxHp();
        lead.id = lead.kind().next;
        lead.hp += lead.maxHp() - oldMax;
        --j.stones;
        j.seen.set(lead.id);
        j.caught.set(lead.id);
        text = "Zappit evolved into Voltrix!";
        screen = Page::result;
        return;
    }
    screen = battle ? Page::battle : Page::field;
    if (battle) {
        battle->pendingEnemy = battle->rival ? 0 : int(j.roll(4));
        resolve();
    }
}
} // namespace johnmon
