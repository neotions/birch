#pragma once
#include "hazard_rules.hpp"
#include "birch/world_play.hpp"
#include <array>
#include <cmath>
#include <stdexcept>

namespace birch_demo {

class HazardWalkthrough {
public:
    void step(birch::WorldPlay &play, HazardRules &rules) {
        using namespace birch;
        if (!play.ready() || done_)
            return;
        if (play.time() > 9500U)
            throw std::runtime_error("Hazardous walkthrough did not finish; stage " + std::to_string(stage_) +
                " at " + std::to_string(play.position().x) + "," + std::to_string(play.position().z));
        const auto tick = [&](MotorInput input={}, std::optional<Vec3> use={}, std::optional<ItemUseRequest> item={}) {
            play.tick(input,use,item);
            rules.update(play);
        };
        // Fixed-tick locomotion through the authored trail. No teleports, and
        // berry pickup uses the same ray shown as the camera crosshair.
        if (stage_ < route.size()) {
            if (play.time() < 80U) { tick(); return; }
            const auto p = feet(route[stage_]);
            auto delta = p - play.position(); delta.y = 0.F;
            if (lengthSquared(delta) > .09F) {
                const auto heading = normalized(delta);
                smooth(normalized(heading+Vec3{0.F,-.065F,0.F}));
                tick({heading * std::min(1.F,.35F+length(delta))});
            } else {
                ++stage_;
                tick();
            }
            return;
        }
        switch (stage_ - route.size()) {
        case 0: {
            const auto exposure = hazardous_exposures().front();
            const auto center = (exposure.min + exposure.max) * .5F;
            auto delta = center - play.position(); delta.y = 0.F;
            if (!stung_) {
                const auto statuses = play.player_effects();
                stung_ = std::ranges::any_of(statuses, [](const auto &e) { return e.name == "Sting"; });
            }
            if (!stung_ && lengthSquared(delta) > .05F) {
                smooth(normalized(normalized(delta)+Vec3{0.F,-.20F,0.F}));
                tick({normalized(delta)*.8F});
            } else {
                smooth(normalized(center - play.eye()));
                tick();
                if (stung_ && play.health() < play.maximum_health()) {
                    ++stage_;
                    pauseUntil_ = play.time()+80;
                }
            }
            break;
        }
        case 1:
            if (play.time() < pauseUntil_) { tick(); break; }
            if (walk(exitRoute[exitLeg_],tick,play) && ++exitLeg_ == exitRoute.size())
                ++stage_;
            break;
        case 2: {
            if (!play.held_item().empty()) { ++stage_; pauseUntil_=play.time()+50; break; }
            const auto figures = play.figures();
            Vec3 point{};
            float best=1.e9F;
            bool any=false;
            for (const auto &item: figures) {
                if (!item.pickup || item.name != "Moonberry") continue;
                const auto center=(item.bounds.min+item.bounds.max)*.5F;
                const auto d=lengthSquared(center-play.eye());
                if (d<best) {best=d;point=center;any=true;}
            }
            if (!any) { tick(); break; }
            smooth(normalized(point-play.eye()));
            const auto found=play.hover(play.eye(),aim_);
            if (found && found->name=="Moonberry" && ticksSinceClick_==0) {
                tick({},aim_);
                ticksSinceClick_=1;
            } else if (best>4.F) {
                Vec3 delta=point-play.position(); delta.y=0.F;
                if (lengthSquared(delta)>.09F)
                    tick({normalized(delta)*.70F});
                else
                    tick();
            } else tick();
            break;
        }
        case 3: {
            if (play.time() < pauseUntil_) { tick(); break; }
            const auto request=play.held_item_use();
            if (!request) throw std::runtime_error("Walkthrough lost the Moonberry");
            healthAtCure_=play.health();
            tick({}, {}, request);
            if (!play.held_item().empty() || !play.player_effects().empty())
                throw std::runtime_error("Moonberry did not clear Sting");
            pauseUntil_=play.time()+140;
            ++stage_;
            break;
        }
        case 4:
            if (play.time() < pauseUntil_) { tick(); break; }
            if (play.health()!=healthAtCure_) throw std::runtime_error("Damage continued after the cure");
            if (walk({505,630},tick,play)) {
                pauseUntil_=play.time()+270;
                ++stage_;
            }
            break;
        default: {
            auto target=feet({534,652})+Vec3{0.F,1.8F,0.F};
            for (const auto &f:play.figures())
                if (f.name.find("frog")!=std::string_view::npos &&
                    lengthSquared(f.bounds.min-play.eye())<64.F) {
                    target=(f.bounds.min+f.bounds.max)*.5F;
                    break;
                }
            smooth(normalized(target-play.eye()));
            tick();
            done_=play.time()>=pauseUntil_;
            break;
        }
        }
    }
    [[nodiscard]] bool done() const { return done_; }
    [[nodiscard]] birch::Vec3 aim() const { return aim_; }
    [[nodiscard]] std::string_view caption() const {
        if (stage_ < 3) return "1  |  Terra firme trail";
        if (stage_ < route.size()) return "2  |  Bamboo gap and the floodplain";
        if (stage_ == route.size()) return "3  |  Stingleaf causes a timed Health drain";
        if (stage_ <= route.size()+2) return "4  |  Find a Moonberry by the water";
        if (stage_ == route.size()+3) return "5  |  Use Moonberry to cure Sting";
        if (stage_ == route.size()+4) return "5  |  Sting cured; Health no longer drains";
        return "6  |  Night wildlife at the oxbow";
    }
private:
    struct Stop { int x,z; };
    static constexpr std::array<Stop,5> route{{{488,558},{492,573},{495,588},{505,597},{508,600}}};
    static constexpr std::array<Stop,3> exitRoute{{{505,605},{503,610},{504,615}}};
    static birch::Vec3 feet(Stop c) {
        return {(static_cast<float>(c.x)+.5F)*birch::kWorldVoxelSize,0.F,
                (static_cast<float>(c.z)+.5F)*birch::kWorldVoxelSize};
    }
    void smooth(birch::Vec3 target) {
        if (birch::lengthSquared(target) > .1F)
            aim_ = birch::normalized(birch::lerp(aim_,target,.085F));
    }
    template<class Tick>
    bool walk(Stop to, const Tick &tick, const birch::WorldPlay &play) {
        auto delta=feet(to)-play.position(); delta.y=0.F;
        if (birch::lengthSquared(delta)<.12F) { tick(); return true; }
        const auto heading=birch::normalized(delta);
        smooth(birch::normalized(heading+birch::Vec3{0.F,-.065F,0.F}));
        tick({heading * std::min(1.F,.30F+birch::length(delta))});
        return false;
    }
    birch::Vec3 aim_{0.F,-.075F,.997F};
    std::size_t stage_{}, exitLeg_{};
    birch::GrowthTick pauseUntil_{};
    unsigned ticksSinceClick_{};
    float healthAtCure_{};
    bool stung_{}, done_{};
};

} // namespace birch_demo
