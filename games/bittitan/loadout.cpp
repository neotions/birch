#include "loadout.hpp"
#include "../../app/world_menu.hpp"
#include "round_view.hpp"
#include "visuals.hpp"

#include <cstdio>

namespace bittitan {
namespace {
using birch::ui::hud_rounded_fill;
using birch::ui::ui_neutral;
constexpr Color paper{.96F, .95F, .93F, 1}, muted{.75F, .74F, .71F, 1}, amber{.93F, .77F, .52F, 1};
constexpr int confirm = 4, back = 5;
constexpr float rangeMeters = 120;
struct Rect {
    float x, y, w, h;
    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};
constexpr Rect sheet{0, 0, 752, 586}, selectBox{505, 65, 222, 37}, button{530, 529, 197, 40};
constexpr Rect graph{248, 265, 457, 76};
constexpr Rect rail(int i) {
    return {12, 68.F + i * 61.F, 186, 57};
}
constexpr Rect option(int i) {
    return {366, 143.F + i * 40.F, 356, 39};
}
struct Layout {
    float s, x, y;
    explicit Layout(const birch::Renderer &r)
        : s(std::min(r.width() / 814.F, r.height() / 628.F)), x((r.width() - sheet.w * s) / 2),
          y((r.height() - sheet.h * s) / 2) {}
};
struct Canvas : Layout {
    birch::DrawList &ui;
    Canvas(birch::DrawList &d, const birch::Renderer &r) : Layout(r), ui(d) {}
    void box(Rect rect, Color color, float radius = 0) const {
        hud_rounded_fill(ui, x + rect.x * s, y + rect.y * s, rect.w * s, rect.h * s, radius * s,
                         color);
    }
    void text(float left, float top, std::string_view value, float size, Color ink = paper,
              float align = 0, float limit = 480) const {
        const float font = std::min(size, limit / std::max(1.F, ui.text_width(value, 1.F))) * s;
        ui.text(x + left * s - align * ui.text_width(value, font), y + top * s, std::string(value),
                font, ink);
    }
    void rule(float y0) const {
        box({231, y0, 496, 1}, ui_neutral(1, .11F));
    }
};
std::span<const int> choices(int tab) {
    if (tab == 0)
        return PilotClass::primarySlots;
    if (tab == 1)
        return PilotClass::antiSlots;
    if (tab == 3)
        return PilotClass::ordnanceSlots;
    return {};
}
std::string number(float value) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.2f", value);
    std::string result(text);
    while (result.ends_with('0'))
        result.pop_back();
    if (result.ends_with('.'))
        result.pop_back();
    return result;
}
float damage(const Weapon &w, float meters) {
    return pilot_weapon_damage(w.id, w.damage, meters);
}
void draw_graph(const Canvas &c, const Weapon &w, const Weapon *base, int meters) {
    const auto bands = pilot_damage_bands(w.id);
    const float peak = std::max(damage(w, 0), base ? damage(*base, 0) : 0.F);
    const float ceiling = std::ceil(peak * 1.3F / 2) * 2;
    const auto px = [](float m) { return graph.x + m * graph.w / rangeMeters; };
    const auto py = [&](float amount) { return graph.y + graph.h * (1 - amount / ceiling); };
    c.rule(226);
    c.text(235, 237, "Damage per shot", 1.66F);
    const std::string comparison =
        base ? "    " + std::string(base->name) + "  " + number(damage(*base, float(meters))) : "";
    c.text(723, 237,
           std::to_string(meters) + " m     " + number(damage(w, float(meters))) + " damage" +
               comparison,
           1.55F, amber, 1, 307);
    for (float y : {0.F, ceiling * .5F, ceiling}) {
        c.box({graph.x, py(y), graph.w, 1}, ui_neutral(1, .13F));
        c.text(graph.x - 6, py(y) - 5, number(y), 1.30F, muted, 1);
    }
    for (int m = 0; m <= 120; m += 20) {
        if (m && std::ranges::any_of(bands,
                                     [&](auto b) { return std::abs(b.throughMeters - m) < 11.F; }))
            continue;
        c.text(px(float(m)), 348, std::to_string(m) + (m == 120 ? " m" : ""), 1.35F, muted, .5F);
    }
    const auto trace = [&](std::span<const DamageBand> profile, bool dashed) {
        float left = graph.x, previous = 0;
        for (auto band : profile) {
            const float right = px(std::min(rangeMeters, band.throughMeters)), y = py(band.damage);
            if (dashed) {
                for (float x = left; x < right; x += 9)
                    c.box({x, y, std::min(5.F, right - x), 1.5F}, muted);
                if (previous)
                    c.box({left, previous, 1, y - previous}, muted);
            } else {
                c.box({left, y, right - left, py(0) - y}, {amber.r, amber.g, amber.b, .09F});
                c.box({left, y - 1, right - left, 2}, amber);
                if (previous)
                    c.box({left - 1, previous - 1, 2, y - previous + 2}, amber);
                const auto label = number(band.damage);
                const float mid = (left + right) / 2;
                c.box({mid - 16, y - 16, 32, 14}, ui_neutral(.09F, .97F));
                c.text(mid, y - 15, label, 1.39F, amber, .5F);
                if (band.throughMeters < rangeMeters) {
                    for (float t = y + 4; t < py(0); t += 5)
                        c.box({right, t, 1, 2}, {amber.r, amber.g, amber.b, .48F});
                    c.text(right, 348, number(band.throughMeters), 1.35F, amber, .5F);
                }
            }
            if (band.throughMeters >= rangeMeters)
                break;
            left = right;
            previous = y;
        }
    };
    const float cursor = px(float(meters));
    for (float t = graph.y; t < py(0); t += 5)
        c.box({cursor, t, 1, 3}, ui_neutral(1, .44F));
    if (base)
        trace(pilot_damage_bands(base->id), true);
    trace(bands, false);
    const float dotY = py(damage(w, float(meters)));
    c.box({cursor - 5, dotY - 5, 10, 10}, ui_neutral(.09F, 1), 5);
    c.box({cursor - 3.5F, dotY - 3.5F, 7, 7}, amber, 3.5F);
}
std::string_view grenade_name(int slot) {
    if (slot == Loadout::empSlot)
        return empGrenade.name;
    return slot == Loadout::smokeSlot ? "Smoke grenade" : pilotGrenade.name;
}
void draw_options(const Canvas &c, int tab, int selected, int highlight) {
    const auto list = choices(tab);
    const float height = 42.F + 40.F * list.size();
    birch::app::menu_sheet(c.ui, c.x + 360 * c.s, c.y + 106 * c.s, 368 * c.s, height * c.s, c.s,
                           true);
    if (tab == 3) {
        c.text(396, 118, "Grenade", 1.48F, muted);
        c.text(708, 118, "Fuse", 1.48F, muted, 1);
    } else {
        c.text(396, 118, tab ? "Direct damage" : "Pilot damage", 1.48F, muted);
        c.text(639, 118, tab ? "Pilot" : "10 m", 1.48F, muted, 1);
        c.text(708, 118, tab ? "Titan" : "60 m", 1.48F, muted, 1);
    }
    for (int i = 0; i < int(list.size()); ++i) {
        const auto r = option(i);
        if (i == highlight || list[i] == selected)
            c.box(r, ui_neutral(1, i == highlight ? .17F : .07F), 5);
        if (list[i] == selected) {
            for (int j = 0; j < 12; ++j)
                c.box({374.F + j, r.y + 22.F - std::abs(j - 4), 2, 2}, paper);
        }
        if (tab == 3) {
            const int fuse = list[i] == Loadout::smokeSlot ? smokeFuseTicks : fragFuseTicks;
            c.text(396, r.y + 12, grenade_name(list[i]), 1.68F);
            c.text(708, r.y + 12, list[i] == Loadout::empSlot ? "Impact" : number(fuse * stepSeconds) + " s", 1.65F, paper, 1);
            continue;
        }
        const auto &w = pilot_gun(list[i]).shot;
        c.text(396, r.y + 12, w.name, 1.68F);
        c.text(639, r.y + 12, number(tab ? w.damage : damage(w, 10)), 1.65F, paper, 1);
        c.text(708, r.y + 12, number(tab ? titan_direct(w) : damage(w, 60)), 1.65F, paper, 1);
    }
}
} // namespace

