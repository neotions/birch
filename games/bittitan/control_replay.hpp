#pragma once
#include "arena.hpp"
#include "controls.hpp"
#include <fstream>

namespace bittitan {
// The solo checks share one continuous run, including held keys and the recording timeline.
struct ControlReplay {
    birch::Renderer &renderer;
    const std::filesystem::path &evidence;
    bool film;
    stock::PreferencesStore &prefs;
    Arena &arena;
    Game &game;
    Sound &sound;
    Controls &keys;
    int movieTick = -1;
    std::ofstream movieAudio{};
    double runDistance = 0;

    static void sendKey(Key code, bool down);
    static void sendButton(Uint8 button, bool down);
    static void tap(Key k);
    static void expect(bool ok, const char *why);
    void point(float px, float py, bool click, Uint8 clicks = 1);
    void tick();
    void deploy(Key k);
    void snap(const std::string &name);
    void mouse(float yaw, float pitch);

    void check_bindings();
    void check_profile();
    void check_start_menu();
    void check_weapons_and_flight();
    void check_grips(bool training);
    void check_movement_and_grapple();
    void check_weapon_feedback();
    void check_gauntlet();
    void check_slide_and_walls();
    void check_pause_and_settings();
};
} // namespace bittitan
