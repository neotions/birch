#include "../games/birch_demo/demo_world_play.hpp"
#include "../games/dangerous_cavern/encounter_audio.hpp"
#include "birch/audio.hpp"
#include "birch/world_play.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <set>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;
const std::filesystem::path assets = std::filesystem::path(BIRCH_SOURCE_DIR) / "engine/assets";

bool settle(WorldPlay &world) {
    for (int i = 0; i < 10000 && !world.ready(); ++i) {
        world.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return world.ready();
}

float peak(std::span<const float> pcm) {
    float result = 0;
    for (float sample : pcm)
        result = std::max(result, std::abs(sample));
    return result;
}

TEST(AudioFacts, RealContactDistanceAndOrderedEvents) {
    WorldSoundFacts facts(29);
    for (std::uint64_t tick = 1; tick < 200; ++tick) {
        facts.movement(tick, {}, {}, true, true, false, false, false, 0.F, SoundCue::wood);
        facts.movement(tick, {}, {.02F, 0, 0}, false, false, false, false, false, 0.F, SoundCue::wood);
        facts.movement(tick, {}, {.02F, 0, 0}, true, true, false, false, false, 0.F, SoundCue::none);
        facts.movement(tick, {}, {.02F, 0, 0}, true, true, true, true, true, 0.F, SoundCue::wood);
    }
    EXPECT_FALSE(facts.pop());
    for (std::uint64_t tick = 200; tick < 264; ++tick)
        facts.movement(tick, {}, {.040F, 0, 0}, true, true, false, false, false, 0.F, SoundCue::wood);
    auto step = facts.pop();
    ASSERT_TRUE(step);
    EXPECT_EQ(step->cue, SoundCue::wood);
    EXPECT_FALSE(facts.pop());
    facts.movement(264, {}, {}, true, false, false, true, false, -4.F, SoundCue::wood);
    const auto splash = facts.pop();
    const auto landing = facts.pop();
    ASSERT_TRUE(splash && landing);
    EXPECT_EQ(splash->cue, SoundCue::splash);
    EXPECT_EQ(landing->cue, SoundCue::landing);
    EXPECT_EQ(landing->surface, SoundCue::wet);
    EXPECT_EQ(splash->tick, landing->tick);
    EXPECT_EQ(splash->session, 29U);
    EXPECT_LT(splash->order, landing->order);
    EXPECT_FALSE(facts.pop());
}

TEST(AudioFacts, MatchesWalkSprintAndWadeCadence) {
    const auto check = [](float speed, bool wet, float stepsPerSecond, unsigned elapsedTicks) {
        WorldSoundFacts facts(1);
        std::uint64_t first = 0, last = 0;
        unsigned steps = 0;
        for (std::uint64_t tick = elapsedTicks; tick <= 10 * kWorldTicksPerSecond; tick += elapsedTicks) {
            facts.movement(tick, {}, {speed * kWorldFixedStep * elapsedTicks, 0, 0}, true, true,
                           wet, wet, false, 0.F, SoundCue::gravel, elapsedTicks);
            if (const auto cue = facts.pop()) {
                EXPECT_EQ(cue->cue, wet ? SoundCue::wet : SoundCue::gravel);
                if (!steps)
                    first = cue->tick;
                last = cue->tick;
                ++steps;
            }
        }
        ASSERT_GT(steps, 2U);
        const float seconds = static_cast<float>(last - first) * kWorldFixedStep;
        EXPECT_NEAR(static_cast<float>(steps - 1) / seconds, stepsPerSecond, .03F);
    };
    for (const auto elapsedTicks : {1U, 2U}) {
        check(5.6F, false, 2.30F, elapsedTicks);
        check(10.15F, false, 3.30F, elapsedTicks);
        check(4.62F, true, 1.78F, elapsedTicks);
    }
}


TEST(AudioMixer, CavernLevelChimeAndArmorContactProduceAudio) {
    const auto dir = assets.parent_path().parent_path() / "games/dangerous_cavern/audio";
    const std::array cues{GameSoundAsset{7,dir/"shell-clack.wav",16.F},
                          GameSoundAsset{8,dir/"level-up.wav",0.F}};
    for (const auto &cue : cues) {
        AudioMixer mixer(assets, {}, {}, {}, {}, cues);
        mixer.publish({.session=1, .tick=6}, {.master=1.F, .effects=1.F, .ambience=0.F});
        std::array<float,8192> pcm{};
        mixer.render(pcm);
        ASSERT_TRUE(mixer.enqueue({1,6,0,{},SoundCue::none,SoundCue::none,0,1.F,cue.id}));
        mixer.render(pcm);
        EXPECT_EQ(mixer.diagnostics().lastMixedGameCue,cue.id);
        EXPECT_TRUE(std::ranges::any_of(pcm,[](float v){return std::abs(v)>.001F;}));
    }
}

TEST(AudioMixer, RegisteredGameCuesSupportPositionalCenteredGainAndUnregisteredSafety) {
    const auto clip = assets.parent_path().parent_path() / "games/dangerous_cavern/audio/enemy-lightning.wav";
    const std::array actions{
        AudioActionAsset{SoundCue::gameAction1, clip},
    };
    constexpr GameSoundId kPositional = 5;
    constexpr GameSoundId kCenteredHurt = 6;
    constexpr GameSoundId kHalfGain = 7;
    constexpr GameSoundId kUnregistered = 12;
    constexpr GameSoundId kFinalSlot = static_cast<GameSoundId>(kMaxGameSoundCues);
    constexpr GameSoundId kOverflow = static_cast<GameSoundId>(kMaxGameSoundCues + 4U);
    const std::array gameCues{
        GameSoundAsset{kPositional, clip, 24.F, 1.F},
        GameSoundAsset{kCenteredHurt, clip, 0.F, 1.F},
        GameSoundAsset{kHalfGain, clip, 0.F, .5F},
        GameSoundAsset{kFinalSlot, clip, 0.F, 1.F},
        GameSoundAsset{0U, clip, 0.F, 1.F},         // Reserved ID ignored.
        GameSoundAsset{kOverflow, clip, 0.F, 1.F},  // Overflow ID ignored.
    };
    const auto renderStock = [&](SoundCue cue, Vec3 position, float effects) {
        AudioMixer mixer(assets, {}, {}, actions, {}, gameCues);
        mixer.publish({.session = 1, .tick = 6}, {.master = 1.F, .effects = effects, .ambience = 0.F});
        std::array<float, 8192> pcm{};
        mixer.render(pcm);
        EXPECT_TRUE(mixer.enqueue({1, 6, 0, position, cue}));
        mixer.render(pcm);
        EXPECT_EQ(mixer.diagnostics().lastMixedCue, cue);
        std::array<float, 2> stereo{};
        for (std::size_t i = 0; i < pcm.size(); ++i)
            stereo[i % 2] = std::max(stereo[i % 2], std::abs(pcm[i]));
        return stereo;
    };
    const auto renderGame = [&](GameSoundId id, Vec3 position, float effects, bool expectMixed = true) {
        AudioMixer mixer(assets, {}, {}, actions, {}, gameCues);
        mixer.publish({.session = 1, .tick = 6}, {.master = 1.F, .effects = effects, .ambience = 0.F});
        std::array<float, 8192> pcm{};
        mixer.render(pcm);
        EXPECT_TRUE(mixer.enqueue({1, 6, 0, position, SoundCue::none, SoundCue::none, 0, 1.F, id}));
        mixer.render(pcm);
        if (expectMixed)
            EXPECT_EQ(mixer.diagnostics().lastMixedGameCue, id);
        else
            EXPECT_EQ(mixer.diagnostics().mixedEvents, 0U);
        std::array<float, 2> stereo{};
        for (std::size_t i = 0; i < pcm.size(); ++i)
            stereo[i % 2] = std::max(stereo[i % 2], std::abs(pcm[i]));
        return stereo;
    };
    const auto right = renderGame(kPositional, {5.F, 0, 0}, 1.F);
    const auto left = renderGame(kPositional, {-5.F, 0, 0}, 1.F);
    EXPECT_GT(right[1], .08F);
    EXPECT_GT(right[1], right[0] * 2.F);
    EXPECT_NEAR(right[0], left[1], .00001F);
    EXPECT_NEAR(right[1], left[0], .00001F);
    EXPECT_FLOAT_EQ(renderGame(kPositional, {25.F, 0, 0}, 1.F)[1], 0.F);
    EXPECT_FLOAT_EQ(renderGame(kPositional, {5.F, 0, 0}, 0.F)[1], 0.F);
    const auto stock = renderStock(SoundCue::gameAction1, {100.F, 0, 0}, 1.F);
    const auto hurt = renderGame(kCenteredHurt, {100.F, 0, 0}, 1.F);
    EXPECT_EQ(stock, hurt);
    EXPECT_EQ(hurt, renderGame(kFinalSlot, {100.F, 0, 0}, 1.F));
    EXPECT_GT(hurt[0], .08F);
    EXPECT_FLOAT_EQ(hurt[0], hurt[1]);
    const auto half = renderGame(kHalfGain, {100.F, 0, 0}, 1.F);
    EXPECT_NEAR(half[0], hurt[0] * .5F, .001F);
    const auto unregistered = renderGame(kUnregistered, {0, 0, 0}, 1.F, false);
    EXPECT_FLOAT_EQ(unregistered[0], 0.F);
    EXPECT_FLOAT_EQ(unregistered[1], 0.F);
    const auto overflow = renderGame(kOverflow, {0, 0, 0}, 1.F, false);
    EXPECT_FLOAT_EQ(overflow[0], 0.F);
    EXPECT_FLOAT_EQ(overflow[1], 0.F);
}

TEST(AudioMixer, HitConfirmationIsCenteredDryAndUsesEffectsLevel) {
    const auto clip = assets.parent_path().parent_path() / "games/birch_demo/audio/hit-confirm.wav";
    const auto render = [&](bool submerged, bool paused, float effects) {
        AudioMixer mix(assets, {}, clip);
        mix.publish({.session = 1, .tick = 6, .submerged = submerged, .paused = paused},
                    {.master = 1.F, .effects = effects, .ambience = 0.F});
        // Let the normal master-volume ramp settle before the transient.
        std::array<float, 8192> pcm{};
        mix.render(pcm);
        ASSERT_TRUE(mix.enqueue({1, 6, 0, {100.F, 0.F, 0.F}, SoundCue::hitConfirm}));
        mix.render(pcm);
        if (paused || effects == 0.F) {
            EXPECT_EQ(peak(pcm), 0.F);
        } else {
            EXPECT_EQ(mix.diagnostics().mixedEvents, 1U);
            EXPECT_EQ(mix.diagnostics().lastMixedCue, SoundCue::hitConfirm);
            EXPECT_GT(peak(pcm), .25F);
            EXPECT_LT(peak(pcm), .8F);
            for (std::size_t i = 0; i < pcm.size(); i += 2)
                EXPECT_FLOAT_EQ(pcm[i], pcm[i+1]);
        }
    };
    render(false, false, 1.F);
    render(true, false, 1.F);
    render(false, true, 1.F);
    render(false, false, 0.F);
}

TEST(AudioMixer, CriticalConfirmationIsDistinctDryAndModestlyLouder) {
    const auto root = assets.parent_path().parent_path() / "games/birch_demo/audio";
    const auto render = [&](SoundCue cue, bool submerged, bool configured) {
        AudioMixer mix(assets, {}, root / "hit-confirm.wav", {},
                       configured ? root / "hit-critical.wav" : std::filesystem::path{});
        mix.publish({.session = 1, .tick = 6, .submerged = submerged},
                    {.master = 1.F, .effects = 1.F, .ambience = 0.F});
        std::array<float, 8192> pcm{};
        mix.render(pcm);
        EXPECT_TRUE(mix.enqueue({1, 6, 0, {100.F, 0.F, 0.F}, cue}));
        mix.render(pcm);
        EXPECT_EQ(mix.diagnostics().mixedEvents, 1U);
        EXPECT_EQ(mix.diagnostics().lastMixedCue, configured ? cue : SoundCue::hitConfirm);
        return pcm;
    };
    const auto normal = render(SoundCue::hitConfirm, false, true);
    const auto critical = render(SoundCue::hitCritical, false, true);
    EXPECT_EQ(critical, render(SoundCue::hitCritical, true, true));
    EXPECT_EQ(normal, render(SoundCue::hitCritical, false, false));
    EXPECT_GT(peak(critical), peak(normal) * 1.10F);
    EXPECT_LT(peak(critical), peak(normal) * 1.24F);
    for (std::size_t i = 0; i < critical.size(); i += 2)
        EXPECT_FLOAT_EQ(critical[i], critical[i+1]);
}

TEST(AudioMixer, RegisteredItemActionAssetPlaysOnlyItsSlot) {
    const auto path = assets.parent_path().parent_path() / "games/birch_demo/audio/wand-release.wav";
    const std::array clips{AudioActionAsset{SoundCue::gameAction1, path}};
    AudioMixer mixer(assets, {}, {}, clips);
    mixer.publish({.session = 1, .tick = 6}, {.master = 1.F, .effects = 1.F, .ambience = 0.F});
    std::array<float, 8192> pcm{};
    mixer.render(pcm);
    ASSERT_TRUE(mixer.enqueue({1, 6, 0, {}, SoundCue::gameAction2}));
    mixer.render(pcm);
    EXPECT_EQ(peak(pcm), 0.F);
    ASSERT_TRUE(mixer.enqueue({1, 6, 0, {}, SoundCue::gameAction1}));
    mixer.render(pcm);
    EXPECT_EQ(mixer.diagnostics().mixedEvents, 1U);
    EXPECT_EQ(mixer.diagnostics().lastMixedCue, SoundCue::gameAction1);
    EXPECT_GT(peak(pcm), .19F);
}

TEST(AudioMixer, CavernWandsPlayForCasterAndNearbyPartyOnly) {
    const auto clips = dangerous_cavern::wand_audio_assets(
        assets.parent_path().parent_path() / "games/dangerous_cavern/audio");
    for (const auto &clip : clips) {
        SCOPED_TRACE(clip.wav.string());
        const auto play = [&](float distance) {
            AudioMixer mixer(assets, {}, {}, clips);
            mixer.publish({.session = 1, .tick = 10, .forward = {0, 0, 1}},
                          {.master = 1.F, .effects = 1.F, .ambience = 0.F});
            std::array<float, 8192> pcm{};
            mixer.render(pcm);
            EXPECT_TRUE(mixer.enqueue({1, 10, 0, {distance, 0, 0}, clip.slot}));
            mixer.render(pcm);
            std::array<float, 2> peaks{};
            for (size_t i = 0; i < pcm.size(); ++i)
                peaks[i % 2] = std::max(peaks[i % 2], std::abs(pcm[i]));
            return peaks;
        };
        const auto self = play(0.F);
        EXPECT_GT(self[0], .01F);
        EXPECT_FLOAT_EQ(self[0], self[1]);
        const auto peer = play(4.F);
        EXPECT_GT(peer[1], .01F);
        EXPECT_GT(peer[1], peer[0] * 2.F);
        const auto distant = play(dangerous_cavern::wandSoundRange + 1.F);
        EXPECT_FLOAT_EQ(distant[0] + distant[1], 0.F);
    }
}

TEST(AudioMixer, PansActualPcmAndKeepsUiDry) {
    const auto right = audio_spatial_gains({}, {0, 0, 1}, {4, 0, 0}, 25);
    const auto left = audio_spatial_gains({}, {0, 0, -1}, {4, 0, 0}, 25);
    const auto center = audio_spatial_gains({}, {1, 0, 0}, {4, 0, 0}, 25);
    EXPECT_GT(right.right, right.left * 3.F);
    EXPECT_GT(left.left, left.right * 3.F);
    EXPECT_FLOAT_EQ(center.left, center.right);
    EXPECT_LT(audio_spatial_gains({}, {0, 0, 1}, {12, 0, 0}, 25).right, right.right);

    SoundSnapshot scene{.session = 1, .tick = 6};
    const auto render = [&](bool wet, bool mono, SoundCue cue) {
        AudioMixer mix(assets);
        EXPECT_TRUE(mix.has_loon());
        scene.submerged = wet;
        mix.publish(scene, {1, 1, 1, mono});
        std::vector<float> pcm(48000);
        mix.render(pcm);
        EXPECT_TRUE(mix.enqueue({1, 6, 7, {4, 0, 0}, cue}));
        mix.render(pcm);
        return pcm;
    };
    const auto ui = render(false, false, SoundCue::ui);
    EXPECT_GT(peak(ui), .01F);
    EXPECT_EQ(ui, render(true, false, SoundCue::ui));
    const auto loon = render(false, false, SoundCue::loon);
    const auto mono = render(false, true, SoundCue::loon);
    double leftEnergy = 0, rightEnergy = 0;
    float monoError = 0.F;
    for (std::size_t i = 0; i < loon.size(); i += 2) {
        leftEnergy += loon[i] * loon[i];
        rightEnergy += loon[i + 1] * loon[i + 1];
        monoError = std::max(monoError, std::abs(mono[i] - mono[i + 1]));
    }
    EXPECT_FLOAT_EQ(monoError, 0.F);
    EXPECT_GT(rightEnergy, leftEnergy * 8);
    EXPECT_GT(peak(mono), .01F);
    EXPECT_LT(peak(render(true, false, SoundCue::loon)), peak(loon) * .70F);
}

TEST(AudioMixer, CoalescesControlsAndDropsOldAndOverloadedEvents) {
    AudioMixer mix(assets);
    SoundSnapshot world{.session = 3, .tick = 190};
    world.sources[0] = {1, {0, 0, 1}, SoundCue::shore, 1.F};
    world.count = 1;
    mix.publish(world, {});
    std::array<float, 512> pcm{};
    for (int i = 0; i < 50; ++i)
        mix.render(pcm);
    EXPECT_GT(peak(pcm), .002F);
    auto fresh = SoundSnapshot{.session = 4, .tick = 150};
    mix.publish({}, {});
    mix.publish(fresh, {});
    EXPECT_TRUE(mix.enqueue({3, 190, 0, {}, SoundCue::wood}));
    EXPECT_TRUE(mix.enqueue({4, 100, 0, {}, SoundCue::wood}));
    for (int i = 0; i < 200; ++i)
        (void)mix.enqueue({4, 150, 0, {}, SoundCue::wood});
    mix.render(pcm);
    const auto stress = mix.diagnostics();
    EXPECT_GE(stress.staleEvents, 2U);
    EXPECT_GT(stress.queueDrops, 0U);
    EXPECT_GT(stress.voiceDrops, 0U);
    EXPECT_LE(stress.mixedVoices, kAudioVoices);
    EXPECT_EQ(stress.minFrames, 256U);
    EXPECT_EQ(stress.maxFrames, 256U);
    for (int i = 0; i < 150; ++i)
        mix.render(pcm);
    EXPECT_FLOAT_EQ(peak(pcm), 0.F);
}

TEST(AudioWorld, SameJoltReplayWithOutputDisabledUnavailableAndMixing) {
    constexpr float offset = static_cast<float>(kWorldSceneCenter - 2048);
    const Vec3 wood = Vec3{2061.5F + offset, 33.F, 2060.5F + offset} * kWorldVoxelSize;
    AudioMixer mix(assets);
    EXPECT_STREQ(audio_backend_name(), "disabled");
    EXPECT_FALSE(open_audio_device(mix));
    std::array<float, 800> pcm{};
    for (auto mode : {WorldMode::mini, WorldMode::peaceful}) {
        DemoWorldPlay silent(mode), unavailable(mode), mixed(mode);
        unavailable.enable_sound(1);
        mixed.enable_sound(2);
        for (auto *world : {&silent, &unavailable, &mixed}) {
            world->teleport(wood);
            ASSERT_TRUE(settle(*world));
            for (int i = 0; i < 35; ++i)
                world->tick({});
            ASSERT_TRUE(world->grounded());
        }
        EXPECT_EQ(mixed.position(), silent.position());
        EXPECT_FALSE(mixed.sound_facts()->pop());
        unsigned woodSteps = 0;
        float loudest = 0.F;
        for (int i = 0; i < 440; ++i) {
            // Walk into the house wall, then hold forward against it.
            const MotorInput input{{1, 0, 0}};
            for (auto *world : {&silent, &unavailable, &mixed})
                world->tick(input);
            EXPECT_EQ(mixed.time(), silent.time());
            EXPECT_EQ(mixed.position(), silent.position());
            EXPECT_EQ(unavailable.position(), silent.position());
            EXPECT_EQ(mixed.grounded(), silent.grounded());
            EXPECT_EQ(mixed.water_movement(), silent.water_movement());
            mix.publish(mixed.sound_snapshot({1, 0, 0}, false), {});
            while (const auto event = mixed.sound_facts()->pop()) {
                if (event->cue == SoundCue::wood)
                    ++woodSteps;
                if (i > 250)
                    ADD_FAILURE() << "step against wall at test tick " << i;
                EXPECT_TRUE(mix.enqueue(*event));
            }
            mix.render(pcm);
            loudest = std::max(loudest, peak(pcm));
        }
        EXPECT_EQ(woodSteps, 1U);
        EXPECT_GT(loudest, .01F);
        EXPECT_EQ(mixed.calendar().minute, silent.calendar().minute);
    }
}

TEST(AudioWorld, FlowShoreAndTheActualSurfacedLoon) {
    DemoWorldPlay play(WorldMode::peaceful);
    play.enable_sound(9);
    play.teleport(play.definition().landmarks()[3].position);
    ASSERT_TRUE(settle(play));
    for (int i = 0; i < 1400; ++i) {
        play.tick({});
        if (i % 12 == 0)
            play.pump();
    }
    auto snapshot = play.sound_snapshot({0, 0, 1}, false);
    EXPECT_EQ(snapshot.session, 9U);
    EXPECT_FALSE(snapshot.submerged);
    std::set<std::uint64_t> keys;
    bool creek = false, drop = false, shore = false;
    for (std::size_t i = 0; i < snapshot.count; ++i) {
        const auto &source = snapshot.sources[i];
        EXPECT_TRUE(keys.insert(source.key).second);
        creek |= source.cue == SoundCue::creek;
        drop |= source.cue == SoundCue::drop;
        shore |= source.cue == SoundCue::shore;
    }
    EXPECT_TRUE(creek && drop && shore);
    EXPECT_FALSE(play.sound_facts()->pop());
    play.sound_facts()->request_call();
    std::optional<SoundEvent> call;
    for (int i = 0; i < 500 && !call; ++i) {
        play.tick({});
        play.pump();
        call = play.sound_facts()->pop();
    }
    ASSERT_TRUE(call);
    EXPECT_EQ(call->cue, SoundCue::loon);
    EXPECT_EQ(play.terrain().liquid_depth(call->position), 0.F);
    const auto handle = EntityHandle{static_cast<std::uint32_t>(call->source),
                                     static_cast<std::uint32_t>(call->source >> 32U)};
    const auto entity = play.entities().get(handle);
    ASSERT_TRUE(entity);
    EXPECT_LT(length(entity->position - call->position), .18F);
    for (int i = 0; i < 1500 && !play.camera_underwater(); ++i) {
        play.pump();
        play.tick({{0, 0, 1}, false, false, -1.F});
    }
    ASSERT_TRUE(play.camera_underwater());
    EXPECT_TRUE(play.sound_snapshot({0, 0, 1}, false).submerged);
    unsigned splashes = 0;
    while (auto event = play.sound_facts()->pop())
        splashes += event->cue == SoundCue::splash;
    EXPECT_EQ(splashes, 1U);
    const DemoWorldDefinition mini(WorldMode::mini);
    EXPECT_TRUE(mini.shore_sounds().empty());
}

TEST(AudioMixer, DirtSoftensTheScratchWithoutMutingContact) {
    const DemoWorldDefinition world(WorldMode::peaceful);
    const auto path = world.materials().find("world:path");
    const auto ground = world.materials().find("world:ground");
    const auto stone = world.materials().find("world:stone");
    ASSERT_TRUE(path && ground && stone);
    EXPECT_EQ(world.step_sound(*path), SoundCue::dirt);
    EXPECT_EQ(world.step_sound(*ground), SoundCue::grass);
    EXPECT_EQ(world.step_sound(*stone), SoundCue::gravel);

    const auto measure = [](SoundCue cue, AudioLevels levels = {}) {
        AudioMixer mix(assets);
        mix.publish(SoundSnapshot{.session = 1}, levels);
        std::vector<float> pcm(2 * kAudioRate / 4);
        mix.render(pcm);
        EXPECT_TRUE(mix.enqueue({1, 0, 0, {}, cue}));
        mix.render(pcm);
        double edges = 0.;
        for (std::size_t i = 2; i < pcm.size(); i += 2) {
            const double diff = pcm[i] - pcm[i - 2];
            edges += diff * diff;
        }
        return std::pair{peak(pcm), edges};
    };
    const auto gravel = measure(SoundCue::gravel);
    const auto dirt = measure(SoundCue::dirt);
    EXPECT_GT(dirt.first, gravel.first * .70F);
    EXPECT_LT(dirt.second, gravel.second * .85);
    EXPECT_FLOAT_EQ(measure(SoundCue::dirt, {.effects=0.F}).first, 0.F);
    EXPECT_FLOAT_EQ(measure(SoundCue::wood, {.master=0.F}).first, 0.F);
}

TEST(AudioMixer, CreekIsLocalAndLeavesQuietGaps) {
    const auto observe = [](SoundCue cue, float metres) {
        AudioMixer mix(assets);
        SoundSnapshot scene{.session = 1};
        scene.sources[0] = {1, {0, 0, metres}, cue, 1.F};
        scene.count = 1;
        mix.publish(scene, {});
        std::array<float, 512> pcm{};
        unsigned quiet = 0;
        float loudest = 0.F;
        for (int block = 0; block < 1000; ++block) {
            mix.render(pcm);
            const float highest = peak(pcm);
            quiet += highest < .00005F;
            loudest = std::max(loudest, highest);
        }
        return std::pair{quiet, loudest};
    };
    const auto creek = observe(SoundCue::creek, 1.F);
    const auto drop = observe(SoundCue::drop, 1.F);
    EXPECT_GT(creek.first, 650U);
    EXPECT_GT(drop.first, 300U);
    EXPECT_LT(drop.first, creek.first);
    EXPECT_GT(creek.second, .012F);
    EXPECT_GT(drop.second, .012F);
    EXPECT_EQ(observe(SoundCue::creek, 8.F).second, 0.F);
    EXPECT_EQ(observe(SoundCue::drop, 6.F).second, 0.F);
}

TEST(AudioMixer, GameLoopsReuseSpatialAmbienceAndStopAtSessionExit) {
    // A small constant clip makes the test independent of game asset authoring.
    AudioMixer mixer(assets, {{1, 20.F, std::vector<float>(96, .4F)}});
    SoundSnapshot snapshot{};
    snapshot.session = 27;
    snapshot.sources[0] = {81, {4, 0, 0}, SoundCue::none, .5F, 1};
    snapshot.count = 1;
    mixer.publish(snapshot, {});
    std::array<float, 2 * 8192> pcm{};
    mixer.render(pcm);
    const auto right = pcm.back();
    const auto left = pcm[pcm.size() - 2];
    EXPECT_GT(right, .035F);
    EXPECT_GT(right, left * 3.F);
    EXPECT_EQ(mixer.diagnostics().mixedVoices, 1U);
    EXPECT_EQ(mixer.diagnostics().mixedEvents, 0U);
    EXPECT_EQ(mixer.diagnostics().clipping, 0U);

    // Match the standard ambience control, including attenuation in menus.
    snapshot.paused = true;
    mixer.publish(snapshot, {});
    mixer.render(pcm);
    EXPECT_NEAR(pcm.back(), right * .27F, .0003F);
    snapshot.session = 0;
    mixer.publish(snapshot, {});
    mixer.render(pcm);
    mixer.render(pcm);
    EXPECT_EQ(peak(pcm), 0.F);
    EXPECT_EQ(mixer.diagnostics().mixedVoices, 0U);
}

TEST(AudioMixer, GameLoopIDsAndPCMHaveFixedBounds) {
    constexpr SoundLoopId invalidLoop = kAudioLoopAssets + 1;
    AudioMixer standard(assets);
    AudioMixer mixer(assets, {
        {1, 24.F, std::vector<float>(96, .1F)},
        {1, 24.F, std::vector<float>(120, .3F)}, // duplicate; first wins
        {2, 24.F, {0.F, std::numeric_limits<float>::quiet_NaN()}},
        {3, 0.F, {0.F, 1.F}},
        {4, 24.F, std::vector<float>(kAudioLoopMaxFrames + 1, 0.F)},
        {invalidLoop, 24.F, {0.F, 1.F}},
    });
    EXPECT_EQ(mixer.decoded_bytes() - standard.decoded_bytes(), 96 * sizeof(float));
    SoundSnapshot snapshot{};
    snapshot.session = 11;
    snapshot.sources[0] = {1, {28, 0, 0}, SoundCue::none, .5F, 1}; // valid but beyond the clip's range
    snapshot.sources[1] = {2, {}, SoundCue::none, .5F, 2};
    snapshot.sources[2] = {3, {}, SoundCue::none, .5F, 3};
    snapshot.sources[3] = {4, {}, SoundCue::none, .5F, 4};
    snapshot.sources[4] = {5, {}, SoundCue::none, .5F, invalidLoop};
    snapshot.sources[5] = {6, {}, SoundCue::creek, .5F, 1}; // ambiguous selector
    snapshot.count = 6;
    mixer.publish(snapshot, {});
    std::array<float, 512> pcm{};
    mixer.render(pcm);
    EXPECT_EQ(peak(pcm), 0.F);
    EXPECT_EQ(mixer.diagnostics().mixedVoices, 0U);
}

TEST(AudioMixer, OfflineBaseline) {
    AudioMixer mix(assets);
    SoundSnapshot world{.session = 1};
    world.sources[0] = {12, {-3, 0, 4}, SoundCue::creek, .8F};
    world.sources[1] = {14, {3, 0, 6}, SoundCue::drop, .9F};
    world.sources[2] = {2, {0, 0, 3}, SoundCue::shore, .45F};
    world.count = 3;
    std::array<float, 512> pcm{};
    std::ofstream trace;
    std::ofstream wav;
    if (const char *path = std::getenv("BIRCH_AUDIO_BASELINE")) {
        const std::filesystem::path folder(path);
        trace.open(folder / "birch-0.3.4-creek-polish-blocks.csv");
        wav.open(folder / "birch-0.3.4-creek-polish-mix.wav", std::ios::binary);
        ASSERT_TRUE(trace && wav);
    }
    constexpr unsigned blocks = 3750, frames = 256, waveBytes = blocks * frames * 4U;
    const auto write16 = [&](unsigned value) {
        wav.put(static_cast<char>(value & 255U));
        wav.put(static_cast<char>((value >> 8U) & 255U));
    };
    const auto write32 = [&](unsigned value) { write16(value); write16(value >> 16U); };
    if (wav.is_open()) {
        trace << "block,mix_microseconds,block_frames,submerged\n";
        wav.write("RIFF", 4); write32(36 + waveBytes); wav.write("WAVEfmt ", 8);
        write32(16); write16(1); write16(2); write32(kAudioRate); write32(kAudioRate * 4);
        write16(4); write16(16); wav.write("data", 4); write32(waveBytes);
    }
    float loudest = 0.F, jump = 0.F;
    std::array<float, 2> previous{};
    for (unsigned block = 0; block < blocks; ++block) {
        world.tick = std::uint64_t{block} * frames * 120U / kAudioRate;
        world.submerged = block >= 1740 && block < 2500;
        mix.publish(world, {});
        if (block % 120 == 10) {
            constexpr std::array steps{SoundCue::wood, SoundCue::gravel, SoundCue::grass, SoundCue::wet};
            EXPECT_TRUE(mix.enqueue({1, world.tick, 0, {}, steps[(block / 120) % steps.size()]}));
        }
        if (block == 870) {
            EXPECT_TRUE(mix.enqueue({1, world.tick, 1, {7, 0, 3}, SoundCue::loon}));
        }
        const auto begin = std::chrono::steady_clock::now();
        mix.render(pcm);
        const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - begin).count();
        if (trace.is_open())
            trace << block << ',' << micros << ',' << frames << ',' << world.submerged << '\n';
        if (wav.is_open())
            for (float sample : pcm)
                write16(static_cast<std::uint16_t>(static_cast<std::int16_t>(sample * 32767.F)));
        jump = std::max({jump, std::abs(pcm[0] - previous[0]), std::abs(pcm[1] - previous[1])});
        previous = {pcm[pcm.size() - 2], pcm.back()};
        loudest = std::max(loudest, peak(pcm));
    }
    const auto stats = mix.diagnostics();
    EXPECT_EQ(stats.callbacks, blocks);
    EXPECT_EQ(stats.clipping, 0U);
    EXPECT_EQ(stats.queueDrops, 0U);
    EXPECT_GT(loudest, .05F);
    EXPECT_LT(jump, .22F);
    std::cout << "offline: callbacks " << stats.callbacks << ", peak " << loudest
              << ", max block edge " << jump << ", worst mix us " << stats.worstMicros
              << ", deadlines missed " << stats.deadlineMisses << ", decoded bytes "
              << mix.decoded_bytes() << '\n';
}

