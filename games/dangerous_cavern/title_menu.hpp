#pragma once

#include "../../app/world_gamepad.hpp"
#include "birch/choice_form.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

namespace dangerous_cavern {

enum class TitleChoice { play, coop, dungeonTest, exit };
inline constexpr std::array titleChoices{TitleChoice::play, TitleChoice::coop, TitleChoice::dungeonTest,
                                         TitleChoice::exit};

struct CoopMenuResult {
    enum class Action { cancel, hostLocal, joinInvite };
    Action action{Action::cancel};
    std::string inviteUri{};
};

// Focus, hit regions and art share one responsive layout. SDL pointer input
// uses logical window coordinates; the native UI uses drawable pixels.
struct TitleLayout {
    float width, height, scale, left, top;
    TitleLayout(float w, float h) noexcept
        : width(w), height(h), scale(std::clamp(std::min(w / 1000.F, h / 570.F), .26F, 1.34F)),
          left(std::clamp(w * .078F, 17.F, 110.F)), top(std::max(12.F, h * .5F - 166.F * scale)) {}
    [[nodiscard]] birch::ui::ChoiceFormRect row(std::size_t index) const noexcept {
        return {left, top + (148.F + 51.F * static_cast<float>(index)) * scale, 268.F * scale, 43.F * scale};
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

// An illustration of Birch Brook, not a world mount. This runs before terrain,
// preference writes or any playable session, and needs no extra runtime assets.
class Backdrop {
  public:
    Backdrop(DrawList &draw, float w, float h) noexcept : draw_(draw), w_(w), h_(h) {}
    void paint() {
        gradient(draw_,0.F,0.F,w_,h_,{.063F,.10F,.16F,1.F},{.075F,.13F,.20F,1.F},
                 {.28F,.27F,.32F,1.F},{.13F,.16F,.23F,1.F});
        rect(.789F,.132F,.043F,.064F,{.63F,.63F,.65F,.10F});
        rect(.794F,.139F,.033F,.050F,{.78F,.76F,.70F,.71F});
        rect(.802F,.146F,.023F,.035F,{.89F,.85F,.77F,.80F});
        for (const Point star : {Point{.52F,.21F},Point{.67F,.18F},Point{.90F,.085F},
                                Point{.71F,.097F},Point{.95F,.182F},Point{.57F,.093F}})
            rect(star.x,star.y,.002F,.0032F,{.76F,.79F,.82F,.65F});
        fold({{0,.53F},{.15F,.38F},{.27F,.43F},{.41F,.32F},{.53F,.42F},{.67F,.23F},
              {.73F,.26F},{.78F,.32F},{.84F,.28F},{1,.39F}}, {.16F,.22F,.30F,1.F});
        fold({{0,.57F},{.16F,.51F},{.30F,.44F},{.40F,.52F},{.49F,.48F},{.56F,.50F},
              {.69F,.38F},{.77F,.46F},{.88F,.36F},{1,.41F}}, {.12F,.19F,.25F,1.F});
        poly({{.605F,.32F},{.67F,.23F},{.73F,.26F},{.782F,.322F},{.729F,.295F},
              {.735F,.323F},{.69F,.290F},{.676F,.321F}}, {.35F,.39F,.46F,.67F});
        poly({{.815F,.319F},{.84F,.28F},{.915F,.33F},{.865F,.316F},{.866F,.331F}},
             {.32F,.36F,.43F,1.F});
        fold({{0,.57F},{.14F,.55F},{.27F,.55F},{.42F,.58F},{.52F,.62F},{.63F,.58F},
              {.74F,.53F},{.84F,.50F},{.91F,.48F},{1,.47F}}, {.08F,.15F,.172F,1.F});
        for (unsigned i=0; i<33U; ++i) {
            const float p = static_cast<float>(i) / 32.F;
            const float x = .50F + .52F*p;
            const float s = static_cast<float>((i*53U)%17U) * .0012F;
            pine(x, .632F - .148F*p + s, .034F + s, {.081F,.154F,.172F,1.F});
        }
        fold({{0,.74F},{.18F,.70F},{.34F,.73F},{.51F,.69F},{.62F,.702F},{.71F,.675F},
              {.83F,.69F},{.93F,.655F},{1,.661F}}, {.091F,.137F,.149F,1.F});
        // Layer the brook back-to-front so the reflection reads as receding water.
        poly({{.742F,.635F},{.784F,.646F},{.837F,.658F},{.757F,.711F},{.828F,.739F},
              {.902F,.808F},{.806F,.905F},{.852F,1.F},{.488F,1.F},{.652F,.897F},
              {.728F,.799F},{.640F,.735F},{.687F,.695F},{.793F,.660F}}, {.11F,.23F,.286F,1.F});
        poly({{.707F,.719F},{.738F,.735F},{.820F,.762F},{.862F,.811F},{.783F,.867F},
              {.804F,.827F},{.805F,.807F},{.756F,.772F},{.676F,.738F}}, {.20F,.32F,.37F,.64F});
        for (unsigned i=0; i<14U; ++i) {
            const float v = static_cast<float>(i)/13.F;
            const float x = .795F - .105F*v + .03F*static_cast<float>((i*11U)%7U)/7.F;
            rect(x,.786F + .18F*v,.014F+.025F*v,.0018F,{.68F,.72F,.74F,.19F-.09F*v});
        }

        cabin(.787F,.646F,.111F);
        cabin(.895F,.638F,.074F);
        cabin(.926F,.631F,.053F);
        poly({{.670F,.702F},{.711F,.674F},{.769F,.676F},{.803F,.685F},{.756F,.704F}},
             {.30F,.226F,.181F,1.F});
        poly({{.672F,.701F},{.756F,.704F},{.803F,.685F},{.799F,.695F},{.756F,.716F},{.672F,.710F}},
             {.168F,.134F,.112F,1.F});
        for (const float x : {.686F,.708F,.737F,.764F,.784F})
            rect(x,.680F,.0028F,.024F,{.43F,.35F,.27F,.86F});
        rect(.685F,.683F,.108F,.0025F,{.45F,.36F,.29F,.88F});
        for (const auto p : {Point{.665F,.695F},Point{.831F,.666F},Point{.899F,.654F}}) {
            rect(p.x,p.y-.025F,.0024F,.026F,{.26F,.22F,.17F,1.F});
            rect(p.x-.003F,p.y-.032F,.008F,.011F,{.72F,.42F,.20F,.15F});
            rect(p.x-.0017F,p.y-.030F,.005F,.007F,{.96F,.68F,.34F,1.F});
        }
        fold({{0,.88F},{.21F,.84F},{.37F,.91F},{.56F,.914F},{.64F,.947F},{.57F,1.F},
              {.89F,1.F},{.88F,.927F},{.91F,.874F},{1,.84F}}, {.054F,.101F,.114F,1.F});
        pine(.965F,.889F,.25F,{.055F,.107F,.126F,1.F});
        pine(.924F,.937F,.235F,{.046F,.092F,.107F,1.F});
        birch(.975F,.996F,.47F);
        birch(.463F,.992F,.36F);
        gradient(draw_,0.F,0.F,w_*.72F,h_,{.018F,.025F,.048F,.96F},{.027F,.04F,.066F,0.F},
                 {.027F,.04F,.066F,0.F},{.013F,.019F,.034F,.99F});
        gradient(draw_,0.F,h_*.81F,w_,h_*.19F,{.012F,.020F,.032F,0.F},{.012F,.020F,.032F,0.F},
                 {.012F,.020F,.032F,.65F},{.012F,.020F,.032F,.65F});
    }
  private:
    Point pixel(Point p) const noexcept { return {p.x*w_,p.y*h_}; }
    void quad(Point a, Point b, Point c, Point d, Color color) {
        for (auto p : {a,b,c,a,c,d}) vertex(draw_,pixel(p),color);
    }
    void rect(float x,float y,float w,float h, Color color) { draw_.rect(x*w_,y*h_,w*w_,h*h_,color); }
    void poly(std::initializer_list<Point> points, Color color) {
        const auto first=points.begin();
        for (auto p=first+1;p+1<points.end();++p)
            for (auto q : {*first,*p,*(p+1)}) vertex(draw_,pixel(q),color);
    }
    void fold(std::initializer_list<Point> edge, Color color) {
        for (auto p=edge.begin();p+1<edge.end();++p)
            quad(*p,*(p+1),{(p+1)->x,1.F},{p->x,1.F},color);
    }
    void pine(float x,float y,float s,Color c) {
        for(unsigned i=0;i<3U;++i) {
            const float n=static_cast<float>(i), r=s*(.12F+.06F*n), tip=y-s+s*.22F*n;
            poly({{x,tip},{x+r,tip+s*.57F},{x-r,tip+s*.57F}},c);
        }
        rect(x-s*.022F,y-s*.3F,s*.044F,s*.31F,c);
    }
    void birch(float x,float y,float h) {
        const float d=h*.040F;
        quad({x-d,y},{x,y},{x-d*.72F,y-h},{x-d*1.53F,y-h},{.35F,.38F,.395F,1.F});
        quad({x-d*.55F,y-.50F*h},{x-d*.30F,y-.54F*h},{x+.095F*h,y-.79F*h},
             {x+.076F*h,y-.76F*h},{.31F,.36F,.39F,1.F});
        for (unsigned i=0;i<8U;++i) {
            const float v=static_cast<float>(i)/8.F;
            rect(x-d*(1.F+.52F*v), y-h*v-.011F, d*(.32F+.21F*static_cast<float>(i%3U)),.004F,
                 {.12F,.17F,.19F,1.F});
        }
    }
    void cabin(float x,float y,float s) {
        const float peak=y-.81F*s;
        const float eave=y-.49F*s;
        quad({x,y},{x+.63F*s,y},{x+.63F*s,eave},{x,eave},{.27F,.218F,.184F,1.F});
        poly({{x+.63F*s,y},{x+s,y-.13F*s},{x+s,eave-.05F*s},{x+.81F*s,peak-.03F*s},
              {x+.63F*s,eave}}, {.19F,.162F,.162F,1.F});
        poly({{x-.075F*s,eave},{x+.29F*s,peak},{x+.81F*s,peak-.03F*s},
              {x+s*1.075F,eave-.04F*s},{x+.61F*s,eave+.015F*s}}, {.111F,.133F,.168F,1.F});
        rect(x+.11F*s,y-.36F*s,.145F*s,.18F*s,{.91F,.629F,.28F,1.F});
        rect(x+.382F*s,y-.36F*s,.145F*s,.18F*s,{.82F,.469F,.21F,1.F});
        rect(x+.172F*s,y-.36F*s,.020F*s,.18F*s,{.42F,.29F,.19F,1.F});
        rect(x+.451F*s,y-.36F*s,.020F*s,.18F*s,{.38F,.26F,.178F,1.F});
    }
    DrawList &draw_;
    float w_,h_;
};
} // namespace title_art

inline void draw_title(birch::Renderer &renderer, const TitleLayout &layout, std::size_t cursor,
                       std::string_view gameVersion) {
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
    constexpr std::array labels{"Play","Co-op","Dungeon Test","Exit"};
    for(std::size_t i=0;i<titleChoices.size();++i) {
        const auto r=layout.row(i);
        const bool focus=i==cursor;
        const bool play=i==0U;
        const auto outline=focus?brass:ui_neutral(.54F,.39F);
        const auto fill=play?ui_neutral(.25F,.92F):ui_neutral(.11F,.79F);
        hud_rounded_fill(ui,r.x,r.y,r.width,r.height,7.F*s,outline);
        hud_rounded_fill(ui,r.x+s,r.y+s,r.width-2.F*s,r.height-2.F*s,6.F*s,fill);
        if(focus) ui.rect(r.x+11.F*s,r.y+11.F*s,2.F*s,r.height-22.F*s,brass);
        ui.text(r.x+22.F*s,r.y+13.F*s,labels[i],1.96F*s,focus||play?ink:quiet);
        if (play) {
            const float ax=r.x+r.width-23.F*s, ay=r.y+r.height*.5F;
            title_art::vertex(ui,{ax-2.F*s,ay-4.F*s},brass);
            title_art::vertex(ui,{ax+3.F*s,ay},brass);
            title_art::vertex(ui,{ax-2.F*s,ay+4.F*s},brass);
        }
    }
    ui.text_style=DrawList::TextStyle::personal;
    ui.text(x,height-29.F*s,std::string(gameVersion),1.33F*s,{.62F,.65F,.69F,.90F});
    renderer.draw({{0,0,0},{0,0,1},78.F,48.F},{},ui);
}

[[nodiscard]] inline std::optional<TitleChoice> title_key(
    std::size_t &cursor, SDL_Scancode key, SDL_Keymod modifiers) noexcept {
    if (key == SDL_SCANCODE_ESCAPE) return TitleChoice::exit;
    if (key == SDL_SCANCODE_1 || key == SDL_SCANCODE_2 || key == SDL_SCANCODE_3)
        return titleChoices[static_cast<std::size_t>(key - SDL_SCANCODE_1)];
    if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_SPACE)
        return titleChoices[cursor];
    const bool backwards = key == SDL_SCANCODE_UP || key == SDL_SCANCODE_LEFT ||
        (key == SDL_SCANCODE_TAB && (modifiers & SDL_KMOD_SHIFT) != 0);
    if (backwards || key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_TAB)
        cursor = (cursor + (backwards ? titleChoices.size() - 1U : 1U)) % titleChoices.size();
    return {};
}

inline std::optional<TitleChoice> choose_title(birch::Renderer &renderer, birch::app::WorldGamepad &gamepad,
                                               std::string_view gameVersion) {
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
            return layout.hit(x*layout.width/static_cast<float>(w),y*layout.height/static_cast<float>(h));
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
                if (const auto row=hit(event.motion.x,event.motion.y)) cursor=*row;
            if (event.type==SDL_EVENT_MOUSE_BUTTON_DOWN&&event.button.windowID==windowId&&
                event.button.button==SDL_BUTTON_LEFT)
                if (const auto row=hit(event.button.x,event.button.y)) return titleChoices[*row];
        }
        draw_title(renderer,layout,cursor,gameVersion);
        SDL_Delay(16);
    }
}

