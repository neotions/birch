#pragma once

#include "birch/world_play.hpp"

namespace dangerous_cavern {

enum class EncounterSound { heavy, burrower, spore, shade, lightning, hurt };

inline void play_encounter_sound(birch::WorldPlay &play,birch::Vec3 position,EncounterSound sound) {
    using birch::SoundCue;
    SoundCue cue{};
    switch (sound) {
    case EncounterSound::heavy: cue=SoundCue::gameAction4; break;
    case EncounterSound::burrower: cue=SoundCue::gameAction5; break;
    case EncounterSound::spore: cue=SoundCue::gameAction6; break;
    case EncounterSound::shade: cue=SoundCue::gameAction7; break;
    case EncounterSound::lightning: cue=SoundCue::gameAction8; break;
    case EncounterSound::hurt: cue=SoundCue::gameAction9; break;
    }
    if (auto *facts=play.sound_facts())
        facts->item_action(play.time(),position,cue);
}

} // namespace dangerous_cavern
