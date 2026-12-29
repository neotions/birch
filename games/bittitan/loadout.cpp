#include "loadout.hpp"
#include "pause.hpp"
#include "../../app/world_menu.hpp"
#include "round_view.hpp"
#include "visuals.hpp"

#include <cstdio>

namespace bittitan {
namespace {
using birch::ui::hud_rounded_fill;
using birch::ui::ui_neutral;
constexpr Color paper{.96F, .95F, .93F, 1}, muted{.75F, .74F, .71F, 1}, amber{.93F, .77F, .52F, 1};
constexpr int heroTab = 4, confirm = 5, back = 6;
constexpr float rangeMeters = 120;
struct Rect {
    float x, y, w, h;
    bool contains(float px, float py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};
constexpr Rect sheet{0, 0, 752, 586}, selectBox{505, 65, 222, 37}, button{530, 529, 197, 40};
constexpr Rect graph{248, 265, 457, 76};
constexpr Rect classGraph{248, 475, 464, 76};
constexpr Rect rail(int i) {
    return {12, 68.F + i * 61.F, 186, 57};
}
constexpr Rect classHeader{224, 0, 528, 78}, classButton{575, 19, 157, 40};
constexpr Rect classRow(int i) {
    return i < 5 ? rail(i) : Rect{12, 456.F + (i - 5) * 61.F, 186, 57};
}
constexpr std::array<Rect, 4> equipment{{
    {224, 90, 322, 264},  // Primary
    {224, 366, 322, 220}, // Anti-Titan
    {558, 90, 194, 228},  // Sidearm
    {558, 330, 194, 256}, // Ordnance
}};
constexpr Rect heroTile{0, 213, 210, 201};
constexpr Rect saveClass{16, 96, 178, 41}, cancelClass{16, 147, 178, 39};
constexpr std::array<Rect, 4> editorTiles{{
    {222, 0, 306, 207},
    {222, 219, 306, 195},
    {540, 0, 212, 231},
    {540, 243, 212, 171},
}};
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
    void begin(const birch::Renderer &renderer, const Game &game) const {
        ui.text_style = birch::DrawList::TextStyle::nunito;
        ui.rect(0, 0, float(renderer.width()), float(renderer.height()),
                ui_neutral(.02F, in_round_panel(game) ? .97F : .53F));
    }
    void panel(Rect rect) const {
        birch::app::menu_sheet(ui, x + rect.x * s, y + rect.y * s, rect.w * s, rect.h * s, s, true);
    }
};
std::span<const int> choices(int tab) {
    static constexpr std::array heroChoices{0, 1, 2, 3, 4, 5};
    static_assert(heroChoices.size() == heroes.size());
    if (tab == heroTab)
        return heroChoices;
    if (tab == 0)
        return PilotClass::primarySlots;
    if (tab == 1)
        return PilotClass::antiSlots;
    if (tab == 2)
        return PilotClass::sidearmSlots;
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
float max_fire_rate(const PilotGun &g) {
    if (g.burst > 1)
        return std::round(60.F * g.burst /
                          (stepSeconds * ((g.burst - 1) * g.shot.cooldownTicks + g.burstCooldown)));
    return std::round(60.F * g.fireRatePercent / (100.F * stepSeconds * g.shot.cooldownTicks));
}
void draw_graph(const Canvas &c, const Weapon &w, const Weapon *base, int meters, Rect plot) {
    const auto bands = pilot_damage_bands(w.id);
    const float peak = std::max(damage(w, 0), base ? damage(*base, 0) : 0.F);
    const float ceiling = std::ceil(peak * 1.3F / 2) * 2;
    const auto px = [&](float m) { return plot.x + m * plot.w / rangeMeters; };
    const auto py = [&](float amount) { return plot.y + plot.h * (1 - amount / ceiling); };
    c.text(plot.x - 13, plot.y - 28, "Damage per shot", 1.66F);
    const std::string comparison =
        base ? "    " + std::string(base->name) + "  " + number(damage(*base, float(meters))) : "";
    c.text(plot.x + plot.w + 18, plot.y - 28,
           std::to_string(meters) + " m     " + number(damage(w, float(meters))) + " damage" +
               comparison,
           1.55F, amber, 1, 307);
    for (float y : {0.F, ceiling * .5F, ceiling}) {
        c.box({plot.x, py(y), plot.w, 1}, ui_neutral(1, .13F));
        c.text(plot.x - 6, py(y) - 5, number(y), 1.30F, muted, 1);
    }
    for (int m = 0; m <= 120; m += 20) {
        if (m && std::ranges::any_of(bands,
                                     [&](auto b) { return std::abs(b.throughMeters - m) < 11.F; }))
            continue;
        c.text(px(float(m)), py(0) + 7, std::to_string(m) + (m == 120 ? " m" : ""), 1.35F, muted, .5F);
    }
    const auto trace = [&](std::span<const DamageBand> profile, bool dashed) {
        float left = plot.x, previous = 0;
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
                    c.text(right, py(0) + 7, number(band.throughMeters), 1.35F, amber, .5F);
                }
            }
            if (band.throughMeters >= rangeMeters)
                break;
            left = right;
            previous = y;
        }
    };
    const float cursor = px(float(meters));
    for (float t = plot.y; t < py(0); t += 5)
        c.box({cursor, t, 1, 3}, ui_neutral(1, .44F));
    if (base)
        trace(pilot_damage_bands(base->id), true);
    trace(bands, false);
    const float dotY = py(damage(w, float(meters)));
    c.box({cursor - 5, dotY - 5, 10, 10}, ui_neutral(.09F, 1), 5);
    c.box({cursor - 3.5F, dotY - 3.5F, 7, 7}, amber, 3.5F);
}
std::string_view grenade_name(int slot) {
    return grenades.at(slot).name;
}
int fuse_ticks(int slot) {
    return slot == Loadout::smokeSlot ? smokeFuseTicks
           : slot == Loadout::stickySlot ? stickyFuseTicks
                                         : fragFuseTicks;
}
void draw_options(const Canvas &c, int tab, int selected, int highlight) {
    const auto list = choices(tab);
    const float height = 42.F + 40.F * list.size();
    birch::app::menu_sheet(c.ui, c.x + 360 * c.s, c.y + 106 * c.s, 368 * c.s, height * c.s, c.s,
                           true);
    if (tab == heroTab) {
        c.text(396, 118, "Pilot", 1.48F, muted);
        c.text(504, 118, "Ability", 1.48F, muted);
        c.text(708, 118, "Cooldown", 1.48F, muted, 1);
    } else if (tab == 3) {
        c.text(396, 118, "Grenade", 1.48F, muted);
        c.text(708, 118, "Fuse", 1.48F, muted, 1);
    } else {
        c.text(396, 118, tab == 1 ? "Direct damage" : "Pilot damage", 1.48F, muted);
        c.text(639, 118, tab == 1 ? "Pilot" : "10 m", 1.48F, muted, 1);
        c.text(708, 118, tab == 1 ? "Titan" : "60 m", 1.48F, muted, 1);
    }
    for (int i = 0; i < int(list.size()); ++i) {
        const auto r = option(i);
        if (i == highlight || list[i] == selected)
            c.box(r, ui_neutral(1, i == highlight ? .17F : .07F), 5);
        if (list[i] == selected) {
            for (int j = 0; j < 12; ++j)
                c.box({374.F + j, r.y + 22.F - std::abs(j - 4), 2, 2}, paper);
        }
        if (tab == heroTab) {
            const auto &spec = heroes[i];
            c.text(396, r.y + 12, spec.name, 1.68F);
            c.text(504, r.y + 12, spec.ability, 1.58F, paper, 0, 132);
            c.text(708, r.y + 12, std::to_string(spec.cooldown / 60) + " s", 1.65F, paper, 1);
            continue;
        }
        if (tab == 3) {
            const int fuse = fuse_ticks(list[i]);
            c.text(396, r.y + 12, grenade_name(list[i]), 1.68F);
            c.text(708, r.y + 12, list[i] == Loadout::empSlot ? "Impact" : number(fuse * stepSeconds) + " s", 1.65F, paper, 1);
            continue;
        }
        const auto &w = pilot_gun(list[i]).shot;
        c.text(396, r.y + 12, w.name, 1.68F);
        c.text(639, r.y + 12, number(tab == 1 ? w.damage : damage(w, 10)), 1.65F, paper, 1);
        c.text(708, r.y + 12, number(tab == 1 ? titan_direct(w) : damage(w, 60)), 1.65F, paper, 1);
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
    const int slot = tab == heroTab ? int(draft.hero) : tab == 3 ? draft.ordnance
                                                    : tab == 0 ? draft.primary : tab == 1 ? draft.anti : draft.sidearm;
    const auto choose = [&](int value) {
        if (tab == heroTab)
            draft.hero = Hero(value);
        else
            (tab == 3 ? draft.ordnance : tab == 0 ? draft.primary : tab == 1 ? draft.anti : draft.sidearm) = value;
    };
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
                        choose(list[i]);
                        dropdown = -1;
                    }
                    return Action::none;
                }
        }
        if (enter)
            choose(list[dropdown]);
        if (click || enter || k == SDL_SCANCODE_ESCAPE)
            dropdown = -1;
        return Action::none;
    }
    if (!titleEdit && (k == SDL_SCANCODE_C || k == SDL_SCANCODE_B ||
                       (click && x >= 10 && x <= 200 && y >= 10 && y < 55)))
        return Action::classes;
    if (k == SDL_SCANCODE_ESCAPE)
        return Action::cancel;
    if (move) {
        focus = (focus + 7 + (up ? -1 : 1)) % 7;
        if (focus <= heroTab)
            tab = focus;
    }
    if (k >= SDL_SCANCODE_1 && k <= SDL_SCANCODE_5)
        tab = focus = k - SDL_SCANCODE_1;
    if (click || motion) {
        if (click && (titleEdit ? heroTile : rail(heroTab)).contains(x, y)) {
            focus = tab = heroTab;
            dropdown = int(draft.hero);
            return Action::none;
        }
        if (titleEdit) {
            if ((tab == 0 || tab == 2) && classGraph.contains(x, y))
                distance = int(std::round((x - classGraph.x) * rangeMeters / classGraph.w));
            if (!click)
                return Action::none;
            if (saveClass.contains(x, y))
                return Action::confirm;
            if (cancelClass.contains(x, y))
                return Action::cancel;
            for (int i = 0; i < 4; ++i) {
                if (!editorTiles[i].contains(x, y))
                    continue;
                const auto tile = editorTiles[i];
                if (i != 3 && y >= tile.y + tile.h - 45)
                    return Action::none;
                focus = tab = i;
                const auto options = choices(i);
                const int current = i == 0 ? draft.primary : i == 1 ? draft.anti
                                  : i == 2 ? draft.sidearm : draft.ordnance;
                if (!options.empty())
                    dropdown = int(std::ranges::find(options, current) - options.begin());
                break;
            }
            return Action::none;
        }
        if (graph.contains(x, y))
            distance = int(std::round((x - graph.x) * rangeMeters / graph.w));
        if (!click)
            return Action::none;
        if (button.contains(x, y))
            return Action::confirm;
        if (rail(5).contains(x, y))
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
            choose(list[(index + count + (k == SDL_SCANCODE_LEFT ? -1 : 1)) % count]);
    }
    return Action::none;
}

