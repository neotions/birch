#include "../app/preferences.hpp"
#include "../app/graphics_runtime.hpp"
#include "../app/world_gamepad.hpp"
#include "../games/dangerous_cavern/character_save.hpp"
#include "../games/dangerous_cavern/class_equipment_input.hpp"
#include "../games/dangerous_cavern/controls.hpp"
#include "../games/dangerous_cavern/encounter_audio.hpp"
#include "birch/audio.hpp"
#include "save_slot_fixture.hpp"

#include <algorithm>
#include <cmath>

namespace {
using namespace birch;
using namespace birch::app;

const auto assets = std::filesystem::path(BIRCH_SOURCE_DIR) / "engine/assets";

std::filesystem::path test_file(std::string_view purpose) {
    const auto time = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::path(BIRCH_BINARY_DIR) /
           ("preferences-" + std::string(purpose) + "-" + std::to_string(time) + ".sqlite3");
}

struct DisposableDatabase {
    std::filesystem::path path;
    ~DisposableDatabase() {
        std::error_code error;
        std::filesystem::remove(path, error);
    }
};

TEST(ReleasePreferences, HardwareChoiceAndCustomGraphicsSurviveRestart) {
    DisposableDatabase database{test_file("graphics")};
    {
        PreferencesStore store(database.path);
        ASSERT_TRUE(store.needs_lighting_defaults());
        store.initialize_lighting(4);
        EXPECT_EQ(store.current.settings.lighting_index(), 4);
        const auto before = store.current;
        store.current.settings.graphics[airSteps] = 0;
        store.current.settings.graphics[adaptiveAir] = 1;
        store.persist_changes(before);
    }
    PreferencesStore again(database.path);
    EXPECT_FALSE(again.needs_lighting_defaults());
    again.initialize_lighting(2);
    EXPECT_EQ(again.current.settings.lighting_index(), -1);
    EXPECT_EQ(again.current.settings.graphics[airSteps], 0U);
    EXPECT_EQ(again.current.settings.graphics[adaptiveAir], 1U);
    EXPECT_TRUE(again.current.settings.enhancedLighting);
    EXPECT_EQ(again.current.settings.contactLevel, 1U);
}

TEST(ReleasePreferences, PartialLegacyLightingKeepsTheAuthoredAtmosphere) {
    DisposableDatabase database{test_file("legacy-lighting")};
    {
        PreferencesStore store(database.path);
        const auto before = store.current;
        store.current.settings.enhancedLighting = true;
        store.persist_changes(before);
    }
    PreferencesStore again(database.path);
    ASSERT_FALSE(again.needs_lighting_defaults());
    again.initialize_lighting(1);
    auto &s = again.current.settings;
    EXPECT_TRUE(s.enhancedLighting);
    EXPECT_EQ(s.graphics[airStrength], 0U);
    CameraView view{{}, {0, 0, 1}};
    view.graphics.shadows = .24F;
    view.graphics.lightWarmth = -.15F;
    s.choose_lighting(4);
    AdvisorSnapshot sample;
    sample.reduction = 2;
    apply_graphics(view, s, sample);
    const auto clear = view.graphics.air.density;
    EXPECT_FLOAT_EQ(view.graphics.shadows, .24F);
    EXPECT_FLOAT_EQ(view.graphics.lightWarmth, -.15F);
    EXPECT_EQ(view.graphics.air.steps, 24U);
    s.graphics[adaptiveAir] = 1;
    apply_graphics(view, s, sample, 1.F);
    EXPECT_EQ(view.graphics.air.steps, 12U);
    EXPECT_FLOAT_EQ(view.graphics.air.density, 2.F * clear);
    EXPECT_EQ(s.graphics[airSteps], 3U);
    s.graphics[airStrength] = 0;
    apply_graphics(view, s, sample);
    EXPECT_EQ(view.graphics.air.steps, 0U);
}

TEST(ReleasePreferences, CavernControlsSaveRebindingAndCancelConflicts) {
    DisposableDatabase database{test_file("cavern-keys")};
    {
        PreferencesStore app(database.path);
        const auto before = app.current;
        dangerous_cavern::Controls controls(app.current.keyBindings);
        controls.open_menu();
        const auto press = [&](SDL_Scancode code, bool gamepad = false) {
            SDL_Event event{};
            event.type = SDL_EVENT_KEY_DOWN;
            event.key.scancode = code;
            controls.menu(event, app.current.keyBindings, {800, 600}, {}, gamepad);
        };
        for (int i = 0; i < 8; ++i)
            press(SDL_SCANCODE_DOWN);
        press(SDL_SCANCODE_RETURN);
        press(SDL_SCANCODE_W); // In use by Forward.
        EXPECT_EQ(controls.key(SDL_SCANCODE_F), SDL_SCANCODE_F);
        press(SDL_SCANCODE_ESCAPE);
        EXPECT_TRUE(controls.menu_open());
        EXPECT_TRUE(app.current.keyBindings.empty());

        press(SDL_SCANCODE_RETURN, true);
        press(SDL_SCANCODE_3); // The hotbar stays on the number keys.
        press(SDL_SCANCODE_Y); // The Skills bag still needs Accept.
        EXPECT_TRUE(app.current.keyBindings.empty());
        press(SDL_SCANCODE_U);
        EXPECT_EQ(controls.key(SDL_SCANCODE_F), SDL_SCANCODE_U);
        EXPECT_EQ(controls.translate(SDL_SCANCODE_F), SDL_SCANCODE_UNKNOWN);
        EXPECT_EQ(controls.translate(SDL_SCANCODE_U), SDL_SCANCODE_F);
        EXPECT_EQ(gamepad_key(SDL_GAMEPAD_BUTTON_WEST, false), SDL_SCANCODE_F);
        app.persist_changes(before);
        ASSERT_TRUE(app.error().empty()) << app.error();
    }
    {
        PreferencesStore app(database.path);
        const auto before = app.current;
        dangerous_cavern::Controls controls(app.current.keyBindings);
        ASSERT_EQ(controls.key(SDL_SCANCODE_F), SDL_SCANCODE_U);
        controls.open_menu();
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = SDL_SCANCODE_DELETE;
        controls.menu(event, app.current.keyBindings, {800, 600}, {}, false);
        EXPECT_EQ(controls.translate(SDL_SCANCODE_F), SDL_SCANCODE_F);
        app.persist_changes(before);
    }
    PreferencesStore reset(database.path);
    EXPECT_TRUE(reset.current.keyBindings.empty());
}

TEST(ReleasePreferences, CavernEquipmentKeepsLegacyBindingsAndCastsOnMatchingRelease) {
    std::string bindings;
    for (const auto key :
         {SDL_SCANCODE_E, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_SPACE,
          SDL_SCANCODE_C, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LCTRL, SDL_SCANCODE_F, SDL_SCANCODE_R,
          SDL_SCANCODE_B, SDL_SCANCODE_M, SDL_SCANCODE_J})
        bindings += std::to_string(static_cast<int>(key)) + ",";
    dangerous_cavern::Controls controls(bindings);
    EXPECT_EQ(controls.key(SDL_SCANCODE_W), SDL_SCANCODE_E);
    EXPECT_EQ(controls.key(SDL_SCANCODE_E), SDL_SCANCODE_U);
    EXPECT_EQ(controls.translate(SDL_SCANCODE_U), SDL_SCANCODE_E);
    EXPECT_EQ(controls.translate(SDL_SCANCODE_E), SDL_SCANCODE_W);

    dangerous_cavern::ClassEquipmentInput input;
    unsigned committed{};
    const auto cast = [&] { ++committed; };
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.scancode = controls.translate(SDL_SCANCODE_U);
    EXPECT_TRUE(input.event(key, false, cast));
    EXPECT_FALSE(input.aiming());
    EXPECT_TRUE(input.event(key, true, cast));
    EXPECT_TRUE(input.aiming());
    key.key.repeat = true;
    EXPECT_TRUE(input.event(key, true, cast));
    EXPECT_EQ(committed, 0U);
    SDL_Event pad{};
    pad.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    pad.gbutton.button = SDL_GAMEPAD_BUTTON_LEFT_SHOULDER;
    EXPECT_TRUE(input.event(pad, true, cast));
    EXPECT_EQ(committed, 0U);
    key.type = SDL_EVENT_KEY_UP;
    EXPECT_TRUE(input.event(key, true, cast));
    EXPECT_EQ(committed, 1U);
    EXPECT_FALSE(input.aiming());

    pad.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    EXPECT_TRUE(input.event(pad, true, cast));
    EXPECT_TRUE(input.aiming());
    SDL_Event cancel{};
    cancel.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    cancel.button.button = SDL_BUTTON_RIGHT;
    EXPECT_TRUE(input.event(cancel, true, cast));
    EXPECT_FALSE(input.aiming());
    pad.type = SDL_EVENT_GAMEPAD_BUTTON_UP;
    EXPECT_TRUE(input.event(pad, true, cast));
    EXPECT_EQ(committed, 1U);
}

TEST(AudioMixer, CavernLevelChimeAndArmorContactProduceAudio) {
    const auto dir = assets.parent_path().parent_path() / "games/dangerous_cavern/audio";
    const std::array cues{GameSoundAsset{7, dir / "shell-clack.wav", 16.F},
                          GameSoundAsset{8, dir / "level-up.wav", 0.F}};
    for (const auto &cue : cues) {
        AudioMixer mixer(assets, {}, {}, {}, {}, cues);
        mixer.publish({.session = 1, .tick = 6}, {.master = 1.F, .effects = 1.F, .ambience = 0.F});
        std::array<float, 8192> pcm{};
        mixer.render(pcm);
        ASSERT_TRUE(mixer.enqueue({1, 6, 0, {}, SoundCue::none, SoundCue::none, 0, 1.F, cue.id}));
        mixer.render(pcm);
        EXPECT_EQ(mixer.diagnostics().lastMixedGameCue, cue.id);
        EXPECT_TRUE(std::ranges::any_of(pcm, [](float v) { return std::abs(v) > .001F; }));
    }
}

TEST(AudioMixer, CavernWandsPlayForCasterAndNearbyPartyOnly) {
    const auto clips = dangerous_cavern::wand_audio_assets(assets.parent_path().parent_path() /
                                                           "games/dangerous_cavern/audio");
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

TEST_F(SaveSlotTest, InvalidCharacterPayloadIsNotOverwritten) {
    const auto validFile = base / "invalid_character.sqlite3";
    const SaveSlot slot{validFile};
    ASSERT_EQ(slot.replace(slot.read(1), {1, "nan"}), SaveSlotStatus::ok);
    dangerous_cavern::CharacterSave invalid{validFile};
    EXPECT_EQ(invalid.status(), SaveSlotStatus::corrupt);
    EXPECT_EQ(invalid.save(83.F), SaveSlotStatus::corrupt);
    EXPECT_EQ(slot.read(1).snapshot, (SaveSnapshot{1, "nan"}));
}

TEST_F(SaveSlotTest, NewAndReopenedCharacterProvideTheCorrectAttributeRange) {
    const auto path = base / "character.sqlite3";
    {
        dangerous_cavern::CharacterSave fresh{path};
        EXPECT_EQ(fresh.status(), SaveSlotStatus::missing);
        EXPECT_EQ(fresh.experience().initial, 0.F);
        ASSERT_EQ(fresh.save(83.125F), SaveSlotStatus::ok);
    }
    dangerous_cavern::CharacterSave reopened{path};
    EXPECT_EQ(reopened.status(), SaveSlotStatus::ok);
    EXPECT_EQ(reopened.experience().initial, 83.125F);
    EXPECT_EQ(reopened.save(-10.F), SaveSlotStatus::corrupt);
}
} // namespace