inline void draw_coop_status_screen(birch::Renderer &renderer, std::string_view heading,
                                    std::string_view detail, std::string_view hint,
                                    std::string_view gameVersion) {
    using namespace birch;
    using namespace birch::ui;
    const TitleLayout layout{static_cast<float>(renderer.width()), static_cast<float>(renderer.height())};
    DrawList ui;
    title_art::Backdrop(ui, layout.width, layout.height).paint();
    ui.text_style = DrawList::TextStyle::modern;
    const auto [width, height, s, x, y] = layout;
    constexpr Color ink{.95F, .94F, .91F, 1.F}, quiet{.71F, .75F, .80F, 1.F}, brass{.91F, .72F, .47F, 1.F};
    ui.rect(x, y - 9.F * s, 39.F * s, 2.F * s, brass);
    ui.text(x, y + 5.F * s, "Dangerous Cavern Co-op", 3.2F * s, {.76F, .78F, .83F, 1.F});
    ui.text(x, y + 56.F * s, std::string(heading), 4.6F * s, ink);
    if (!detail.empty())
        ui.text(x, y + 122.F * s, std::string(detail), 1.9F * s, quiet);
    if (!hint.empty())
        ui.text(x, y + 164.F * s, std::string(hint), 1.65F * s, brass);
    ui.text_style = DrawList::TextStyle::personal;
    ui.text(x, height - 29.F * s, std::string(gameVersion), 1.33F * s, {.62F, .65F, .69F, .90F});
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, ui);
}