LoadoutMenu::Action LoadoutMenu::event(const SDL_Event &event, const birch::Renderer &renderer) {
    const bool click =
        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT;
    const bool motion = event.type == SDL_EVENT_MOUSE_MOTION;
    const bool key = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat;
    if (!click && !motion && !key)
        return Action::none;
    const auto k = key ? event.key.scancode : SDL_SCANCODE_UNKNOWN;
    const bool enter = k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER;
    const bool up =
        k == SDL_SCANCODE_UP || (k == SDL_SCANCODE_TAB && (event.key.mod & SDL_KMOD_SHIFT));
    const bool move = up || k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_TAB;
    const auto list = choices(tab);
    int &slot = tab == 3 ? draft.ordnance : tab == 0 ? draft.primary : draft.anti;
    const int count = int(list.size());
    const int index = int(std::ranges::find(list, slot) - list.begin());
    float x = -1, y = -1;
    if (click || motion) {
        const Layout l(renderer);
        const auto p =
            birch::app::drawable_pointer(renderer, motion ? event.motion.x : event.button.x,
                                         motion ? event.motion.y : event.button.y);
        x = (p.x - l.x) / l.s;
        y = (p.y - l.y) / l.s;
    }
    if (dropdown >= 0) {
        if (move)
            dropdown = (dropdown + count + (up ? -1 : 1)) % count;
        if (click || motion) {
            for (int i = 0; i < count; ++i)
                if (option(i).contains(x, y)) {
                    dropdown = i;
                    if (click) {
                        slot = list[i];
                        dropdown = -1;
                    }
                    return Action::none;
                }
        }
        if (enter)
            slot = list[dropdown];
        if (click || enter || k == SDL_SCANCODE_ESCAPE)
            dropdown = -1;
        return Action::none;
    }
    if (k == SDL_SCANCODE_ESCAPE)
        return Action::cancel;
    if (move) {
        focus = (focus + 6 + (up ? -1 : 1)) % 6;
        if (focus < 4)
            tab = focus;
    }
    if (k >= SDL_SCANCODE_1 && k <= SDL_SCANCODE_4)
        tab = focus = k - SDL_SCANCODE_1;
    if (click || motion) {
        if (graph.contains(x, y))
            distance = int(std::round((x - graph.x) * rangeMeters / graph.w));
        if (!click)
            return Action::none;
        if (button.contains(x, y))
            return Action::confirm;
        if (rail(4).contains(x, y))
            return Action::cancel;
        for (int i = 0; i < 4; ++i)
            if (rail(i).contains(x, y)) {
                tab = focus = i;
                return Action::none;
            }
        if (count && selectBox.contains(x, y)) {
            focus = tab;
            dropdown = index;
        }
        return Action::none;
    }
    if (enter && focus == back)
        return Action::cancel;
    if ((enter && focus == confirm) || k == SDL_SCANCODE_SPACE)
        return Action::confirm;
    if (focus == tab && count) {
        if (enter)
            dropdown = index;
        if (k == SDL_SCANCODE_LEFT || k == SDL_SCANCODE_RIGHT)
            slot = list[(index + count + (k == SDL_SCANCODE_LEFT ? -1 : 1)) % count];
    }
    return Action::none;
}

