#include "../shared/identity/discord_oauth.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "birch/content.hpp"
#include "birch/path.hpp"
#include "capture.hpp"
#include "controls_checks.hpp"
#include "pause.hpp"
#include "play.hpp"
#include "record_store.hpp"
#include "round_view.hpp"
#include "sound.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <fstream>
#include <iostream>
#include <stdexcept>

int main(int argc, char **argv) {
    using namespace bittitan;
    std::filesystem::path database;
    try {
        const std::string_view option = argc > 1 ? argv[1] : "";
        if (argc == 2 && (option == "--assault-check" || option == "--assault-rules")) {
            check_assault(option == "--assault-check");
            return 0;
        }
        const bool firstLight = argc == 2 && option == "--heavenfall";
        const bool olympusDemo = argc == 2 && option == "--olympus-demo";
        const bool courseCheck = argc == 3 && option == "--gauntlet-check";
        const bool courseFilm = argc == 3 && option == "--record-gauntlet";
        const bool menus =
            argc == 3 && (option == "--menu-check" || option == "--menu-check-small");
        const bool small =
            argc == 3 && (option == "--playtest-small" || option == "--menu-check-small");
        const bool playtest =
            courseCheck || courseFilm || menus || small || (argc == 3 && option == "--playtest");
        const bool controlsCheck = (argc == 2 || argc == 3) && option == "--domination-controls-check";
        const bool check = playtest || controlsCheck || (argc == 2 && option == "--check");
        if (argc == 2 && option == "--audio-check") {
            Sound sound(birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets", true);
            return sound.check_output() ? 0 : 1;
        }
        if (argc == 2 && option == "--version") {
            std::cout << "Bit Titans " BITTITAN_VERSION "\n";
            return 0;
        }
        if (argc == 2 && option == "--engine-version") {
            std::cout << "Birch " BIRCH_VERSION "\n";
            return 0;
        }
        if (argc == 2 && option == "--identity-status") {
            birch::identity::DiscordOAuthProvider discord;
            birch::identity::GuestIdentityProvider guest("Pilot");
            std::cout << "Bit Titans " BITTITAN_VERSION " | identity="
                      << (discord.configured() ? "discord+guest" : "guest") << "\n";
            return 0;
        }
#if defined(_WIN32) || defined(__linux__)
        if (argc == 2 && option == "--heavenfall-check") {
            check_heavenfall();
            check_first_light();
            return 0;
        }
        if (argc == 2 && option == "--uplink-check") {
            check_uplink();
            return 0;
        }
        if (argc == 2 && option == "--breakers-check") {
            check_breakers();
            return 0;
        }
        if (argc == 2 && option == "--fissure-check") {
            check_fissure();
            return 0;
        }
        const bool basinFilm = argc == 3 && option == "--record-basin";
#else
        const bool basinFilm = false;
#endif
        const bool basinCheck = argc == 3 && option == "--basin-check";
        const bool overhead = argc == 3 && option == "--overhead";
        const bool domViews =
            argc == 3 && (option == "--domination-views" || option == "--domination-views-small" ||
                          option == "--domination-views-hd");
        const bool bakeMaps = argc == 3 && option == "--map-backdrops";
        const bool viperViews = argc == 3 && option == "--viper-views";
        const bool cityViews =
            argc == 3 && (option == "--city-views" || option == "--lighting-views" ||
                          option == "--lighting-diag" || domViews || bakeMaps || viperViews ||
                          option == "--street-views" || option == "--first-light-views" || option == "--heavenfall-views" ||
                          option == "--uplink-views" || option == "--breakers-views" ||
                          option == "--fissure-views" || option == "--eden-views" ||
                          option == "--range-views" || option == "--map-profile" || option == "--olympus-views" || option == "--assault-views");
        const bool sweep = argc == 3 && option == "--sweep";
        const bool capture = argc == 3 && (option == "--capture" || sweep || overhead ||
                                           basinCheck || basinFilm || cityViews);
        if (argc != 1 && !capture && !check && !olympusDemo && !firstLight) {
            std::cerr
                << "bittitan [--heavenfall | --check | --gauntlet-check DIR | --playtest DIR | "
                   "--playtest-small DIR | --domination-controls-check [DIR] | "
                   "--menu-check DIR | --menu-check-small DIR | --capture "
                   "DIR | --sweep DIR | "
                   "--overhead DIR | --domination-views[-small|-hd] DIR | --street-views DIR "
                   "| --breakers-check | --breakers-views DIR "
                   "| --uplink-check | --uplink-views DIR | --fissure-check | --fissure-views DIR | --heavenfall-check | "
                   "--heavenfall-views DIR | --first-light-views DIR | --map-backdrops DIR | "
                   "--range-views DIR | --map-profile eden|downtown|range|olympus|uplink | --lighting-views DIR | "
                   "--eden-views DIR | --city-views "
                   "DIR | --basin-check "
                   "DIR | --record-basin DIR | --record-gauntlet DIR | --version | "
                   "--assault-check | --assault-rules | --assault-views DIR | --viper-views DIR | --olympus-demo | --olympus-views DIR | --audio-check | --engine-version]\n";
            return 2;
        }
        if ((capture || check) &&
            !SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE))
            throw std::runtime_error("Could not select offscreen video");
        const auto assets = birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets";
        const auto checkout = assets.parent_path().parent_path().parent_path().parent_path();
        if (!small &&
            std::filesystem::is_regular_file(assets.parent_path() / "birch-development-root.txt") &&
            std::filesystem::is_regular_file(checkout / "games/bittitan/CMakeLists.txt"))
            stock::load_development_hud_font(checkout);
        if (!capture && !check) {
            char *dir = SDL_GetPrefPath("Birch", "BitTitan");
            if (dir) {
                database = birch::path_from_utf8(dir) / "preferences.sqlite";
                SDL_free(dir);
            }
        }
        stock::PreferencesStore prefs(database, defaults());
        auto size = prefs.current.settings.window;
        birch::Renderer renderer("Bit Titans", assets,
                                 option == "--domination-views-small"  ? 800
                                 : option == "--domination-views-hd" || viperViews ? 1280
                                 : (overhead || cityViews)             ? 1920
                                 : small                               ? 800
                                 : sweep                               ? 768
                                 : (courseFilm || basinFilm) ? 960
                                                                       : size.width,
                                 option == "--domination-views-small"  ? 600
                                 : option == "--domination-views-hd" || viperViews ? 720
                                 : overhead                            ? 1920
                                 : cityViews                           ? 1080
                                 : small                               ? (menus ? 550 : 600)
                                 : sweep                               ? 432
                                 : (courseFilm || basinFilm) ? 540
                                                                       : size.height,
                                 true, prefs.current.settings.antialiasing);
        load_materials(renderer, assets);
        if (viperViews) {
            capture_viper(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--range-views") {
            capture_range(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if(cityViews && option=="--assault-views"){
            capture_assault(renderer,birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--olympus-views") {
            capture_olympus(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--lighting-views") {
            capture_lighting(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--lighting-diag") {
            SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BITTITAN_LIGHTING_DIAG", "1", true);
            capture_lighting(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (bakeMaps) {
            capture_map_backdrops(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (!capture || domViews || option == "--heavenfall-views" || option == "--uplink-views" ||
            option == "--fissure-views") {
            unsigned slot = 0;
            for (const auto &view : mapViews) {
                if (renderer.set_backdrop(++slot, assets / view.image))
                    continue;
                if (domViews || controlsCheck || menus || option == "--heavenfall-views" ||
                    option == "--uplink-views" || option == "--fissure-views")
                    throw std::runtime_error("Missing map view: " + std::string(view.image));
                std::cerr << "Could not load " << view.image << '\n';
            }
        }
        if (cityViews && option == "--breakers-views") {
            capture_breakers(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--uplink-views") {
            capture_uplink(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--map-profile") {
            profile_map(renderer, argv[2]);
            return 0;
        }
        if (cityViews && option == "--first-light-views") {
            capture_first_light(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--heavenfall-views") {
            capture_heavenfall(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--fissure-views") {
            capture_fissure(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--eden-views") {
            capture_eden(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (cityViews && option == "--street-views") {
            capture_streets(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
#if defined(_WIN32) || defined(__linux__)
        if (controlsCheck) {
            DominationControlsCheck::run(renderer, prefs, assets,
                                         argc == 3 ? birch::path_from_utf8(argv[2]) : std::filesystem::path{});
            return 0;
        }
        if (domViews) {
            capture_downtown(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (basinFilm) {
            record_basin(renderer, birch::path_from_utf8(argv[2]), assets);
            return 0;
        }
        if (basinCheck) {
            check_basin(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
#endif
        if (cityViews) {
            capture_city(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (overhead) {
            capture_basin(renderer, birch::path_from_utf8(argv[2]));
            return 0;
        }
        if (check) {
            if (!menus && !run_game_checks())
                return 1;
            const auto mode = courseCheck  ? ControlCheck::gauntlet
                              : menus      ? ControlCheck::menus
                              : courseFilm ? ControlCheck::film
                                           : ControlCheck::all;
            check_controls(renderer,
                           playtest ? birch::path_from_utf8(argv[2]) : std::filesystem::path{},
                           mode);
            return 0;
        }
        Arena arena(capture ? Arena::Layout::training : Arena::Layout::title);
        upload_arena(renderer, arena);
        if (sweep)
            sweep_run(renderer, arena, birch::path_from_utf8(argv[2]));
        else if (capture)
            capture_run(renderer, arena, birch::path_from_utf8(argv[2]));
        else {
            CourseRecord highScore(database.empty()
                                       ? database
                                       : database.parent_path() / "course-kilnworks-01.sqlite");
            play(renderer, arena, assets, prefs, highScore, olympusDemo, firstLight);
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Bit Titans: " << error.what() << '\n';
        // Desktop launches may have no visible console. Keep only the latest
        // fatal exception for interactive runs, separate from automated checks.
        if (!database.empty()) {
            std::ofstream log(database.parent_path() / "last-error.log");
            log << "Bit Titans " BITTITAN_VERSION "\n" << error.what() << '\n';
        }
        return 1;
    }
}