int PauseMenu::class_hit(const birch::Renderer &r, float x, float y) {
    const Layout layout(r);
    x = (x - layout.x) / layout.s;
    y = (y - layout.y) / layout.s;
    for (int i = 0; i < 7; ++i)
        if (classRow(i).contains(x, y))
            return i;
    if (classButton.contains(x, y))
        return 7;
    for (int i = 0; i < 4; ++i)
        if (equipment[i].contains(x, y))
            return 8 + i;
    return -1;
}

void PauseMenu::draw_classes(birch::DrawList &ui, const birch::Renderer &r, const Game &game,
                             const Prompts &keys) const {
    const Canvas c(ui, r);
    c.begin(r, game);
    c.panel({0, 0, 210, sheet.h});
    c.panel(classHeader);
    c.text(23, 25, "Classes", 2.F, muted);
    for (int i = 0; i < 7; ++i) {
        const auto rect = classRow(i);
        if (i == classSlot || i == focus)
            c.box(rect, ui_neutral(1, i == focus ? .17F : .07F), 8);
        if (i < 5) {
            const auto &entry = presets.slots[i];
            c.text(23, rect.y + 10, entry.name, 1.72F, paper, 0, 164);
            c.text(23, rect.y + 32, pilot_gun(entry.kit.primary).shot.name, 1.46F, muted, 0, 108);
            if (i == presets.selected)
                c.text(187, rect.y + 32, "Active", 1.4F, paper, 1);
        } else {
            c.text(23, rect.y + 20, i == 5 ? "Rename" : "Back", 1.7F, muted);
            if (i == 6)
                c.text(187, rect.y + 21, keys.pad ? "B" : "Esc", 1.5F, muted, 1);
        }
    }
    const auto &entry = presets.slots[classSlot];
    const auto &kit = entry.kit;
    if (renameClass)
        c.box({238, 9, 320, 36}, ui_neutral(1, .1F), 6);
    c.text(246, 16, renameClass ? draft + "_" : entry.name, 2.52F, paper, 0, 305);
    c.text(246, 49,
           !message.empty() ? message : renameClass ? "Enter saves, Esc cancels" : "Pilot loadout",
           1.49F, muted, 0, 310);
    c.box(classButton, Color{.82F, .81F, .78F, 1}, 6);
    c.text(classButton.x + classButton.w / 2, classButton.y + 13,
           renameClass ? "Save name" : "Edit class", 1.68F, ui_neutral(.07F, 1), .5F, 140);
    constexpr std::array labels{"Primary", "Anti-Titan", "Sidearm", "Ordnance"};
    const std::array weapons{kit.primary, kit.anti, kit.sidearm};
    for (int i = 0; i < 4; ++i) {
        const auto tile = equipment[i];
        c.panel(tile);
        if (classItem == i)
            c.box(tile, ui_neutral(1, .11F), 12);
        const auto gun = i == 3 ? std::nullopt : std::optional{weapons[i]};
        c.text(tile.x + 16, tile.y + 12, labels[i], 1.46F, muted);
        if (gun && !accountName.empty())
            c.text(tile.x + tile.w - 16, tile.y + 12,
                   "Lv. " + std::to_string(career_level(weaponXP[*gun], true)), 1.45F, muted, 1);
        c.text(tile.x + 16, tile.y + tile.h - 41,
               gun ? pilot_gun(*gun).shot.name : grenade_name(kit.ordnance),
               2.15F, paper, 0, tile.w - 32);
        draw_loadout_item(ui, game, gun, c.x + (tile.x + tile.w / 2) * c.s,
                          c.y + (tile.y + tile.h / 2 - 5) * c.s, tile.w * .68F * c.s,
                          tile.h * .40F * c.s, kit.ordnance);
    }
}

