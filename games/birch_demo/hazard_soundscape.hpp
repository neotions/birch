#pragma once
#include "audio/hazardous_audio.hpp"
#include "birch/world_scene.hpp"
#include <algorithm>

namespace birch_demo {

class HazardSoundscape {
public:
    explicit HazardSoundscape(const birch::WorldDefinition &world) {
        constexpr std::array anchors{
            Sample{488,553,kHazardousInsectsLoop,.39F},
            Sample{497,589,kHazardousInsectsLoop,.30F},
            Sample{505,622,kHazardousInsectsLoop,.27F},
            Sample{511,631,kHazardousFrogsLoop,.53F},
            Sample{515,636,kHazardousFrogsLoop,.24F},
        };
        for (std::size_t i=0; i<anchors.size(); ++i) {
            const auto &a=anchors[i];
            const auto base=static_cast<float>(world.ground_height(a.x,a.z))*birch::kWorldVoxelSize;
            origin_[i]={1001U+i, {(static_cast<float>(a.x)+.5F)*birch::kWorldVoxelSize,
                                base+1.F, (static_cast<float>(a.z)+.5F)*birch::kWorldVoxelSize},
                        birch::SoundCue::none, a.gain, a.loop};
        }
    }
    void append(birch::SoundSnapshot &state) const {
        std::array<std::size_t,5> order{0,1,2,3,4};
        const auto distance=[&](auto i) { return birch::lengthSquared(origin_[i].position-state.listener); };
        std::ranges::sort(order, {}, distance);
        for (const auto i : std::span{order}.first(3)) {
            if (state.count == state.sources.size())
                return;
            state.sources[state.count++]=origin_[i];
        }
    }

private:
    struct Sample { int x,z; birch::SoundLoopId loop; float gain; };
    std::array<birch::SoundSource,5> origin_{};
};

} // namespace birch_demo
