#include "controls_checks.hpp"
#if defined(_WIN32) || defined(__linux__)
#include "../shared/identity/identity_provider.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "birch/ui_components.hpp"
#include "controls.hpp"
#include "loading.hpp"
#include "visuals.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace bittitan {
// Exercise the real SDL menu, network inputs and local HUD.
void DominationControlsCheck::run(birch::Renderer &renderer, stock::PreferencesStore &prefs,
                                  const std::filesystem::path &assets,
                                  const std::filesystem::path &evidence) {
    using Match = DominationMatch;
    const auto check = [](bool ok, const char *reason) {
        if (!ok)
            throw std::runtime_error(reason);
    };
    Sound sound(assets, false);
    {
        Controls controls;
        Loading loading(renderer, controls);
        Arena title(Arena::Layout::title);
        Game menuGame(title);
        upload_arena(renderer, title);
        auto cam = menuGame.camera();
        birch::DrawList scene, alpha;
        auto casters =
            draw_start_scene(menuGame, cam, scene, alpha, renderer.width(), renderer.height());
        present(renderer, menuGame, cam, scene, alpha, {}, {}, false, casters);
        auto cancelled = loading.prepare_map(Arena::Layout::range);
        SDL_Event escape{};
        escape.type = SDL_EVENT_KEY_DOWN;
        escape.key.scancode = SDL_SCANCODE_ESCAPE;
        check(SDL_PushEvent(&escape), "queue cancel");
        bool returned = false;
        try {
            loading.finish(std::move(cancelled), "Firing Range");
        } catch (const Loading::Cancelled &) {
            returned = true;
        }
        check(returned && controls.running, "cancel did not return to menu");
        bool failed = false;
        try {
            auto fault = loading.prepare([]() -> std::unique_ptr<Arena> {
                throw std::runtime_error("map fixture failed");
            });
            loading.finish(std::move(fault), "Firing Range");
        } catch (const std::runtime_error &error) {
            failed = std::string_view(error.what()) == "map fixture failed";
        }
        check(failed && controls.running, "map build failure did not reach the menu");
        auto mission =
            loading.finish(loading.prepare_map(Arena::Layout::training), "Pilot's Gauntlet");
        Game solo(*mission);
        solo.start_gauntlet();
        solo.step({.forward = 1});
        const auto feet = solo.player().feet;
        controls.menu.online = true;
        check(SDL_PushEvent(&escape), "queue rotation exit");
        bool prompted = false;
        auto map =
            loading.finish(loading.prepare_map(Arena::Layout::mountain), "Cinder Basin", [&] {
                if (!prompted && controls.menu.confirming_exit()) {
                    prompted = true;
                    check(SDL_PushEvent(&escape), "queue rotation stay");
                }
            });
        check(prompted && !controls.menu.confirming_exit() &&
                  controls.menu.request == PauseMenu::Request::none,
              "rotation did not offer to stay connected");
        const auto previousLayer = renderer.terrain_layer();
        bool interrupted = false;
        try {
            upload_arena(renderer, *map, [&](size_t submitted) {
                check(submitted > 0 && submitted <= map->geometry().vertices.size(),
                      "invalid terrain progress");
                throw Loading::Cancelled{};
            });
        } catch (const Loading::Cancelled &) {
            interrupted = true;
        }
        check(interrupted && renderer.terrain_layer() == previousLayer &&
                  solo.player().feet == feet && solo.tick() == 1 && solo.gauntlet(),
              "cancelled upload lost the paused run");
        size_t uploaded = 0;
        upload_arena(renderer, *map, [&](size_t count) {
            check(count > uploaded, "terrain progress did not advance");
            uploaded = count;
        });
        check(uploaded == map->geometry().vertices.size(), "incomplete terrain progress");
        std::cout << "PASS title, cancelled and failed builds, retry, interrupted upload and saved solo run\n";
    }
    {
        Arena range(Arena::Layout::range);
        Game rig(range);
        for (int i = 0; i < deploymentCount; ++i) {
            const auto type = Chassis(i);
            rig.deploy(type);
            const bool aircraft = is_aircraft(type);
            check(rig.player().firstPerson == !aircraft, "deployment camera");
            Controls controls;
            controls.key(SDL_SCANCODE_V, true, rig, sound);
            check(controls.consume().toggleCamera == aircraft, "keyboard camera routing");
            controls.controller(SDL_GAMEPAD_BUTTON_NORTH, rig, sound);
            const auto north = controls.consume();
            check(north.toggleCamera == aircraft && north.grenade == (type == Chassis::pilot),
                  "controller camera and grenade routing");
            rig.step({.toggleCamera = true});
            check(rig.player().firstPerson, "ground lock or aircraft cockpit");
            rig.step({.toggleCamera = true});
            check(rig.player().firstPerson == !aircraft, "aircraft chase or ground lock");
        }
        std::cout << "PASS pilot and ground Titan cameras locked, Dart and Goliath toggle\n";
    }
    {
        const auto selected = BasinHost::opening_map(true, {});
        auto opening = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true, selected);
        auto &fresh = *opening;
        const auto first = fresh.world().match().map;
        auto joining = std::make_unique<BasinClient>(fresh.arena_, fresh.invite());
        auto &pilot = *joining;
        for (int i = 0; i < 120 && !pilot.ready(); ++i) {
            fresh.pump();
            pilot.poll();
            SDL_Delay(1);
        }
        check((first == DominationMatch::Map::downtown || first == DominationMatch::Map::eden) &&
                  first == selected && pilot.ready() && pilot.view.match().map == first &&
                  !fresh.arena_.mountain() &&
                  fresh.arena_.downtown() == (first == DominationMatch::Map::downtown) &&
                  fresh.arena_.eden() == (first == DominationMatch::Map::eden) &&
                  !fresh.arena_.olympus(),
              "private opening map disagrees with terrain or first snapshot");
        std::cout << "PASS private Domination started on " << DominationMatch::map_name(first)
                  << '\n';
    }
    const auto checkFeed = [&](Game &game, const char *filename) {
        const auto draw = [&](bool capture) {
            auto camera = game.camera();
            birch::DrawList scene, effects, overlay, foreground;
            const auto casters = draw_game(game, camera, scene, effects, overlay, foreground,
                                           renderer.width(), renderer.height());
            if (capture && !evidence.empty()) {
                std::filesystem::create_directories(evidence);
                present(renderer, game, camera, scene, effects, overlay, foreground, false, casters);
                renderer.capture(evidence / filename);
            }
            return overlay.vertices.size();
        };
        const auto visible = draw(true);
        const auto feed = std::exchange(game.match_.feed, {});
        const auto empty = draw(false);
        game.match_.feed = feed;
        check(visible > empty, "replicated feed did not draw on the team HUD");
    };
    {
        auto room = std::make_unique<BasinHost>(BasinHost::AssaultRoom{});
        Arena mountain(Arena::Layout::assaultView);
        const auto ticket = room->issue_ticket(1, "Nova").value();
        const auto invite = birch::identity::encode_opaque_invite({"127.0.0.1", room->port(), ticket});
        auto pilot = std::make_unique<BasinClient>(mountain, invite);
        const auto pump = [&] {
            room->pump();
            pilot->poll();
            SDL_Delay(1);
        };
        for (int i = 0; i < 300 && !pilot->ready(); ++i)
            pump();
        check(pilot->ready(), "Assault feed client admission");
        auto &world = room->game_;
        world.grant_points(1, 2, 10, WeaponId::rocketLauncher, Chassis::viper);
        world.grant_points(3, 4, 5, WeaponId::sniper);
        world.grant_points(1, Match::parkedLast + 2, 1, WeaponId::ar);
        for (int i = 0; i < 48 && !pilot->view.match().feed[1].source; ++i)
            pump();
        const auto &feed = pilot->view.match().feed;
        check(feed[0].weapon == WeaponId::sniper && feed[1].destroyed == Chassis::viper &&
                  feed[1].weapon == WeaponId::rocketLauncher && feed[1].victim == 2,
              "Assault pilot and vehicle feed or grunt filtering");
        if (!evidence.empty())
            upload_arena(renderer, mountain);
        checkFeed(pilot->view, "assault-kill-feed.bmp");
    }
    auto server = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true,
                                              DominationMatch::Map::mountain);
    auto &host = *server;
    if (!evidence.empty()) {
        // Replay identical openings without transport or rendering. Lock charges
        // for the control, then measure normal bot choices and 32 moving copies.
        Arena benchmark(Arena::Layout::mountain);
        for (int mode = 0; mode < 3; ++mode) {
            auto sim = std::make_unique<Game>(benchmark);
            sim->start_match();
            sim->match_.stage = Match::Stage::live;
            for (int id = 1; id <= Match::seats; ++id) {
                if (!mode)
                    sim->abilities_[id] = {1800, 1800};
                if (mode == 2) {
                    sim->match_.roster[id].current.hero = Hero::pixel;
                    auto &slot = sim->squad_.at(id);
                    sim->exchange(slot);
                    Input split;
                    split.ability[0] = true;
                    sim->use_hero(split);
                    sim->exchange(slot);
                }
            }
            std::array<double, 240> timings{};
            for (int n = 0; n < 30; ++n)
                sim->step_domination();
            for (auto &ms : timings) {
                const auto start = std::chrono::steady_clock::now();
                sim->step_domination();
                ms = std::chrono::duration<double, std::milli>(
                         std::chrono::steady_clock::now() - start).count();
            }
            check(mode != 2 || sim->doubles().size() == Match::seats, "missing benchmark decoy");
            std::ranges::sort(timings);
            constexpr std::array names{"charges locked", "normal", "32 Split"};
            std::cout << "Cinder Basin " << names[mode] << " simulation ms p95 " << timings[227]
                      << " p99 " << timings[237] << " max " << timings.back() << '\n';
        }
    }
    check_pilot_timing(host.arena_);
    check_pilot_timing(*host.rotationArenas_[size_t(DominationMatch::Map::downtown)]);
    check_grunt_lift(*host.rotationArenas_[size_t(DominationMatch::Map::downtown)]);
    {
        auto sim =
            std::make_unique<Game>(*host.rotationArenas_[size_t(DominationMatch::Map::eden)]);
        sim->start_match();
        auto &m = sim->match_;
        m.stage = Match::Stage::live;
        m.deathmatch = true;
        m.score = {19, 31};
        sim->replace_seat(1, "Pilot", Loadout{1, 5});
        m.roster[1].meter = 11;
        m.roster[1].points = 22;
        m.roster[1].kills = 3;
        check(sim->switch_team(1) == 2 && m.roster[2].meter == 11 &&
                  m.roster[2].points == 22 && m.roster[2].kills == 3 &&
                  m.score[0] == 19 && m.score[1] == 31 && !m.roster[2].spawn.pending() &&
                  sim->squad_.at(2).player.armor > 0 &&
                  length(sim->squad_.at(2).player.feet - sim->home_pad(2)) < 1.F,
              "Deathmatch team switch changed score, stats or home deployment");
        check(sim->switch_team(1) == 1 && !m.roster[1].human, "bot switched teams");
        m.stage = Match::Stage::results;
        check(sim->switch_team(2) == 2 && m.roster[2].human, "team changed after results");
        m.stage = Match::Stage::live;
        auto &pilot = m.roster[2];
        pilot.spawn = {};
        pilot.ready = pilot.human = true;
        pilot.disconnected = pilot.awaitingMap = false;
        sim->collectCareer_ = true;
        sim->grant_points(2, 1, 5, WeaponId::smg);
        pilot.disconnected = true;
        sim->grant_points(2, 1, 5, WeaponId::ar);
        check(sim->careerEvents_.size() == 1 && sim->careerEvents_[0].gun == 1 &&
                  sim->careerEvents_[0].seat == 2 && sim->careerEvents_[0].kind == 1,
              "career credited the wrong gun or bot takeover");
        check(!pilot.awards[0].baseXP && pilot.awards[1].baseXP == 100,
              "XP popup without an eligible career event");
        pilot.disconnected = false;
        sim->tick_ += 181;
        sim->grant_points(2, 1, 10);
        sim->grant_points(2, 1, 5);
        check(pilot.awards[0].chain == 1 && pilot.awards[1].baseXP == 250,
              "expired chain or paired Titan and pilot counted twice");
        sim->grant_points(2, 0, 5);
        check(!pilot.awards[0].chain && pilot.awards[0].baseXP == 200, "capture as kill");
        sim->tick_ += 180;
        sim->grant_points(2, 3, 5);
        check(pilot.awards[0].chain == 2, "double kill at three seconds");
        sim->grant_points(2, 5, 5);
        check(pilot.awards[0].chain == 3, "triple kill");
        sim->grant_points(2, 7, 5);
        check(pilot.awards[0].chain == 4 && pilot.awards[0].total == 35 &&
                  pilot.awards[0].totalXP == 850, "point total reset inside the kill window");
        sim->grant_points(2, 0, 5);
        check(pilot.awards[0].total == 40 && pilot.awards[0].totalXP == 1050 &&
                  pilot.awards[0].source == AwardSource::capture, "fourth reward lost points");
        sim->grant_points(2, Match::locustKill, 1);
        sim->grant_points(2, Match::locustKill, 1);
        check(pilot.awards[0].chain == 6 && pilot.awards[1].chain == 5,
              "same-tick drone eliminations collapsed or capture counted");
        sim->tick_ += Award::windowTicks + 1;
        sim->grant_points(2, 1, 5);
        check(pilot.awards[0].chain == 1 && pilot.awards[0].total == 5 && !pilot.awards[1].points,
              "expired multikill kept its old rows");
        std::cout << "PASS Deathmatch switch, stats, team scores, bot and results guards\n";
    }
    {
        // Separate local connections receive the same match and individual scan results.
        auto room = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true,
                                                Match::Map::downtown);
        auto &world = room->game_;
        std::vector<std::unique_ptr<BasinClient>> pilots;
        const auto advance = [&](int ticks) {
            for (int n = 0; n < ticks; ++n) {
                room->pump();
                room->pump();
                for (const auto &pilot : pilots)
                    pilot->poll();
            }
        };
        for (int n = 1; n <= 5; ++n) {
            auto &pilot = pilots.emplace_back(
                std::make_unique<BasinClient>(room->arena_, room->invite()));
            for (int k = 0; k < 100 && !pilot->ready(); ++k) {
                advance(1);
                SDL_Delay(1);
            }
            check(pilot->ready() && pilot->view.local_pilot() == n, "hero room admission");
        }
        constexpr std::array selection{Hero::echo, Hero::ghost, Hero::doc, Hero::pixel, Hero::dexter};
        for (int n = 0; n < 5; ++n) {
            Loadout kit;
            kit.hero = selection[n];
            pilots[n]->send({.loadout = kit.packed()});
        }
        advance(Match::openingTicks + 10);
        check(world.match_.live(), "hero room opening");
        const std::array<Vec3, 5> pads{{{-4, -5.88F, 0}, {6, -5.88F, -2}, {-7, -5.88F, 1},
                                        {6, -5.88F, 0}, world.home_pad(5)}};
        for (int n = 1; n <= 5; ++n)
            world.spawn_actor(n, Chassis::pilot, pads[n - 1]);
        world.squad_.at(1).player.yaw = std::numbers::pi_v<float> / 2;
        world.squad_.at(4).player.yaw = std::numbers::pi_v<float>;
        auto &medic = world.squad_.at(3);
        world.entities_.changeHealth(medic.entity, -70.F);
        medic.player.armor = 30;
        medic.player.shields.delay = 400;
        advance(8);
        for (int n : {2, 3, 4}) {
            Controls pad;
            pad.controller(SDL_GAMEPAD_BUTTON_DPAD_DOWN, pilots[n - 1]->view, sound);
            pilots[n - 1]->send(pad.consume());
        }
        advance(20);
        Input pulse;
        pulse.ability[0] = true;
        pilots[0]->send(pulse);
        advance(6);
        auto &echo = pilots[0]->view;
        check(echo.allies().at(2).cloakTicks && echo.doubles().contains(Game::doubleBase + 4),
              "remote cloak or split");
        for (int n = 0; n < 5; ++n)
            for (int actor : {2, 4, Game::doubleBase + 4})
                check(pilots[n]->view.revealed(actor) == (n == 0 || n == 2),
                      "Echo recipient mismatch");
        room->sessions_.at(1).pilot.account = 42;
        room->onReward = [](std::uint64_t, unsigned, int, int) {};
        advance(1);
        world.grant_points(1, Match::parkedLast + 2, 1);
        world.grant_points(3, 2, 5);
        advance(12);
        world.grant_points(1, 4, 10);
        advance(12);
        const auto &card = echo.player().awards;
        check(card[0].chain == 2 && card[0].baseXP == 250 && card[0].total == 11 &&
                  card[0].totalXP == 275 && card[0].source == AwardSource::titan &&
                  card[1].source == AwardSource::grunt &&
                  pilots[2]->view.player().awards[0].points == 5 &&
                  !pilots[2]->view.player().awards[0].baseXP &&
                  !pilots[2]->view.player().awards[0].totalXP,
              "private double kill or guest XP");
        const auto captureRewards = [&](const char *name) {
            if (evidence.empty())
                return;
            std::filesystem::create_directories(evidence);
            auto camera = echo.camera();
            birch::DrawList scene, alpha, ui, gun;
            const auto casters = draw_game(echo, camera, scene, alpha, ui, gun,
                                           renderer.width(), renderer.height());
            present(renderer, echo, camera, scene, alpha, ui, gun, false, casters);
            renderer.capture(evidence / name);
        };
        if (!evidence.empty()) {
            Arena visible(Arena::Layout::downtown);
            upload_arena(renderer, visible);
            captureRewards("echo-subway.bmp");
        }
        const auto deadline = pilots[2]->view.ability(3).readyAt;
        advance(135); // The reward snapshot checks above consumed 25 ticks.
        check(medic.player.armor == 80 && deadline > world.tick_ &&
                  pilots[2]->view.ability(3).readyAt == deadline, "live controller Stim");
        advance(85);
        check(!echo.revealed(2) && !pilots[2]->view.revealed(4) &&
                  echo.doubles().contains(Game::doubleBase + 4), "remote scan or Split lifetime");
        // All five arrive in one snapshot, including the two in the second column.
        // The expired 11 must not roll forward.
        for (int target : {2, 4, 6, 8, 10})
            world.grant_points(1, target, 10);
        advance(2);
        captureRewards("reward-bounce.bmp");
        advance(10);
        check(card.front().total == 50 && card.front().totalXP == 1250 && card[0].chain == 5 &&
                  card[1].chain == 4 && card[2].chain == 3 && card[3].chain == 2 &&
                  card[4].chain == 1 && card[4].points == 10 &&
                  card[4].source == AwardSource::titan && !card[5].points,
              "missing second column or expired contribution in owner snapshot");
        captureRewards("reward-total.bmp");
        for (int i = 0; i < 24; ++i) {
            advance(1);
            world.grant_points(1, 2, 10);
        }
        advance(12);
        check(card[0].chain == 29 && card[1].chain == 28 && card[2].chain == 27 &&
                  card[0].total == 290 && card[0].totalXP == 7250 &&
                  card[0].tick - card[2].tick == 2 && card[5].chain == 24 &&
                  card[0].tick - card[5].tick == 5,
              "long multikill truncated the counter, score, XP or hit times");
        captureRewards("reward-long-chain.bmp");
        std::cout << "PASS stacked multikills through 29, 290 points and 7250 XP over loopback\n";
        std::cout << "PASS five clients, three Echo silhouettes, range boundary, controller Stim\n";
    }
    auto connection = std::make_unique<BasinClient>(host.arena_, host.invite());
    auto &client = *connection;
    auto &g = host.game_;
    auto &view = client.view;
    Controls keys;
    keys.menu.downtown = keys.menu.online = true;
    keys.menu.open(Screen::play);
    bool cover = false;
    const auto step = [&] {
        if (cover) {
            // Hold two friendly patrols over A and C. Let the actual host count
            // their air presence and publish the resulting eligibility.
            g.airPresence_ = {};
            for (int flag : {0, 2}) {
                auto &f = g.match_.flags[flag];
                f.owner = 0;
                f.progress = Match::full;
            }
            int count = 0;
            for (auto &d : g.drones_) {
                if (d.team || !d.hornet() || d.health <= 0)
                    continue;
                const int flag = count % 2 ? 2 : 0;
                d.position = g.match_.flag_pos(flag) + Vec3{float(count * 4), 90, 0};
                g.airPresence_[Match::seats + d.slot] = {flag, air_rules::qualifyTicks, d.id};
                if (++count == 8)
                    break;
            }
            check(count >= 2, "fixture needs a living friendly patrol over each flag");
        }
        if (client.ready()) {
            auto input = keys.match_input(view);
            client.send(input, std::exchange(keys.deployment, -1));
        }
        host.pump();
        host.pump();
        const int priorSeat = view.match().local;
        client.poll();
        if (client.ready())
            keys.sync_spawn(view, priorSeat);
    };
    const auto press = [&](SDL_Scancode code) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = code;
        SDL_PushEvent(&e);
        e.type = SDL_EVENT_KEY_UP;
        SDL_PushEvent(&e);
        events(keys, view, sound, renderer, prefs);
    };
    for (int k = 0; k < 120 && !client.ready(); ++k) {
        step();
        SDL_Delay(1);
    }
    check(client.ready() && view.match().local == 1, "Domination connection");
    const auto &seat = view.match().roster[1];
    check(!seat.ready && !view.match().live(), "admission bypassed the loadout");
    // Releasing a held movement key during the lobby must reach the input latch.
    keys.key(SDL_SCANCODE_W, true, view, sound);
    SDL_Event released{};
    released.type = SDL_EVENT_KEY_UP;
    released.key.scancode = SDL_SCANCODE_W;
    check(SDL_PushEvent(&released), "queue lobby release");
    events(keys, view, sound, renderer, prefs);
    check(!keys.consume().forward && !keys.paused(), "lobby swallowed movement release");
    keys.key(SDL_SCANCODE_D, true, view, sound);
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    check(SDL_PushEvent(&lost), "queue lobby focus loss");
    events(keys, view, sound, renderer, prefs);
    check(keys.menu.page == Screen::pause && !keys.consume().right,
          "lobby focus loss did not reset held input");
    press(SDL_SCANCODE_ESCAPE);
    check(!keys.paused(), "lobby focus recovery did not return to the round panel");
    using Request = PauseMenu::Request;
    press(SDL_SCANCODE_ESCAPE);
    check(keys.paused() && keys.menu.confirming_exit() && keys.menu.request == Request::none,
          "Escape left the lobby");
    if (!evidence.empty()) {
        std::filesystem::create_directories(evidence);
        birch::DrawList dialog;
        RoundPanel(view.match(), renderer).draw(dialog, renderer, keys.roundFocus, keys.showRoster);
        keys.menu.draw(dialog, renderer, prefs.current, view, keys.menu.bindings.prompts);
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, dialog);
        renderer.capture(evidence / "leave-lobby.bmp");
    }
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_DOWN);
    SDL_Event repeat{};
    repeat.type = SDL_EVENT_KEY_DOWN;
    repeat.key.repeat = true;
    for (auto key : {SDL_SCANCODE_ESCAPE, SDL_SCANCODE_RETURN}) {
        repeat.key.scancode = key;
        check(SDL_PushEvent(&repeat), "queue held key");
    }
    events(keys, view, sound, renderer, prefs);
    check(keys.menu.confirming_exit() && keys.menu.request == Request::none,
          "key repeat answered the exit prompt");
    press(SDL_SCANCODE_ESCAPE);
    step();
    check(!keys.paused() && !seat.ready && keys.menu.request == Request::none &&
              keys.roundFocus == 0 && client.ready(),
          "lobby cancel changed focus, opened loadout or lost the seat");
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_RETURN);
    check(keys.menu.confirming_exit() && keys.menu.request == Request::none,
          "Main Menu skipped confirmation");
    press(SDL_SCANCODE_RETURN);
    check(!keys.paused() && keys.menu.request == Request::none && keys.roundFocus == 1,
          "Enter did not default to Stay");
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_TAB);
    check(!keys.showRoster, "lobby toggled unavailable standings");
    press(SDL_SCANCODE_RETURN);
    check(keys.menu.page == Screen::loadout, "roster did not open loadout");
    press(SDL_SCANCODE_C);
    check(keys.menu.page == Screen::classes && !seat.ready, "classes readied a lobby pilot");
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    check(keys.menu.page == Screen::loadout && keys.menu.classSlot == 1 && !seat.ready,
          "selecting a class should only change the draft");
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_ESCAPE);
    check(keys.menu.page == Screen::loadout && keys.menu.loadout.draft.primary == 0,
          "cancel dropdown changed weapon or left loadout");
    press(SDL_SCANCODE_ESCAPE);
    check(!keys.paused() && !seat.ready, "back confirmed a kit");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_DOWN); // Hero
    press(SDL_SCANCODE_RIGHT); // Ghost
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.next.hero == Hero::ghost && view.match().roster[1].next.hero == Hero::ghost,
          "pilot hero lobby round trip");
    check(seat.ready && !keys.paused(), "initial loadout");
    check(keys.menu.presets.slots[keys.menu.presets.selected].kit.primary == f303bSlot,
          "confirmed lobby kit did not update the selected class");
    check(view.match().opening(), "private confirmation should skip the lobby");
    press(stock::gamepad_key(SDL_GAMEPAD_BUTTON_EAST, true));
    check(keys.menu.confirming_exit() && keys.menu.request == Request::none,
          "Back left the opening countdown");
    press(stock::gamepad_key(SDL_GAMEPAD_BUTTON_EAST, true));
    check(!keys.paused() && keys.menu.request == Request::none, "Back did not cancel leaving");
    for (int k = 0; k < DominationMatch::openingTicks + 12 && !view.match().live(); ++k)
        step();
    check(view.match().live() && view.match().localEquipTicks > 0, "private opening or equip timer");
    auto &player = g.squad_.at(1);
    check(seat.current.primary == f303bSlot && player.player.selected == f303bSlot &&
              view.player().selected == f303bSlot && view.player().ammo == 30,
          "F-303B lobby choice did not reach the host and client");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.current.primary == model2097Slot && player.player.selected == model2097Slot &&
              view.player().selected == model2097Slot && view.player().ammo == 6,
          "Model 2097 spawn choice did not reach the host and client");
    const auto life = player.entity;
    client.send({.toggleCamera = true});
    for (int k = 0; k < 6; ++k)
        step();
    check(player.player.firstPerson && view.player().firstPerson, "network pilot camera lock");
    keys.key(SDL_SCANCODE_C, true, view, sound);
    for (int n = 0; n < 12; ++n)
        step();
    check(player.player.traversal.low && view.player().traversal.low &&
              !view.player().traversal.sliding && player.motor->height() < 1.1F,
          "stationary crouch missing on host or client");
    const auto feet = player.player.feet;
    const auto crouchHead = g.trace(feet + Vec3{0, 1.32F, 0}, feet + Vec3{0, .90F, 0});
    check(crouchHead.entity == player.entity && crouchHead.region != 0 &&
              crouchHead.point.y - feet.y < 1.13F, "crouched helmet did not follow the pilot");
    keys.key(SDL_SCANCODE_C, false, view, sound);
    keys.key(SDL_SCANCODE_W, true, view, sound);
    for (int n = 0; n < 18; ++n)
        step();
    keys.key(SDL_SCANCODE_W, false, view, sound);
    check(player.player.traversal.low && view.player().traversal.low &&
              length(player.player.feet - feet) > .25F && player.motor->height() < 1.1F,
          "network crouch walk failed");
    press(SDL_SCANCODE_C);
    for (int n = 0; n < 12; ++n)
        step();
    check(!player.player.traversal.low && !view.player().traversal.low &&
              player.motor->height() > 1.5F, "pilot stayed crouched after second press");
    std::cout << "PASS network pilot crouch toggle, collider and movement\n";
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT); // Model 2097 -> F-303B -> AR, then pick SMG from the list.
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(player.entity == life && seat.current.primary == 1 && seat.current.anti == chargeRifleSlot &&
              view.player().selected == 1 && view.player().ammo == pilot_gun(1).magazine,
          "loadout did not change in place near spawn");
    press(SDL_SCANCODE_Q);
    for (int k = 0; k < 6; ++k)
        step();
    check(view.player().cloakTicks && view.ability(1).readyAt > view.tick() &&
              !view.match().localEquipTicks, "host rejected Q or failed to replicate Cloak");
    const int readyAt = view.ability(1).readyAt;
    keys.controller(SDL_GAMEPAD_BUTTON_DPAD_DOWN, view, sound);
    keys.trigger(true);
    step();
    keys.trigger(false);
    for (int k = 0; k < 8; ++k)
        step();
    check(!view.player().cloakTicks && view.ability(1).readyAt == readyAt,
          "fire did not break Cloak or repeated input changed cooldown");
    check(view.player().ammo < pilot_gun(1).magazine && !view.match().localEquipTicks,
          "spawn shot did not close equip timer");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_4);
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.match().roster[1].next.ordnance == Loadout::smokeSlot &&
              seat.current.ordnance == Loadout::fragSlot, "smoke did not queue for respawn");
    check(seat.next.primary == 2 && seat.current.primary == 1 && view.player().selected == 1,
          "shot at spawn did not defer loadout");
    const auto hit = [&](int from, int to) {
        auto &attacker = g.squad_.at(from);
        g.exchange(attacker);
        g.hit_player(g.squad_.at(to), 5000, ShotKind::rocket, true, 0, {1, 0, 0},
                     WeaponId::rocketLauncher);
        g.exchange(attacker);
    };
    for (int id : {2, 4}) {
        g.match_.roster[id].vehicle = Chassis::goliath;
        g.board(id);
        hit(1, id);
        check(g.squad_.at(id).player.critical && g.dismount(id, true), "enemy ejection");
    }
    hit(2, 1);
    for (int k = 0; k < 8; ++k)
        step();
    check(view.player().armor <= 0 && seat.meter == 20 && view.player().points == 20 &&
              seat.kills == 2 && view.match().feed[0].weapon == WeaponId::rocketLauncher &&
              view.match().feed[0].destroyed == Chassis::pilot &&
              view.match().feed[1].destroyed == Chassis::goliath &&
              view.player().killCamTicks > 0,
          "ejection credit, kill feed weapon or death camera on client");
    checkFeed(view, "kill-feed.bmp");
    // Verify L (Loadout) remains accessible during death camera and Space skips it.
    press(SDL_SCANCODE_L);
    check(keys.menu.page == Screen::loadout, "L did not open loadout during death camera");
    press(SDL_SCANCODE_SPACE);
    check(!keys.paused(), "Confirm did not close loadout during death camera");
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 4; ++k)
        step();
    check(!view.player().killCamTicks && seat.respawn > 0, "Space did not skip death camera");
    auto camera = view.camera();
    birch::DrawList scene, alpha, ui, gun;
    draw_game(view, camera, scene, alpha, ui, gun, 1280, 720);
    check(std::ranges::any_of(ui.vertices,
                              [](const auto &v) {
                                  return v.color.r == 1.F && v.color.g == .12F && v.color.b == .06F;
                              }),
          "missing direction on lethal hit");
    check(keys.menu.page == Screen::spawn && seat.spawn.location == -1,
          "skip also selected a spawn or did not show the map");
    cover = true;
    for (int n = 0; n < 12; ++n)
        step();
    check(view.match().can_spawn(1, 0) && view.match().can_spawn(1, 2),
          "two eligible flag choices were not replicated");
    if (!evidence.empty()) {
        std::filesystem::create_directories(evidence);
        Arena visible(Arena::Layout::mountain);
        upload_arena(renderer, visible);
    }
    const auto sample = [&](const char *name) {
        scene.vertices.clear();
        alpha.vertices.clear();
        gun.vertices.clear();
        ui.clear_geometry();
        camera = view.camera();
        const auto casters = keys.menu.spawn_view(camera, scene, alpha, ui, gun, renderer, view);
        if (!evidence.empty()) {
            present(renderer, view, camera, scene, alpha, ui, gun, false, casters);
            renderer.capture(evidence / name);
        }
    };
    const auto click = [&](float x, float y) {
        SDL_Event e{};
        e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.x = x;
        e.button.y = y;
        check(SDL_PushEvent(&e), "queue spawn click");
        events(keys, view, sound, renderer, prefs);
    };
    press(stock::gamepad_key(SDL_GAMEPAD_BUTTON_DPAD_DOWN, true, true));
    check(keys.menu.card_focus() == 1 && keys.menu.spawnChoice == -1, "pad focus committed A");
    const MapPickerLayout picker(renderer, Match::flagCount + 2);
    click(55 * picker.s, (picker.rowTop(2) + 12) * picker.s);
    check(keys.menu.spawnChoice == -1, "disabled row selected a flag");
    sample("spawn-map.bmp");
    const auto target = birch::ui::project_world_anchor(
        camera, {float(renderer.width()), float(renderer.height())}, view.match().flag_pos(2));
    check(target && target->x > picker.split, "C outside spawn map");
    click(target->x, target->y);
    for (int n = 0; n < 240 && !seat.spawn.descent; ++n)
        step();
    check(seat.spawn.location == 2 && seat.spawn.descent && seat.respawn == seat.spawn.descent,
          "click did not schedule C inside the countdown");
    for (int n = 0; n < 46; ++n)
        step();
    sample("spawn-overhead.bmp");
    check(camera.eye.y > seat.spawn.feet.y + 40 && camera.axes().forward.y < -.96F,
          "missing overhead camera");
    cover = false;
    g.match_.flags[2] = {};
    for (int n = 0; n < 8; ++n)
        step();
    check(keys.menu.page == Screen::spawn && seat.spawn.location == -1 &&
              !seat.spawn.descent && seat.respawn < 50, "loss mid-flight did not return to map");
    for (int n = 0; n < 380; ++n)
        step();
    check(view.player().armor <= 0 && !seat.respawn && seat.deaths == 1 &&
              keys.menu.page == Screen::spawn, "unconfirmed respawn or repeated death");
    click(55 * picker.s, (picker.rowTop(0) + 12) * picker.s);
    for (int n = 0; n < 8; ++n)
        step();
    check(seat.spawn.location == Match::home && seat.spawn.descent >= 80,
          "late Home choice skipped full descent");
    for (int n = 0; n < 76; ++n)
        step();
    sample("spawn-approach.bmp");
    check(view.player().armor <= 0 && camera.eye.y < seat.spawn.feet.y + 12,
          "pilot exposed during descent or camera failed to approach");
    for (int n = 0; n < 15; ++n)
        step();
    check(keys.menu.page == Screen::play && !seat.spawn.pending() &&
              length(view.player().feet - g.home_pad(1)) < 1, "failed to return control at Home");
    std::cout << "PASS flag map click, lost descent, extended wait and full Home approach\n";
    check(seat.current.ordnance == Loadout::smokeSlot, "respawn lost queued smoke");
    check(view.player().armor > 0 && seat.current.primary == 2 && view.player().selected == 2 &&
              view.player().ammo == pilot_gun(2).magazine && view.player().points == 20,
          "next spawn kit or retained points");
    press(SDL_SCANCODE_2);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.player().selected == pistolSlot && g.squad_.at(1).player.selected == pistolSlot,
          "slot 2 did not equip the pistol");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_3);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 20; ++k)
        step();
    check(seat.current.sidearm == magnumSlot && view.match().roster[1].next.sidearm == magnumSlot &&
              view.player().selected == magnumSlot && view.player().ammo == 6,
          "switching drawn sidearm at spawn did not replicate");
    press(SDL_SCANCODE_3);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.player().selected == chargeRifleSlot, "respawn anti-Titan slot");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_4);
    press(SDL_SCANCODE_LEFT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.current.ordnance == Loadout::fragSlot, "frag did not equip at spawn");
    check(seat.current.anti == 5 && view.player().selected == 5 && view.player().points == 20 &&
              seat.meter == 20 && seat.deaths == 1,
          "respawn did not reopen loadout changes or keep the active slot and score");
    const int ammo = view.player().ammo;
    const auto capturePilot = [&](const char *file, const Vec3 *cloud = nullptr) {
        if (evidence.empty())
            return;
        camera = view.camera();
        if (cloud) {
            camera.target = *cloud + Vec3{0, 1.6F, 0};
            camera.eye = camera.target + normalized(camera.eye - camera.target) * 26.F;
        }
        scene.vertices.clear();
        alpha.vertices.clear();
        ui.clear_geometry();
        gun.vertices.clear();
        const auto casters = draw_game(view, camera, scene, alpha, ui, gun, renderer.width(),
                                       renderer.height());
        present(renderer, view, camera, scene, alpha, ui, gun, false, casters);
        renderer.capture(evidence / file);
    };
    for (auto kind : {HitKind::titan, HitKind::titanCritical}) {
        const int tick = g.tick();
        player.player.hits.confirm(tick, kind, 90.F);
        for (int k = 0; k < 6 && view.player().hits.ticks.front() != tick; ++k)
            step();
        check(view.player().hits.ticks.front() == tick && view.player().hits.kinds.front() == kind,
              "Titan hit marker lost in owner snapshot");
        capturePilot(kind == HitKind::titan ? "titan-hit.bmp" : "titan-crit.bmp");
        for (int k = 0; k < HitPulses::lifetime; ++k)
            step();
    }
    keys.key(SDL_SCANCODE_G, true, view, sound);
    for (int k = 0; k < 30; ++k)
        step();
    check(view.player().fragFuse > 0 && view.player().fragFuse < fragFuseTicks &&
              player.player.fragFuse > 0 && !view.player().cooldown[1], "network grenade cook");
    check(view.player().throwTicks == throwReady, "network grenade ready pose");
    capturePilot("frag-ready.bmp");
    keys.key(SDL_SCANCODE_G, false, view, sound);
    for (int k = 0; k < 10; ++k)
        step();
    check(view.player().throwTicks > 0 && view.player().throwTicks <= throwRelease,
          "network grenade follow-through");
    capturePilot("frag-release.bmp");
    check(!view.match().localEquipTicks && view.player().ammo == ammo &&
              view.player().cooldown[1] > 0 &&
              std::ranges::any_of(view.projectiles(), [](const auto &shot) {
                  return shot.effect == ShotKind::frag;
              }), "network grenade, ammo or spawn window");
    const int recharge = player.player.cooldown[1];
    press(SDL_SCANCODE_G);
    for (int k = 0; k < 4; ++k)
        step();
    check(player.player.cooldown[1] < recharge, "grenade fired again during recharge");
    for (int k = 0; k < throwRelease; ++k)
        step();
    check(!view.player().throwTicks, "grenade pose did not recover");
    player.player.cooldown[1] = 0;
    press(SDL_SCANCODE_H);
    for (int k = 0; k < 10; ++k)
        step();
    check(view.player().throwSlot == Loadout::smokeSlot && view.player().throwTicks > throwRelease,
          "network smoke windup");
    capturePilot("smoke-windup.bmp");
    for (int k = 0; k < smokeFuseTicks + throwDuration; ++k)
        step();
    check(std::ranges::any_of(view.effects(), [](const auto &field) {
              return field.kind == FieldKind::smoke;
          }), "network smoke cloud");
    if (!evidence.empty()) {
        auto &field = *std::ranges::find(view.effects_, FieldKind::smoke, &FieldEffect::kind);
        const int start = field.start;
        capturePilot("smoke-opening.bmp", &field.point);
        field.start = view.tick() - 90;
        capturePilot("smoke-expanded.bmp", &field.point);
        field.start = view.tick() - 125;
        capturePilot("smoke-drift.bmp", &field.point);
        field.start = start;
    }
    std::cout << "PASS grenade cooking, replicated arc and smoke, equip timer and recharge\n";
    press(SDL_SCANCODE_T);
    check(keys.menu.page == Screen::titan, "T did not open picker");
    press(SDL_SCANCODE_RETURN);
    keys.trigger(true);
    for (int k = 0; k < 12; ++k)
        step();
    check(seat.drop > 0 && !seat.meter && player.player.armor > 0, "Titan drop not accepted");
    std::cout << "PASS live and queued loadouts, first shot, respawn, ejection points, fatal hit "
                 "arc and drop\n";

    // Let the next death camera run its full course, then confirm C with a
    // controller. Snapshot the actual eye position on both sides of handoff.
    hit(2, 1);
    cover = true;
    for (int n = 0; n < Match::deathViewTicks - 5; ++n)
        step();
    check(view.player().killCamTicks && keys.menu.page == Screen::play,
          "shortened unskipped death camera");
    for (int n = 0; n < 10; ++n)
        step();
    check(!view.player().killCamTicks && keys.menu.page == Screen::spawn &&
              seat.deaths == 2 && seat.spawn.location == -1 && view.match().can_spawn(1, 2),
          "unskipped camera did not open selection after 1.5 seconds");
    SDL_Event hover{};
    hover.type = SDL_EVENT_MOUSE_MOTION;
    hover.motion.x = target->x;
    hover.motion.y = target->y;
    check(SDL_PushEvent(&hover), "queue flag hover");
    events(keys, view, sound, renderer, prefs);
    check(keys.menu.card_focus() == 3 && keys.menu.spawnChoice == -1, "flag hover committed C");
    press(stock::gamepad_key(SDL_GAMEPAD_BUTTON_SOUTH, true, true));
    for (int n = 0; n < 6; ++n)
        step();
    check(seat.spawn.location == 2 && !seat.spawn.descent, "controller did not select C");
    sample("flag-selected.bmp");
    for (int n = 0; n < Match::respawnTicks && !seat.spawn.descent; ++n)
        step();
    check(seat.spawn.descent && seat.respawn == seat.spawn.descent,
          "early choice did not descend during the countdown");
    for (int n = 0; n < 48; ++n)
        step();
    sample("flag-overhead.bmp");
    for (int n = 0; n < 33; ++n)
        step();
    sample("flag-approach.bmp");
    check(seat.spawn.descent && seat.spawn.location == 2, "lost C on the final approach");
    check(view.player().armor <= 0, "early pilot activation");
    const auto landing = seat.spawn.feet;
    for (int n = 0; n < 16 && seat.spawn.pending(); ++n)
        step();
    cover = false;
    check(keys.menu.page == Screen::play && view.player().firstPerson && view.player().armor > 0 &&
              g.in_capture_ring(player.player, 2) && length(view.player().feet - landing) < .25F &&
              dot(view.camera().axes().forward, camera.axes().forward) > .95F &&
              std::abs(view.camera().fov_deg - camera.fov_deg) < 5.F,
          "flag handoff missed landing, heading, FOV or active pilot");
    capturePilot("flag-pilot.bmp");
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_4);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.match().roster[1].current.ordnance == Loadout::smokeSlot, "equip smoke at flag");
    press(SDL_SCANCODE_G);
    for (int k = 0; k < throwDuration; ++k)
        step();
    check(std::ranges::any_of(view.projectiles(), [](const auto &shot) {
              return shot.effect == ShotKind::smoke;
          }), "grenade button did not throw equipped smoke");
    std::cout << "PASS ordnance dropdown, queued smoke, immediate frag and smoke on G\n";
    std::cout << "PASS unskipped camera, controller confirmation and timed Flag C arrival\n";

    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_4);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
    for (int n = 0; n < 12; ++n)
        step();
    check(view.match().roster[1].next.ordnance == Loadout::empSlot &&
              view.match().roster[1].current.ordnance == Loadout::smokeSlot,
          "EMP queued loadout over network");
    const auto switchMenu = [&] {
        press(SDL_SCANCODE_ESCAPE);
        for (int n = 0; n < 3; ++n)
            press(SDL_SCANCODE_DOWN);
        check(keys.menu.page == Screen::pause, "missing team switch menu");
        press(SDL_SCANCODE_RETURN);
        for (int n = 0; n < 6; ++n)
            step();
    };
    const auto name = seat.name;
    const auto kit = seat.next.packed();
    const int kills = seat.kills, deaths = seat.deaths;
    const auto previousLife = player.entity;
    switchMenu();
    const auto &red = view.match().roster[2];
    check(view.match().local == 2 && keys.menu.page == Screen::spawn &&
              !seat.human && red.human && red.name == name && red.next.packed() == kit &&
              red.kills == kills && red.deaths == deaths && player.entity != previousLife &&
              !red.owns() && red.spawn.location == -1 && !view.match().can_spawn(2, 2),
          "team switch lost identity or retained old equipment or flags");
    press(SDL_SCANCODE_RETURN);
    for (int n = 0; n < Match::descentTicks + 10; ++n)
        step();
    check(keys.menu.page == Screen::play && view.player().armor > 0 &&
              length(view.player().feet - g.home_pad(2)) < 1.F,
          "did not deploy on the opposite team");

    check(view.match().roster[2].current.ordnance == Loadout::empSlot, "EMP respawn");
    press(SDL_SCANCODE_G);
    for (int n = 0; n < 9; ++n)
        step();
    check(view.player().throwSlot == Loadout::empSlot, "EMP network windup");
    for (int n = 0; n < 12; ++n)
        step();
    check(std::ranges::any_of(view.projectiles(), [](const auto &shot) {
              return shot.effect == ShotKind::pilotEmp;
          }), "EMP network projectile");
    bool sawPulse = false;
    for (int n = 0; n < 180 && !sawPulse; ++n) {
        step();
        for (const auto &burst : view.bursts())
            if (burst.contact == Contact::empPulse) {
                const auto point = burst.position;
                for (int k = 0; k < 5; ++k)
                    step();
                capturePilot("emp-impact.bmp", &point);
                sawPulse = true;
                break;
            }
    }
    check(sawPulse, "EMP impact missing from client");
    std::cout << "PASS EMP queue, spawn, windup, projectile and pulse replication\n";

    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_4);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
    for (int n = 0; n < 12; ++n)
        step();
    check(view.match().roster[2].next.ordnance == Loadout::stickySlot, "sticky queue");
    // Open another spawn window at the same pad to test a live sticky throw.
    g.spawn_actor(2, Chassis::pilot, g.home_pad(2));
    for (int n = 0; n < 8; ++n)
        step();
    check(view.match().roster[2].current.ordnance == Loadout::stickySlot, "sticky spawn");
    press(SDL_SCANCODE_G);
    for (int n = 0; n < 9; ++n)
        step();
    check(view.player().throwSlot == Loadout::stickySlot, "sticky network windup");
    capturePilot("sticky-ready.bmp");
    for (int n = 0; n < 12; ++n)
        step();
    const auto charge = [&] {
        return std::ranges::find(view.projectiles(), ShotKind::sticky, &Projectile::effect);
    };
    check(charge() != view.projectiles().end() && charge()->life > 0 &&
              charge()->life < stickyFuseTicks, "sticky network fuse");
    for (int n = 0; n < stickyFuseTicks && charge() != view.projectiles().end(); ++n)
        step();
    const auto blast = std::ranges::find_if(view.bursts(), [](const Burst &b) {
        return std::abs(b.radius - 9.8F) < .001F && b.color.g < .2F;
    });
    check(blast != view.bursts().end(), "sticky network blast");
    const auto center = blast->position;
    for (int n = 0; n < 6; ++n)
        step();
    capturePilot("sticky-impact.bmp", &center);
    std::cout << "PASS sticky queue, windup, projectile and blast replication\n";

    // Reserve every blue slot, including a disconnected pilot. Exercise
    // both the menu block and an already in-flight request on the host.
    for (int id = 1; id <= Match::seats; id += 2)
        g.match_.roster[id].human = true;
    g.match_.roster[1].disconnected = true;
    for (int n = 0; n < 6; ++n)
        step();
    switchMenu();
    check(view.match().local == 2 && keys.menu.page == Screen::pause &&
              !view.match().opposite_seat(2), "full team accepted a menu switch");
    client.send({.switchTeam = true});
    for (int n = 0; n < 6; ++n)
        step();
    check(view.match().local == 2 && g.match_.roster[1].human, "host displaced a reserved pilot");
    for (int id = 1; id <= Match::seats; id += 2)
        g.match_.roster[id].human = false;
    g.match_.roster[1].disconnected = false;
    for (int n = 0; n < 6; ++n)
        step();
    press(SDL_SCANCODE_RETURN);
    for (int n = 0; n < 6; ++n)
        step();
    check(view.match().local == 1 && seat.human && !red.human &&
              keys.menu.page == Screen::spawn, "return to blue after a seat opened");
    std::cout << "PASS team switch, opposite spawn, full team rejection and switch back\n";

    // Exercise the scoring boundary without waiting for an entire round.
    auto &match = g.match_;
    match.flags = {};
    match.flags[0].owner = 0;
    match.score = {299, 0};
    for (int score = 300; score < 600; ++score) {
        match.score_tick();
        check(match.score[0] == score && match.winner < 0 && !match.results(),
              "Domination ended before 600 points");
    }
    match.score_tick();
    for (int k = 0; k < 8; ++k)
        step();
    check(view.match().score[0] == 600 && view.match().winner == 0 && view.match().results(),
          "client missed the 600-point victory");
    DominationMatch tied;
    tied.score = {599, 599};
    tied.flags[0].owner = 0;
    tied.flags[1].owner = 1;
    tied.score_tick();
    check(tied.winner < 0 && !tied.results(), "tie at 600 ended the round");
    tied.flags[2].owner = 1;
    tied.score_tick();
    check(tied.winner == 1 && tied.results(), "overtime did not resolve");
    std::cout << "PASS Domination first to 600, client victory and overtime\n";
    const auto finished = view.match().round;
    const auto finalName = view.match().standings[1].name;
    press(SDL_SCANCODE_TAB);
    check(keys.showRoster, "missing next roster");
    const RoundPanel panel(view.match(), renderer);
    const auto toggle = [&] {
        SDL_Event click{};
        click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        click.button.button = SDL_BUTTON_LEFT;
        click.button.x = panel.left + 665 * panel.scale;
        click.button.y = panel.top + 454 * panel.scale;
        check(SDL_PushEvent(&click), "queue roster switch");
        events(keys, view, sound, renderer, prefs);
    };
    toggle();
    check(!keys.showRoster && !keys.paused() && !keys.replay,
          "standings click activated an action");
    toggle();
    check(keys.showRoster, "roster click did not switch views");
    click(panel.left + 690 * panel.scale, panel.top + 505 * panel.scale);
    check(keys.menu.confirming_exit() && keys.menu.request == Request::none,
          "results click bypassed confirmation");
    press(SDL_SCANCODE_ESCAPE);
    check(!keys.paused() && keys.showRoster && !keys.replay && keys.menu.request == Request::none,
          "results cancel lost the roster or started a replay");
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_L);
    press(SDL_SCANCODE_RIGHT);
    press(SDL_SCANCODE_SPACE);
    for (int k = 0; k < 12; ++k)
        step();
    check(view.match().results() && view.match().standings[1].name == finalName &&
              view.match().score[0] == 600 && seat.next.packed() == keys.menu.loadout.draft.packed(),
          "results changed during edit");
    press(SDL_SCANCODE_RETURN);
    for (int k = 0; k < 30 && !view.match().opening(); ++k)
        step();
    check(view.match().round == finished + 1 && view.match().opening() &&
              view.match().map == DominationMatch::Map::eden &&
              seat.current.packed() == keys.menu.loadout.draft.packed(),
          "private Play Again lost kit or started a second lobby");
    std::cout << "PASS roster, back, results edit and private replay into New Eden\n";
    press(SDL_SCANCODE_ESCAPE);
    press(SDL_SCANCODE_DOWN);
    press(SDL_SCANCODE_RETURN);
    check(keys.menu.request == Request::leave && !keys.menu.confirming_exit() && keys.running,
          "explicit confirmation did not request leave");
    std::cout << "PASS lobby, countdown, results, Stay and confirmed leave\n";
}
} // namespace bittitan
#endif
