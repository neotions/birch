#pragma once

#include "between_flecks.hpp"
#include "knockwater_props.hpp"
#include "birch/ui_style.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

namespace dangerous_cavern::journal_ui {

enum class Quest { hearth, highWater, knockwater, fishery, hart, flecks };
inline constexpr std::array titles{"Birch Hearth", "High Water", "Knockwater Cave",
                                   "The Fishery", "The Hollow Hart", "Between Two Flecks"};
struct Entry {
    std::string_view area, task, note;
};

inline Entry high_water(const Provisions &p) {
    if (p.saved.unlocks & Rewards::discount)
        return {"Birch Brook", "You returned the manifest to Nell at the mill.",
                "Your permanent discount brings Healing Potions to 3 coins and Damage Potions to 5."};
    if (p.claimed & 8)
        return {"Birch Brook", "Take the manifest to Nell at the mill in Birch Brook.",
                "It was still dry inside the crate. Nell promised a coin off every potion."};
    if (p.claimed & 4)
        return {"Waterfall Grotto", "Search the stranded crate behind the woodland falls.",
                "The flood marks led downstream. Bring Nell the manifest for a permanent one-coin discount on potions."};
    if (p.claimed & 1)
        return {"Flooded Prospect", "Follow the axe marks from the cabin to the flooded prospect. Search the chest by the water.",
                "The forester found a bottle. Return Nell's missing manifest for a permanent one-coin discount on potions."};
    return {"Birch Brook", "Search the forester's cabin past the Wood Troll on the Old Cut trail.",
            "Bring Nell the manifest for a permanent one-coin discount on potions."};
}

inline Entry passage(const knockwater::ExpeditionView &v, bool torch) {
    const auto route = knockwater::cave_journal(v, torch);
    if (v.complete) return {"The Upfall", route.next, route.prior};
    if (v.openings & 8)
        return {"The Tarn", route.next, "The Hart split the roots. Choose a set of tracks to start the hunt."};
    if (v.openings & 4)
        return {"Hanging Wood", "Stand by the split roots. Dodge when the Hart charges.",
                "The jaw lifted in Whalefall. A charge can break the roots across the path."};
    if (v.openings & 2)
        return {"Whalefall", route.next, "The timber spans the gap. The loose plate will open the way into Hanging Wood."};
    if (v.openings & 1)
        return {"Sunken Cathedral", "Follow the foam behind the falls. Free the timber from the far bank.",
                "Walk down the shelves or take the cage. The timber will bridge the gap to Whalefall."};
    return {torch ? "The Flutes" : "The Swallow", route.next,
            torch ? "The timber blocks the path to the Fishery." : "Look for the torch rack near the entrance."};
}

inline Entry fishery(const knockwater::ExpeditionView &v, bool supper) {
    const auto stage = knockwater::fishery_journal(v, supper);
    if (supper)
        return {"The Fishery", stage.next, "Fisher's Supper gave you 15% more damage for an hour."};
    if (v.fishery >= 3)
        return {"The Fishery", stage.next, v.fishery == 3 ?
                "Both gills are free. Fisher's Supper gives you 15% more damage for an hour." :
                "Old Knock fell silent. Fisher's Supper gives you 15% more damage for an hour."};
    constexpr auto reward = "Free Old Knock from the line. Ned's supper gives you 15% more damage for an hour.";
    if (v.fishery == 2) {
        if (knockwater::gill_exposed(v, 0)) return {"West bank", "Pull the line free at the west sounding stone now.", reward};
        if (knockwater::gill_exposed(v, 1)) return {"East bank", "Pull the line free at the east sounding stone now.", reward};
        return {"Old Knock", stage.next, v.snags ? "One gill is free. Dodge, then pull at the stone for the last one." :
                "Follow the silverfin past the back door. Pull the line loose at each stone as Old Knock recovers."};
    }
    return {"Knockwater Cave", v.fishery ? stage.next : "Start the feed hammer by Ned's hut, then divert the chute.",
            v.fishery ? "The hammer is running. Check the Fishery shelf for a healing potion before you follow the shoal." : reward};
}

inline Entry hunt(const knockwater::ExpeditionView &v, const Rewards &r) {
    if ((!v.phase || v.complete) && (r.unlocks & Rewards::crossedUpfall))
        return {"Strange Dimension", "You crossed the Upfall.", "The lake hung overhead. Somewhere above it I heard our mill turn."};
    const auto stage = knockwater::hart_journal(v, r.unlocks & Rewards::ice);
    if (v.complete)
        return {"The Upfall", stage.next, "The Hollow Hart has fallen. Hunt entrants receive Strange Matter and can open the Hart chest."};
    if (v.phase) return {"The Tarn", stage.next, stage.prior};
    return {"The Tarn", "Gather at the Tarn. Choose wet hoofprints for an ambush or violet tracks for a direct fight.",
            "Only hunters at the tracks when the fight starts can claim the Hart's rewards."};
}

inline Entry iron(const Rewards &r) {
    if (r.unlocks & Rewards::turnedRail)
        return {"Birch Brook", "You heard the mill wheel through the iron.", "The wheelhouse rail in Birch Brook felt my hand. When?"};
    if (r.unlocks & Rewards::strangeMatter)
        return {"The Upfall", flecks::journal(r), "The iron in Hanging Wood held five lights. Examining the rail costs no charge."};
    return {"Hanging Wood", "Find the other end of the iron.",
            "Five lights stayed in the iron when I lifted my hand. Five lights between the Hart's ribs."};
}

struct Hit {
    float x{}, y{}, w{}, h{};
    bool contains(birch::Vec3 p) const {
        return p.x >= x && p.x < x+w && p.y >= y && p.y < y+h;
    }
};

struct Layout {
    std::array<Hit, titles.size()> rows{};
    Hit toggle{}, close{};
};

inline constexpr auto bright = birch::ui::ui_neutral(.98F, 1.F);
inline constexpr auto sub = birch::ui::ui_neutral(.83F, 1.F);
inline constexpr auto divider = birch::ui::ui_neutral(1.F, .18F);

// Width and height are measured with the same face used to paint the text.
// Reflow the text at word boundaries instead of shrinking long objectives.
template<class Visit>
float wrap(const birch::DrawList &ui, std::string_view words, float width, float em, Visit visit) {
    float advance = 0;
    while (!words.empty()) {
        auto end = words.size();
        while (ui.text_width(words.substr(0, end), em/8.F) > width) {
            const auto cut = words.rfind(' ', end - 1);
            if (cut == std::string_view::npos || !cut) break;
            end = cut;
        }
        visit(advance, words.substr(0,end));
        advance += 1.34F * em;
        words.remove_prefix(std::min(end+1, words.size()));
    }
    return advance;
}

inline float key_width(const birch::DrawList &ui, std::string_view label, float em) {
    return std::clamp(ui.text_width(label, .82F*em/8.F) + .6F*em, 1.38F*em, 6.F*em);
}

inline void key(birch::DrawList &ui, float x, float y, std::string_view label, float em) {
    const auto width = key_width(ui, label, em);
    const auto size = std::min(.82F*em/8.F,(width-.5F*em)/std::max(1.F,ui.text_width(label,1.F)));
    birch::ui::hud_rounded_fill(ui, x, y, width, 1.36F*em, 3.F, birch::ui::ui_neutral(1.F, .15F));
    ui.text(std::round(x+.5F*(width-ui.text_width(label,size))), std::round(y+.23F*em),
            std::string(label), size, bright);
}

inline void tracker(birch::DrawList &ui, float width, float height, std::string_view title,
                    std::string_view task, std::string_view binding) {
    namespace style = birch::ui;
    if (!(width>0 && height>0)) return;
    const auto prior = ui.text_style;
    ui.text_style = birch::DrawList::TextStyle::modern;
    const float em = std::min(std::clamp(std::min(width/64.F, height/36.F), 15.F, 28.F),width/40.F);
    const float x = std::max(12.F, width*.023F);
    const float y = std::max(54.F, height*.067F);
    const float w = std::min(19.F*em, width*.42F);
    const float inside = w - 1.5F*em;
    const float body = wrap(ui, task, inside, em, [](float, auto){});
    style::hud_card(ui, x, y, w, 3.2F*em + body);
    const float left = x + .75F*em;
    const float badge = key_width(ui, binding, em*.84F);
    const float titleSize = std::min(em*1.12F/8.F, (inside-badge-.3F*em) / ui.text_width(title,1.F));
    ui.text(std::round(left), std::round(y+.55F*em), std::string(title), titleSize, bright);
    key(ui, left+inside-badge, y+.54F*em, binding, em*.84F);
    ui.rect(left, y+2.F*em, inside, 1.F, divider);
    wrap(ui, task, inside, em, [&](float dy, auto text) {
        ui.text(std::round(left), std::round(y+2.41F*em+dy), std::string(text), em/8.F, bright);
    });
    ui.text_style = prior;
}

struct Row {
    bool visible{}, complete{};
    Entry content{};
};
using Rows = std::array<Row, titles.size()>;

inline Layout book(birch::DrawList &ui, float width, float height, const Rows &rows,
                   int selected, int tracked, std::string_view interact) {
    namespace style = birch::ui;
    using namespace std::literals;
    Layout layout;
    if (!(width>0 && height>0)) return layout;
    const auto prior = ui.text_style;
    ui.text_style = birch::DrawList::TextStyle::modern;
    const bool valid = selected >= 0 && selected < static_cast<int>(rows.size()) && rows[selected].visible;
    const bool active = valid && !rows[selected].complete;
    const auto &entry = valid ? rows[selected].content : Entry{};
    const float count = static_cast<float>(std::ranges::count(rows,true,&Row::visible));
    const auto measure = [](float, std::string_view) {};
    // Layout in ems first, so the expanded task and every visible row share
    // a single scale even at 720p with all six quest lines discovered.
    const float noteWidth = 28.9F;
    const float taskLines = wrap(ui, entry.task, noteWidth, 1.F, measure);
    const float noteLines = wrap(ui, entry.note, noteWidth, .88F, measure);
    const float detail = valid ? taskLines + noteLines + (entry.note.empty() ? 1.F : 1.46F) : 2.6F;
    const float total = 6.4F + count*2.5F + detail;
    const float em = std::min({std::clamp(width*.0183F, 18.F, 32.F), width*.92F/32.F, height*.93F/total});
    const float w = 32.F*em, h = total*em;
    const float x = .5F*(width-w), y = .5F*(height-h);
    const float left=x+em, right=x+w-em;
    const auto line = [&](float px, float py, std::string_view words, float size, birch::Color color) {
        ui.text(std::round(px), std::round(py), std::string(words), size*em/8.F, color);
    };
    ui.rect(0, 0, width, height, {0,0,0,.20F});
    style::hud_card(ui, x, y, w, h);
    line(left,y+.68F*em,"Objectives",1.35F,bright);
    ui.rect(left,y+2.73F*em,right-left,1.F,divider);
    float top = y+2.92F*em;
    if (!valid)
        line(left,top+.6F*em,"No objectives to show yet.",1.F,sub);
    for (int id=0; id<static_cast<int>(rows.size()); ++id) {
        if (!rows[id].visible) continue;
        layout.rows[id] = {left,top,right-left,2.3F*em};
        if (id == selected)
            style::hud_rounded_fill(ui,left,top,right-left,2.3F*em,4.F,style::ui_neutral(1.F,.16F));
        const std::string_view status = rows[id].complete ? "Completed"sv :
                                        id==tracked ? "Tracking"sv : rows[id].content.area;
        line(left+.52F*em,top+.58F*em,titles[id],1.F,bright);
        line(right-.52F*em-ui.text_width(status,.82F*em/8.F),top+.72F*em,status,.82F,sub);
        top+=2.5F*em;
        if (id != selected) continue;
        const auto block = [&](std::string_view content, float offset, float size, birch::Color color) {
            wrap(ui,content,noteWidth*em,size*em,[&](float dy,auto text) {
                line(left+.54F*em,top+offset*em+dy,text,size,color);
            });
        };
        block(entry.task,.19F,1.F,bright);
        block(entry.note,.65F+taskLines,.88F,sub);
        top+=detail*em;
        if (top < y+h-4.F*em)
            ui.rect(left+.54F*em,top-.24F*em,noteWidth*em,1.F,divider);
    }
    ui.rect(left,y+h-3.F*em,right-left,1.F,divider);
    float button=left;
    const auto option = [&](std::string_view binding, std::string_view label, birch::Color color) {
        const float buttonY=y+h-2.25F*em;
        const float labelX=button+key_width(ui,binding,em)+.50F*em;
        key(ui,button,buttonY,binding,em);
        line(labelX,buttonY+.14F*em,label,.93F,color);
        const float buttonEnd=labelX+ui.text_width(label,.93F*em/8.F);
        Hit zone{button,buttonY-.34F*em,buttonEnd-button,2.04F*em};
        button=buttonEnd+1.16F*em;
        return zone;
    };
    if (active)
        layout.toggle=option(interact,selected==tracked ? "Stop tracking"sv : "Track objective"sv,bright);
    layout.close=option("Esc","Close",active ? sub : bright);
    ui.text_style = prior;
    return layout;
}
} // namespace dangerous_cavern::journal_ui
