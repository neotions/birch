#pragma once

#include "birch/render.hpp"
#include "birch/world_play.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>

namespace dangerous_cavern {

// A confirmed HP change is not the same event as an attack attempt, a
// ward absorb, or the attacker's hit marker. Don't show red for the latter.
class IncomingHit {
public:
    [[nodiscard]] static IncomingHit from_snapshot(std::optional<birch::Vec3> origin,
                                                   birch::GrowthTick tick, float committedDamage) noexcept {
        IncomingHit hit;
        if (origin && tick && committedDamage > 0.F) {
            hit.origin_ = *origin;
            hit.tick_ = tick;
            hit.damage_ = committedDamage;
        }
        return hit;
    }

    bool record(const birch::EntityRegistry &entities, const birch::EntityHitConfirmed &hit,
                birch::EntityHandle player, birch::GrowthTick now) {
        if (hit.target != player || hit.actor == player || hit.attribute != birch::Attribute::health ||
            !(hit.appliedDelta < 0.F)) return false;
        const auto *attacker=entities.get(hit.actor);
        if (!attacker) return false;
        const bool sameBurst=tick_ && now>=*tick_ && now-*tick_<birch::kWorldTicksPerSecond/4;
        damage_=(sameBurst?damage_:0.F)-hit.appliedDelta;
        origin_=attacker->position;
        tick_=now;
        return true;
    }

    [[nodiscard]] float opacity(birch::GrowthTick now) const noexcept {
        constexpr auto duration=birch::kWorldTicksPerSecond * 3 / 4;
        if (!tick_ || now<*tick_ || now-*tick_>=duration) return 0.F;
        const auto t=static_cast<float>(now-*tick_)/static_cast<float>(duration);
        return .92F*(1.F-t*t);
    }

    [[nodiscard]] float damage() const noexcept { return damage_; }
    enum class Side { front, right, back, left };
    [[nodiscard]] Side side(birch::Vec3 eye,birch::Vec3 aim) const {
        using namespace birch;
        const auto f=normalized(Vec3{aim.x,0.F,aim.z});
        const auto d=normalized(Vec3{origin_.x-eye.x,0.F,origin_.z-eye.z});
        const float across=dot(cross(Vec3{0,1,0},f),d), ahead=dot(f,d);
        if (std::abs(across)>std::abs(ahead)) return across>0.F?Side::right:Side::left;
        return ahead<0.F?Side::back:Side::front;
    }

    void draw(birch::DrawList &ui,float width,float height,birch::Vec3 eye,
              birch::Vec3 aim,birch::GrowthTick now) const {
        using namespace birch;
        const auto alpha=opacity(now);
        if (alpha<=0.F) return;
        const auto where=side(eye,aim);
        const Color edge{.65F,.025F,.017F,alpha*.58F};
        const Color fade{edge.r,edge.g,edge.b,0.F};
        const auto v=[&](float x,float y,Color c){return DrawVertex{{x,y,0},{0,0,1},c};};
        const auto quad=[&](DrawVertex a,DrawVertex b,DrawVertex c,DrawVertex d) {
            ui.vertices.insert(ui.vertices.end(),{a,b,c,a,c,d});
        };
        // Non-strobing color at the edges leaves the crosshair and enemy
        // silhouette readable. The attacker side gets a deeper band.
        const float deep=std::clamp(height*.16F,46.F,132.F);
        const float thin=deep*.40F;
        const float left=where==Side::left?deep:thin, right=where==Side::right?deep:thin;
        const float top=where==Side::front?deep:thin, bottom=where==Side::back?deep:thin;
        quad(v(0,0,edge),v(width,0,edge),v(width-right,top,fade),v(left,top,fade));
        quad(v(width,0,edge),v(width,height,edge),v(width-right,height-bottom,fade),v(width-right,top,fade));
        quad(v(width,height,edge),v(0,height,edge),v(left,height-bottom,fade),v(width-right,height-bottom,fade));
        quad(v(0,height,edge),v(0,0,edge),v(left,top,fade),v(left,height-bottom,fade));

        const Color signal{1.F,.40F,.32F,alpha};
        const float cx=width*.5F,cy=height*.5F;
        const float reach=std::clamp(height*.14F,57.F,105.F);
        const float dx=where==Side::right?1.F:where==Side::left?-1.F:0.F;
        const float dy=where==Side::back?1.F:where==Side::front?-1.F:0.F;
        const auto px=cx+dx*reach,py=cy+dy*reach;
        const auto cue=[&](float along,float across,Color c) {
            return v(px+dx*along-dy*across,py+dy*along+dx*across,c);
        };
        quad(cue(-4,-19,signal),cue(7,0,signal),cue(2,0,signal),cue(-9,-19,signal));
        quad(cue(7,0,signal),cue(-4,19,signal),cue(-9,19,signal),cue(2,0,signal));

        // Exact health actually lost, not the attempted hit's nominal damage.
        // Combine only the tightly spaced damage in the same burst.
        char number[32]{};
        const int precision=damage_<1.F || std::abs(damage_-std::round(damage_))>.05F?1:0;
        std::snprintf(number,sizeof(number),"-%.*f HP",precision,static_cast<double>(damage_));
        const auto old=ui.text_style;
        ui.text_style=DrawList::TextStyle::personal;
        constexpr float scale=2.15F;
        const auto wide=std::max(92.F,ui.text_width(number,scale)+22.F);
        const auto y=cy+44.F;
        ui.rect(cx-wide*.5F,y,wide,29.F,{.14F,.016F,.014F,alpha*.87F});
        ui.rect(cx-wide*.5F,y,wide,2.F,signal);
        ui.text(cx-ui.text_width(number,scale)*.5F,y+6.F,number,scale,{1.F,.83F,.77F,alpha});
        ui.text_style=old;
    }

private:
    birch::Vec3 origin_{};
    float damage_{};
    std::optional<birch::GrowthTick> tick_;
};

} // namespace dangerous_cavern