void LoadoutMenu::draw(birch::DrawList &ui, const birch::Renderer &renderer, const Game &game,
                       const Prompts &keys) const {
    const Canvas c(ui, renderer);
    ui.text_style = birch::DrawList::TextStyle::nunito;
    ui.rect(0, 0, float(renderer.width()), float(renderer.height()),
            ui_neutral(.02F, in_round_panel(game) ? .97F : .53F));
    birch::app::menu_sheet(ui, c.x, c.y, sheet.w * c.s, sheet.h * c.s, c.s, true);
    c.box({210, 16, 1, sheet.h - 32}, ui_neutral(1, .14F));
    c.text(23, 25, "Pilot loadout", 2.43F, muted);
    const auto &m = game.match();
    const auto &seat = m.roster[m.local];
    const bool lobby = !seat.ready || !m.live();
    const bool nextRound = m.results();
    const bool immediate = !lobby && m.localEquipTicks > 0;
    const bool queued = !lobby && !immediate;
    const auto &baseKit = lobby ? seat.next : seat.current;
    const std::array names{pilot_gun(draft.primary).shot.name, pilot_gun(draft.anti).shot.name,
                           pilot_gun(pistolSlot).shot.name, grenade_name(draft.ordnance)};
    constexpr std::array tabs{"Primary", "Anti-Titan", "Sidearm", "Ordnance"};
    constexpr std::array titles{"Primary weapon", "Anti-Titan weapon", "Sidearm", "Ordnance"};
    const std::array railWeapons{draft.primary, draft.anti, pistolSlot};
    for (int i = 0; i < 4; ++i) {
        const auto rect = rail(i);
        if (tab == i)
            c.box(rect, ui_neutral(1, .085F), 6);
        if (tab == i && focus == i)
            c.box({rect.x, rect.y + 10, 2, rect.h - 20}, paper);
        c.text(23, rect.y + 10, tabs[i], 1.72F);
        c.text(23, rect.y + 32, names[i], 1.46F, muted, 0, 135);
        const auto &key = i == 3 ? keys.grenade : keys.slots[draft.slot_for(railWeapons[i])];
        c.text(187, rect.y + 22, key, 1.42F, muted, 1, 33);
    }
    if (focus == back)
        c.box(rail(4), ui_neutral(1, .13F), 6);
    c.text(23, rail(4).y + 20, "Back", 1.7F, muted);
    c.text(187, rail(4).y + 21, keys.pad ? "B" : "Esc", 1.5F, muted, 1);
    c.text(234, 23, titles[tab], 2.52F);
    c.text(723, 27,
           nextRound                  ? "Results"
           : lobby                    ? "Match lobby"
           : immediate                ? "At spawn"
           : game.player().armor <= 0 ? "Respawning"
                                      : "In combat",
           1.49F, muted, 1);
    c.rule(55);
    const bool fixed = tab == 2;
    const bool empRound = tab == 3 && draft.ordnance == Loadout::empSlot;
    const bool smokeRound = tab == 3 && draft.ordnance == Loadout::smokeSlot;
    const int slot = tab == 0 ? draft.primary : tab == 1 ? draft.anti : pistolSlot;
    const int original = tab == 0 ? baseKit.primary : tab == 1 ? baseKit.anti : pistolSlot;
    const bool compare = slot != original;
    const auto &gun = pilot_gun(slot), &base = pilot_gun(original);
    if (fixed) {
        c.text(235, 76, names[tab], 1.77F);
        c.text(722, 77, "Standard issue", 1.55F, muted, 1);
    } else {
        c.text(235, 76, tab == 3 ? "Grenade" : "Weapon", 1.72F);
        c.box(selectBox, ui_neutral(1, .3F), 4);
        c.box({506, 66, 220, 35}, ui_neutral(.06F, 1), 3);
        c.text(517, 76, names[tab], 1.68F);
        for (int i = 0; i < 5; ++i)
            c.box({704.F + i, 81.F + i, 10.F - 2 * i, 1}, muted);
    }
    draw_loadout_item(ui, game, tab == 3 ? std::nullopt : std::optional{slot}, c.x + 479 * c.s,
                      c.y + 153 * c.s, 365 * c.s, 86 * c.s, draft.ordnance);
    const auto id = gun.shot.id;
    const auto type = empRound ? "Disrupts machines through cover. Destroys drones."
                      : smokeRound ? "Obscures vision. Bullets pass through the cloud."
                      : tab == 3 ? "Bounces before detonation. Cover blocks the blast."
                      : id == WeaponId::chargeRifle ? "Piercing beam    /    Hold to charge"
                      : id == WeaponId::sparrow     ? "Homing missile    /    Airborne targets only"
                      : id == WeaponId::rocketLauncher ? "Unguided rocket"
                      : id == WeaponId::sideWinder ? "Automatic rockets    /    Direct hits only"
                      : id == WeaponId::dmr        ? "Semi-auto railgun    /    200 RPM"
                      : id == WeaponId::f303b      ? "3-round burst railgun    /    900 RPM burst"
                      : id == WeaponId::sniper     ? "Bolt action"
                      : id == WeaponId::model2097  ? "Pump-action shotgun    /    12 pellets per shell"
                      : gun.semiAuto               ? "Semi-auto"
                                                   : "Automatic";
    c.text(478, 204, type, 1.49F, muted, .5F);
    if (tab == 0 || tab == 2)
        draw_graph(c, gun.shot, compare ? &base.shot : nullptr, distance);
    float y = tab == 1 || tab == 3 ? 226.F : 368.F;
    const auto row = [&](std::string_view label, std::string value, std::string delta = {}) {
        c.rule(y);
        const float top = y + (tab == 1 || tab == 3 ? 16 : 10);
        c.text(235, top, label, 1.62F, muted);
        c.text(722, top, value, 1.65F, paper, 1);
        if (!delta.empty())
            c.text(709 - ui.text_width(value, 1.65F), top + 1, delta, 1.4F, muted, 1);
        y += tab == 1 || tab == 3 ? 45 : 33;
    };
    const auto stat = [&](std::string_view label, float value, float old, std::string unit = "") {
        const auto diff = value - old;
        row(label, number(value) + unit,
            compare && std::abs(diff) > .005F ? (diff > 0 ? "+" : "") + number(diff) : "");
    };
    if (tab == 3) {
        if (empRound) {
            row("Shield drain", number(empGrenade.damage));
            row("Pulse radius", number(empGrenade.radius) + " m");
            row("Disruption", number(empDisruptionTicks * stepSeconds) + " s");
            row("Impact throw", keys.grenade);
        } else if (smokeRound) {
            row("Smoke duration", number(smokeDuration * stepSeconds) + " s");
            row("Fuse", number(smokeFuseTicks * stepSeconds) + " s");
            row("Throw", keys.grenade);
        } else {
            row("Peak damage", number(pilotGrenade.damage));
            row("Blast radius", number(pilotGrenade.radius) + " m");
            row("Fuse", number(fragFuseTicks * stepSeconds) + " s");
            row("Cook / release", keys.grenade);
        }
        row("Recharge", number(pilotGrenade.cooldownTicks * stepSeconds) + " s");
        const int cooldown = game.player().cooldown[1];
        if (!lobby && game.player().chassis == Chassis::pilot && game.player().armor > 0)
            row("Status",
                cooldown ? std::to_string((cooldown + 59) / 60) + " s remaining" : "Ready");
    } else {
        if (tab == 1) {
            stat("Direct hit on pilot", gun.shot.damage, base.shot.damage);
            stat("Direct hit on Titan", titan_direct(gun.shot), titan_direct(base.shot));
            if (id == WeaponId::chargeRifle)
                row("Charge", number(chargeTicks * stepSeconds) + " s");
            else if (id == WeaponId::sparrow)
                row("Air lock", number(Player::lockTime * stepSeconds) + " s");
            else if (id == WeaponId::rocketLauncher)
                row("Blast radius", number(gun.shot.radius) + " m");
            else
                row("Fire rate", number(60.F / (stepSeconds * gun.shot.cooldownTicks)) + " rpm");
        } else if (tab == 0) {
            const auto rate = [](const PilotGun &g) {
                if (g.burst > 1)
                    return std::round(60.F * g.burst /
                                      (stepSeconds * ((g.burst - 1) * g.shot.cooldownTicks +
                                                      g.burstCooldown)));
                return std::round(60.F * g.fireRatePercent /
                                  (100.F * stepSeconds * g.shot.cooldownTicks));
            };
            stat("Max fire rate", rate(gun), rate(base), " rpm");
        } else
            row("Equip time", number(std::round(gun.equip * stepSeconds * 1000)) + " ms");
        stat("Magazine", float(gun.magazine), float(base.magazine),
             gun.magazine == 1 ? " round" : " rounds");
        stat("Reload", gun.reload * stepSeconds, base.reload * stepSeconds, " s");
        constexpr std::array sights{"",      "Reflex",   "Iron sights", "Scope",
                                    "Prism", "Marksman", "Launcher"};
        row("Optic",
            std::string(sights.at(int(gun.sight))) + "   " + number(gun.magnification) + "x");
    }
    if (compare) {
        const auto label = "Compared with " + std::string(base.shot.name);
        c.text(722, 501, label, 1.37F, muted, 1);
        if (tab == 0)
            for (int i = 0; i < 3; ++i)
                c.box({692.F + i * 8 - ui.text_width(label, 1.37F), 506, 5, 1.5F}, muted);
    }
    c.rule(516);
    if (nextRound)
        c.text(235, 542, "Changes apply next round", 1.55F, muted);
    else if (lobby)
        c.text(235, 542,
               std::string(m.mode_name(m.results())) + "    /    " +
                   std::string(DominationMatch::map_name(m.results() ? m.upcoming_map() : m.map)),
               1.55F, muted);
    else if (immediate) {
        c.text(235, 532, std::to_string((m.localEquipTicks + 59) / 60) + " s left to equip", 1.55F);
        c.text(235, 552, "Within 5 m of spawn, no shots fired", 1.4F, muted);
    } else {
        c.text(235, 532, "Equipped", 1.55F);
        c.text(235, 552,
               std::string(pilot_gun(seat.current.primary).shot.name) + "  /  " +
                   std::string(pilot_gun(seat.current.anti).shot.name) + "  /  " +
                   std::string(grenade_name(seat.current.ordnance)),
               1.4F, muted, 0, 280);
    }
    if (focus == confirm)
        c.box({button.x - 4, button.y - 4, button.w + 8, button.h + 8}, ui_neutral(1, .38F), 9);
    c.box(button, focus == confirm ? paper : Color{.82F, .81F, .78F, 1}, 6);
    c.text(button.x + button.w / 2, 542,
           nextRound    ? "Save for next round"
           : queued     ? "Save for next spawn"
           : immediate  ? "Equip now"
           : seat.ready ? "Save loadout"
                        : "Confirm and ready",
           1.68F, ui_neutral(.07F, 1), .5F, 181);
    if (dropdown >= 0)
        draw_options(c, tab, tab == 3 ? draft.ordnance : slot, dropdown);
}
} // namespace bittitan