namespace {
void draw_editor(const Canvas &c, const Game &game, const LoadoutMenu &menu) {
    const auto &kit = menu.draft;
    c.panel({0, 0, 210, 201});
    c.text(17, 18, "Edit class", 1.6F, muted);
    c.text(17, 47, menu.className, 2.42F, paper, 0, 176);
    c.box(saveClass, menu.focus == confirm ? paper : ui_neutral(.84F, 1), 7);
    c.text(105, 109, "Save class", 1.72F, ui_neutral(.06F, 1), .5F);
    c.box(cancelClass, ui_neutral(1, menu.focus == back ? .2F : .07F), 7);
    c.text(105, 159, "Back", 1.65F, paper, .5F);
    c.panel(heroTile);
    const auto &hero = heroes[int(kit.hero)];
    if (menu.tab == heroTab)
        c.box(heroTile, ui_neutral(1, .095F), 12);
    c.text(17, 230, "Hero", 1.7F, muted);
    c.text(17, 263, hero.name, 2.65F, paper);
    c.text(17, 301, hero.ability, 1.86F, amber, 0, 176);
    c.text(17, 364, std::to_string(hero.duration / 60) + " s active", 1.52F, muted);
    c.text(17, 384, std::to_string(hero.cooldown / 60) + " s cooldown", 1.52F, muted);
    constexpr std::array labels{"Primary", "Anti-Titan", "Sidearm", "Ordnance"};
    const std::array weapons{kit.primary, kit.anti, kit.sidearm};
    for (int i = 0; i < 4; ++i) {
        const auto tile = editorTiles[i];
        c.panel(tile);
        if (i == menu.tab)
            c.box(tile, ui_neutral(1, .095F), 12);
        const auto gun = i == 3 ? std::nullopt : std::optional{weapons[i]};
        c.text(tile.x + 16, tile.y + 15, labels[i], 1.5F, muted);
        c.text(tile.x + 16, tile.y + 36,
               gun ? pilot_gun(*gun).shot.name : grenade_name(kit.ordnance),
               2.05F, paper, 0, tile.w - 48);
        for (int j = 0; j < 5; ++j)
            c.box({tile.x + tile.w - 28 + j, tile.y + 42 + j, 10.F - j * 2, 1}, muted);
        draw_loadout_item(c.ui, game, gun, c.x + (tile.x + tile.w / 2) * c.s,
                          c.y + (tile.y + tile.h / 2 + (gun ? 7 : 23)) * c.s,
                          tile.w * .64F * c.s, tile.h * .37F * c.s, kit.ordnance);
        if (!gun)
            continue;
        const float slotY = tile.y + tile.h - 40;
        c.text(tile.x + 16, slotY + 7, "Attachments", 1.43F, muted, 0, tile.w - 130);
        for (int j = 0; j < 3; ++j)
            c.box({tile.x + tile.w - 106 + j * 32.F, slotY, 26, 26},
                  ui_neutral(1, .085F), 4);
    }
    c.panel({0, 426, sheet.w, 160});
}
} // namespace