TEST(WorldPlayPolicy, HitConfirmAudioIsConfigurableDeduplicatedAndDistinctFromDirectHealth) {
    birch_demo::DemoWorldPlay play(birch_demo::WorldMode::mini, nullptr,
                                   birch_demo::demo_streaming_config(birch_demo::WorldMode::mini));
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (!play.ready() && std::chrono::steady_clock::now() < end) {
        play.pump();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    ASSERT_TRUE(play.ready());
    play.enable_sound(701);
    const auto a = play.spawn_mortal_entity(play.position() + Vec3{2.F, 0.F, 0.F}, {0.F, 50.F, 50.F});
    const auto b = play.spawn_mortal_entity(play.position() + Vec3{3.F, 0.F, 0.F}, {0.F, 50.F, 50.F});
    ASSERT_TRUE(a && b);

    unsigned observedFacts = 0;
    play.on_hit_confirmed([&](const EntityRegistry &, const EntityHitConfirmed &, GameplayRules::Commands &) {
        ++observedFacts;
    });
    const auto drainHitCues = [&] {
        unsigned count = 0;
        while (auto ev = play.sound_facts()->pop()) {
            if (ev->cue == SoundCue::hitConfirm || ev->cue == SoundCue::hitCritical)
                ++count;
        }
        return count;
    };
    (void)drainHitCues();

    // Direct health change must not trigger hit-confirm audio or last_player_hit_tick.
    ASSERT_TRUE(play.change_entity_health(*a, -5.F));
    play.tick({});
    EXPECT_EQ(drainHitCues(), 0U);
    EXPECT_EQ(observedFacts, 0U);
    EXPECT_FALSE(play.last_player_hit_tick().has_value());

    // Two confirmed hits in the same tick coalesce into ONE hit-confirm audio pulse.
    ASSERT_TRUE(play.hit_confirm_audio_enabled());
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), *a, Attribute::health, -4.F));
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), *b, Attribute::health, -4.F));
    play.tick({});
    EXPECT_EQ(observedFacts, 2U);
    EXPECT_EQ(drainHitCues(), 1U);
    ASSERT_TRUE(play.last_player_hit_tick().has_value());
    const auto firstTick = *play.last_player_hit_tick();

    // Opting out of stock hit-confirm audio still delivers facts & updates last_player_hit_tick.
    play.set_hit_confirm_audio_enabled(false);
    ASSERT_TRUE(play.apply_entity_hit(play.player_handle(), *a, Attribute::health, -4.F));
    play.tick({});
    EXPECT_EQ(observedFacts, 3U);
    EXPECT_EQ(drainHitCues(), 0U);
    ASSERT_TRUE(play.last_player_hit_tick().has_value());
    EXPECT_GT(*play.last_player_hit_tick(), firstTick);
}

TEST(WorldPlayPolicy, BreathExhaustionPolicyDefaultsAndOverridesCleanly) {
    birch_demo::DemoWorldPlay play(birch_demo::WorldMode::mini, nullptr,
                                   birch_demo::demo_streaming_config(birch_demo::WorldMode::mini));
    EXPECT_EQ(play.breath_exhaustion_policy().intervalTicks, kWorldTicksPerSecond);
    EXPECT_FLOAT_EQ(play.breath_exhaustion_policy().healthDelta, -10.F);
    play.set_breath_exhaustion_policy({0U, 0.F});
    EXPECT_EQ(play.breath_exhaustion_policy().intervalTicks, 0U);
    EXPECT_FLOAT_EQ(play.breath_exhaustion_policy().healthDelta, 0.F);
}
} // namespace
