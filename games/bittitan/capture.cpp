#include "capture.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "birch/chunk_streamer.hpp"
#include "birch/content.hpp"
#include "birch/path.hpp"
#include "birch/ui_components.hpp"
#include "flag_navigation.hpp"
#include "sound.hpp"
#include "surface_mesh.hpp"
#include "visuals.hpp"
#include <SDL3/SDL.h>
#include <fstream>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace bittitan {
namespace {
void require(bool condition, std::string message) {
    if (!condition)
        throw std::runtime_error(message);
}

// A/B changes only the moving light on identical GPU submissions. With no actors
// or particles submitted for this pair, any changed pixel belongs to the arena.
void compare_surface_pixels(const std::filesystem::path &lit, const std::filesystem::path &dark,
                            bool tileTest = false) {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface a(SDL_LoadBMP(birch::path_to_utf8(lit).c_str()), SDL_DestroySurface);
    Surface b(SDL_LoadBMP(birch::path_to_utf8(dark).c_str()), SDL_DestroySurface);
    require(a && b && a->w == b->w && a->h == b->h, "Could not compare surface captures");
    int brighter = 0, peak = 0, different = 0;
    for (int y = 0; y < a->h; ++y) {
        for (int x = 0; x < a->w; ++x) {
            Uint8 ar{}, ag{}, ab{}, aa{}, br{}, bg{}, bb{}, ba{};
            require(SDL_ReadSurfacePixel(a.get(), x, y, &ar, &ag, &ab, &aa) &&
                        SDL_ReadSurfacePixel(b.get(), x, y, &br, &bg, &bb, &ba),
                    "Could not read GPU capture");
            const int gain = std::max({ar - br, ag - bg, ab - bb});
            brighter += gain >= 12;
            different += std::max({std::abs(ar - br), std::abs(ag - bg), std::abs(ab - bb)}) >= 4;
            peak = std::max(peak, gain);
        }
    }
    if (tileTest) {
        require(different > a->w * a->h / 100, "material missing from camera comparison");
        std::cout << "PASS " << lit.filename().string() << " tile changed " << different
                  << " pixels by at least 4/255\n";
        return;
    }
    require(brighter > 200 && peak >= 22, "Explosion failed to illuminate nearby arena surfaces");
    std::cout << "PASS isolated explosion light: " << brighter
              << " arena pixels gained >=12/255, peak " << peak << "/255 (" << a->w << "x" << a->h
              << ")\n";
}

struct Captures {
    birch::Renderer &renderer;
    std::filesystem::path out;

    birch::CameraView render(const Game &game, std::string_view name, bool selecting = false,
                             std::optional<birch::CameraView> survey = {}) const {
        auto camera = survey.value_or(game.camera());
        birch::DrawList scene, translucent, ui, foreground;
        draw_game(game, camera, scene, translucent, ui, foreground, renderer.width(),
                  renderer.height(), selecting);
        if (survey) {
            ui.vertices.clear();
            foreground.vertices.clear();
        }
        present(renderer, game, camera, scene, translucent, ui, foreground);
        renderer.capture(out / (std::string(name) + ".bmp"));
        return camera;
    }
};
} // namespace

void load_materials(birch::Renderer &renderer, const std::filesystem::path &assets) {
    std::array<std::filesystem::path, tileNames.size()> files;
    std::transform(tileNames.begin(), tileNames.end(), files.begin(),
                   [&](const char *n) { return assets / n; });
    renderer.set_voxel_texture_files(files);
}
void upload_arena(birch::Renderer &renderer, const Arena &arena) {
    if (arena.basin()) {
        // Harbor and Downtown alternate in the single city column. Stage the
        // whole replacement before releasing the previously published mesh.
        const auto previousLayer = renderer.terrain_layer();
        renderer.set_terrain_layer(5);
        const auto vertices = std::span(arena.geometry().vertices);
        const bool replace = renderer.triangles() != 0;
        bool staged = false;
        try {
            if (replace)
                renderer.begin_terrain_replacement({0, 0}, vertices.size());
            else
                renderer.begin_terrain_column({0, 0}, vertices.size());
            staged = true;
            size_t uploaded = 0;
            for (const auto &section : arena.sections()) {
                require(section.begin == uploaded && section.count <= vertices.size() - uploaded,
                        "Invalid city terrain section");
                const auto mesh = vertices.subspan(section.begin, section.count);
                if (replace)
                    renderer.upload_terrain_replacement_section({0, 0}, mesh, section.center,
                                                                section.halfSize);
                else
                    renderer.upload_terrain_section({0, 0}, mesh, section.center, section.halfSize);
                uploaded += section.count;
            }
            require(uploaded && uploaded == vertices.size(), "Incomplete city terrain");
            if (replace)
                renderer.publish_terrain_replacement({0, 0});
            else
                renderer.publish_terrain_column({0, 0});
        } catch (...) {
            if (staged) {
                if (replace)
                    renderer.cancel_terrain_replacement({0, 0});
                else
                    renderer.remove_terrain_column({0, 0});
            }
            renderer.set_terrain_layer(previousLayer);
            throw;
        }
        renderer.set_terrain_layer(previousLayer);
        return;
    }
    for (auto layer : {0, 3}) {
        if (arena.range() && layer == 3)
            break;
        renderer.set_terrain_layer(arena.range() ? 6 : layer);
        const auto &vertices = arena.geometry(layer == 3).vertices;
        float extent = 1.F;
        for (const auto &v : vertices)
            extent = std::max(
                {extent, std::abs(v.position.x), std::abs(v.position.y), std::abs(v.position.z)});
        renderer.begin_terrain_column({0, 0}, vertices.size());
        renderer.upload_terrain_section({0, 0}, vertices, {}, extent);
        renderer.publish_terrain_column({0, 0});
    }
    renderer.set_terrain_layer(0);
}