inline CoopMenuResult choose_coop_menu(birch::Renderer &renderer, birch::app::WorldGamepad &gamepad,
                                       std::string_view gameVersion, std::string_view errorBanner = {}) {
    using namespace birch;
    using namespace birch::ui;
    auto *const window = renderer.window();
    if (!window) return {};
    const auto windowId = SDL_GetWindowID(window);
    std::size_t cursor = 0;
    bool enteringInvite = false;
    std::string inviteText;
    std::string errorText(errorBanner);
    constexpr std::array<std::string_view, 3> items{"Host Local", "Join Invite", "Back"};

    for (;;) {
        const TitleLayout layout{static_cast<float>(renderer.width()), static_cast<float>(renderer.height())};
        const auto [width, height, s, x, y] = layout;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == windowId)) {
                if (enteringInvite) SDL_StopTextInput(window);
                return {CoopMenuResult::Action::cancel, {}};
            }
            if (enteringInvite) {
                if (event.type == SDL_EVENT_TEXT_INPUT && event.text.text) {
                    if (inviteText.size() < 160)
                        inviteText += event.text.text;
                } else if (event.type == SDL_EVENT_KEY_DOWN &&
                           (event.key.windowID == windowId || event.key.windowID == 0U)) {
                    const auto sc = event.key.scancode;
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        enteringInvite = false;
                        SDL_StopTextInput(window);
                    } else if (sc == SDL_SCANCODE_BACKSPACE && !inviteText.empty()) {
                        inviteText.pop_back();
                    } else if (sc == SDL_SCANCODE_V && (event.key.mod & SDL_KMOD_CTRL) != 0) {
                        if (char *clip = SDL_GetClipboardText()) {
                            inviteText += clip;
                            SDL_free(clip);
                            while (!inviteText.empty() &&
                                   (inviteText.back() == '\r' || inviteText.back() == '\n' || inviteText.back() == ' '))
                                inviteText.pop_back();
                        }
                    } else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) {
                        SDL_StopTextInput(window);
                        if (!inviteText.empty())
                            return {CoopMenuResult::Action::joinInvite, inviteText};
                        errorText = "Paste or type a birch-invite:// URI first.";
                        enteringInvite = false;
                    }
                }
                continue;
            }
            gamepad.translate(event, true);
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
                (event.key.windowID == windowId || event.key.windowID == 0U)) {
                const auto sc = event.key.scancode;
                if (sc == SDL_SCANCODE_ESCAPE)
                    return {CoopMenuResult::Action::cancel, {}};
                if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_LEFT)
                    cursor = (cursor + items.size() - 1U) % items.size();
                else if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_TAB)
                    cursor = (cursor + 1U) % items.size();
                else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == SDL_SCANCODE_SPACE) {
                    if (cursor == 0U) return {CoopMenuResult::Action::hostLocal, {}};
                    if (cursor == 1U) {
                        enteringInvite = true;
                        errorText.clear();
                        SDL_StartTextInput(window);
                    } else {
                        return {CoopMenuResult::Action::cancel, {}};
                    }
                }
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.windowID == windowId &&
                event.button.button == SDL_BUTTON_LEFT) {
                int w{}, h{};
                if (SDL_GetWindowSize(window, &w, &h) && w > 0 && h > 0) {
                    const float mx = event.button.x * width / static_cast<float>(w);
                    const float my = event.button.y * height / static_cast<float>(h);
                    for (std::size_t i = 0; i < items.size(); ++i) {
                        if (layout.row(i).contains(mx, my)) {
                            if (i == 0U) return {CoopMenuResult::Action::hostLocal, {}};
                            if (i == 1U) {
                                enteringInvite = true;
                                errorText.clear();
                                SDL_StartTextInput(window);
                            } else {
                                return {CoopMenuResult::Action::cancel, {}};
                            }
                        }
                    }
                }
            }
        }

        DrawList ui;
        title_art::Backdrop(ui, width, height).paint();
        ui.text_style = DrawList::TextStyle::modern;
        constexpr Color ink{.95F, .94F, .91F, 1.F}, quiet{.71F, .75F, .80F, 1.F}, brass{.91F, .72F, .47F, 1.F};
        ui.rect(x, y - 9.F * s, 39.F * s, 2.F * s, brass);
        ui.text(x, y + 5.F * s, "Dangerous Cavern", 3.4F * s, {.76F, .78F, .83F, 1.F});
        ui.text(x, y + 48.F * s, "Co-op", 6.2F * s, ink);
        if (!errorText.empty())
            ui.text(x, y + 118.F * s, errorText, 1.65F * s, {.96F, .44F, .38F, 1.F});
        if (enteringInvite) {
            ui.text(x, y + 150.F * s, "Invite URI (Ctrl+V to paste, Enter to join, Esc to cancel):", 1.75F * s, brass);
            hud_rounded_fill(ui, x, y + 186.F * s, 540.F * s, 44.F * s, 7.F * s, brass);
            hud_rounded_fill(ui, x + s, y + 187.F * s, 538.F * s, 42.F * s, 6.F * s, ui_neutral(.12F, .92F));
            ui.text(x + 14.F * s, y + 199.F * s, inviteText.empty() ? "birch-invite://v1/127.0.0.1:..." : inviteText,
                    1.65F * s, inviteText.empty() ? quiet : ink);
        } else {
            for (std::size_t i = 0; i < items.size(); ++i) {
                const auto r = layout.row(i);
                const bool focus = i == cursor;
                const auto outline = focus ? brass : ui_neutral(.54F, .39F);
                const auto fill = i == 0U ? ui_neutral(.25F, .92F) : ui_neutral(.11F, .79F);
                hud_rounded_fill(ui, r.x, r.y, r.width, r.height, 7.F * s, outline);
                hud_rounded_fill(ui, r.x + s, r.y + s, r.width - 2.F * s, r.height - 2.F * s, 6.F * s, fill);
                if (focus) ui.rect(r.x + 11.F * s, r.y + 11.F * s, 2.F * s, r.height - 22.F * s, brass);
                ui.text(r.x + 22.F * s, r.y + 13.F * s, std::string(items[i]), 1.96F * s, focus || i == 0U ? ink : quiet);
            }
        }
        ui.text_style = DrawList::TextStyle::personal;
        ui.text(x, height - 29.F * s, std::string(gameVersion), 1.33F * s, {.62F, .65F, .69F, .90F});
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78.F, 48.F}, {}, ui);
        SDL_Delay(16);
    }
}
} // namespace dangerous_cavern
