#pragma once

#include "campaign_protocol.hpp"
#include "encounter_audio.hpp"

namespace dangerous_cavern::campaign {

// Each visit owns an ordered stream of committed releases. A rolling snapshot
// can repeat a release or deliver several casts made in the same host tick.
class WandReleasePlayback {
  public:
    // A newly arrived or reconnected listener should not hear old casts.
    void baseline(const PublicView &view) noexcept {
        last_ = view.wandReleases.empty() ? 0 : view.wandReleases.back().serial;
    }

    void observe(const PublicView &view, Area area, std::uint64_t actor, birch::Vec3 listener,
                 birch::WorldSoundFacts *facts) {
        if (area != view.area)
            return;
        for (const auto &release : view.wandReleases) {
            if (release.serial <= last_)
                continue;
            last_ = release.serial;
            const auto at = actor == release.caster ? listener : release.origin;
            if (!facts || lengthSquared(at - listener) >= wandSoundRange * wandSoundRange)
                continue;
            facts->item_action(view.tick - release.age, at, release.cue);
        }
    }

  private:
    std::uint64_t last_{};
};

} // namespace dangerous_cavern::campaign
