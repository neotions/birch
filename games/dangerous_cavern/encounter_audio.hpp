#pragma once

#include "birch/audio.hpp"
#include "birch/world_play.hpp"

#include <array>
#include <filesystem>

namespace dangerous_cavern {

inline constexpr float wandSoundRange = 22.F;

[[nodiscard]] inline std::array<birch::AudioActionAsset, 3> wand_audio_assets(
    const std::filesystem::path &audioDir) {
    return {
        birch::AudioActionAsset{birch::SoundCue::gameAction1, audioDir / "wand-flux.wav", wandSoundRange},
        birch::AudioActionAsset{birch::SoundCue::gameAction2, audioDir / "wand-ice.wav", wandSoundRange},
        birch::AudioActionAsset{birch::SoundCue::gameAction3, audioDir / "wand-fire.wav", wandSoundRange},
    };
}

enum class EncounterSound : birch::GameSoundId {
    heavy = 1,
    burrower = 2,
    spore = 3,
    shade = 4,
    lightning = 5,
    hurt = 6,
    shell = 7,
    level = 8,
    bite = 9,
    reel = 10,
    chop = 11,
    sizzle = 12,
};

[[nodiscard]] constexpr birch::GameSoundId encounter_cue_id(EncounterSound sound) noexcept {
    return static_cast<birch::GameSoundId>(sound);
}

[[nodiscard]] inline std::array<birch::GameSoundAsset, 12> encounter_audio_assets(
    const std::filesystem::path &audioDir) {
    return {
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::heavy), audioDir / "enemy-giant.wav", 22.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::burrower), audioDir / "enemy-burrower.wav", 22.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::spore), audioDir / "enemy-spore.wav", 22.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::shade), audioDir / "enemy-shade.wav", 22.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::lightning), audioDir / "enemy-lightning.wav", 22.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::hurt), audioDir / "player-hurt.wav", 0.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::shell), audioDir / "shell-clack.wav", 16.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::level), audioDir / "level-up.wav", 0.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::bite), audioDir / "skill-bite.wav", 19.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::reel), audioDir / "skill-reel.wav", 18.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::chop), audioDir / "skill-chop.wav", 16.F},
        birch::GameSoundAsset{encounter_cue_id(EncounterSound::sizzle), audioDir / "skill-sizzle.wav", 10.F},
    };
}

inline void play_encounter_sound(birch::WorldPlay &play, birch::Vec3 position, EncounterSound sound) {
    if (auto *facts = play.sound_facts())
        facts->game_cue(play.time(), position, encounter_cue_id(sound));
}

} // namespace dangerous_cavern
