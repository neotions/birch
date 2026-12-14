#pragma once

#include "class_equipment_specs.hpp"
#include "encounter_audio.hpp"
#include "progression.hpp"
#include <cmath>
#include <string>

namespace dangerous_cavern {

// Compare the authoritative level before and after a simulation update.
// An arrival snapshot is a baseline, even if the previous visit was at level 1.
class LevelUp {
    unsigned level_{}, gained_{};
    birch::GrowthTick at_{};

  public:
    bool observe(unsigned before, unsigned after, birch::GrowthTick tick, bool arrival,
                 birch::WorldSoundFacts *facts, birch::Vec3 listener) {
        if (arrival) {
            gained_ = 0;
            return false;
        }
        if (!before || after <= before || after > levelThresholds.size())
            return false;
        level_ = after;
        gained_ = after - before;
        at_ = tick;
        if (facts)
            facts->game_cue(tick, listener, encounter_cue_id(EncounterSound::level));
        return true;
    }

    [[nodiscard]] bool active(double tick) const {
        return gained_ && tick >= static_cast<double>(at_) &&
               tick - static_cast<double>(at_) < 3.1 * birch::kWorldTicksPerSecond;
    }

    void draw(birch::DrawList &out, float w, float h, double tick, std::string_view equipment = {}) const {
        using namespace birch;
        const auto t = static_cast<float>((tick - static_cast<double>(at_)) / kWorldTicksPerSecond);
        if (!active(tick) || w < 240 || h < 145)
            return;
        const auto old = out.text_style;
        out.text_style = DrawList::TextStyle::modern;
        const float a = std::clamp(std::min(t * 8.F, (3.1F - t) * 2.F), 0.F, 1.F);
        const float s = std::clamp(std::min(w / 760.F, h / 510.F), .64F, 1.3F);
        const float x = std::floor(w * .5F);
        const float y = std::floor(h * .30F + (1.F - a) * 5.F);
        const Color gold{1, .78F, .36F, a}, cream{1, .95F, .80F, a};
        const Color ink{.03F, .045F, .062F, .88F * a};
        const auto rect = [&](float dx, float dy, float width, float height, Color c) {
            out.rect(std::round(x + dx * s), std::round(y + dy * s),
                     std::max(1.F, std::round(s * width)), std::max(1.F, std::round(s * height)),
                     c);
        };
        const auto label = [&](const std::string &text, float dy, float size, Color c) {
            out.text(std::floor(x - out.text_width(text, size * s) * .5F), std::floor(y + dy * s),
                     text, size * s, c);
        };
        // A small stepped brass nameplate and two sprays of pixel sparks.
        rect(-103, -22, 206, 44, ink);
        for (int sign : {-1, 1}) {
            const float side = static_cast<float>(sign);
            rect(side * 107.F - 4, -14, 8, 28, ink);
            rect(side * 111.F - 2, -7, 4, 14, gold);
            rect(side * 85.F - 10, -7, 20, 1, gold);
            rect(side * 70.F - 2, -8, 4, 3, cream);
            for (int i = 0; i < 12; ++i) {
                const float phase = (t - .046F * (i % 5)) / 1.16F;
                if (phase <= 0 || phase >= 1)
                    continue;
                const float d = 104.F + (14.F + (i * 17) % 53) * (2.F - phase) * phase;
                const float rise = (37.F + (i * 31) % 89) * phase - 72.F * phase * phase;
                const float size = (i % 3 + 1.F) * (1.F - phase) + 1;
                rect(side * d, -rise, size, size,
                     {1, .69F + .14F * (i % 3), .34F, a * (1.F - phase)});
            }
        }
        rect(-74, -23, 148, 1, gold);
        rect(-74, 22, 148, 1, gold);
        label("LEVEL  " + std::to_string(level_), -17, 2.25F, gold);
        label("+" + std::to_string(gained_ * 10U) + "% base health and damage", 5, 1.28F, cream);
        if (!equipment.empty() && level_ >= classEquipmentLevel && level_ - gained_ < classEquipmentLevel) {
            rect(-103, 26, 206, 22, ink);
            label(std::string(equipment) + " unlocked", 31.F, 1.33F, gold);
        }
        out.text_style = old;
    }
};

} // namespace dangerous_cavern
