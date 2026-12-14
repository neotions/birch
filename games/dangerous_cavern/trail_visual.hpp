#pragma once
#include "collection_art.hpp"
#include "knockwater_visual.hpp"
#include "trail_rewards.hpp"

namespace dangerous_cavern::trail {
// Fine details sit on the banks. All walkable surfaces and the fallen
// tree itself are part of the packed terrain shared by both simulations.
inline void swallow_bank(DrawList &out,Vec3 eye) {
    using namespace knockwater::art;
    const auto basket=site(1853,237,1559);
    if(lengthSquared(eye-basket)>36.F*36.F) return;
    constexpr Color wicker{.56F,.37F,.19F,1},wood{.37F,.23F,.135F,1};
    for(int k=0;k<=8;++k) {
        const float angle=.392699F*k;
        const auto at=basket+Vec3{0,.21F*std::sin(angle),.23F*std::cos(angle)};
        if(!(k%2)) cube(out,at,{.89F,.035F,.035F},wood,0);
        for(float x:{-.44F,-.25F,.17F,.44F})
            cube(out,at+Vec3{x,0,0},{.045F,.092F,.09F},wicker,0);
    }
    for(int i=0;i<6;++i) {
        const auto stem=site(1848+i,237,1554)+Vec3{0,0,float(i%2)*.2F};
        const float h=.36F+.16F*float(i%3);
        cube(out,stem+Vec3{0,.5F*h,0},{.034F,h,.03F},{.19F,.38F,.11F,1},0);
        for(float s:{-1.F,1.F})
            cube(out,stem+Vec3{0,.5F*h+.08F*s,.07F*s},{.08F,.064F,.16F},{.28F,.46F,.12F,1},s*.4F);
        cube(out,stem+Vec3{0,h,0},{.13F,.12F,.13F},{.95F,.52F,.09F,1},.1F*i);
        cube(out,stem+Vec3{-.04F,h+.072F,0},{.082F,.076F,.08F},{1,.67F,.15F,1},0);
    }
    for (int i=0;i<27;++i) {
        const int x=1845+(i*13)%31;
        const int z=i%2==0 ? (x<1848||x>1863?1562:x<1852||x>1858?1561:1560) : 1555;
        const float size=.048F+.026F*float(i%5);
        cube(out,site(x,237,z),{size*1.6F,size,size},{.4F,.415F,.395F,1},.37F*i);
    }
    for(int i=0;i<29;++i) {
        const int z=1570-i;
        const auto trunk=site(1858,250+(1572-z)/6,z);
        if(i%2==0) cube(out,trunk+Vec3{-.17F,.05F*float(i%6),0},{.024F,.135F,.038F},wood,0);
    }
    for(int k=0;k<4;++k) {
        const int z=1559-3*k;
        for(int j=0;j<9;++j) {
            const auto branch=site(1858,250+(1572-z)/6,z)+Vec3{-.06F*j,.12F+.067F*j*(k%2?-1:1),-.086F*j};
            cube(out,branch,{.127F,.107F,.13F},{.69F,.64F,.53F,1},.36F);
        }
    }
    for(int i=0;i<9;++i) {
        const auto root=site(1857,249,1571+i%5)+Vec3{-.19F,0,.12F*(i%2)};
        for(int j=0;j<4+i%5;++j)
            cube(out,root+Vec3{-.065F*float(j%3),-.15F*j,.06F*j},{.13F,.2F,.125F},wood,0);
    }
}
// A stretch of the same rail, three places. Along the upper path the
// trail of leaves rises away from the floor towards the suspended birch.
inline void rails(DrawList &out, Vec3 eye, bool cave, const Provisions &bag, float seconds) {
    using namespace knockwater::art;
    using flecks::Site;
    for (const auto &rail : flecks::rails) {
        if (cave == (rail.site == Site::brook) || lengthSquared(eye - rail.feet) > 35.F * 35.F) continue;
        const auto at = rail.feet + Vec3{0, 1, 0};
        const bool seen = (bag.saved.unlocks & Rewards::touchedRail) != 0;
        const bool turned = (bag.saved.unlocks & Rewards::turnedRail) != 0;
        const bool responds = rail.site == Site::wood ? seen : rail.site == Site::brook ? turned :
            (seen && (bag.saved.unlocks & Rewards::strangeMatter));
        constexpr Color rust{.65F,.31F,.12F,1}, enamel{.05F,.09F,.12F,1};
        for (float sign : {-1.F, 1.F}) {
            const auto post = at + Vec3{sign * .79F,0,0};
            cube(out, post - Vec3{0,.55F,0}, {.11F,1.2F,.11F}, iron, 0);
            cube(out, post - Vec3{0,.91F,0}, {.23F,.18F,.23F}, enamel, 0);
            cube(out, post + Vec3{0,.04F,0}, {.165F,.09F,.165F}, rust, 0);
            cube(out, post + Vec3{0,.12F,0}, {.12F,.07F,.12F}, silver, 0);
        }
        cube(out, at, {1.62F,.102F,.11F}, iron, 0);
        cube(out, at+Vec3{0,.052F,0}, {1.55F,.013F,.078F}, silver, 0);
        cube(out, at - Vec3{0,.27F,0}, {1.49F,.055F,.066F}, enamel, 0);
        for (float x : {-.046F,.046F})
            cube(out, at + Vec3{x,.01F,0}, {.022F,.12F,.125F}, rust, 0, true);
        if (rail.site == Site::brook && !turned) continue;
        if (rail.site == Site::wood) {
            for (int i=0; i<13; ++i) {
                const float t = std::fmod(seconds * .13F + i * .381966F, 1.F);
                const auto p = at + Vec3{.45F*std::sin(9*t)+.26F*t, t*1.45F, 5.35F*t};
                cube(out, p, {.128F,.03F,.073F}, warm, 16.F*t, true);
            }
        }
        const float distance = responds ? .39F : .12F;
        for (int i = 0; i < 5; ++i) {
            const float a = 1.256637F*i + seconds*.92F;
            const auto v = Vec3{std::sin(a)*distance, .26F + (responds?.17F:.05F)*std::cos(a*2),
                                std::cos(a)*distance*.52F};
            cube(out, at + v, {.047F,.091F,.047F}, violet, a, true);
            cube(out, at + v + Vec3{0,.051F,0}, {.036F,.028F,.036F}, ice, a, true);
        }
        if (!responds) continue;
        // A lake suspended over the hand. The tiny trees cross BOTH marks
        // while the rest of the scene remains still.
        for (int i=-10; i<=10; ++i) {
            const float k = static_cast<float>(i);
            const float y = .84F - .0013F*k*k + .012F*std::sin(seconds*2.F+k*.71F);
            cube(out, at + Vec3{k*.043F,y,0}, {.047F,.027F,.124F}, ice, 0, true);
            cube(out, at + Vec3{k*.043F,y+.033F,0}, {.047F,.039F,.11F}, {.21F,.41F,.91F,1}, 0, true);
        }
        for (int i=0; i<5; ++i) {
            const float x = std::fmod(seconds*.076F + .14F*i,.7F)-.35F;
            const float y = .807F-.76F*x*x;
            const float tall = i%2 ? .76F : 1.12F;
            cube(out,at+Vec3{x,y-.078F,0},{.026F,.15F,.026F},silver,0,true);
            for(int j=0;j<4;++j) {
                const float w=(.118F-j*.027F)*tall;
                cube(out, at + Vec3{x,y-(.077F+.042F*j)*tall,0}, {w,.047F*tall,w},
                     {.28F+.092F*j,.25F+.09F*j,.57F+.109F*j,1},0,true);
            }
        }
        cube(out, at + Vec3{0,.136F,0}, {.033F,.15F,.04F}, ice, .7F, true);
    }
}
inline void draw(DrawList &out, Vec3 eye, bool cave, const Provisions &bag, float seconds = 0) {
    using namespace knockwater::art;
    rails(out, eye, cave, bag, seconds);
    if (!cave) {
        swallow_bank(out,eye);
        const auto axle=site(1439,114,915)+Vec3{0,.16F,0};
        if (lengthSquared(eye-axle)<70.F*70.F) {
            const float phase=float(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()%8000)*.00078539816F;
            for (int k=0;k<8;++k) {
                const float t=phase+.78539816F*k;
                const Vec3 dir{std::cos(t),std::sin(t),0};
                for (int j=1;j<10;++j)
                    cube(out,axle+dir*(.26F*j),{.32F,.32F,1.05F},oak,0,false);
                cube(out,axle+dir*2.76F,{.36F,.36F,1.32F},{.47F,.31F,.18F,1},0,false);
            }
        }
    }
    for (unsigned i = cave ? 4U : 0U; i < (cave ? 8U : 4U); ++i) {
        const Vec3 at = caches[i].at;
        if (lengthSquared(eye - at) > 32.F * 32.F)
            continue;
        const bool opened = (bag.emptyCaches & (1U << i)) != 0;
        const Color wood = i == 1   ? Color{.6F, .42F, .22F, 1}
                           : i == 5 ? Color{.17F, .34F, .32F, 1}
                                    : oak;
        const Color trim = i == 6 ? silver : brass;
        const auto part = [&](Vec3 offset, Vec3 size, Color tint, bool lit = false) {
            cube(out, at + offset, size, tint, 0, lit);
        };
        part({0, .09F, 0}, {.87F, .13F, .61F}, iron);
        for (int n = 0; n < 4; ++n) {
            const float y = .2F + .108F * static_cast<float>(n);
            for (float s : {-1.F, 1.F}) {
                part({0, y, s * .29F}, {.89F, .096F, .075F}, wood);
                part({s * .409F, y, 0}, {.068F, .096F, .56F}, wood);
            }
        }
        for (float s : {-1.F, 1.F}) {
            part({s * .322F, .36F, 0}, {.064F, .46F, .68F}, trim);
            part({s * .322F, .36F, 0}, {.072F, .4F, .69F}, iron);
            part({0, .5F, s * .35F}, {.145F, .13F, .06F}, trim);
            if (!opened)
                part({0, .496F, s * .386F}, {.045F, .064F, .014F}, warm, true);
        }
        if (opened)
            part({0, .82F, -.31F}, {.94F, .55F, .11F}, wood);
        else {
            part({0, .636F, 0}, {.94F, .15F, .69F}, wood);
            part({0, .741F, 0}, {.82F, .07F, .5F}, wood);
            for (float s : {-1.F, 1.F})
                part({.322F * s, .7F, 0}, {.071F, .17F, .7F}, trim);
            if (i == 3)
                part({0, .79F, 0}, {.35F, .025F, .31F}, silver);
        }
    }
    if (cave || lengthSquared(eye - counter) > 45.F * 45.F)
        return;
    const auto piece = [&](Vec3 offset, Vec3 size, Color tint) {
        cube(out, counter + offset, size, tint, 0);
    };
    constexpr Color teal{.1F, .38F, .38F, 1}, hair{.35F, .15F, .1F, 1}, skin{.86F, .6F, .41F, 1};
    piece({0, .55F, 0}, {.46F, 1.09F, .55F}, teal);
    piece({0, 1.13F, 0}, {.39F, .51F, .54F}, teal);
    piece({-.22F, .78F, 0}, {.065F, .83F, .38F}, silver);
    piece({0, 1.55F, 0}, {.38F, .41F, .4F}, skin);
    piece({.08F, 1.69F, 0}, {.43F, .25F, .46F}, hair);
    piece({.31F, 1.68F, 0}, {.19F, .2F, .22F}, hair);
    piece({-.042F, 1.75F, 0}, {.45F, .08F, .48F}, brass);
    for (float s : {-1.F, 1.F}) {
        piece({-.196F, 1.54F, s * .104F}, {.035F, .05F, .055F}, iron);
        piece({-.04F, 1.11F, s * .34F}, {.22F, .42F, .19F}, teal);
        piece({-.18F, .97F, s * .34F}, {.19F, .15F, .15F}, skin);
    }
    for (unsigned i : {1U, 2U}) {
        const auto pos = counter_at(i);
        cube(out, pos + Vec3{0, .39F, 0}, {.58F, .78F, 1.03F}, oak, 0);
        cube(out, pos + Vec3{0, .8F, 0}, {.62F, .095F, 1.08F}, brass, 0);
        for (float z : {-.32F, 0.F, .32F}) {
            const auto at = pos + Vec3{0, 1.F, z};
            cube(out, at, {.2F, .29F, .21F},
                 birch_demo::dangerous_item_spec(i == 1 ? DangerousItem::healingPotion
                                                        : DangerousItem::damagePotion)
                     .color,
                 0);
            cube(out, at + Vec3{0, .19F, 0}, {.11F, .11F, .11F}, silver, 0);
            cube(out, at + Vec3{0, .256F, 0}, {.1F, .05F, .1F}, oak, 0);
        }
    }
}
inline void bag_panel(DrawList &out, float w, float h, Rewards rewards) {
    if (w < 164.F || h < 148.F)
        return;
    const auto prior = out.text_style;
    out.text_style = DrawList::TextStyle::modern;
    const float width = std::min(416.F, w - 32.F);
    const float x = std::floor((w - width) * .5F);
    const bool full = h >= 396.F && width >= 315.F;
    const float y = std::max(3.F, std::floor(h * .5F - (full ? 192.F : 142.F)));
    const auto balance = std::to_string(rewards.coins) + " coins";
    ui::hud_card(out, x, y, width, full ? 80.F : 30.F);
    out.rect(x + 14, y + 10, 9, 10, {.81F, .53F, .17F, 1});
    out.rect(x + 16, y + 8, 5, 14, {.96F, .73F, .26F, 1});
    out.rect(x + 17, y + 10, 2, 7, {1, .91F, .58F, 1});
    out.text(x + 32, y + 8, balance, 1.68F, {1, .82F, .43F, 1});
    if ((rewards.unlocks & Rewards::discount) && width > 300.F) {
        const std::string message = "Mill discount active";
        out.text(x + width - 14.F - out.text_width(message, 1.46F), y + 9, message, 1.46F,
                 {.58F, .86F, .68F, 1});
    }
    if (full) {
        const float tile = std::floor((width - 28.F) / 3.F);
        for (unsigned i = 0; i < collectionArt.size(); ++i) {
            const float left = x + 10.F + static_cast<float>(i) * (tile + 4.F);
            const bool owned = (rewards.unlocks & (1U << i)) != 0;
            ui::hud_rounded_fill(out, left, y + 30.F, tile, 41.F, 4.F, ui::panelInset);
            draw_emblem(out, collectionArt[i], left + 5.F, y + 34.F, 2.F, owned);
            const std::string label = owned ? names[i] : "Unfound";
            const float scale =
                std::min(1.42F, (tile - 47.F) / std::max(1.F, out.text_width(label, 1.F)));
            out.text(left + 42.F, y + 44.F, label, scale,
                     owned ? Color{.92F, .96F, 1, 1} : Color{.60F, .65F, .68F, 1});
        }
    }
    out.text_style = prior;
}
inline void hud(DrawList &out, float w, float h, Vec3, const Provisions &bag,
                std::uint64_t now) {
    const auto old = out.text_style;
    out.text_style = DrawList::TextStyle::modern;
    if (bag.saved.feasting(now)) {
        const auto seconds = bag.saved.feastUntil - now;
        const auto text = "Fisher's Supper   +15%   " + std::to_string(seconds / 60) +
                          (seconds % 60 < 10 ? ":0" : ":") + std::to_string(seconds % 60);
        out.text(20, h * .71F, text, 1.42F, {1, .79F, .39F, 1});
    }
    std::string text;
    if (bag.messageUntil > now)
        text = bag.message;
    if (!text.empty()) {
        const auto size =
            std::min(1.71F, 1.71F * (w - 32.F) / std::max(1.F, out.text_width(text, 1.71F)));
        const float x = (w - out.text_width(text, size)) * .5F;
        out.text(x + 1, h * .22F + 2, text, size, {.02F, .025F, .045F, 1});
        out.text(x, h * .22F, text, size, {1, .86F, .53F, 1});
    }
    out.text_style = old;
}
} // namespace dangerous_cavern::trail