void sweep_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out) {
    require(!renderer.window(), "sweep must use the offscreen target");
    std::filesystem::create_directories(out);
    for (bool training : {false, true}) {
        auto reversed = arena.geometry(training).vertices;
        for (size_t i = 0; i < reversed.size() / 2; i += 3)
            for (size_t k = 0; k < 3; ++k)
                std::swap(reversed[i + k], reversed[reversed.size() - 3 - i + k]);
        renderer.set_terrain_layer(training ? 4 : 2);
        renderer.begin_terrain_column({0, 0}, reversed.size());
        renderer.upload_terrain_section({0, 0}, reversed, {}, 820);
        renderer.publish_terrain_column({0, 0});
    }
    renderer.set_terrain_layer(0);
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    const auto pixels = [&](const std::filesystem::path &file) {
        Surface raw(SDL_LoadBMP(birch::path_to_utf8(file).c_str()), SDL_DestroySurface);
        require(bool(raw), "sweep BMP load");
        return Surface(SDL_ConvertSurface(raw.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    };
    int frames = 0, worst = 0, nearHits = 0, bankFrames = 0;
    long long total = 0;
    for (int pass = 0; pass < 3; ++pass) {
        const bool training = pass == 2;
        auto c = pass == 1 ? Chassis::medium : Chassis::pilot;
        Game game(arena, c);
        if (training)
            game.start_gauntlet();
        else {
            for (int i = 0; i < 7000 && game.sector() == 0 && game.phase() == Phase::active; ++i)
                game.step(combat_replay_input(game, arena));
            require(game.sector() == 1, "sweep failed to enter mill");
        }
        bool jumped = false, kicked = false, boosted = false;
        for (int t = 0; t < (training ? 280 : 144); ++t) {
            const float theta = static_cast<float>(t) * .046F;
            Input in;
            in.forward = .68F;
            in.right = .32F * std::cos(theta);
            in.yawDelta = .032F * std::cos(theta);
            in.pitchDelta = .007F * std::sin(theta);
            if (training) {
                const auto &p = game.player();
                const float x = p.feet.x - course::origin;
                const float target = kicked ? -1.68F : 1.68F;
                in.forward = 1;
                in.sprint = true;
                in.right = x < target - .10F ? -1.F : x > target + .10F ? 1.F : 0.F;
                in.yawDelta = .0019F * std::cos(theta);
                in.pitchDelta = .005F * std::sin(theta);
                if (!jumped && p.feet.z < -10) {
                    in.jump = true;
                    jumped = true;
                }
                if (!kicked && p.traversal.wallSide == -1 && p.feet.z < -19.3F) {
                    in.jump = true;
                    kicked = true;
                }
                if (kicked && !boosted && !p.traversal.wallSide && p.feet.z < -20.85F) {
                    in.jump = true;
                    boosted = true;
                }
            }
            game.step(in);
            bankFrames += training && game.player().traversal.lean != 0;
            auto cam = game.camera();
            const auto sight = normalized(cam.target - cam.eye);
            nearHits +=
                arena.physics().sweep_sphere(cam.eye, cam.eye + sight * .071F, .072F).has_value();
            birch::DrawList scene, alpha, ui, fg;
            draw_game(game, cam, scene, alpha, ui, fg, renderer.width(), renderer.height());
            for (unsigned layer : {0U, 2U}) {
                auto copy = scene, translucent = alpha;
                present(renderer, game, cam, copy, translucent, ui, fg, layer != 0);
                renderer.capture(out / (layer ? "reverse.bmp" : "forward.bmp"));
            }
            auto a = pixels(out / "forward.bmp"), b = pixels(out / "reverse.bmp");
            int changed = 0;
            for (int y = 0; y < a->h; ++y) {
                auto *p = static_cast<const Uint8 *>(a->pixels) + y * a->pitch,
                     *q = static_cast<const Uint8 *>(b->pixels) + y * b->pitch;
                for (int x = 0; x < a->w; ++x, p += 4, q += 4)
                    changed += std::max({std::abs(p[0] - q[0]), std::abs(p[1] - q[1]),
                                         std::abs(p[2] - q[2])}) >= 16;
            }
            total += changed;
            worst = std::max(worst, changed);
            if (t % 12 == 0) {
                const auto name = (training              ? "gauntlet-"
                                   : c == Chassis::pilot ? "pilot-"
                                                         : "orion-") +
                                  std::to_string(t) + ".bmp";
                std::filesystem::copy_file(out / "forward.bmp", out / name,
                                           std::filesystem::copy_options::overwrite_existing);
            }
            ++frames;
        }
    }
    renderer.set_terrain_layer(0);
    std::cout << "CAMERA SWEEP " << frames << " paired native frames, differing pixels " << total
              << ", worst frame " << worst << ", near-plane contacts " << nearHits
              << ", banked Gauntlet frames " << bankFrames << "\n";
    require(bankFrames > 15 && !nearHits, "wall sweep coverage or near-plane contact");
}
// Orthographic survey. Draw the actual upward triangles back to front,
// with projected shadows and tactical markers that stay readable at map scale.
void capture_basin(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::basin);
    Game game(arena);
    game.populate_basin();
    const auto &mesh = arena.geometry().vertices;
    std::vector<size_t> ground, roofs;
    for (const auto &section : arena.sections()) {
        for (size_t i = section.begin; i < section.begin + section.count; i += 3) {
            if (mesh[i].normal.y <= 0)
                continue;
            if (mesh[i].position.y <= .1F)
                ground.push_back(i);
            else
                roofs.push_back(i);
        }
    }
    auto byElevation = [&](size_t a, size_t b) { return mesh[a].position.y < mesh[b].position.y; };
    std::stable_sort(ground.begin(), ground.end(), byElevation);
    std::stable_sort(roofs.begin(), roofs.end(), byElevation);
    constexpr Color ink{.06F, .095F, .12F}, white{.96F, .95F, .86F}, gold{1.F, .69F, .19F},
        cyan{.24F, 1.F, .93F};
    for (bool close : {false, true}) {
        birch::DrawList map;
        map.text_style = birch::DrawList::TextStyle::modern;
        const float span = close ? 150.F : Arena::extent * 2, scale = 1760.F / span;
        auto project = [&](Vec3 v) { return Vec3{960 - v.x * scale, 960 + v.z * scale, 0}; };
        auto emit = [&](size_t i, bool shadow, bool terrain) {
            const auto v = mesh[i].position;
            if (close && (std::abs(v.x) > 101 || std::abs(v.z) > 101))
                return;
            const float height = shadow ? v.y - arena.ground(v.x, v.z) : 0;
            if (shadow && height < 1.F)
                return;
            for (size_t k = i; k < i + 3; ++k) {
                auto p = project(mesh[k].position);
                auto tint = mesh[k].color;
                if (shadow) {
                    p += Vec3{.45F, .56F, 0} * (scale * height);
                    tint = {.08F, .11F, .15F, .43F};
                } else if (terrain) {
                    float gain =
                        .59F + .57F * std::max(0.F, dot(mesh[k].normal, Vec3{.61F, .66F, -.43F}));
                    tint = {tint.r * gain, tint.g * gain, tint.b * gain};
                }
                map.vertices.push_back({p, {}, tint});
            }
        };
        for (auto i : ground)
            emit(i, false, true);
        for (auto i : roofs)
            emit(i, true, false);
        for (auto i : roofs)
            emit(i, false, false);
        auto mark = [&](Vec3 pos, float radius, Color c) {
            auto xy = project(pos);
            map.rect(xy.x - radius - 2, xy.y - radius - 2, radius * 2 + 4, radius * 2 + 4, ink);
            map.rect(xy.x - radius, xy.y - radius, radius * 2, radius * 2, c);
        };
        int titans = 0;
        for (const auto &u : game.defenders()) {
            bool titan = u.unit != Unit::rifleman;
            if (titan)
                ++titans;
            if (close || titan)
                mark(u.feet, close ? (titan ? 17.F : 8.F) : 3.5F, titan ? gold : white);
        }
        mark({0, 0, 32}, close ? 17.F : 11.F, cyan);
        map.rect(0, 0, 1920, 80, ink);
        map.rect(0, 1840, 1920, 80, ink);
        map.rect(0, 80, 80, 1760, ink);
        map.rect(1840, 80, 80, 1760, ink);
        map.text(80, 24,
                 close ? "BIT TITANS    /    CENTRAL STRIP" : "BIT TITANS    /    CINDER HARBOR", 3.2F,
                 white);
        map.text(1550, 24, close ? "150 M   x   150 M" : "1.37 KM   x   1.37 KM", 2.35F, white);
        map.rect(80, 1870, 20, 20, cyan);
        map.text(120, 1865, "Deployment", 2.55F, white);
        map.rect(400, 1870, 20, 20, gold);
        map.text(440, 1865, close ? "Hostile Titan" : std::to_string(titans) + " hostile Titans",
                 2.55F, white);
        if (close) {
            map.rect(790, 1870, 20, 20, white);
            map.text(830, 1865, "Infantry", 2.55F, white);
        }
        const float bar = (close ? 20.F : 200.F) * scale;
        map.rect(1840 - bar, 1880, bar, 4, white);
        map.text(1460, 1865, close ? "20 m" : "200 m", 2.55F, white);
        renderer.draw({{0, 10, 1}, {0, 0, 0}}, {}, map);
        renderer.capture(out / (close ? "strip.bmp" : "basin.bmp"));
    }
    std::cout << "Cinder Harbor: " << game.defenders().size() << " defenders, " << mesh.size() / 3
              << " triangles" << std::endl;
}
#if defined(_WIN32) || defined(__linux__)
void capture_downtown(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::downtown);
    upload_arena(renderer, arena);
    BasinHost host("127.0.0.1", 0, HarborTime::day, true, DominationMatch::Map::downtown);
    BasinClient client(arena, host.invite());
    for (int n = 0; n < 180 && !client.ready(); ++n) {
        host.pump();
        client.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(client.ready(), "downtown connection");
    for (int n = 0; n < 250; ++n) {
        Input in;
        if (n == 0)
            in.loadout = 78;
        in.sprint = true;
        in.forward = 1;
        client.send(in);
        host.pump();
        host.pump();
        client.poll();
    }
    auto &game = client.view;
    require(game.player().selected == heavyARSlot && game.match().elapsed > 0, "loadout wire");
    const auto checkGrunts = [](const Game &clientView) {
        using Match = DominationMatch;
        for (int id = Match::parkedLast + 1; id <= Match::lastActor; ++id) {
            const auto &grunt = clientView.allies().at(id);
            require(grunt.actor == id && grunt.chassis == Chassis::pilot &&
                        grunt.infantry_gun().shot.id == WeaponId::gruntServiceRifle,
                    "client did not decode a grunt as infantry");
        }
        std::cout << "PASS " << Match::map_name(clientView.match().map) << " client decoded "
                  << Match::gruntCount << " grunts as infantry with service rifles\n";
    };
    checkGrunts(game);
    const auto street = game.camera();
    const auto visible = std::ranges::count_if(game.drones(), [&](const Drone &d) {
        const auto line = d.position - street.eye;
        return !d.hornet && d.health > 0 && lengthSquared(line) < 70.F * 70.F &&
               birch::ui::project_world_anchor(
                   street, {float(renderer.width()), float(renderer.height())}, d.position) &&
               !arena.physics().raycast(street.eye, line);
    });
    if (visible < Drone::scoutsPerSide) {
        std::cerr << "Street camera x=" << street.eye.x << " at " << game.tick() << '\n';
        for (const auto &d : game.drones())
            if (!d.hornet && d.team == 0)
                std::cerr << "Locust " << d.slot << " at " << d.position.x << ' '
                          << d.position.y << ' ' << d.position.z << '\n';
    }
    require(visible >= Drone::scoutsPerSide, "no visible Locust flock on the approach to A");
    std::cout << "PASS " << visible << " Locusts in street view on the approach to A\n";
    // Objective pins follow the view. Opening the scoreboard hides the pins,
    // leaving a camera-independent HUD on this approach.
    const auto street_hud = [&](birch::CameraView camera, bool scoreboard) {
        birch::DrawList scene, alpha, ui, gun;
        draw_game(game, camera, scene, alpha, ui, gun, renderer.width(), renderer.height(), false,
                  {.scoreboard = scoreboard});
        return ui;
    };
    auto sky = street;
    sky.target = sky.eye + Vec3{.1F, 1.F, 0.F};
    const auto hud = street_hud(street, false);
    const auto scoreboard = street_hud(street, true);
    const auto same = [](const birch::DrawList &a, const birch::DrawList &b) {
        return std::ranges::equal(a.vertices, b.vertices, {}, &birch::DrawVertex::position,
                                  &birch::DrawVertex::position);
    };
    require(!hud.vertices.empty() && !same(hud, street_hud(sky, false)),
            "objective bearings did not follow the view");
    require(scoreboard.vertices.size() > hud.vertices.size() &&
                same(scoreboard, street_hud(sky, true)),
            "objective bearings leaked into the scoreboard");
    std::cout << "PASS projected flag bearings and clear Tab scoreboard\n";
    require(game.harborTime == HarborTime::day, "Downtown Domination must run in daylight");
    for (int j = 0; j < 8; ++j) {
        auto camera = game.camera();
        if (j == 1)
            camera = {{-40, 10.2F, 3}, {14, 7.6F, 12}, 75, 960};
        if (j == 2)
            camera = {{-224, 400, 0}, {0, 0, 0}, 73, 1100};
        if (j == 3)
            camera = {{-144, 34, -242}, {16, 12, -76}, 73, 1100};
        const auto tower = city_layout::canalZ;
        if (j == 4)
            camera = {{-108, 100, tower - 145}, {0, 96, tower}, 78, 1100};
        if (j == 5)
            camera = {{-3, -3.5F, tower - 22}, {5, -1, tower + 9}, 76, 960};
        if (j == 6)
            camera = {{41, 212, tower - 44}, {0, 183, tower}, 65, 1100};
        if (j == 7)
            camera = {{19, 186, tower - 23}, {5, 187, tower - 12}, 78, 960};
        birch::DrawList scene, alpha, ui, gun;
        auto span = draw_game(game, camera, scene, alpha, ui, gun, renderer.width(),
                              renderer.height(), false, {});
        if (j) {
            gun.vertices.clear();
            ui.vertices.clear();
        }
        present(renderer, game, camera, scene, alpha, ui, gun, false, span);
        renderer.capture(out / ("day-" + std::to_string(j) + ".bmp"));
    }
    // Render representative local roles against the same replicated Downtown scene.
    Captures views{renderer, out};
    const int seat = game.match_.local;
    game.match_.flags[0] = {0, DominationMatch::full};
    game.match_.flags[1] = {1, -DominationMatch::full / 2, true};
    game.match_.flags[4] = {1, -DominationMatch::full};
    auto &pilot = game.player_;
    pilot.feet = {-3, city_layout::lobby, city_layout::canalZ - 22};
    pilot.yaw = 3.14159F;
    views.render(game, "flags-lobby");
    pilot.feet = game.match_.flag_pos(3) + Vec3{4, .1F, 0};
    require(game.in_capture_ring(pilot, 3), "sky garden ring");
    views.render(game, "flags-garden");
    for (const auto &[type, name] :
         {std::pair{Chassis::medium, "flags-titan"}, std::pair{Chassis::aircraft, "flags-dart"},
          std::pair{Chassis::goliath, "flags-goliath"}}) {
        game.spawn_actor(seat, type, game.match_.flag_pos(0) + Vec3{0, .12F, 0});
        game.exchange(game.squad_.at(seat));
        game.match_.roster[seat].vehicle = type;
        if (type == Chassis::aircraft)
            pilot.pitch = -.60F;
        require(pilot.firstPerson == !is_aircraft(type), "Domination deployment view");
        views.render(game, name);
        game.exchange(game.squad_.at(seat));
    }
    Arena mountain(Arena::Layout::mountain);
    upload_arena(renderer, mountain);
    BasinHost mountainHost("127.0.0.1", 0, HarborTime::day, true, DominationMatch::Map::mountain);
    BasinClient mountainClient(mountain, mountainHost.invite());
    for (int n = 0; n < 180 && !mountainClient.ready(); ++n) {
        mountainHost.pump();
        mountainClient.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(mountainClient.ready() &&
                mountainClient.view.match().map == DominationMatch::Map::mountain &&
                mountainClient.view.harborTime == HarborTime::day,
            "Cinder Basin Domination connection or daylight state");
    const auto homeSquad = [&](int j) -> const Player & {
        return mountainClient.view.allies().at(DominationMatch::parkedLast + 1 + j * 2);
    };
    std::array<int, 5> departed{};
    float widest = 0.F;
    int splitPace = 0;
    for (int n = 0; n < 330; ++n) {
        Input in;
        if (n == 0)
            in.loadout = 78;
        // Follow the home squad several metres behind on its approach to A.
        in.forward = n > 114 ? .75F : 0.F;
        mountainClient.send(in);
        mountainHost.pump();
        mountainHost.pump();
        mountainClient.poll();
        const int time = mountainClient.view.match().elapsed;
        if (!time)
            continue;
        float slow = 100.F, fast = 0.F;
        for (int j = 0; j < 5; ++j) {
            const auto &soldier = homeSquad(j);
            const float speed = std::hypot(soldier.velocity.x, soldier.velocity.z);
            if (speed > 1.F && !departed[j])
                departed[j] = time;
            slow = std::min(slow, speed);
            fast = std::max(fast, speed);
            widest = std::max(widest, std::abs(soldier.feet.x - homeSquad(0).feet.x));
        }
        if (time > 90 && fast - slow > 1.F)
            ++splitPace;
    }
    const auto [first, last] = std::ranges::minmax(departed);
    std::cout << "Home squad start spread " << last - first << " ticks, depth " << widest << " m, "
              << splitPace << " frames with independent pace\n";
    require(first > 0 && last - first >= 12 && widest >= 3.F && splitPace >= 10,
            "grunt squad advanced in lockstep");
    auto &mountainGame = mountainClient.view;
    checkGrunts(mountainGame);
    for (int team : {0, 1}) {
        const auto centerZ = [&](int role) {
            float sum = 0.F;
            for (int j = 0; j < 5; ++j) {
                const int id = DominationMatch::parkedLast + 1 + team + 2 * (role * 5 + j);
                sum += mountainGame.allies().at(id).feet.z;
            }
            return sum / 5.F;
        };
        const float home = centerZ(0);
        require(centerZ(2) < home - 12.F && centerZ(4) > home + 12.F,
                "multiple squads crowded the home approach");
    }
    for (int j = 0; j < 3; ++j) {
        auto camera = mountainGame.camera();
        if (j == 1)
            camera = {{-28, 159.F, -270}, {0, 152, -294}, 73, 1150};
        if (j == 2)
            camera = {{-220, 320, 220}, {0, 40, -100}, 73, 1300};
        birch::DrawList scene, alpha, ui, gun;
        auto span = draw_game(mountainGame, camera, scene, alpha, ui, gun, renderer.width(),
                              renderer.height(), false, {});
        if (j) {
            gun.vertices.clear();
            ui.vertices.clear();
        }
        present(renderer, mountainGame, camera, scene, alpha, ui, gun, false, span);
        renderer.capture(out / ("mountain-" + std::to_string(j) + ".bmp"));
    }
    // Reproduce the Cinder Basin approach with A, C and E near the sight.
    // Replay a slow pan using the connected client's projection and HUD units.
    auto &observer = mountainGame.player_;
    observer.feet = {-252.25F, mountain.ground(-252.25F, 13.F) + .12F, 13.F};
    observer.yaw = 1.541F;
    observer.pitch = .032F;
    mountainGame.match_.flags[0] = {0, DominationMatch::full};
    mountainGame.match_.flags[2] = {1, -DominationMatch::full};
    mountainGame.match_.flags[4] = {1, -DominationMatch::full};
    views.render(mountainGame, "flags-approach");
    const auto approach = navigation::project(mountainGame, mountainGame.camera(), 1138, 640);
    for (const auto &pin : approach)
        if (pin.flag == 0 || pin.flag == 2 || pin.flag == 4)
            require(pin.opacity > .85F, "lost A, C or E on the home approach");
    observer.feet.z = 0.F;
    observer.yaw = 1.570796F;
    views.render(mountainGame, "flags-overlap");
    observer.feet.z = 13.F;
    for (float w : {1080.F, 1138.F, 1493.F}) {
        std::array<Vec3, DominationMatch::flagCount> previous{};
        for (int step = -400; step <= 400; ++step) {
            const float turn = float(step) * .001F;
            observer.yaw = 1.541F + turn;
            observer.pitch = .75F * turn;
            auto camera = mountainGame.camera();
            const auto pins = navigation::project(mountainGame, camera, w, 640.F);
            const auto &home = pins.front();
            require(home.flag == 0 && home.edge == 0.F, "lost visible home flag");
            const auto ground = birch::ui::project_world_anchor(camera, {w, 640.F},
                                                                mountainGame.match().flag_pos(0));
            require(ground && std::abs(home.badge.x - ground->x) < .01F &&
                        std::abs(home.badge.y + navigation::lift - ground->y) < .01F,
                    "flag drifted off the objective");
            for (const auto &pin : pins) {
                const auto pos = pin.position();
                require(birch::finite(pos) && pos.x > 15 && pos.x < w - 15 && pos.y > 95 &&
                            pos.y < 528,
                        "flag escaped the viewport");
                if (step > -400)
                    require(length(pos - previous[pin.flag]) < 4.F, "flag jumped during pan");
                previous[pin.flag] = pos;
            }
        }
    }
    std::cout << "PASS A/C/E pan and flag anchor at three aspect ratios\n";
    std::cout << "PASS Cinder Basin terrain replacement and daytime Domination views\n";
}
#endif
// Fixed views use the same lift renderer as a match without starting a session.
void capture_streets(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    for (auto layout : {Arena::Layout::downtown, Arena::Layout::basin}) {
        Arena arena(layout);
        upload_arena(renderer, arena);
        renderer.set_terrain_layer(5);
        const auto view = [&](const char *file, Vec3 eye, Vec3 target, HarborTime time,
                              int elapsed = 76) {
            birch::CameraView camera{eye, target, 68.F, 1350.F};
            basin_sky(camera, .74F, 0, time);
            birch::DrawList scene, alpha;
            harbor_lights(camera, arena, alpha);
            if (arena.downtown())
                draw_headquarters_lifts(scene, alpha, elapsed);
            renderer.draw(camera, scene, {}, alpha.vertices);
            renderer.capture(out / file);
        };
        if (arena.downtown()) {
            namespace hq = city_layout::hq;
            constexpr auto day = HarborTime::day;
            const auto flag = DominationMatch::flag(2);
            constexpr float y = hq::ground, top = hq::executive;
            view("hq-court.bmp", flag + Vec3{16, 2, 3.7F}, flag + Vec3{-2, 3.5F, -1}, day);
            view("hq-tower.bmp", {64, 111, 132}, {0, y + 74, 0}, day, 404);
            view("hq-plaza.bmp", {37, 33, 49}, {0, y + 3, 9}, day);
            view("hq-lobby.bmp", {4, y + 2.1F, 4.1F}, {-19, y + 3.2F, -1}, day);
            view("hq-landing.bmp", {22, y + 1.75F, 5.9F}, {29.6F, y + 2.4F, 0}, day);
            constexpr int mid = hq::Car::dwell + hq::Car::travel / 2;
            constexpr float ride = (y + top) * .5F;
            view("hq-elevator.bmp", {hq::carX, ride + 1.7F, 0}, {hq::carX + 3, ride - 2, 10}, day,
                 mid);
            view("hq-boardroom.bmp", {6.9F, top + 1.8F, -4.4F}, {-4, top + 1.5F, 1}, day);
            view("hq-stairs.bmp", {20.4F, top + 1.7F, 10.6F}, {20.4F, top + 4, 0}, day);
            view("hq-roof.bmp", {-30, hq::rooftop + 27, -37}, {0, hq::rooftop, 0}, day);
            view("hq-view.bmp", {12, hq::rooftop + 1.7F, -3}, {0, top - 15, -155}, day);
            view("hq-subway.bmp", {27.65F, -4.3F, 9}, {27.65F, 3.4F, 19}, day);
            const auto citadel = DominationMatch::flag(1);
            view("hq-citadel.bmp", citadel + Vec3{22, 56, 43}, citadel + Vec3{0, 2, 0}, day);
            view("downtown.bmp", {-324, 5.7F, 0}, {-246, 11, 0}, HarborTime::day);
            view("exchange.bmp", {-297, 5.7F, 3}, {-270, 10, -22}, HarborTime::night);
        } else {
            view("harbor.bmp", {4, 2.5F, 8}, {-10, 14, -74}, HarborTime::day);
            view("harbor-night.bmp", {2, 6, 66}, {-3, 15, -84}, HarborTime::night);
        }
    }
}

void capture_city(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::basin);
    upload_arena(renderer, arena);
    renderer.set_terrain_layer(5);
    std::cout << "Harbor light fixtures and window panels: " << arena.lamps().size() << std::endl;
    auto view = [&](const char *file, Vec3 eye, Vec3 target, float fov = 69.F,
                    HarborTime time = HarborTime::day) {
        birch::CameraView camera{eye, target, fov, 1350.F};
        basin_sky(camera, .74F, 0, time);
        birch::DrawList alpha;
        harbor_lights(camera, arena, alpha);
        if (time == HarborTime::night)
            require(!alpha.vertices.empty(), "missing night lighting");
        else
            require(alpha.vertices.empty(), "lights remain on at midday");
        renderer.draw(camera, {}, {}, alpha.vertices);
        renderer.capture(out / file);
    };
    view("harbor-night.bmp", {-673, 102, 111}, {-218, 24, -126}, 45, HarborTime::night);
    view("downtown-night.bmp", {-248, 154, 84}, {-14, 53, -141}, 61, HarborTime::night);
    view("metro-night.bmp", {-166, 18, 64}, {-150, 14, 2}, 58, HarborTime::night);
    view("runway-night.bmp", {2, 6, 66}, {-3, 15, -84}, 71, HarborTime::night);
    view("wheel-night.bmp", {-535, 24, -25}, {-410, 36, -82}, 62, HarborTime::night);
    view("harbor.bmp", {-673, 102, 111}, {-218, 24, -126}, 45);
    view("downtown.bmp", {-248, 154, 84}, {-14, 53, -141}, 61);
    view("boulevard.bmp", {4, 2.5F, 8}, {-10, 14, -74}, 73);
    view("metro.bmp", {-166, 18, 64}, {-150, 14, 2}, 58);
    view("port.bmp", {-620, 27, 107}, {-498, 15, 4}, 63);
    view("wheel.bmp", {-535, 24, -25}, {-410, 36, -82}, 62);
    view("pier.bmp", {-620, 61, -34}, {-297, 28, -113}, 54);
    view("skyline.bmp", {-649, 79, 62}, {-194, 29, -102}, 42);
    view("waterfront.bmp", {-611, 69, 101}, {-237, 34, -124}, 46);
    view("promenade.bmp", {-469, 3, -36}, {-414, 31, -76}, 76);
    view("street.bmp", {-18, 2.8F, 63}, {-17, 9, -31}, 70);
    view("bay.bmp", {-219, 130, -80}, {-534, 26, 87}, 65);
    view("stadium.bmp", {516, 101, 148}, {365, 8, 75}, 53);
    view("pitch.bmp", {403, 6, 101}, {361, 12, 66}, 73);
    view("rooftops.bmp", {40, 84, 132}, {-55, 54, -173});
    renderer.set_terrain_layer(0);
}
void capture_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out) {
    require(renderer.window() == nullptr, "Offscreen capture unexpectedly created a window");
    std::filesystem::create_directories(out);
    Captures capture{renderer, out};
    Game game(arena);
    // Same camera and terrain submission on both sides of each tile comparison.
    const auto assets = birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets";
    for (bool training : {false, true}) {
        if (training)
            game.start_gauntlet();
        const auto close = training
                               ? birch::CameraView{course::point(5.F, 4.92F, -179),
                                                   course::point(8.4F, 4.30F, -182), 69}
                               : birch::CameraView{{7.8F, 1.5F, 15.4F}, {9.94F, 1.02F, 12.F}, 69};
        const auto normal = training ? birch::CameraView{course::point(0, 5, -170),
                                                         course::point(1, 3.45F, -188), 72}
                                     : birch::CameraView{{4, 2.8F, 20}, {-2, 1.4F, -8}, 72};
        for (bool textured : {false, true}) {
            if (textured)
                load_materials(renderer, assets);
            else
                renderer.set_voxel_texture_files({});
            const std::string prefix =
                std::string(training ? "gauntlet" : "sunspire") + (textured ? "-tile-" : "-base-");
            capture.render(game, prefix + "near", false, close);
            capture.render(game, prefix + "normal", false, normal);
        }
        for (const char *distance : {"near", "normal"}) {
            std::string name = training ? "gauntlet" : "sunspire";
            compare_surface_pixels(out / (name + "-tile-" + distance + ".bmp"),
                                   out / (name + "-base-" + distance + ".bmp"), true);
        }
    }
    game.deploy(Chassis::medium);
    capture.render(game, "chassis-bay", true);
    capture.render(game, "coastline", false, birch::CameraView{{68, 91, 21}, {0, 0, -50}, 60, 350});
    capture.render(game, "quay", false, birch::CameraView{{7, 6, 22}, {-8, 3, -18}, 72});
    capture.render(game, "turbine", false, birch::CameraView{{-9, 7, -33}, {4, 8, -65}, 65});
    capture.render(game, "relay", false, birch::CameraView{{7, 5, -82}, {0, 14, -129}, 66});
    for (auto chassis : {Chassis::light, Chassis::medium, Chassis::heavy, Chassis::aircraft}) {
        game.restart(chassis);
        for (int t = 0; t < 35; ++t)
            game.step({.forward = 1});
        if (is_aircraft(chassis)) {
            capture.render(game, std::string(frame(chassis).name) + "-third");
            game.step({.toggleCamera = true});
        }
        capture.render(game, std::string(frame(chassis).name) + "-first");
    }
    game.restart(Chassis::pilot);
    for (int i = 0; i < pilotSlots; ++i) {
        game.step({.weapon = i});
        for (int t = 0; t < pilot_gun(i).equip; ++t)
            game.step({});
        capture.render(game, "pilot-" + std::to_string(i + 1));
    }
    game.restart(Chassis::medium);
    // Fire a live fuse rocket into the rail bed, then freeze its ordinary gameplay
    // snapshot for the lit/unlit comparison without moving the impact or the camera.
    game.step({.pitchDelta = -.29F, .ability = {true, false, false}});
    for (int t = 0; t < 160 && game.bursts().empty(); ++t)
        game.step({});
    require(!game.bursts().empty(), "Fuse rocket failed to impact");
    for (int t = 0; t < 3; ++t)
        game.step({});
    auto camera = capture.render(game, "rocket-impact");
    require(camera.movingLight.has_value(), "Impact did not publish a moving point light");
    renderer.draw(camera, {}, {});
    renderer.capture(out / "deck-lit.bmp");
    camera.movingLight.reset();
    renderer.draw(camera, {}, {});
    renderer.capture(out / "deck-unlit.bmp");
    compare_surface_pixels(out / "deck-lit.bmp", out / "deck-unlit.bmp");

    game.restart(Chassis::medium);
    bool charge = false, guard = false, blast = false;
    for (int t = 0; t < 7200 && game.phase() == Phase::active; ++t) {
        auto in = combat_replay_input(game, arena);
        // Stay in the aqueduct encounter long enough to see its recovery ability.
        if (game.sector() == 1 && !guard && game.player().armor > 120) {
            in.fire = false;
            in.ability = {};
            in.forward = .15F;
        }
        game.step(in);
        for (const auto &unit : game.defenders()) {
            bool wind = unit.unit == Unit::lancer && unit.tactic == Tactic::windup &&
                        unit.brace.phase() > .72F;
            if ((!charge && wind) || (!guard && unit.shield && unit.guard.phase() > .70F)) {
                const Vec3 target = unit.feet + Vec3{0, unit.height * .53F, 0};
                const Vec3 toward = normalized(game.camera().eye - target);
                const auto eye = arena.physics().camera_sweep(
                    target, target + toward * 12.F + Vec3{2, 1.6F, 0}, .18F);
                capture.render(game, wind ? "lancer-charge" : "bulwark-guard", false,
                               birch::CameraView{eye, target, 54});
                if (wind)
                    charge = true;
                else
                    guard = true;
            }
        }
        if (game.sector() == 1 && game.sounds().blast && !blast) {
            capture.render(game, "aqueduct-engagement");
            blast = true;
        }
    }
    require(guard && charge && blast, "opponent ability captures");
    require(game.phase() == Phase::victory, "mission result capture");
    capture.render(game, "relay-secured");
    std::cout << "PASS native captures, " << renderer.driver() << ", "
              << renderer.antialias_samples() << "x MSAA, " << renderer.triangles()
              << " static triangles\n";
}
#if defined(_WIN32) || defined(__linux__)
// Replay actual client inputs through a loopback host at simulation speed.
void record_basin(birch::Renderer &renderer, const std::filesystem::path &out,
                  const std::filesystem::path &assets) {
    Arena arena(Arena::Layout::basin);
    upload_arena(renderer, arena);
    std::filesystem::create_directories(out);
    Captures captures{renderer, out};
    std::ofstream audio(out / "audio.f32", std::ios::binary);
    int image = 0;
    for (bool pilot : {false, true}) {
        BasinHost host("127.0.0.1");
        BasinClient client(arena, host.invite());
        Sound sound(assets, false);
        auto step = [&] {
            host.pump();
            host.pump();
            client.poll();
        };
        for (int i = 0; i < 300 && !client.ready(); ++i)
            step();
        require(client.ready(), "recording failed to join");
        client.send({}, static_cast<int>(pilot ? Chassis::pilot : Chassis::light));
        for (int i = 0; i < 12; ++i)
            step();
        const Game &game = client.view;
        for (int t = 0; t < 360; ++t) {
            Input in;
            in.forward = t < 264 ? 1.F : 0.F;
            in.sprint = true;
            in.right = .36F * std::sin(.026F * t);
            if (pilot) {
                in.slide = t == 48 || t == 167;
                in.jump = t == 67 || t == 99 || t == 180 || t == 209;
                in.focus = t >= 256 && t < 331;
            } else {
                // Hold the same camera through a walk, run, full burn and touchdown.
                in.sprint = t >= 72;
                in.jump = t == 151;
                in.lift = t >= 151 && t < 228 ? 1.F : 0.F;
                in.right = 0;
                in.focus = t >= 309;
            }
            if (t >= (pilot ? 45 : 305)) {
                auto sight = combat_replay_input(game, arena);
                if (sight.fire) {
                    in.yawDelta = std::clamp(sight.yawDelta, -.025F, .025F);
                    in.pitchDelta = std::clamp(sight.pitchDelta, -.023F, .023F);
                    in.fire = t > 216;
                }
            }
            client.send(in);
            step();
            sound.step(game);
            std::array<float, 1600> pcm{};
            sound.render(pcm);
            audio.write(reinterpret_cast<const char *>(pcm.data()), sizeof(pcm));
            if (t % 2 == 0)
                captures.render(game, "frame-" + std::to_string(100000 + image++).substr(1));
        }
        std::cout << frame(game.player().chassis).name << " kills " << game.kills() << " armor "
                  << game.player().armor << "\n";
    }
    // Two close views of actual lethal hits. Vary the opening shot tick,
    // never the result. Keep the original host event and the client mix.
    std::array<bool, 2> recorded{};
    for (int take = 0; take < 16 && !(recorded[0] && recorded[1]); ++take) {
        BasinHost host("127.0.0.1");
        BasinClient client(arena, host.invite());
        auto step = [&]() {
            host.pump();
            host.pump();
            client.poll();
        };
        for (int i = 0; i < 300 && !client.ready(); ++i)
            step();
        require(client.ready(), "destruction replay failed to join");
        const auto &game = client.view;
        for (int i = 0; i < 300 && game.deaths().empty(); ++i) {
            const auto unit = std::ranges::find_if(game.defenders(), [](const auto &d) {
                return d.unit == Unit::lancer &&
                       lengthSquared(d.feet - Arena::outpost(0, 0)) < 45 * 45;
            });
            if (unit == game.defenders().end())
                break;
            const auto delta = unit->feet + Vec3{0, unit->height * .55F, 0} - game.camera().eye;
            Input in;
            in.yawDelta =
                game.player().yaw + game.player().aimDrift * .86F - std::atan2(delta.x, -delta.z);
            in.pitchDelta = std::atan2(delta.y, std::hypot(delta.x, delta.z)) -
                            game.player().pitch - game.player().aimKick * game.player().recoil_retention();
            in.fire = i >= 6 + take * 3;
            client.send(in);
            step();
        }
        if (game.deaths().empty())
            continue;
        const auto death = game.deaths().front();
        if (recorded[death.explosion])
            continue;
        recorded[death.explosion] = true;
        const auto target = death.feet + Vec3{0, death.explosion ? 3.8F : 2.5F, 0};
        const auto eye = target + Vec3{4, 4, death.explosion ? 19.F : 13.F};
        Sound sound(assets, false);
        for (int t = 0; t < (death.explosion ? 90 : 150); ++t) {
            sound.step(game);
            std::array<float, 1600> pcm{};
            sound.render(pcm);
            audio.write(reinterpret_cast<const char *>(pcm.data()), sizeof(pcm));
            if (t % 2 == 0)
                captures.render(game, "frame-" + std::to_string(100000 + image++).substr(1), false,
                                birch::CameraView{eye, target, 54, 520});
            client.send({});
            step();
        }
        std::cout << (death.explosion ? "Detonation" : "Breakup") << " through frame " << image
                  << "\n";
    }
    require(recorded[0] && recorded[1], "both live destruction views required");
    require(bool(audio), "Basin recording audio failed");
}
#endif

