#pragma once
#include "birch/camera_sequence.hpp"
#include "birch/render.hpp"
#include <algorithm>
#include <cmath>
#include <string>
#include "knockwater_state.hpp"
#include "knockwater_layout.hpp"
#include "between_flecks.hpp"

namespace dangerous_cavern {
class CavernCamera {
    using Key=birch::CameraKey;
    using Vec=birch::Vec3;
    enum class Moment { none, arrival, bridge, hart, iron } moment_{};
    std::array<Key, 4> railShots_{};
    flecks::Site railSite_{};
    std::optional<std::uint32_t> railSerial_;
    birch::CameraSequence camera_;
    bool seenBrook_{},crossing_{};
    unsigned hunt_{},generation_{};
    static constexpr std::array brookShots{
        Key{0,{427,38.4F,303},{429,39,309}},
        Key{1.9F,{431,39.7F,300},{427.8F,39,309}},
        Key{2,{461,48,286},{468,44,268},true},
        Key{3.6F,{463.6F,47.2F,285},{468,44,268}},
        Key{3.7F,{431,39.6F,295},{429,42,309},true},
        Key{5.4F,{431.6F,39.5F,296},{430,41,309}}};
    static constexpr std::array spanShots{
        Key{0,{401,97,192},{406,94,199}},
        Key{1.2F,{402,97,198},{406,94,204}},
        Key{2.6F,{405,96,201},{406,94,212}}};
    static constexpr std::array tarnShots{
        Key{0,{385,36.55F,244},{391,36.1F,245}},
        Key{2,{391,36.65F,245},{396,36.2F,245}},
        Key{4,{394,37.1F,246},{400,37.5F,245}},
        Key{6.8F,{395,37.7F,247},{400,39,245}}};
  public:
    bool active()const{return camera_.active();}
    [[nodiscard]] float title_opacity() const noexcept {
        if (moment_ != Moment::arrival || !active()) return 0.F;
        const float t = camera_.elapsed();
        const float a = std::clamp(std::min((t-.28F)/.72F, (4.95F-t)/.85F), 0.F, 1.F);
        return a*a*(3.F-2.F*a);
    }
    void draw_title(birch::DrawList &ui, float width, float height) const {
        if (moment_ == Moment::iron && active()) {
            const bool upstream = railSite_ == flecks::Site::wood;
            const bool downstream = railSite_ == flecks::Site::upfall;
            const char *first = upstream ? "A voice comes through the iron." :
                downstream ? "You roll Strange Matter between two flecks of rust." :
                "You know that voice now. It's yours.";
            const char *reply = upstream ? "\"Hold still. There's a birch growing out of your shadow.\"" :
                downstream ? "A whole forest passes under your thumb." :
                "\"I'm still holding on. How long have you been gone?\"";
            const auto style = ui.text_style;
            ui.text_style = birch::DrawList::TextStyle::modern;
            const float s = std::min(width/1280.F, height/720.F);
            const auto line = [&](const char *text, float y, float size, birch::Color ink) {
                const float x = std::round((width - ui.text_width(text, size*s))*.5F);
                ui.text(x+1,y*height+2,text,size*s,{.01F,.02F,.04F,.94F});
                ui.text(x,y*height,text,size*s,ink);
            };
            ui.rect(0,height*.783F,width,height*.151F,{.016F,.021F,.044F,.79F});
            line(first,.807F,1.68F,{.78F,.73F,.97F,1});
            line(reply,.856F,2.05F,{.96F,.98F,1,1});
            ui.text_style = style;
            return;
        }
        const float a = title_opacity();
        if (a <= 0.F) return;
        static const std::string name{"Birch Brook"};
        const auto style = ui.text_style;
        ui.text_style = birch::DrawList::TextStyle::modern;
        const float scale = std::min(width/1280.F, height/720.F);
        const float size = scale * 5.1F;
        const float x = std::round((width-ui.text_width(name,size))*.5F);
        const float y = std::round(height*.735F);
        const float shadow = std::max(1.F, std::round(2.F*scale));
        ui.text(x+shadow,y+shadow,name,size,{.035F,.025F,.016F,.88F*a});
        ui.text(x,y,name,size,{1.F,.954F,.825F,a});
        ui.text_style = style;
    }
    bool skip() {
        const bool vote=moment_==Moment::hart;
        moment_=Moment::none;camera_.stop();return vote;
    }
    std::optional<birch::CameraPose> sample(float dt,bool cave,Vec eye,bool unavailable,
            const knockwater::ExpeditionView &view,bool entrant,bool introduce,
            const Provisions *bag = nullptr) {
        const bool touched = bag && railSerial_ && *railSerial_ != bag->railSerial;
        if (bag) railSerial_ = bag->railSerial;
        if(unavailable) {skip();return {};}
        if(!cave && introduce && !seenBrook_) {
            seenBrook_=true;
            moment_=Moment::arrival;
            camera_.play(brookShots);
        }
        if(cave) {
            if(generation_!=view.generation){generation_=view.generation;crossing_=false;hunt_=0;skip();}
            if(!(view.openings&2))crossing_=false;
            if((view.openings&2) && !crossing_) {
                crossing_=true;
                if(lengthSquared(eye-knockwater::logJam)<49) {
                    moment_=Moment::bridge;
                    camera_.play(spanShots);
                }
            }
            if(entrant && view.reveal && hunt_!=view.attempt) {
                hunt_=view.attempt;
                moment_=Moment::hart;
                camera_.play(tarnShots,(960-view.reveal)/120.F);
            }
            if(moment_==Moment::hart && (!entrant || !view.reveal))skip();
        }
        // Only a fresh, personal discovery can take the camera. Stay at
        // the player's own eye for the entire shot, even at the rail ends.
        if (touched && !active() && bag->railCue && bag->railCue <= flecks::rails.size()) {
            const auto rail = flecks::rails[bag->railCue - 1];
            const auto spot = rail.feet + Vec{0, 1, 0};
            if (cave != (rail.site == flecks::Site::brook) && lengthSquared(eye-spot)<16.F &&
                std::hypot(eye.x-spot.x,eye.z-spot.z)>.35F) {
                const auto high = spot + Vec{0,.67F,0};
                railShots_ = {Key{0,eye,spot},Key{.82F,eye,high},
                              Key{2.45F,eye,high},Key{3.15F,eye,spot}};
                railSite_=rail.site;
                moment_=Moment::iron;
                camera_.play(railShots_);
            }
        }
        if (moment_==Moment::iron && active() && lengthSquared(eye-railShots_[0].eye)>.04F) skip();
        camera_.advance(dt);
        auto pose=camera_.sample();
        if(!pose)return {};
        if(moment_==Moment::hart) {
            for(const auto &enemy:view.enemies) if(enemy.species==knockwater::Species::hart){
                const auto delta=enemy.feet-knockwater::hart;
                if(lengthSquared(delta)>1.F) {
                    // Preserve the alternate hunt's approach from the opposite bank.
                    pose->eye=enemy.feet+Vec{-6.F*pose->forward.x,pose->eye.y-36.F,3.5F};
                    pose->forward=birch::normalized(enemy.feet+Vec{0,2.F,0}-pose->eye);
                }
                break;
            }
        }
        return pose;
    }
};
} // namespace dangerous_cavern
