#pragma once
#include "birch/math.hpp"
#include <optional>
#include <span>

namespace birch {
struct CameraKey {
    float seconds;
    Vec3 eye, target;
    bool cut{};
};
struct CameraPose { Vec3 eye, forward; };
// Immutable, game-owned keys must outlive playback. Sampling never mutates
// the character's pose, camera or controls. No pose means ordinary view.
class CameraSequence {
    std::span<const CameraKey> keys_;
    float time_{};
  public:
    bool play(std::span<const CameraKey> keys,float elapsed=0.F) {
        stop();
        if(keys.size()<2 || keys.front().seconds!=0 || !std::isfinite(elapsed) || elapsed<0) return false;
        for(std::size_t i=0;i<keys.size();++i) {
            const auto &k=keys[i];
            if(!std::isfinite(k.seconds) || !finite(k.eye) || !finite(k.target) ||
               (i && k.seconds<=keys[i-1].seconds) || k.eye==k.target) return false;
        }
        keys_=keys;advance(elapsed);return active();
    }
    void stop(){keys_={};time_=0;}
    bool active()const{return !keys_.empty();}
    [[nodiscard]] float elapsed() const noexcept { return time_; }
    void advance(float dt) {
        if(!active())return;
        if(!std::isfinite(dt) || dt<0 || (time_+=dt)>=keys_.back().seconds)stop();
    }
    std::optional<CameraPose> sample(std::optional<Vec3> follow={}) const {
        if(!active())return {};
        std::size_t i=1;
        while(i+1<keys_.size() && keys_[i].seconds<=time_)++i;
        const auto &a=keys_[i-1],&b=keys_[i];
        const float u=b.cut?0.F:(time_-a.seconds)/(b.seconds-a.seconds);
        const float t=u*u*(3-2*u);
        const Vec3 eye=a.eye+(b.eye-a.eye)*t;
        const auto look=follow.value_or(a.target+(b.target-a.target)*t);
        if(!finite(look) || lengthSquared(look-eye)<.00001F)return {};
        return CameraPose{eye,normalized(look-eye)};
    }
};
} // namespace birch