void record_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out,
                const std::filesystem::path &assets) {
    require(!renderer.window(), "recording opened a window");
    std::filesystem::create_directories(out);
    Captures captures{renderer, out};
    std::ofstream audio(out / "audio.f32", std::ios::binary);
    require(bool(audio), "cannot write audio");
    int image = 0;
    struct Take {
        Chassis chassis;
        int sector, duration;
    };
    const std::array takes{Take{Chassis::medium, 0, 456}, Take{Chassis::pilot, 0, 480},
                           Take{Chassis::medium, 1, 324}, Take{Chassis::aircraft, 0, 516},
                           Take{Chassis::pilot, 2, 360}};
    for (const auto &take : takes) {
        const auto chassis = take.chassis;
        Game game(arena, chassis);
        Sound sound(assets, false);
        while (game.sector() < take.sector && game.tick() < 7200 && game.phase() == Phase::active)
            game.step(combat_replay_input(game, arena));
        require(game.sector() == take.sector, "film run did not reach the selected set piece");
        for (int t = 0; t < take.duration && game.phase() == Phase::active; ++t) {
            Input in;
            if (chassis == Chassis::aircraft) {
                in.forward = t < 96 ? 1.F : 0.F;
                in.right = t >= 96 && t < 178 ? .65F : t >= 285 && t < 367 ? -.72F : 0.F;
                in.lift = t < 125 ? .82F : 0.F;
                in.lurch = t == 86 || t == 340;
                in.ability[1] = t == 92 || t == 401;
                if (t > 125) {
                    auto sight = combat_replay_input(game, arena);
                    if (sight.fire) {
                        in.yawDelta = std::clamp(sight.yawDelta, -.022F, .022F);
                        in.pitchDelta = std::clamp(sight.pitchDelta, -.018F, .018F);
                        in.fire = t % 110 < 54;
                        in.ability[0] = t % 180 == 0;
                    }
                }
            } else {
                in = combat_replay_input(game, arena);
                in.yawDelta = std::clamp(in.yawDelta, -.033F, .033F);
                in.pitchDelta = std::clamp(in.pitchDelta, -.025F, .025F);
                if (t < (take.sector == 0 ? 104 : 60)) {
                    in.fire = false;
                    in.ability = {};
                    in.forward = .8F;
                }
                if (chassis == Chassis::medium) {
                    in.lurch = t == 65;
                    in.ability = {t % 201 == 109, t % 320 == 251, false};
                    if (t > 180 && t < 330)
                        in.forward = .78F;
                } else {
                    in.ability = {};
                    if (t == 175) {
                        in.reload = true;
                        in.fire = false;
                    }
                    if (t == 280)
                        in.weapon = 5;
                    if (t == 468)
                        in.weapon = 3;
                    if (take.sector == 2) {
                        if (t == 0)
                            in.weapon = 4;
                        if (t == 280)
                            in.weapon = 2;
                        in.focus = t % 160 > 68 && t % 160 < 130;
                    }
                    if (t > 220 && t < 310)
                        in.right = .65F;
                }
            }
            game.step(in);
            sound.step(game);
            std::array<float, 1600> pcm{};
            sound.render(pcm);
            audio.write(reinterpret_cast<const char *>(pcm.data()), sizeof(pcm));
            if (t % 2 == 0) {
                auto digits = std::to_string(100000 + image++).substr(1);
                captures.render(game, "frame-" + digits);
            }
        }
        std::cout << frame(chassis).name << " " << game.tick() << " ticks, " << game.kills()
                  << " kills, sector " << game.sector() + 1 << ", altitude " << game.player().feet.y
                  << "\n";
    }
    require(bool(audio), "audio write failed");
    std::cout << "PASS " << image << " offscreen frames with native stereo mix\n";
}
} // namespace bittitan
