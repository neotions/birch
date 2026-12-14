#pragma once

#include "../../app/world_gamepad.hpp"
#include "birch/choice_form.hpp"
#include "class_equipment_specs.hpp"
#include "progression.hpp"

#include <algorithm>
#include <cmath>
#include <array>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

namespace dangerous_cavern {

enum class TitleChoice { play, coop, dungeonTest, feedback, presence, exit };
#ifdef _WIN32
inline constexpr std::array titleChoices{TitleChoice::play, TitleChoice::coop, TitleChoice::dungeonTest, TitleChoice::feedback, TitleChoice::exit};
inline constexpr std::array titleLabels{"Play", "Multiplayer", "Dungeon Test", "Feedback", "Exit"};
#else
inline constexpr std::array titleChoices{TitleChoice::play, TitleChoice::dungeonTest, TitleChoice::exit};
inline constexpr std::array titleLabels{"Play", "Dungeon Test", "Exit"};
#endif

[[nodiscard]] inline std::filesystem::path character_profile(TitleChoice mode,
                                                              const std::filesystem::path &profile) {
    return mode == TitleChoice::play ? profile : std::filesystem::path{};
}

// Seed the character before WorldPlay computes health and observes level changes.
// Offscreen previews also use the test kit, but skip the title selection.
[[nodiscard]] inline constexpr birch::AttributeRange title_experience(TitleChoice mode) {
    auto xp = experienceRange;
    if (mode == TitleChoice::dungeonTest)
        xp.initial = levelThresholds.at(classEquipmentLevel - 1U);
    return xp;
}

// Focus, hit regions and art share one responsive layout. SDL pointer input
// uses logical window coordinates; the native UI uses drawable pixels.
struct TitleLayout {
    float width, height, scale, left, top;
    TitleLayout(float w, float h) noexcept
        : width(w), height(h), scale(std::clamp(std::min(w / 1000.F, h / 640.F), .26F, 1.34F)),
          left(std::clamp(w * .078F, 17.F, 110.F)), top(std::max(12.F, h * .5F - 166.F * scale)) {}
    [[nodiscard]] birch::ui::ChoiceFormRect row(std::size_t index) const noexcept {
        return {left, top + (148.F + 51.F * static_cast<float>(index)) * scale, 268.F * scale, 43.F * scale};
    }
    [[nodiscard]] birch::ui::ChoiceFormRect discord() const noexcept {
        return {left, height - 65.F * scale, 268.F * scale, 28.F * scale};
    }
    [[nodiscard]] std::optional<std::size_t> hit(float x, float y) const noexcept {
        for (std::size_t i = 0; i < titleChoices.size(); ++i)
            if (row(i).contains(x,y)) return i;
        return {};
    }
};

namespace title_art {
using birch::Color;
using birch::DrawList;
using birch::Vec3;
struct Point { float x, y; };
inline void vertex(DrawList &draw, Point pos, Color color) {
    draw.vertices.push_back({{pos.x,pos.y,0.F},{0.F,0.F,1.F},color});
}
inline void gradient(DrawList &draw, float x, float y, float w, float h,
                     Color tl, Color tr, Color br, Color bl) {
    const Point a{x,y}, b{x+w,y}, c{x+w,y+h}, d{x,y+h};
    vertex(draw,a,tl); vertex(draw,b,tr); vertex(draw,c,br);
    vertex(draw,a,tl); vertex(draw,c,br); vertex(draw,d,bl);
}

class Backdrop {
    DrawList &draw_;
    float w_,h_;
  public:
    Backdrop(DrawList &draw,float w,float h):draw_(draw),w_(w),h_(h){}
    void paint() {
        draw_.backdrop=1;
        gradient(draw_,0,0,w_*.61F,h_,{.01F,.024F,.04F,.84F},{0,0,0,0},
                 {0,0,0,0},{.013F,.026F,.034F,.9F});
    }
};
} // namespace title_art

inline void draw_title(birch::Renderer &renderer, const TitleLayout &layout, std::size_t cursor,
                       std::string_view gameVersion, [[maybe_unused]] bool sharing = false) {
    using namespace birch;
    using namespace birch::ui;
    DrawList ui;
    title_art::Backdrop(ui,layout.width,layout.height).paint();
    ui.text_style=DrawList::TextStyle::modern;
    const auto [width,height,s,x,y]=layout;
    constexpr Color ink{.95F,.94F,.91F,1.F}, quiet{.71F,.75F,.80F,1.F}, brass{.91F,.72F,.47F,1.F};
    ui.rect(x,y-9.F*s,39.F*s,2.F*s,brass);
    ui.text(x,y+5.F*s,"Dangerous",4.0F*s,{.76F,.78F,.83F,1.F});
    ui.text(x,y+48.F*s,"Cavern",6.9F*s,ink);
    for(std::size_t i=0;i<titleChoices.size();++i) {
        const auto r=layout.row(i);
        const bool focus=i==cursor;
        const bool play=i==0U;
        const auto outline=focus?brass:ui_neutral(.54F,.39F);
        const auto fill=play?ui_neutral(.25F,.92F):ui_neutral(.11F,.79F);
        hud_rounded_fill(ui,r.x,r.y,r.width,r.height,7.F*s,outline);
        hud_rounded_fill(ui,r.x+s,r.y+s,r.width-2.F*s,r.height-2.F*s,6.F*s,fill);
        if(focus) ui.rect(r.x+11.F*s,r.y+11.F*s,2.F*s,r.height-22.F*s,brass);
        ui.text(r.x+22.F*s,r.y+13.F*s,titleLabels[i],1.96F*s,focus||play?ink:quiet);
        if (play) {
            const float ax=r.x+r.width-23.F*s, ay=r.y+r.height*.5F;
            title_art::vertex(ui,{ax-2.F*s,ay-4.F*s},brass);
            title_art::vertex(ui,{ax+3.F*s,ay},brass);
            title_art::vertex(ui,{ax-2.F*s,ay+4.F*s},brass);
        }
    }
#ifdef _WIN32
    const auto toggle = layout.discord();
    hud_rounded_fill(ui,toggle.x,toggle.y,toggle.width,toggle.height,6.F*s,ui_neutral(.08F,.75F));
    ui.text(toggle.x+12.F*s,toggle.y+7.F*s,"Discord activity   [D]",1.5F*s,quiet);
    ui.text(toggle.x+218.F*s,toggle.y+7.F*s,sharing?"On":"Off",1.5F*s,sharing?brass:quiet);
#endif
    ui.text_style=DrawList::TextStyle::personal;
    ui.text(x,height-29.F*s,std::string(gameVersion),1.33F*s,{.62F,.65F,.69F,.90F});
    renderer.draw({{0,0,0},{0,0,1},78.F,48.F},{},ui);
}

[[nodiscard]] inline std::optional<TitleChoice> title_key(
    std::size_t &cursor, SDL_Scancode key, SDL_Keymod modifiers) noexcept {
    if (key == SDL_SCANCODE_ESCAPE) return TitleChoice::exit;
    if (key == SDL_SCANCODE_1) return TitleChoice::play;
#ifdef _WIN32
    if (key == SDL_SCANCODE_2) return TitleChoice::coop;
    if (key == SDL_SCANCODE_4) return TitleChoice::feedback;
    if (key == SDL_SCANCODE_D) return TitleChoice::presence;
#endif
    if (key == SDL_SCANCODE_3) return TitleChoice::dungeonTest;
    if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_SPACE)
        return titleChoices[cursor];
    const bool backwards = key == SDL_SCANCODE_UP || key == SDL_SCANCODE_LEFT ||
        (key == SDL_SCANCODE_TAB && (modifiers & SDL_KMOD_SHIFT) != 0);
    if (backwards || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_TAB)
        cursor = (cursor + (backwards ? titleChoices.size() - 1U : 1U)) % titleChoices.size();
    return {};
}

