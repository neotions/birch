#pragma once

#include "birch/lighting.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>

namespace birch {

// One owner per view. The game supplies identity and importance, the engine
// bounds work and smooths admission. A redraw must not advance the fade.
struct LightHistory {
    struct Entry {
        std::uint64_t id{};
        float weight{};
    };
    std::array<Entry, kMaxDynamicPointLights> slots{};
};

class LightSelection {
    struct Candidate {
        std::uint64_t id{};
        float score{}, weight{};
        PointLight light{};
    };
    std::array<Candidate, kMaxDynamicPointLights> best_{};
    std::size_t count_{};
    LightHistory previous_;
    float step_;

  public:
    LightSelection(const LightHistory &previous, float fadeStep)
        : previous_(previous),
          step_(std::isfinite(fadeStep) ? std::clamp(fadeStep, 0.F, 1.F) : 1.F) {}

    void offer(std::uint64_t id, float score, const PointLight &light, bool immediate = false) {
        if (!id || !(score > 0.F) || !std::isfinite(score) || !(light.radius > 0.F) ||
            !std::isfinite(light.radius) || !finite(light.position) || !finite(light.color))
            return;
        float weight = immediate ? 1.F : step_;
        for (const auto &old : previous_.slots) {
            if (old.id == id) {
                if (old.weight > .05F)
                    score *= 1.15F;
                weight = std::min(1.F, old.weight + weight);
                break;
            }
        }
        // Sort only the bounded result. Resolve ties by ID so producer
        // iteration order cannot make overlapping lights change priority.
        std::size_t at = 0;
        while (at < count_ &&
               (best_[at].score > score || (best_[at].score == score && best_[at].id < id)))
            ++at;
        if (at == best_.size())
            return;
        std::size_t end = std::min(count_, best_.size() - 1);
        for (std::size_t i = 0; i < count_; ++i) {
            if (best_[i].id != id)
                continue;
            if (i < at)
                return;
            end = i;
            --count_;
            break;
        }
        for (auto i = end; i > at; --i)
            best_[i] = best_[i - 1];
        best_[at] = {id, score, weight, light};
        count_ = std::min(best_.size(), count_ + 1);
    }

    std::size_t publish(LightHistory &history, std::span<PointLight> lights) const {
        history = {};
        const auto n = std::min(lights.size(), count_);
        for (std::size_t i = 0; i < n; ++i) {
            history.slots[i] = {best_[i].id, best_[i].weight};
            lights[i] = best_[i].light;
            lights[i].color *= best_[i].weight;
        }
        return n;
    }
};

} // namespace birch