void LoadoutMenu::draw(birch::DrawList &ui, const birch::Renderer &renderer, const Game &game,
                       const Prompts &keys, const Loadout *saved) const {
    const Canvas c(ui, renderer);
    c.begin(renderer, game);
    const auto &m = game.match();
    const auto &seat = m.roster[m.local];
    const bool lobby = !seat.ready || !m.live();
    const bool nextRound = m.results();
    const bool immediate = !lobby && m.localEquipTicks > 0;
    const bool queued = !lobby && !immediate;
    const auto &baseKit = saved ? *saved : lobby ? seat.next : seat.current;
    const auto &spec = heroes[int(draft.hero)];
    const std::array names{pilot_gun(draft.primary).shot.name, pilot_gun(draft.anti).shot.name,
                           pilot_gun(draft.sidearm).shot.name, grenade_name(draft.ordnance), spec.name};
    constexpr std::array tabs{"Primary", "Anti-Titan", "Sidearm", "Ordnance", "Hero"};
    constexpr std::array titles{"Primary weapon", "Anti-Titan weapon", "Sidearm", "Ordnance", "Pilot hero"};
    const std::array railWeapons{draft.primary, draft.anti, draft.sidearm};
    const bool empRound = tab == 3 && draft.ordnance == Loadout::empSlot;
    const bool smokeRound = tab == 3 && draft.ordnance == Loadout::smokeSlot;
    const bool stickyRound = tab == 3 && draft.ordnance == Loadout::stickySlot;
    const int slot = tab == 0 ? draft.primary : tab == 1 ? draft.anti : draft.sidearm;
    const int original = tab == 0 ? baseKit.primary : tab == 1 ? baseKit.anti : baseKit.sidearm;
    const bool compare = tab <= 2 && slot != original;
    const auto &gun = pilot_gun(slot), &base = pilot_gun(original);
    const auto id = gun.shot.id;
    const std::string_view type = tab == heroTab ? spec.description : empRound ? "Disrupts machines through cover. Destroys drones."
                      : smokeRound ? "Obscures vision. Bullets pass through the cloud."
                      : stickyRound ? "Sticks to surfaces and units. Fuse starts on release."
                      : tab == 3 ? "Bounces before detonation. Cover blocks the blast."
                      : id == WeaponId::chargeRifle ? "Piercing beam    /    Hold to charge"
                      : id == WeaponId::sparrow     ? "Homing missile    /    Airborne targets only"
                      : id == WeaponId::rocketLauncher ? "Unguided rocket"
                      : id == WeaponId::sideWinder ? "Automatic rockets    /    Direct hits only"
                      : id == WeaponId::dmr        ? "Semi-auto railgun    /    200 RPM"
                      : id == WeaponId::f303b      ? "3-round burst railgun    /    900 RPM burst"
                      : id == WeaponId::sniper     ? "Bolt action"
                      : id == WeaponId::model2097  ? "Pump-action shotgun    /    18 pellets per shell"
                      : id == WeaponId::magnum     ? "Six-shot revolver    /    Semi-auto"
                      : gun.semiAuto               ? "Semi-auto"
                                                   : "Automatic";
    const bool ranged = tab == 0 || tab == 2;
    if (titleEdit) {
        draw_editor(c, game, *this);
        c.text(20, 443, names[tab], 1.95F, paper, 0, 181);
        if (!ranged)
            c.text(730, 445, type, 1.5F, muted, 1, 490);
    } else {
        c.panel(sheet);
        c.box({210, 16, 1, sheet.h - 32}, ui_neutral(1, .14F));
        c.text(23, 25,
               className.empty() ? "Pilot loadout"
                                 : className + (keys.pad ? "   [Y]" : "   [C]"),
               2.0F, muted, 0, 170);
        for (int i = 0; i <= heroTab; ++i) {
            const auto rect = rail(i);
            if (tab == i)
                c.box(rect, ui_neutral(1, .085F), 6);
            if (tab == i && focus == i)
                c.box({rect.x, rect.y + 10, 2, rect.h - 20}, paper);
            c.text(23, rect.y + 10, tabs[i], 1.72F);
            c.text(23, rect.y + 32, names[i], 1.46F, muted, 0, 135);
            if (i == heroTab) {
                c.text(187, rect.y + 22, keys.pad ? "Down" : keys.cycleTarget, 1.42F, muted, 1, 38);
                continue;
            }
            const auto &key = i == 3 ? keys.grenade : keys.slots[draft.slot_for(railWeapons[i])];
            c.text(187, rect.y + 22, key, 1.42F, muted, 1, 33);
        }
        if (focus == back)
            c.box(rail(5), ui_neutral(1, .13F), 6);
        c.text(23, rail(5).y + 20, "Back", 1.7F, muted);
        c.text(187, rail(5).y + 21, keys.pad ? "B" : "Esc", 1.5F, muted, 1);
        c.text(234, 23, titles[tab], 2.52F);
        c.text(723, 27,
               nextRound                ? "Results"
               : lobby                    ? "Match lobby"
               : immediate                ? "At spawn"
               : game.player().armor <= 0 ? "Respawning"
                                          : "In combat",
               1.49F, muted, 1);
        c.rule(55);
        c.text(235, 76, tab == heroTab ? "Pilot" : tab == 3 ? "Grenade" : "Weapon", 1.72F);
        c.box(selectBox, ui_neutral(1, .3F), 4);
        c.box({506, 66, 220, 35}, ui_neutral(.06F, 1), 3);
        c.text(517, 76, names[tab], 1.68F);
        for (int i = 0; i < 5; ++i)
            c.box({704.F + i, 81.F + i, 10.F - 2 * i, 1}, muted);
        if (tab == heroTab)
            c.text(478, 144, spec.ability, 2.68F, amber, .5F);
        else
            draw_loadout_item(ui, game, tab == 3 ? std::nullopt : std::optional{slot}, c.x + 479 * c.s,
                          c.y + 153 * c.s, 365 * c.s, 86 * c.s, draft.ordnance);
        c.text(478, 204, type, 1.49F, muted, .5F);
        if (ranged)
            c.rule(226);
    }
    if (ranged)
        draw_graph(c, gun.shot, compare ? &base.shot : nullptr, distance,
                   titleEdit ? classGraph : graph);
    int statIndex = 0;
    float y = tab == 1 || tab == 3 ? 226.F : 368.F;
    const auto row = [&](std::string_view label, std::string value, std::string delta = {}) {
        if (titleEdit) {
            const float x = ranged ? 20.F : 20.F + 244.F * (statIndex % 3);
            const float top = ranged ? 477.F + 25.F * statIndex : 481.F + 49.F * (statIndex / 3);
            c.text(x, top, label, 1.46F, muted, 0, ranged ? 95.F : 122.F);
            c.text(x + (ranged ? 181.F : 219.F), top, value, 1.5F, paper, 1,
                   ranged ? 85.F : 92.F);
            ++statIndex;
            return;
        }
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
    if (tab == heroTab) {
        row("Ability", std::string(spec.ability));
        row("Duration", std::to_string(spec.duration / 60) + " s");
        row("Cooldown", std::to_string(spec.cooldown / 60) + " s");
    } else if (tab == 3) {
        if (empRound) {
            row("Shield drain", number(empGrenade.damage));
            row("Pulse radius", number(empGrenade.radius) + " m");
            row("Disruption", number(empDisruptionTicks * stepSeconds) + " s");
            row("Impact throw", keys.grenade);
        } else if (smokeRound) {
            row("Smoke duration", number(smokeDuration * stepSeconds) + " s");
            row("Cloud radius", number(smokeGrenade.radius) + " m");
            row("Fuse", number(smokeFuseTicks * stepSeconds) + " s");
            row("Throw", keys.grenade);
        } else {
            const auto &grenade = grenades.at(draft.ordnance);
            row("Peak damage", number(grenade.damage));
            row("Blast radius", number(grenade.radius) + " m");
            row("Fuse", number(fuse_ticks(draft.ordnance) * stepSeconds) + " s");
            row(stickyRound ? "Throw" : "Cook / release", keys.grenade);
        }
        row("Recharge", number(pilotGrenade.cooldownTicks * stepSeconds) + " s");
        const int cooldown = game.player().cooldown[1];
        if (!titleEdit && !lobby && game.player().chassis == Chassis::pilot && game.player().armor > 0)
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
            stat("Max fire rate", max_fire_rate(gun), max_fire_rate(base), " rpm");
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
    if (titleEdit) {
        if (dropdown >= 0)
            draw_options(c, tab, tab == heroTab ? int(draft.hero) : tab == 3 ? draft.ordnance : slot, dropdown);
        return;
    }
    if (compare) {
        const auto label = "Compared with " + std::string(base.shot.name);
        c.text(722, 501, label, 1.37F, muted, 1);
        if (ranged)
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
        draw_options(c, tab, tab == heroTab ? int(draft.hero) : tab == 3 ? draft.ordnance : slot, dropdown);
}
} // namespace bittitan