inline std::optional<TitleChoice> choose_title(birch::Renderer &renderer, birch::app::WorldGamepad &gamepad,
                                               std::string_view gameVersion, bool sharing = false) {
    auto *const window=renderer.window();
    if (!window) return {};
    const auto windowId=SDL_GetWindowID(window);
    const auto makeLayout=[&] { return TitleLayout{static_cast<float>(renderer.width()),
                                                 static_cast<float>(renderer.height())}; };
    std::size_t cursor=0;
    for (;;) {
        const auto layout=makeLayout();
        const auto hit=[&](float x,float y) -> std::optional<std::size_t> {
            int w{},h{};
            if (!SDL_GetWindowSize(window,&w,&h)||w<=0||h<=0) return {};
            x *= layout.width / static_cast<float>(w);
            y *= layout.height / static_cast<float>(h);
#ifdef _WIN32
            if (layout.discord().contains(x,y)) return titleChoices.size();
#endif
            return layout.hit(x,y);
        };
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type==SDL_EVENT_QUIT ||
                (event.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED&&event.window.windowID==windowId))
                return {};
            gamepad.translate(event,true);
            if (event.type==SDL_EVENT_KEY_DOWN&&!event.key.repeat&&
                (event.key.windowID==windowId||event.key.windowID==0U)) {
                if (const auto choice=title_key(cursor,event.key.scancode,event.key.mod))
                    return choice;
            }
            if (event.type==SDL_EVENT_MOUSE_MOTION&&event.motion.windowID==windowId)
                if (const auto row=hit(event.motion.x,event.motion.y); row && *row<titleChoices.size()) cursor=*row;
            if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN&&event.button.windowID==windowId&&
                event.button.button==SDL_BUTTON_LEFT)
                if (const auto row=hit(event.button.x,event.button.y))
                    return *row==titleChoices.size() ? TitleChoice::presence : titleChoices[*row];
        }
        draw_title(renderer,layout,cursor,gameVersion,sharing);
        SDL_Delay(16);
    }
}

} // namespace dangerous_cavern
