#include "capture.hpp"
#include "arena.hpp"
#include "basin.hpp"
#include "birch/chunk_streamer.hpp"
#include "birch/content.hpp"
#include "birch/path.hpp"
#include "birch/ui_components.hpp"
#include "controls.hpp"
#include "flag_navigation.hpp"
#include "first_light_orbit.hpp"
#include "lighting.hpp"
#include "../../app/graphics_runtime.hpp"
#include "loadout.hpp"
#include "pause.hpp"
#include "round_view.hpp"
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
                             std::optional<birch::CameraView> survey = {},
                             std::string_view readouts = {}) const {
        auto camera = survey.value_or(game.camera());
        birch::DrawList scene, translucent, ui, foreground;
        draw_game(game, camera, scene, translucent, ui, foreground, renderer.width(),
                  renderer.height(), selecting);
        if (!readouts.empty())
            draw_match_status(ui, float(renderer.width()), float(renderer.height()), readouts);
        if (survey) {
            ui.clear_geometry();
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
    // Geological tiles carry partial coverage so local strata and contact
    // shading survive the mip chain. The original six tiles stay opaque.
    renderer.set_voxel_texture_files(files, regolithTile);
}
void upload_arena(birch::Renderer &renderer, const Arena &arena,
                  const std::function<void(size_t)> &progress) {
    if (arena.first_light() || arena.basin() || arena.olympus() || arena.superflat()) {
        // Harbor and Downtown alternate in the single city column. Stage the
        // whole replacement before releasing the previously published mesh.
        const auto previousLayer = renderer.terrain_layer();
        renderer.set_terrain_layer(arena.first_light() || arena.olympus() || arena.superflat() ? 8 : 5);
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
                if (progress)
                    progress(uploaded);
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
        if (arena.layout() == Arena::Layout::training && !layer)
            continue;
        if ((arena.range() || arena.layout() == Arena::Layout::title) && layer == 3)
            break;
        renderer.set_terrain_layer(arena.layout() == Arena::Layout::title ? 7
                                   : arena.range()                        ? 6
                                                                          : layer);
        const auto &vertices = arena.geometry(layer == 3).vertices;
        renderer.begin_terrain_column({0, 0}, vertices.size());
        if (layer == 3) {
            // The district is much longer than its sightlines. Use the
            // renderer's section culling for the roofs and backdrop alike.
            constexpr size_t slices = 12;
            const auto slice = [](Vec3 p) {
                return std::clamp(int(-p.z / 64.F), 0, int(slices) - 1);
            };
            std::array<size_t, slices> counts{}, next{};
            for (size_t i = 0; i < vertices.size(); i += 3)
                counts[slice(vertices[i].position)] += 3;
            for (size_t i = 1; i < slices; ++i)
                next[i] = next[i - 1] + counts[i - 1];
            std::vector<birch::DrawVertex> ordered(vertices.size());
            for (size_t i = 0; i < vertices.size(); i += 3) {
                auto &offset = next[slice(vertices[i].position)];
                std::copy_n(vertices.data() + i, 3, ordered.data() + offset);
                offset += 3;
            }
            for (size_t i = 0; i < slices; ++i) {
                if (!counts[i])
                    continue;
                const auto batch = std::span(ordered).subspan(next[i] - counts[i], counts[i]);
                const auto center = course::point(0, 20, -32 - 64.F * float(i));
                float extent = 1;
                for (const auto &v : batch) {
                    const auto d = v.position - center;
                    extent = std::max({extent, std::abs(d.x), std::abs(d.y), std::abs(d.z)});
                }
                renderer.upload_terrain_section({0, 0}, batch, center, extent);
            }
        } else {
            float extent = 1.F;
            for (const auto &v : vertices)
                extent = std::max({extent, std::abs(v.position.x), std::abs(v.position.y),
                                   std::abs(v.position.z)});
            renderer.upload_terrain_section({0, 0}, vertices, {}, extent);
        }
        renderer.publish_terrain_column({0, 0});
    }
    renderer.set_terrain_layer(0);
}

void sweep_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out) {
    require(!renderer.window(), "sweep must use the offscreen target");
    std::filesystem::create_directories(out);
    for (bool training : {true}) {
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
    for (int pass = 2; pass < 3; ++pass) {
        const bool training = pass == 2;
        auto c = pass == 1 ? Chassis::medium : Chassis::pilot;
        Game game(arena, c);
        if (training)
            game.start_gauntlet();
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
        map.text(80, 24, close ? "BIT TITANS    /    CENTRAL STRIP" : "BIT TITANS    /    DOWNTOWN",
                 3.2F, white);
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
    std::cout << "Downtown: " << game.defenders().size() << " defenders, " << mesh.size() / 3
              << " triangles" << std::endl;
}
#if defined(_WIN32) || defined(__linux__)
// Render the actual flight and effects at 30 fps. Hold the runway and hostile
// entry fixed so a change in bot navigation cannot mask a launch regression.
void capture_viper(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Sound sound(birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets", false);
    std::ofstream audio(out / "audio.f32", std::ios::binary);
    Arena arena(Arena::Layout::mountain);
    upload_arena(renderer, arena);
    Game game(arena);
    game.start_match();
    game.harborTime = HarborTime::day;
    const auto pad = game.match_.flag_pos(2) + Vec3{0, .12F, 0};
    game.match_.stage = DominationMatch::Stage::live;
    game.match_.local = 1;
    game.match_.roster[1].ready = true;
    game.match_.roster[1].vehicle = Chassis::viper;
    game.match_.roster[1].name = "Viper";
    game.spawn_actor(1, Chassis::viper, pad);
    auto &owner = game.squad_.at(1);
    owner.player.coreCharge = Player::coreCapacity;
    owner.player.yaw = owner.player.hullYaw = 0;
    owner.player.pitch = .43F;
    for (auto &drone : game.drones_)
        drone.position = pad + Vec3{900, 200, 0};
    Captures views{renderer, out};
    for (int t = 0; t < 360; ++t) {
        ++game.tick_;
        game.age_effects();
        // Fly a formation through the sight before the Core launch. The
        // cannons, shot travel, recoil and damage use the live combat stages.
        if (t < 100) {
            for (int i = 0; i < 3; ++i) {
                auto &contact = game.drones_[Drone::hornets + 6 + i];
                contact.velocity = {35, 0, 0};
                contact.position = pad + Vec3{(i - 1) * 13.F, 42.F + (i - 1) * 3, -80.F} +
                                   contact.velocity * ((t - 65) / 60.F);
            }
        }
        Input controls{};
        controls.fire = t >= 36 && t < 95;
        controls.ability[2] = t == 20;
        controls.core = t == 132;
        game.exchange(owner);
        game.sounds_ = {};
        game.advance_player(controls);
        game.perform_attacks(controls);
        game.exchange(owner);
        game.advance_rounds();
        if (t == 100) {
            int down = 0;
            for (int i = 0; i < 3; ++i) {
                auto &contact = game.drones_[Drone::hornets + 6 + i];
                down += contact.health <= 0;
                contact.position = pad + Vec3{900, 200, 0};
            }
            std::cout << "Viper crossing pass: " << down << "/3 Hornets down with "
                      << frame(Chassis::viper).magazine - owner.player.ammo << " rounds\n";
        }
        if (t >= 208)
            for (int i = 0; i < 6; ++i) {
                auto &drone = game.drones_[Drone::hornets + i];
                drone.velocity = {24, 0, 34};
                drone.position = pad + Vec3{(i - 3) * 23.F, 54.F + i * 7, -156.F} +
                                 drone.velocity * ((t - 208) / 60.F);
            }
        game.update_projectiles();
        if (t == 140)
            require(game.projectiles_.size() == ViperKit::swarmSize, "missing launch pack");
        game.exchange(owner);
        sound.step(game);
        std::array<float, 1600> pcm{};
        sound.render(pcm);
        audio.write(reinterpret_cast<const char *>(pcm.data()), sizeof(pcm));
        if (t % 2) {
            game.exchange(owner);
            continue;
        }
        const auto name = "viper-" + std::to_string(1000 + t / 2);
        if (t < 100) {
            game.allies_[1] = game.player_;
            const auto offset = Vec3{-14.F + .10F * t, 10.F + .06F * t, 14.F};
            views.render(game, "pulse-" + std::to_string(1000 + t / 2), false,
                         birch::CameraView{pad + offset, pad + Vec3{0, 7.F, -4.F}, 66, 900});
            game.allies_.erase(1);
        }
        if (t >= 232) {
            const float u = float(t - 232) / 128.F;
            views.render(game, name, false,
                         birch::CameraView{pad + Vec3{-44.F + u * 58.F, 79.F, -50.F},
                                           pad + Vec3{u * 37.F, 73.F, -143.F + u * 64.F}, 58, 900});
        } else if (t < 100 || t >= 200) {
            views.render(game, name);
        } else {
            game.allies_[1] = game.player_;
            const float u = std::max(0.F, (t - 132) / 68.F);
            views.render(
                game, name, false,
                birch::CameraView{pad + Vec3{-12.F - u * 31.F, 6.F + u * 19.F, 14.F + u * 24.F},
                                  pad + Vec3{0, 5.F + 22.F * u, -3.F - 20.F * u}, 66, 900});
            game.allies_.erase(1);
        }
        game.exchange(owner);
    }
    require(bool(audio), "Viper recording audio failed");
}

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
    const auto start = [&](BasinHost &server, BasinClient &local) {
        const auto &m = local.view.match();
        const bool city = m.map == DominationMatch::Map::downtown;
        const std::string prefix = city ? "downtown-" : "basin-";
        draw_loading_screen(renderer, DominationMatch::map_name(m.map), "Uploading terrain", .73F,
                            .64F);
        renderer.capture(out / (prefix + "loading.bmp"));
        birch::DrawList roster;
        RoundPanel(m, renderer).draw(roster, renderer, 0, false);
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, roster);
        renderer.capture(out / (prefix + "lobby.bmp"));
        LoadoutMenu loadout;
        loadout.draft = m.roster[m.local].next;
        loadout.draw(roster, renderer, local.view, {});
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, roster);
        renderer.capture(out / (prefix + "loadout.bmp"));
        local.send({.loadout = 78});
        int cue = 0;
        constexpr std::array samples{245, 171, 101, 41};
        for (int n = 0; n < DominationMatch::openingTicks + 120 && !m.live(); ++n) {
            server.pump();
            server.pump();
            local.poll();
            if (!m.opening() || cue == int(samples.size()) || m.remaining > samples[cue])
                continue;
            auto cam = local.view.camera();
            const bool flying = opening_camera(m, cam);
            birch::DrawList scene, alpha, ui, gun;
            const auto shadows = draw_game(local.view, cam, scene, alpha, ui, gun, renderer.width(),
                                           renderer.height());
            ui.clear_geometry();
            if (flying)
                gun.vertices.clear();
            draw_countdown(ui, m, renderer.width(), renderer.height());
            present(renderer, local.view, cam, scene, alpha, ui, gun, false, shadows);
            renderer.capture(out / (prefix + "opening-" + std::to_string(cue++) + ".bmp"));
            require(m.elapsed == 0 && local.view.player().selected == heavyARSlot &&
                        local.view.player().ammo == local.view.player().magazine(),
                    "opening changed kit");
        }
        require(m.live() && cue == 4, "opening timed out or skipped a countdown beat");
        require(m.localEquipTicks > 0, "missing equip window at spawn");
        loadout.draft = m.roster[m.local].current;
        loadout.draft.primary = 0;
        auto cam = local.view.camera();
        birch::DrawList scene, alpha, ui, gun;
        const auto shadows = draw_game(local.view, cam, scene, alpha, ui, gun, renderer.width(),
                                       renderer.height());
        ui.clear_geometry();
        loadout.draw(ui, renderer, local.view, {});
        present(renderer, local.view, cam, scene, alpha, ui, gun, false, shadows);
        renderer.capture(out / (prefix + "loadout-spawn.bmp"));
    };
    start(host, client);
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
        return d.locust() && d.health > 0 && lengthSquared(line) < 70.F * 70.F &&
               birch::ui::project_world_anchor(
                   street, {float(renderer.width()), float(renderer.height())}, d.position) &&
               !arena.physics().raycast(street.eye, line);
    });
    if (visible < Drone::scoutsPerSide) {
        std::cerr << "Street camera x=" << street.eye.x << " at " << game.tick() << '\n';
        for (const auto &d : game.drones())
            if (d.locust() && d.team == 0)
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
            ui.clear_geometry();
        }
        present(renderer, game, camera, scene, alpha, ui, gun, false, span);
        renderer.capture(out / ("day-" + std::to_string(j) + ".bmp"));
    }
    // Render representative local roles against the same replicated Downtown scene.
    Captures views{renderer, out};
    const int seat = game.match_.local;
    const auto &air = game.drones();
    require(std::ranges::count(air, true, &Drone::hornet) == 48 &&
                std::ranges::count(air, true, &Drone::harpoon) == 4 &&
                std::ranges::count(air, true, &Drone::locust) == 12,
            "incomplete opening air formations");
    const auto &harpoon = *std::ranges::find(air, true, &Drone::harpoon);
    views.render(game, "harpoon", false,
                 birch::CameraView{harpoon.position + Vec3{3.9F, 2.7F, -.6F},
                                   harpoon.position, 46.F, 960.F});
    // Exercise the compact Pilot row and both independent air indicators.
    {
        const auto saved = game.match_;
        const auto body = game.player_;
        auto &m = game.match_;
        m.score = {345, 233};
        m.roster[seat].current = {xm64Slot, sideWinderSlot};
        m.roster[seat].meter = 5;
        for (int i = 0; i < DominationMatch::flagCount; ++i)
            m.flags[i] = i == 4 ? DominationMatch::Flag{1, -DominationMatch::full}
                                : DominationMatch::Flag{0, DominationMatch::full};
        m.flags[3].airLead = 0;
        m.flags[1] = {0, DominationMatch::full / 2, true, 1, 1};
        auto &p = game.player_;
        p.selected = xm64Slot;
        p.ammo = p.magazine();
        p.points = 83;
        p.velocity = {};
        // Place separated contacts behind the camera, including a shot behind cover.
        auto squad = std::move(game.allies_);
        game.allies_.clear();
        const auto contact = [&](int id, Chassis type, float side, float back) {
            auto &a = game.allies_[id];
            a.actor = id;
            a.chassis = type;
            a.armor = frame(type).armor;
            const Vec3 right{-std::cos(p.yaw), 0, -std::sin(p.yaw)};
            const Vec3 forward{std::sin(p.yaw), 0, -std::cos(p.yaw)};
            a.feet = p.feet + right * side - forward * back;
            if (!p.friendly(a)) {
                a.radarOrigin = a.feet;
                a.radarTicks = Player::radarLifetime;
            }
        };
        contact(3, Chassis::pilot, -105, 70);
        contact(5, Chassis::heavy, -48, 100);
        contact(7, Chassis::aircraft, 45, 60);
        contact(2, Chassis::lynx, 100, 95);
        contact(DominationMatch::parkedLast + 1, Chassis::pilot, -62, 51);
        views.render(game, "pilot-hud-idle");
        p.velocity = {12, 0, 0};
        // Fixed-width sample for the version and FPS layout, not a benchmark.
        views.render(game, "pilot-hud", false, {}, "165 FPS");
        // Keep ownership and scores fixed while switching the viewer's side.
        m.local = p.actor = DominationMatch::team(seat) == 0 ? 4 : 1;
        views.render(game, "pilot-hud-opposite", false, {}, "165 FPS");
        m.local = seat;
        p.actor = body.actor;
        // Show each glyph and exercise the blocked, charging and ready colors.
        const auto charge = game.abilities_[seat];
        for (int h = 0; h < int(Hero::count); ++h) {
            m.roster[seat].current.hero = Hero(h);
            const auto &spec = heroes[h];
            p.jamUntil = Hero(h) == Hero::dexter ? game.tick() + 240 : 0;
            p.armor = 65;
            const int wait = Hero(h) == Hero::doc ? 0 : (spec.cooldown * h) / 5;
            game.abilities_[seat] = {game.tick() + wait, spec.cooldown};
            views.render(game, "pilot-hud-" + std::string(spec.name));
        }
        game.abilities_[seat] = charge;
        game.allies_ = std::move(squad);
        game.player_ = body;
        game.match_ = saved;
    }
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
          std::pair{Chassis::viper, "viper-cockpit"}, std::pair{Chassis::goliath, "flags-goliath"}}) {
        game.spawn_actor(seat, type, game.match_.flag_pos(0) + Vec3{0, .12F, 0});
        game.exchange(game.squad_.at(seat));
        game.match_.roster[seat].vehicle = type;
        if (type == Chassis::aircraft)
            pilot.pitch = -.60F;
        require(pilot.firstPerson == !is_aircraft(type), "Domination deployment view");
        if (type == Chassis::viper) {
            pilot.pitch = .48F;
            game.fire(2);
            game.fire(0);
            views.render(game, "viper-picker", true);
        }
        views.render(game, name);
        game.exchange(game.squad_.at(seat));
    }
    // Deterministic gallery staging uses the same actors, camera, rigs, objective renderer and
    // score transition as play. All names are local fixtures, never live accounts.
    {
        auto &m = game.match_;
        const auto streetY = arena.ground(-163, 0) + .12F;
        const auto actor = [&](int id, Chassis type, float x, float z, float yaw) -> Player & {
            auto &p = game.allies_[id];
            p = {};
            p.actor = id;
            p.chassis = type;
            p.armor = frame(type).armor;
            p.shields.charge = frame(type).shield;
            p.feet = {x, arena.ground(x, z) + .12F, z};
            p.yaw = p.hullYaw = yaw;
            return p;
        };
        const auto shot = [&](std::string name, Vec3 eye, Vec3 target, float fov) {
            auto camera = game.camera();
            camera.eye = eye;
            camera.target = target;
            camera.fov_deg = fov;
            camera.far_distance = 1050;
            views.render(game, name, false, camera);
        };
        game.allies_.clear();
        game.tracers_.clear();
        game.bursts_.clear();
        game.spawn_actor(seat, Chassis::pilot, {-170, streetY, 0});
        game.exchange(game.squad_.at(seat));
        m.roster[seat].vehicle = Chassis::pilot;
        auto &viper = actor(3, Chassis::viper, -147, -1, -1.15F);
        viper.pitch = .26F;
        viper.scanTicks = 180;
        shot("viper", {-161, streetY + 5.F, 2.6F}, {-147, streetY + 4.25F, -1}, 43);
        actor(2, Chassis::heavy, -147, -1, -1.32F);
        actor(3, Chassis::pilot, -157, -3, 1.76F);
        shot("gallery-01", {-162, streetY + 1.18F, -1.55F}, {-148, streetY + 3.7F, -1.65F}, 53);
        shot("gallery-01b", {-161, streetY + 1.15F, -5.5F}, {-148, streetY + 3.55F, -1}, 49);
        pilot.feet = {-151, 36, -4};
        pilot.yaw = 1.64F;
        pilot.pitch = -.37F;
        pilot.airborne = true;
        pilot.velocity = {18, 6, 4};
        pilot.hook.latch({-94, 49, -13}, 60, game.tick() - 12);
        views.render(game, "gallery-02");
        auto &swing = actor(3, Chassis::pilot, -141, 1, 1.68F);
        swing.feet.y = 31;
        swing.airborne = true;
        swing.velocity = {16, 9, 0};
        swing.hook.latch({-110, 64, -20}, 50, game.tick() - 20);
        shot("gallery-02b", {-148, 34, -4}, {-130, 30, 2}, 62);
        game.exchange(game.squad_.at(seat));
        game.spawn_actor(seat, Chassis::medium, {-168, streetY, 2});
        game.exchange(game.squad_.at(seat));
        m.roster[seat].vehicle = Chassis::medium;
        pilot.yaw = pilot.hullYaw = 1.47F;
        pilot.pitch = -.055F;
        pilot.muzzleFlash = 3;
        auto &foe = actor(2, Chassis::heavy, -150, -1, -1.5F);
        foe.muzzleFlash = 3;
        game.bursts_.push_back({{-151, streetY + 4, -2}, {1, .42F, .06F, 1}, 2.4F, 16, 22});
        game.tracers_.emplace_back(Vec3{-166, streetY + 5, 3}, Vec3{-151, streetY + 4, -2},
                                   birch::Color{1, .65F, .22F, 1}, 2, .074F, 15.F);
        views.render(game, "gallery-03");
        game.bursts_.clear();
        game.tracers_.clear();
        m.online = true;
        m.flags = {};
        m.flags[0].owner = 0;
        m.score = {DominationMatch::target - 1, 548};
        for (int id = 1; id <= DominationMatch::seats; ++id) {
            auto &s = m.roster[id];
            s.name = id == 1 ? "Juniper" : id == 2 ? "Kestrel" : "CPU " + std::to_string(id);
            s.human = id <= 2;
            s.ready = true;
            s.kills = 5 + (id * 13) % 17;
            s.deaths = 4 + (id * 7) % 13;
            s.captures = 1 + (id * 5) % 7;
        }
        m.score_tick();
        require(m.results() && m.remaining == 900, "gallery results");
        birch::DrawList results;
        RoundPanel(m, renderer).draw(results, renderer, 0, false);
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, results);
        renderer.capture(out / "gallery-06.bmp");
        draw_loading_screen(renderer, "Domination", "Connecting to the host", .73F);
        renderer.capture(out / "connecting.bmp");
        for (const auto *map : {"Firing Range", "Pilot's Gauntlet", "New Eden"}) {
            draw_loading_screen(renderer, map, "Building the map", .73F);
            renderer.capture(out / ("loading-" + std::string(map) + ".bmp"));
        }
        // Exercise every results backdrop with the same final standings.
        for (auto map : {DominationMatch::Map::downtown, DominationMatch::Map::mountain,
                         DominationMatch::Map::eden}) {
            auto finished = m;
            finished.map = map;
            finished.online = false;
            finished.remaining = 0;
            results.clear_geometry();
            RoundPanel(finished, renderer).draw(results, renderer, 1, false);
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, results);
            renderer.capture(out /
                             ("results-" + std::string(DominationMatch::map_name(map)) + ".bmp"));
            const auto played = results.backdrop;
            results.clear_geometry();
            RoundPanel(finished, renderer).draw(results, renderer, 0, true);
            require(played && results.backdrop && results.backdrop != played,
                    "next roster did not change the map view");
            renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, results);
            renderer.capture(
                out / ("roster-" + std::string(DominationMatch::map_name(finished.upcoming_map())) +
                       ".bmp"));
        }
        auto playlist = m;
        playlist.map = DominationMatch::Map::eden;
        playlist.featured = playlist.deathmatch = true;
        playlist.remaining = 408;
        playlist.local = 2;
        results.clear_geometry();
        RoundPanel(playlist, renderer).draw(results, renderer, 0, false);
        renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, results);
        renderer.capture(out / "eden-deathmatch.bmp");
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
    start(mountainHost, mountainClient);
    const auto homeSquad = [&](int j) -> const Player & {
        return mountainClient.view.allies().at(DominationMatch::parkedLast + 1 + j * 2);
    };
    std::array<int, 5> departed{};
    std::array<float, 5> origin{};
    for (int j = 0; j < 5; ++j)
        origin[j] = homeSquad(j).feet.x;
    std::array<double, 330> pumpTimes{};
    float widest = 0.F;
    int splitPace = 0;
    for (int n = 0; n < 330; ++n) {
        Input in;
        if (n == 0)
            in.loadout = 78;
        // Follow the home squad several metres behind on its approach to A.
        in.forward = n > 114 ? .75F : 0.F;
        mountainClient.send(in);
        const auto startTick = std::chrono::steady_clock::now();
        mountainHost.pump();
        mountainHost.pump();
        pumpTimes[n] = std::chrono::duration<double, std::milli>(
                           std::chrono::steady_clock::now() - startTick).count();
        mountainClient.poll();
        const int time = mountainClient.view.match().elapsed;
        if (!time)
            continue;
        float slow = 100.F, fast = 0.F;
        for (int j = 0; j < 5; ++j) {
            const auto &soldier = homeSquad(j);
            const float speed = std::hypot(soldier.velocity.x, soldier.velocity.z);
            // One quantized position step on the slope reads as 1.875 m/s
            // even before an order. Count a sustained half-metre advance.
            if (!departed[j] && speed > 1.F && soldier.feet.x - origin[j] >= .5F)
                departed[j] = time;
            slow = std::min(slow, speed);
            fast = std::max(fast, speed);
            widest = std::max(widest, std::abs(soldier.feet.x - homeSquad(0).feet.x));
        }
        if (time > 90 && fast - slow > 1.F)
            ++splitPace;
    }
    std::ranges::sort(pumpTimes);
    std::cout << "Cinder Basin host and local transport ms p95 " << pumpTimes[313]
              << " p99 " << pumpTimes[326] << " max " << pumpTimes.back() << '\n';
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
            ui.clear_geometry();
        }
        present(renderer, mountainGame, camera, scene, alpha, ui, gun, false, span);
        renderer.capture(out / ("mountain-" + std::to_string(j) + ".bmp"));
    }
    {
        auto &m = mountainGame.match_;
        const auto flag = m.flag_pos(2);
        m.flags[2] = {0, DominationMatch::full, true};
        const auto onRunway = [&](int id, Chassis type, float x, float z, float yaw) {
            auto &p = mountainGame.allies_[id];
            p = {};
            p.actor = id;
            p.chassis = type;
            p.armor = frame(type).armor;
            p.shields.charge = frame(type).shield;
            p.feet = flag + Vec3{x, .12F, z};
            p.yaw = p.hullYaw = yaw;
            p.muzzleFlash = 3;
            require(mountainGame.in_capture_ring(p, 2), "gallery actor outside C");
        };
        onRunway(2, Chassis::ion, 6, 2, -1.45F);
        onRunway(3, Chassis::medium, -6, -2, 1.48F);
        onRunway(5, Chassis::pilot, -3, 4, 1.1F);
        onRunway(4, Chassis::pilot, 3, 4, -1.3F);
        auto cam = mountainGame.camera();
        cam.eye = flag + Vec3{2, 10, 16};
        cam.target = flag + Vec3{0, 2, 0};
        cam.fov_deg = 51;
        views.render(mountainGame, "gallery-04", false, cam);
        cam.eye = flag + Vec3{-2, 5, 16};
        cam.target = flag + Vec3{0, 3, 0};
        views.render(mountainGame, "gallery-04b", false, cam);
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
// Reuse the same vertices, caster ranges and map time for both exposures.
void capture_lighting(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    const auto *diagFlag = SDL_getenv("BITTITAN_LIGHTING_DIAG");
    if (diagFlag && std::string_view(diagFlag) == "1") {
        const auto read_patch_stats = [](const std::filesystem::path &bmp, int cx, int cy,
                                         int half) {
            using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
            Surface s(SDL_LoadBMP(birch::path_to_utf8(bmp).c_str()), SDL_DestroySurface);
            require(bool(s), "Failed to load diagnostic BMP: " + bmp.string());
            double rSum = 0, gSum = 0, bSum = 0, maxLuma = 0;
            int peakR = 0, peakG = 0, peakB = 0, count = 0;
            const int x0 = std::clamp(cx - half, 0, s->w - 1),
                      x1 = std::clamp(cx + half, 0, s->w - 1);
            const int y0 = std::clamp(cy - half, 0, s->h - 1),
                      y1 = std::clamp(cy + half, 0, s->h - 1);
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    Uint8 r{}, g{}, b{}, a{};
                    SDL_ReadSurfacePixel(s.get(), x, y, &r, &g, &b, &a);
                    rSum += r;
                    gSum += g;
                    bSum += b;
                    peakR = std::max(peakR, int(r));
                    peakG = std::max(peakG, int(g));
                    peakB = std::max(peakB, int(b));
                    const double luma = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0;
                    maxLuma = std::max(maxLuma, luma);
                    ++count;
                }
            }
            const double inv = count > 0 ? 1.0 / double(count) : 1.0;
            return std::array<double, 7>{rSum * inv, gSum * inv, bSum * inv, double(peakR),
                                         double(peakG), double(peakB), maxLuma};
        };
        Arena arena(Arena::Layout::downtown);
        upload_arena(renderer, arena);
        const auto center = DominationMatch::flag(2);
        const birch::CameraView nightCam{center + Vec3{16, 2.2F, 3.7F}, center + Vec3{-2, 3.5F, -1},
                                         68.F, 1350.F};
        const auto capture_regime = [&](const std::string &label, HarborTime time, bool ultra,
                                        bool withForeground, bool stripBloom) {
            Game game(arena);
            game.start_match();
            game.harborTime = time;
            auto cam = nightCam;
            birch::DrawList scene, alpha, ui, foreground;
            const auto casters = draw_game(game, cam, scene, alpha, ui, foreground,
                                           renderer.width(), renderer.height());
            auto settings = defaults().settings;
            settings.enhancedLighting = ultra;
            apply_lighting(cam, game, settings);
            if (stripBloom)
                cam.graphics.bloom = 0.F;
            present(renderer, game, cam, scene, alpha, {},
                    withForeground ? foreground : birch::DrawList{}, false, casters);
            const auto path = out / (label + ".bmp");
            renderer.capture(path);
            const auto skyStats = read_patch_stats(path, renderer.width() / 2, 120, 16);
            const auto wallStats =
                read_patch_stats(path, renderer.width() / 2, renderer.height() / 2, 16);
            const auto fgStats = read_patch_stats(path, int(renderer.width() * 0.74),
                                                  int(renderer.height() * 0.78), 16);
            const auto status = renderer.graphics_status();
            std::cout << "DIAG " << label << " bloom=" << status.active.bloom
                      << " filterPasses=" << status.filterPasses << " skyMean=("
                      << int(skyStats[0]) << "," << int(skyStats[1]) << "," << int(skyStats[2])
                      << ") wallMean=(" << int(wallStats[0]) << "," << int(wallStats[1]) << ","
                      << int(wallStats[2]) << ") fgMean=(" << int(fgStats[0]) << ","
                      << int(fgStats[1]) << "," << int(fgStats[2]) << ")\n";
        };
        capture_regime("downtown-day-standard", HarborTime::day, false, true, false);
        capture_regime("downtown-day-ultra", HarborTime::day, true, true, false);
        capture_regime("downtown-night-standard", HarborTime::night, false, true, false);
        capture_regime("downtown-night-ultra", HarborTime::night, true, true, false);
        capture_regime("downtown-night-ultra-nobloom", HarborTime::night, true, true, true);
        return;
    }
    const auto *flag = SDL_getenv("BITTITAN_LIGHTING_BATCH");
    const bool profile = flag && std::string_view(flag) == "1";
    const auto pair = [&](Arena::Layout layout, std::string name, birch::CameraView camera) {
        Arena arena(layout);
        upload_arena(renderer, arena);
        Game game(arena);
        game.start_match();
        game.harborTime = HarborTime::day;
        birch::DrawList scene, alpha, ui, foreground;
        const auto casters = draw_game(game, camera, scene, alpha, ui, foreground, renderer.width(),
                                       renderer.height());
        auto settings = defaults().settings;
        const auto *selection = SDL_getenv("BITTITAN_LIGHTING_PROFILES");
        const bool profiles = selection != nullptr;
        const bool maximum = profiles && std::string_view(selection) == "maximum";
        // Keep the original two views available for a like-for-like comparison.
        // Also measure the same maximum shadows and air with just the
        // scene scale reduced to 200%, as available in Lighting detail.
        constexpr unsigned highOffIndex = 6, reducedScaleIndex = 7;
        for (unsigned preset : {0U, 1U, 2U, 3U, 4U, highOffIndex, reducedScaleIndex, 5U}) {
            if (!profiles && preset >= 2)
                break;
            const bool reduced = preset == reducedScaleIndex;
            if (maximum ? (preset != 1 && preset != 5 && !reduced) : reduced)
                continue;
            auto view = camera;
            const bool ultra = preset == 1;
            const bool highOff = preset == highOffIndex;
            const auto index = highOff ? 4U : reduced ? 5U : preset;
            const auto label = highOff   ? std::string("High-off")
                               : reduced ? std::string("Enthusiast-200")
                                         : std::string(birch::app::lightingPresets[index].name);
            if (profiles) {
                settings.choose_lighting(index);
                if (reduced)
                    settings.graphics[birch::app::sceneScale] = 2;
            } else
                settings.enhancedLighting = ultra;
            apply_lighting(view, game, settings);
            if (profiles)
                birch::app::apply_graphics(view, settings, {}, view.precipitation);
            if (highOff)
                view.graphics.air = {};
            const auto render = [&](int frames) {
                std::array<double, 240> elapsed{};
                for (int i = 0; i < frames; ++i) {
                    const auto start = std::chrono::steady_clock::now();
                    present(renderer, game, view, scene, alpha, {}, {}, false, casters);
                    elapsed[i] = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() - start)
                                     .count();
                }
                // Synchronous readback drains the queue before the counter sample.
                const std::string suffix = profiles ? label : (ultra ? "ultra" : "standard");
                renderer.capture(out / (name + "-" + suffix + ".bmp"));
                if (frames == static_cast<int>(elapsed.size())) {
                    std::ranges::sort(elapsed);
                    std::cout << "Frame ms p95 " << elapsed[227] << " p99 " << elapsed[237]
                              << " max " << elapsed.back() << '\n';
                }
            };
            render(profile ? 30 : 1);
            const auto status = renderer.graphics_status();
            std::cout << name << ' ' << label << ' ' << renderer.width() << 'x' << renderer.height()
                      << " scale " << status.active.scenePercent << "% sun override "
                      << status.active.sunMapOverride << " tile " << status.active.air.tilePixels
                      << " local views " << status.localShadowViews << " air passes "
                      << status.scatteringPasses << " MSAA " << renderer.antialias_samples()
                      << " depth draws " << status.depthDraws << " shadow draws "
                      << status.shadowDraws << " filter passes " << status.filterPasses
                      << " cached bytes " << status.cachedTextureBytes << '\n';
            require(status.failure.empty() &&
                        (profiles ? (status.scatteringPasses > 0) == (view.graphics.air.steps > 0)
                                  : status.active.highResolutionShadows == ultra &&
                                        (status.depthDraws > 0) == ultra && status.shadowDraws > 0),
                    "Lighting capture missing requested effects: " + std::string(status.failure));
            if (profile) {
                const auto sample = [&](const char *phase) {
                    std::cout << phase << ' ' << name << ' ' << label << std::endl;
                    std::string line;
                    require(bool(std::getline(std::cin, line)), "Missing GPU counter sampler");
                };
                for (int batch = 0; batch < 3; ++batch) {
                    sample("BEGIN");
                    render(240);
                    sample("END");
                }
            }
        }
    };
    const auto center = DominationMatch::flag(2);
    pair(Arena::Layout::downtown, "downtown",
         {center + Vec3{16, 2, 3.7F}, center + Vec3{-2, 3.5F, -1}, 68.F, 1350.F});
    pair(Arena::Layout::heavenfall, "heavenfall", {{-18, 14, -14}, {-5, 12, 10}, 75.F, 1550.F});
    if (SDL_getenv("BITTITAN_LIGHTING_PROFILES")) {
        // Keep the real gun, recoil and accepted shot, with a neutral receiver
        // ahead and a floor below. Freeze input while comparing the passes.
        Arena fixture;
        Game pilot(fixture, Chassis::pilot);
        for (int i = 0; i < 30; ++i)
            pilot.step({});
        pilot.step({.fire = true});
        auto camera = pilot.camera();
        birch::DrawList scene, alpha, ui, gun, receivers;
        draw_game(pilot, camera, scene, alpha, ui, gun, renderer.width(), renderer.height());
        require(camera.spotlight.has_value(), "Fired pilot has no projected flash");
        const auto axes = camera.axes();
        const auto wall = camera.eye + axes.forward * 6.F;
        const Vec3 up{0, 1, 0};
        const auto quad = [&](Vec3 c, Vec3 x, Vec3 y, Vec3 normal) {
            for (auto point : {c - x - y, c + x - y, c + x + y, c - x - y, c + x + y, c - x + y})
                receivers.vertices.push_back({point, normal, {.35F, .35F, .35F, 1.F}});
        };
        quad(wall, axes.right * 12.F, axes.up * 7.F, axes.forward * -1.F);
        quad(camera.eye - up * 1.5F, axes.right * 12.F, normalized(cross(axes.right, up)) * 10.F,
             up);
        auto settings = defaults().settings;
        settings.choose_lighting(4);
        camera.atmosphere = birch::sample_atmosphere(22.F, 1.F);
        apply_lighting(camera, pilot, settings);
        birch::app::apply_graphics(camera, settings, {});
        camera.graphics.shadows = 0;
        camera.lighting.reset();
        camera.selectedCount = 0;
        camera.movingLight.reset();
        for (const auto *name : {"combined", "no-bloom", "surface", "unlit"}) {
            if (std::string_view(name) == "no-bloom")
                camera.graphics.bloom = 0;
            if (std::string_view(name) == "surface")
                camera.graphics.air = {};
            if (std::string_view(name) == "unlit")
                camera.spotlight.reset();
            renderer.draw(camera, receivers, {}, {}, {}, gun.vertices);
            renderer.capture(out / ("muzzle-" + std::string(name) + ".bmp"));
        }
    }
}

// Fixed views use the same lift renderer as a match without starting a session.
// Compare both districts along the same orbit. Timings include submission and
// any renderer waits, excluding map construction, upload, file I/O and warmup.
void profile_map(birch::Renderer &renderer, std::string_view name) {
    require(name == "eden" || name == "downtown" || name == "range" || name == "olympus" ||
                name == "uplink",
            "Choose eden, downtown, range, olympus or uplink");
    Arena arena(name == "uplink"    ? Arena::Layout::uplink
                : name == "olympus" ? Arena::Layout::olympus
                : name == "range"   ? Arena::Layout::range
                : name == "eden"    ? Arena::Layout::edenRoam
                                    : Arena::Layout::roam);
    upload_arena(renderer, arena);
    Game game(arena);
    birch::DrawList scene, translucent, ui, foreground;
    if (arena.uplink()) {
        game.start_match();
        game.harborTime = HarborTime::day;
    }
    std::array<double, 240> ms{};
    for (int i = -30; i < int(ms.size()); ++i) {
        const float a = i * 6.2831853F / float(ms.size());
        birch::CameraView camera{{220 * std::sin(a), 148, 220 * std::cos(a)}, {0, 20, 0}, 68, 1350};
        if (arena.uplink()) {
            // Hold storm phase and route constant between builds, including the second strike.
            game.match_.elapsed = 56 * 60 - uplink::openingWeatherTicks + i;
            camera = {{26.F * std::sin(a), 7.F, 29.F * std::cos(a)}, {0, 4, 0}, 68, 1650};
        } else if (arena.olympus()) {
            game.step({});
            camera = game.camera();
        } else if (arena.range()) {
            const float z = 46.F - 43.F * std::clamp(float(i) / 239.F, 0.F, 1.F);
            camera = {{0, 1.65F, z}, {0, 1.65F, z - 1}, 73, 520};
            game.step({});
        }
        const auto start = SDL_GetTicksNS();
        scene.vertices.clear();
        translucent.vertices.clear();
        ui.clear_geometry();
        foreground.vertices.clear();
        auto span = draw_game(game, camera, scene, translucent, ui, foreground, renderer.width(),
                              renderer.height(), false);
        if (arena.olympus())
            present(renderer, game, camera, scene, translucent, ui, foreground, false, span);
        else
            present(renderer, game, camera, scene, translucent, {}, {}, false, span);
        if (i >= 0)
            ms[i] = double(SDL_GetTicksNS() - start) / 1e6;
    }
    double total = 0;
    for (double frame : ms)
        total += frame;
    std::sort(ms.begin(), ms.end());
    std::cout << name << " " << renderer.width() << "x" << renderer.height() << " vertices "
              << arena.geometry().vertices.size() << " CPU frame ms p50 " << ms[119] << " p95 "
              << ms[227] << " p99 " << ms[237] << " max " << ms.back() << " mean "
              << total / ms.size() << '\n';
}

// Bake HUD-free views from the playable layouts. The loading path must never
// construct the destination arena just to show its picture.
void capture_range(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Captures views{renderer, out};
    Arena arena(Arena::Layout::range);
    upload_arena(renderer, arena);
    Game game(arena, Chassis::pilot);
    views.render(game, "arrival");
    const auto &bomb = game.bomb_drill();
    auto place = [&](Vec3 pos, float pitch) {
        game.entities_.destroy(game.pilot_);
        game.reset_player(Chassis::pilot, pos);
        game.player_.pitch = pitch;
    };
    place(bomb.site + Vec3{0, .12F, 2}, -.32F);
    for (int i = 0; i < bomb.plantTicks; ++i) {
        game.step({.interact = true});
        if (i == 12)
            views.render(game, "raise");
        if (i == 75)
            views.render(game, "plant");
    }
    game.step({});
    require(bomb.fuse > 0, "range plant");
    views.render(game, "confirm");
    for (int i = 0; i < bomb.raiseTicks; ++i)
        game.step({});
    views.render(game, "armed");
    for (int i = 0; i < bomb.defuseTicks / 2; ++i)
        game.step({.interact = true});
    views.render(game, "defuse");
    for (int i = 0; i < bomb.raiseTicks; ++i)
        game.step({});
    require(!bomb.hold && !bomb.lift && bomb.fuse, "interrupted defuse did not stow controller");
    views.render(game, "release");
    place({0, .12F, 31}, -.03F);
    game.player_.yaw = -.30F;
    for (int i = 0; i < bomb.fuseTicks && bomb.fuse; ++i) {
        game.step({});
        if (bomb.fuse == 72)
            views.render(game, "countdown");
    }
    require(game.sounds().blast, "range detonation");
    for (int i = 0; i < 7; ++i)
        game.step({});
    views.render(game, "blast");
    for (int i = 0; i < bomb.resetTicks; ++i)
        game.step({});
    const auto &tank = game.tanks().front();
    const auto origin = tank.site.pos;
    const birch::CameraView view{origin + Vec3{13, 1, 34}, origin, 60, 500};
    views.render(game, "tank", false, view);
    place({origin.x, .12F, 0}, .1F);
    game.damage_tanks(tank.entity, tank.health, origin);
    game.step({});
    require(!tank.solid && game.sounds().blast, "range vessel did not explode");
    require(game.player().armor > 0 && game.player().armor < 100,
            "a full-health pilot at the firing line should survive the tank blast");
    for (int i = 0; i < 10; ++i)
        game.step({});
    views.render(game, "tank-line");
    views.render(game, "tank-blast", false,
                 birch::CameraView{origin + Vec3{46, 38, 115}, origin, 66, 500});
    for (int i = 0; i < 480; ++i)
        game.step({});
    require(game.tanks().front().solid && game.tanks().front().hp == assault::Tank::health,
            "range vessel did not reset");
}

// The campaign card and the loading screen share this view. Show Central
// before the attack, even when the multiplayer fixture already has a breach.
static void station_artwork(birch::Renderer &renderer, const Game &game, const std::filesystem::path &out) {
    Captures{renderer, out}.render(game, "map-heavenfall", false,
        birch::CameraView{{0, 11.75F, 48.7F}, {0, 13.8F, 28}, 76, 1500});
}

void capture_map_backdrops(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Captures views{renderer, out};
    using Layout = Arena::Layout;
    const auto shot = [&](Layout layout, const char *name, Vec3 eye, Vec3 target, float fov) {
        Arena arena(layout);
        upload_arena(renderer, arena);
        Game game(arena);
        if (arena.domination())
            game.start_match();
        const birch::CameraView view{eye, target, fov, 1600.F};
        if (layout == Layout::uplink)
            game.harborTime = HarborTime::day;
        if (layout == Layout::downtown) {
            views.render(game, "map-downtown-day", false, view);
            game.harborTime = HarborTime::night;
        }
        views.render(game, name, false, view);
    };
    shot(Layout::superflat, "map-roam", {-16, 7, 12}, {38, 1, -29}, 67);
    shot(Layout::uplink, "map-uplink", {-26.F, 16.7F, 49.F}, {3.F, 6.35F, 21.F}, 65.F);
    {
        Arena arena(Layout::firstLight);
        upload_arena(renderer, arena);
        Game game(arena, Chassis::pilot);
        for (int i = 0; i < 570; ++i)
            game.step({});
        station_artwork(renderer, game, out);
    }
    shot(Layout::olympus, "map-olympus", {172, 1097, -138}, {92, 1075, -44}, 68);
    shot(Layout::fissure, "map-fissure", {42, 110, 296}, {0, 105, -35}, 59);
    shot(Layout::eden, "map-eden", {-237, 63, 59}, {0, 12, -3}, 54);
    shot(Layout::downtown, "map-downtown", {-217, 190, -258}, {16, 55, 12}, 62);
    shot(Layout::mountain, "map-basin", {-67, 106, 148}, {8, 32, -93}, 62);
    {
        Arena range(Layout::range);
        upload_arena(renderer, range);
        Game pilot(range, Chassis::pilot);
        views.render(pilot, "map-range", false, pilot.camera());
        views.render(pilot, "range-gallery", false,
                     birch::CameraView{{-15, 5.6F, 19}, {2, 2, -20}, 70, 520});
        views.render(pilot, "range-hangar", false,
                     birch::CameraView{{30, 2, 17}, {45, 3, 28}, 70, 520});
        views.render(pilot, "range-lab", false,
                     birch::CameraView{{-21, 1.7F, 18}, {-34, 1.7F, 23}, 68, 520});
        views.render(pilot, "range-line", false,
                     birch::CameraView{{-17, 3, -7}, {0, 3, -36}, 60, 520});
    }
    shot(Layout::training, "map-gauntlet", course::point(-42, 41, -240), course::point(4, 6, -350),
         63);
}

void capture_assault(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::assault);
    upload_arena(renderer,arena);
    Captures views{renderer,out};
    auto match=std::make_unique<Game>(arena,Chassis::pilot);
    for(int i=0;i<190;i++) match->step({});
    views.render(*match,"foothills");
    auto survey=[&](std::string_view name,Vec3 from,Vec3 to){
        auto camera=match->camera();
        camera.eye=from;
        camera.target=to;
        views.render(*match,name,false,camera);
    };
    survey("ridge",{-30,814,-1065},{15,812,-981});
    for (const auto &target : match->assault_state()->targets)
        if (target.deployment == assault::Deployment::windScoop)
            survey("wind-scoop-escort", target.pos + Vec3{36, -39, 55}, target.pos + Vec3{0, -9, 7});
    survey("cut",{109,839,-663},{102,851,-570});
    survey("interchange",{19,878,-700},{105,845,-601});
    survey("rail",{91,875,-464},{90,865,-385});
    survey("climb",{125,888,-179},{111,930,103});
    survey("breach",{113,958,90},{112,950,145});
    survey("freight",{112,941.6F,162},{112,945,241});
    survey("upper",{95,1101.6F,215},{118,1105,264});
    survey("dock",{127,1156.6F,634},{264,1164,649});
    survey("canyon",{103,1131,322},{116,1142,502});
    survey("loading",{342,1200,552},{211,1155,659});
    survey("summit",{112,1185,841},{114,1179,921});
    // Follow a live Hornet through a turn with the camera on a fixed bearing.
    const auto &wing = match->drones().at(1);
    for (int frame = 0; frame < 3 && wing.health > 0; ++frame) {
        survey("air-pass-" + std::to_string(frame), wing.position + Vec3{8, 4, 9}, wing.position);
        for (int i = 0; i < 15; ++i)
            match->step({});
    }
    auto &front = *match->assault_;
    front.stage = 2;
    front.line = 1;
    front.deploy(match->tick());
    for (const auto &ship : front.targets) {
        if (ship.deployment != assault::Deployment::freight)
            continue;
        for (int i = 0; i < 30 && !ship.volleys; ++i)
            match->step({});
        require(ship.volleys > 0, "Freight gunship failed to fire");
        match->step({});
        survey("freight-gatlings", ship.pos + Vec3{-25, -32, 58}, ship.pos + Vec3{0, -7, 8});
        survey("freight-hover", {95, 941.7F, 96}, ship.pos);
        // A scheduled pass can be empty if the infantry have not reached the door.
        for (int i = 0; i < 60 && ship.lastCannon < 0; ++i)
            match->step({});
        require(ship.lastCannon == match->tick(), "Freight siege cannon failed to fire");
        survey("freight-cannon", ship.pos + Vec3{50, -32, 34}, ship.pos + Vec3{0, -10, 12});
        for (int i = 0; i < 5; ++i)
            match->step({});
        survey("freight-impact", ship.aim + Vec3{30, 14, -36}, ship.aim);
        for (int i = 0; i < 5; ++i)
            match->step({});
        survey("freight-bow", ship.pos + Vec3{12, -24, 65}, ship.pos + Vec3{0, -8, 8});
    }
    front.stage = 6;
    front.line = 0;
    front.deploy(match->tick());
    survey("core-last-stand", {114, 1179, 892}, assault::center(6));
    const auto &tank = front.tanks.at(0);
    const auto origin = tank.site.pos;
    const auto eye = origin + Vec3{78, 24, -86};
    const auto focus = origin + Vec3{0, 21, 0};
    survey("pipe-tanks", eye, focus);
    match->damage_tanks(tank.entity, tank.health, origin);
    match->resolve_tanks();
    for (int i = 1; i <= 70; ++i) {
        match->step({});
        if (i == 13)
            survey("pipe-fireball", eye, focus);
    }
    survey("pipe-aftermath", eye, focus);
}

namespace {
// Three samples per axis of the 360 x 360 survey. Only the topmost triangle
// in the built mesh contributes its height and material to each pixel.
void breakers_plan(const Arena &arena, const std::filesystem::path &file) {
    constexpr int scale = 3, size = 360 * scale;
    constexpr float missing = -10000.F;
    std::vector<float> height(size * size, missing);
    std::vector<Uint8> material(size * size);
    std::vector<Uint8> rgb(size * size * 3);
    const auto screen = [](Vec3 p) {
        constexpr float pixels = float(scale) / breakers::metresPerPixel;
        return Vec3{float(size / 2) - p.x * pixels, p.y, float(size / 2) + p.z * pixels};
    };
    const auto det = [](Vec3 u, Vec3 v) { return u.x * v.z - u.z * v.x; };
    const auto &mesh = arena.geometry().vertices;
    for (size_t i = 0; i + 2 < mesh.size(); i += 3) {
        const auto a = screen(mesh[i].position), b = screen(mesh[i + 1].position),
                   c = screen(mesh[i + 2].position);
        const auto ab = b - a, ac = c - a;
        const float area = det(ab, ac);
        if (std::abs(area) < .0001F)
            continue;
        const auto color = mesh[i].color;
        const auto tint = Uint8(std::clamp(8.F * (color.r + color.g + color.b), 0.F, 24.F));
        const int left = std::max(0, int(std::min({a.x, b.x, c.x})));
        const int right = std::min(size - 1, int(std::max({a.x, b.x, c.x})));
        const int top = std::max(0, int(std::min({a.z, b.z, c.z})));
        const int bottom = std::min(size - 1, int(std::max({a.z, b.z, c.z})));
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x) {
                const auto delta = Vec3{float(x) + .5F, 0, float(y) + .5F} - a;
                const float u = det(delta, ac) / area, v = det(ab, delta) / area;
                if (u < -.00001F || v < -.00001F || u + v > 1.00001F)
                    continue;
                const int pixel = y * size + x;
                const float h = a.y + u * ab.y + v * ac.y;
                if (h > height[pixel]) {
                    height[pixel] = h;
                    material[pixel] = tint;
                }
            }
    }
    // Cut off the distant scenery. Derive both the perimeter and the roof
    // outlines from the resulting height discontinuities, never the radar map.
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (!breakers::inside(
                    breakers::at((float(x) + .5F) / float(scale), (float(y) + .5F) / float(scale))))
                height[y * size + x] = missing;
    for (int y = 1; y < size - 1; ++y)
        for (int x = 1; x < size - 1; ++x) {
            const int i = y * size + x;
            const float surface = height[i];
            if (surface == missing)
                continue;
            const auto pt = breakers::at((float(x) + .5F) / float(scale), (float(y) + .5F) / float(scale));
            const float h = surface - breakers::ground(pt.x, pt.z);
            const auto low =
                std::min({height[i - 1], height[i + 1], height[i - size], height[i + size]});
            const int tone = low == missing   ? 232
                             : surface - low > .65F ? 192
                             : h > .35F       ? 95 + material[i] + int(std::min(h * 5.F, 62.F))
                                              : 36 + material[i];
            rgb[3 * i] = Uint8(tone);
            rgb[3 * i + 1] = Uint8(tone + 9);
            rgb[3 * i + 2] = Uint8(tone + 17);
        }
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    Surface plan(SDL_CreateSurfaceFrom(size, size, SDL_PIXELFORMAT_RGB24, rgb.data(), size * 3),
                 SDL_DestroySurface);
    require(plan && SDL_SaveBMP(plan.get(), birch::path_to_utf8(file).c_str()),
            "Could not save Breakers overhead view");
}
} // namespace

void capture_breakers(birch::Renderer &renderer, const std::filesystem::path &out) {
    using breakers::at;
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::breakers);
    breakers_plan(arena, out / "breakers-plan.bmp");
    upload_arena(renderer, arena);
    Game game(arena);
    Captures views{renderer, out};
    const auto shot = [&](const char *name, Vec3 eye, Vec3 target, float fov) {
        views.render(game, name, false, birch::CameraView{eye, target, fov, 1200.F});
    };
    using breakers::on_ground;
    shot("map-breakers", at(108, 241, 17.F), at(165, 179, 3.9F), 55.F);
    views.render(game, "breakers-spawn", false, game.camera());
    shot("breakers-office", at(67, 219, 1.8F), at(99, 207, 2.2F), 72.F);
    shot("breakers-tower", on_ground(127, 203, 1.8F), at(173, 191, 4.3F), 68.F);
    shot("breakers-grade", on_ground(127, 106, 1.7F), on_ground(112, 166, 2.4F), 71.F);
    shot("breakers-range", on_ground(279, 261, 1.7F), on_ground(298, 233, 2.F), 76.F);
    shot("breakers-descent", on_ground(181, 274, 1.7F), on_ground(219, 272, 1.9F), 74.F);
}

void capture_uplink(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::uplink);
    upload_arena(renderer, arena);
    Game game(arena);
    game.start_match();
    Captures views{renderer, out};
    const auto shot = [&](const char *name, Vec3 eye, Vec3 target, float fov = 68.F) {
        views.render(game, name, false, birch::CameraView{eye, target, fov, 1650.F});
    };
    // All menu and gameplay captures use the same in-match weather clock.
    game.harborTime = HarborTime::day;
    game.match_.elapsed = 0;
    shot("map-uplink", {-26.F, 16.7F, 49.F}, {3.F, 6.35F, 21.F}, 65.F);
    shot("uplink-ridge", {-26.6F, 12.55F, -49.4F}, {-7.F, 13.2F, -49.3F}, 77.F);
    shot("uplink-climb", {-28.57F, 4.32F, -27.89F}, {-28.F, 11.86F, -46.F}, 71.F);
    shot("uplink-crest", {-.5F, 12.53F, -45.9F}, {0.F, 9.36F, -2.F}, 74.F);
    shot("uplink-roof", {-.37F, 10.11F, -11.85F}, {.7F, 10.82F, -42.F}, 75.F);
    shot("uplink-stair", {19.74F, 5.5F, .34F}, {19.35F, 8.66F, -11.8F}, 76.F);
    shot("uplink-exchange", {7.85F, -4.84F, 47.24F}, {-3.6F, -4.6F, 46.1F}, 73.F);
    shot("uplink-bridge", {-8.7F, 16.7F, -30.5F}, {1.F, 8.6F, -14.2F}, 76.F);
    shot("uplink-fan", {-4.1F, -2.79F, 40.4F}, {0.F, -4.11F, 48.5F}, 72.F);
    shot("uplink-gantry", {-8.21F, 13.87F, -23.F}, {2.24F, 11.1F, -34.F}, 69.F);
    shot("uplink-cliff", {-20.23F, 3.1F, 52.F}, {2.7F, 1.32F, 30.F}, 75.F);
    shot("uplink-spawn", {-46.F, 2.86F, -16.F}, {-26.F, 2.86F, -6.34F}, 75.F);
    shot("uplink-approach", {-32.2F, 3.69F, -6.F}, {-13.F, 4.4F, -2.5F}, 73.F);
    shot("uplink-intake", {-5.55F, 3.86F, -25.65F}, {-12.1F, 5.9F, -32.7F}, 70.F);
    shot("uplink-day-storm", {-28.F, 12.5F, 25.F}, {1.F, 4.8F, 2.F}, 68.F);
    shot("uplink-indoor-core", {-10.F, 1.75F, -5.6F}, {0.F, 3.35F, -3.F}, 74.F);
    shot("uplink-mezzanine", {-2.F, 5.5F, 9.55F}, {1.5F, 5.F, -7.F}, 74.F);
    shot("uplink-indoor-shelter", {0.F, 1.7F, -5.5F}, {-18.F, 2.2F, -6.5F}, 72.F);
    shot("uplink-walk", {-.35F, 5.55F, 23.F}, {.2F, 5.9F, -5.F}, 69.F);
    shot("uplink-trench", {-16.F, 1.75F, -15.2F}, {3.F, 2.3F, -15.F}, 70.F);
    game.match_.stage = DominationMatch::Stage::opening;
    for (int t : {0, 60, 119}) {
        game.match_.remaining = DominationMatch::openingTicks - t;
        birch::CameraView camera{};
        require(opening_camera(game.match(), camera), "Uplink opening flyover");
        views.render(game, "uplink-flight-" + std::to_string(t), false, camera);
    }
    game.match_.stage = DominationMatch::Stage::live;
    game.match_.remaining = 0;
    shot("uplink-service", {33.F, 3.36F, 0.F}, {0.F, 5.12F, 0.F}, 68.F);
    game.match_.elapsed = 3 * 60 + 9;
    shot("uplink-cliff-dish", {-22.F, 2.8F, 21.F}, {4.F, 7.5F, 33.F}, 70.F);
    shot("uplink-fork", {7.F, 9.4F, 11.F}, {-18.F, 16.F, 53.F}, 73.F);
    game.match_.elapsed = 71 * 60;
    shot("uplink-day-clear", {-28.F, 12.5F, 25.F}, {1.F, 4.8F, 2.F}, 68.F);
    shot("uplink-rainforest-pools", {5.36F, 5.06F, -27.53F}, {12.F, 6.67F, -34.F}, 71.F);
    game.harborTime = HarborTime::night;
    shot("uplink-night-clear", {-28.F, 12.5F, 25.F}, {1.F, 4.8F, 2.F}, 68.F);
    game.match_.elapsed = 10 * 60;
    shot("uplink-night-storm", {-28.F, 12.5F, 25.F}, {1.F, 4.8F, 2.F}, 68.F);
    shot("uplink-night-ridge", {-1.1F, 12.4F, -42.F}, {2.F, 9.55F, -6.F}, 69.F);
    shot("uplink-night-low", {21.F, -4.88F, 40.92F}, {3.F, -2.3F, 43.F}, 72.F);
    shot("uplink-night-core", {-10.F, 5.45F, 0.F}, {0.F, 4.75F, -3.F}, 72.F);
    game.match_.elapsed = 13 * 60 + 9;
    shot("uplink-lightning", {-21.F, 13.1F, 30.F}, {1.F, 21.F, 13.F}, 64.F);
}

void capture_olympus(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::olympus);
    upload_arena(renderer, arena);
    Captures views{renderer, out};
    {
        Game mission(arena, Chassis::pilot);
        mission.start_second_shift();
        Controls controls;
        controls.menu.open(Screen::play);
        Sound sound(birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets", false);
        const auto ammo = mission.player().ammo;
        for (int i = 0; i < SecondShift::end; ++i) {
            require(mission.campaign_shot(), "Second Shift ended early");
            if (i == 60 || i == 195 || i == 246 || i == 330 || i == 430 || i == 550 ||
                i == 577 || i == 627 || i == 810 || i == 930 || i == 1010 || i == 1300 ||
                i == 1410 || i == 1480)
                views.render(mission, "shift-" + std::to_string(i), false, mission.camera());
            if (i == 840 || i == 960) {
                const auto key = i == 840 ? SDL_SCANCODE_F : SDL_SCANCODE_SPACE;
                controls.physical(key, true, mission, sound);
                controls.physical(key, false, mission, sound);
                mission.step(controls.combat_input(mission));
                if (i == 960)
                    require(mission.second_shift().jumped == 961, "Orion did not jump");
            } else
                mission.step({.forward = 1, .fire = true});
            if (i == 400)
                require(mission.player().ammo == ammo && mission.tick() == 0,
                        "Second Shift leaked gameplay");
        }
        require(!mission.campaign_shot() && mission.player().chassis == Chassis::medium &&
                    mission.motor_->grounded(), "Second Shift Titan landing");
        views.render(mission, "shift-survivor");
        const auto start = mission.player().feet;
        for (int i = 0; i < 60; ++i)
            mission.step({.forward = 1});
        require(length(mission.player().feet - start) > 1, "Second Shift Titan stuck");
        mission.restart(Chassis::pilot);
        mission.step({.jump = true, .interact = true});
        require(mission.second_shift().ticks == SecondShift::hit, "Second Shift skip");
        for (int i = SecondShift::hit; i < SecondShift::end; ++i)
            mission.step({});
        require(mission.campaign_shot() && mission.second_shift().ticks == SecondShift::hit &&
                    mission.player().chassis == Chassis::pilot, "Unprotected pilot survived");
        for (int i = SecondShift::hit; i < SecondShift::end; ++i) {
            mission.step({.jump = i == 805, .interact = i == 800});
            if (i == 900)
                require(mission.second_shift().boarded >= 0 && mission.second_shift().jumped < 0,
                        "Jump accepted before boarding finished");
        }
        require(mission.second_shift().ticks == SecondShift::hit &&
                    mission.second_shift().boarded < 0 && mission.second_shift().jumped < 0,
                "Staying aboard survived or retry kept escape state");
    }
    Game game(arena, Chassis::pilot);
    require(!game.campaign_shot() && length(game.player().feet - Arena::olympus_spawn()) < .3F,
            "Olympus walk entered campaign");
    const auto shot = [&](const char *name, int seconds) {
        for (int i = game.tick(); i < seconds * 60; ++i)
            game.step({});
        views.render(game, name);
    };
    shot("olympus-rim", 1);
    const auto survey = [&](const char *name, Vec3 eye, Vec3 target) {
        views.render(game, name, false, birch::CameraView{eye, target, 68, 14000});
    };
    survey("olympus-ship", {0, 1112, 0}, {88, 1080, -58});
    survey("olympus-launch", {121, 1054, -18}, {103, 1059, -63});
    survey("olympus-works", {298, 1218, -322}, {98, 973, -60});
    survey("olympus-brake", {127, 821, -62}, {127, 802, -95});
    survey("olympus-rail", {144, 566, -127}, {110, 564, -155});
    survey("olympus-ridge", {220, 1210, 384}, {90, 1110, 162});
    survey("olympus-tanks", {96, 1136, 181}, {104, 1140, 216});
    survey("olympus-plant", {96, 1167, 340}, {96, 1172, 372});
    survey("olympus-gates", {166, 1054, -99}, {168, 1051, -120});
    survey("olympus-control", {90, 1052, -27}, {64, 1053, -27});
    survey("olympus-winch", {97, 806, -68}, {72, 809, -59});
    survey("olympus-carrier", {116, 807, -85}, {128, 810, -57});
    survey("olympus-cab", {131, 564, -154.5F}, {136, 563.7F, -156});
    survey("olympus-crossing", {26, 1112, 15}, {71, 1115, 17});
    survey("olympus-cradle", {172, 1097, -138}, {92, 1075, -44});
    shot("olympus-front", 36);
    shot("olympus-redout", 68);
    shot("olympus-clearing", 105);
    // Use real pilot inputs to back away from the lip and fire over it.
    const auto start = game.player().feet;
    for (int i = 0; i < 24; ++i)
        game.step({.forward = -1.F});
    const int rounds = game.player().ammo;
    game.step({.fire = true});
    require(game.player().chassis == Chassis::pilot && game.player().firstPerson &&
                game.player().feet.z > start.z + .4F && game.player().ammo < rounds,
            "Olympus pilot could not walk and fire");
    views.render(game, "olympus-pilot");
    const auto place = [&](Vec3 at) {
        game.entities_.destroy(game.pilot_);
        game.reset_player(Chassis::pilot, at);
    };
    const auto drop = [&](float x, bool sprint, float deck) {
        place({x, 1050.12F, -26});
        for (int i = 0; i < 660; ++i) {
            game.step({.forward = 1.F, .sprint = sprint});
            if (game.player().feet.y < 1000 && game.motor_->grounded())
                break;
        }
        const auto p = game.player().feet;
        std::cout << "Olympus drop " << x << " sprint " << sprint << " landed " << p.x << " " << p.y
                  << " " << p.z << '\n';
        require(game.motor_->grounded() && std::abs(p.y - deck) < .25F, "Olympus pilot landing");
    };
    drop(114, true, 804);
    drop(132, false, 804);
    drop(132, true, 560);
    game.restart(Chassis::pilot);
    place({160, 560.12F, -112});
    for (int i = 0; i < 1330; ++i)
        game.step({});
    require(std::abs(game.player().feet.y - 1050.F) < .25F, "Olympus freight ascent");

    // The other car is docked at the upper floor at startup. Walk out over
    // open air before the automatic boarding tick and ride the actual deck.
    game.restart(Chassis::pilot);
    place({176, 1050.12F, -112});
    for (int i = 0; i < olympus::leg; ++i) {
        game.step({.forward = i < 106 ? 1.F : 0.F});
        const auto car = olympus::Car(game.tick(), 1);
        require(std::abs(game.player().feet.y - car.deck.y) < .25F, "Olympus walk-on lost floor");
        if (i == 130)
            require(game.player().feet.z < -122 && game.motor_->grounded(),
                    "Olympus upper car is not walkable");
    }
    for (int i = 0; i < 155; ++i)
        game.step({.forward = -1.F});
    require(game.player().feet.z > -108.F && std::abs(game.player().feet.y - 804.F) < .25F,
            "Olympus middle exit");
    game.restart(Chassis::pilot);
    place({160, 1050.12F, -112});
    for (int i = 0; i < 100; ++i)
        game.step({.forward = 1.F});
    require(game.player().feet.z > -116 && game.motor_->grounded(), "Unoccupied lift gate");
    for (int k = 0; k < DominationMatch::flagCount; ++k) {
        const auto center = game.match().flag_pos(k);
        place(center + Vec3{0, .12F, 0});
        for (int n = 0; n < 360; ++n)
            game.step({});
        require(game.match().flags[k].secure(0) && game.motor_->grounded(),
                "Olympus capture floor");
        auto above = game.player();
        above.feet.y += 5;
        require(!game.in_capture_ring(above, k), "Olympus wrong floor counted");
    }
    survey("olympus-secured", {96, 1136, 181}, {96, 1137, 208});
#if defined(_WIN32) || defined(__linux__)
    using Match = DominationMatch;
    auto host =
        std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true, Match::Map::olympus);
    Arena battlefield(Arena::Layout::olympusMatch);
    BasinClient client(battlefield, host->invite());
    for (int n = 0; n < 250 && !client.ready(); ++n) {
        host->pump();
        client.poll();
        SDL_Delay(1);
    }
    const auto &match = client.view.match();
    require(client.ready() && match.map == Match::Map::olympus && !match.featured,
            "Olympus local admission");
    Input ready;
    ready.loadout = Loadout{}.packed();
    client.send(ready);
    const auto step = [&] {
        host->pump();
        host->pump();
        client.poll();
    };
    for (int n = 0; n < 420 && !match.live(); ++n)
        step();
    require(match.live() && client.view.player().feet.y > 1049, "Olympus launch deck spawn");
    views.render(client.view, "olympus-ready");
    std::array<bool, Match::flagCount> reached{};
    for (int n = 0; n < 1000; ++n) {
        step();
        for (const auto &[id, pilot] : client.view.allies())
            for (int k = 0; k < Match::flagCount; ++k)
                reached[k] |= client.view.in_capture_ring(pilot, k);
    }
    require(std::ranges::all_of(reached, [](bool flag) { return flag; }),
            "Olympus bots must reach all five flags");
    views.render(client.view, "olympus-battle");
#endif
}

void capture_fissure(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::fissure);
    upload_arena(renderer, arena);
    Game game(arena);
    game.start_match();
    Captures views{renderer, out};
    const auto shot = [&](const char *name, Vec3 eye, Vec3 target, float fov = 68.F) {
        views.render(game, name, false, birch::CameraView{eye, target, fov, 1650.F});
    };
    shot("map-fissure", {42, 110, 296}, {0, 105, -35}, 59);
    shot("shore-trail", {-118.F, 9.2F, 134.F}, {-44.F, 16.F, 78.F}, 68.F);
    shot("the-drop", {-46.F, 222.6F, -4.1F}, {-38.F, 122.F, 50.F}, 74.F);
    shot("crosshead-bridge", {-96.F, 118.F, 10.F}, {48.F, 114.F, -4.F}, 68.F);
    shot("dry-lift", {82, 44, 18}, {-12, 67, -48}, 66);
    shot("west-spawn", {-265, 114, 14}, {-202, 116, 9}, 75);
    shot("waterfront", {-58, 6, 107}, {4, 20, 53}, 74);
    shot("undertruss", {-78.F, 104.5F, -9.F}, {35.F, 105.F, -9.F}, 72.F);
    shot("petrel-interior", {-44.F, 60.5F, -46.F}, {40.F, 60.5F, -46.F}, 72.F);
    shot("crown-dish", {-56.F, 226.F, -64.F}, {16.F, 236.F, -106.F}, 68.F);
    shot("intake-a", {-224.F, 119.F, 12.F}, {-168.F, 115.F, -4.F}, 68.F);
    shot("dispatch-e", {142.F, 119.F, 16.F}, {198.F, 116.F, -4.F}, 68.F);
    shot("falls-gallery", {-62.F, 168.8F, -66.F}, {18.F, 168.F, -62.F}, 72.F);
    shot("tide-dock", {0.F, 14.F, 118.F}, {0.F, 12.F, 68.F}, 70.F);
    shot("overview", {190.F, 335.F, 280.F}, {0.F, 100.F, -30.F}, 64.F);
    game.match_.flags[1].owner = 0;
    game.match_.flags[1].progress = DominationMatch::full;
    for (int id = DominationMatch::parkedLast + 1; id < DominationMatch::parkedLast + 21; id += 2)
        game.squad_.at(id).player.armor = 0;
    for (int id = 0; id < 8; ++id)
        game.retire_drone(game.drones_[id]);
    for (int i = 0; i < 1240; ++i) {
        ++game.tick_;
        game.step_transports();
        if (i >= 1200)
            game.update_drones();
    }
    const auto vtol = game.transports_[0].position, carrier = game.transports_[1].position;
    shot("vtol", vtol + Vec3{21, -10, 8}, vtol - Vec3{0, 3, 0}, 49);
    shot("ropes", vtol + Vec3{19, -23, -17}, vtol - Vec3{0, 11, 0}, 65);
    shot("carrier", carrier + Vec3{23, -6, 29}, carrier, 44);
    require(game.launch_convoy(0) && game.launch_convoy(1), "Fissure Mule lanes");
    for (int i = 0; i < Convoy::approach; ++i)
        game.step_convoys();
    const auto observer = game.player_.actor;
    game.player_.actor = 1; // EEF perspective for the formation views.
    auto &earth = game.convoys_[0];
    const auto stop = earth.mule.position;
    shot("mule-front", stop + Vec3{-10, 4.7F, -9}, stop + Vec3{-1, 1.47F, 0}, 50);
    const auto east = game.convoys_[1].mule.position;
    shot("mule-mra", east + Vec3{10, 4.7F, 9}, east + Vec3{1, 1.47F, 0}, 50);
    // Stage both host-spawned variants in the same light for silhouette checks.
    auto &martian = game.convoys_[1];
    const auto original = martian;
    martian.forward = earth.forward;
    martian.mule.position = stop + Vec3{2, 0, -5};
    shot("mules", stop + Vec3{-12, 6, -11}, stop + Vec3{.5F, 1.4F, -2.5F}, 48);
    martian = original;
    for (int i = 0; i < Convoy::ramp + 2 * Convoy::deploy / 3; ++i)
        game.step_convoys();
    shot("mule", stop + Vec3{14, 5, -11}, stop + Vec3{2, 1, 0}, 48);
    for (int i = 0; i < 2 * Convoy::deploy; ++i)
        game.step_convoys();
    const auto crawler = game.convoys_[0].units[0].feet;
    shot("piston", crawler + Vec3{5, 2.45F, -4}, crawler + Vec3{0, 1, 0}, 44);
    shot("piston-rear", crawler + Vec3{-3, 2.9F, 4}, crawler + Vec3{0, 1, 0}, 53);
    require(game.convoys_[0].units[0].hull && martian.units[0].hull, "Both Piston deployments");
    const auto other = martian.units[0].feet;
    shot("piston-mra", other + Vec3{-5, 2.45F, 4}, other + Vec3{0, 1, 0}, 44);
    earth.units[1] = {};
    earth.mule.phase = Transport::idle;
    martian.forward = earth.forward;
    martian.units[0].feet = crawler + Vec3{2.55F, 0, 3.5F};
    martian.units[0].yaw = martian.units[0].camera = martian.heading();
    const auto center = crawler + Vec3{1.28F, 1.14F, 1.75F};
    const auto eye = center + Vec3{6.7F, 1.88F, -4.89F};
    shot("pistons", eye, center, 49);
    game.player_.actor = 2;
    shot("pistons-reverse-iff", eye, center, 49);
    game.player_.actor = observer;
    game.start_match();

    // Peak Patagonian mountain snowstorm captures (t = 75 s, storm_intensity == 1.0).
    game.match_.elapsed = 75 * 60;
    shot("storm-fjord", {42, 110, 296}, {0, 105, -35}, 59);
    shot("storm-crown", {-56.F, 226.F, -64.F}, {16.F, 236.F, -106.F}, 68.F);
    shot("storm-hangar", {-36.F, 10.F, 82.F}, {0.F, 18.F, 20.F}, 70.F);

#if defined(_WIN32) || defined(__linux__)
    // Use the actual round panel, host, network input and player camera for
    // the first rollout. Do not set the client's pose or advance it by hand.
    using Match = DominationMatch;
    auto host =
        std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true, Match::Map::fissure);
    BasinClient client(arena, host->invite());
    for (int n = 0; n < 250 && !client.ready(); ++n) {
        host->pump();
        client.poll();
        SDL_Delay(1);
    }
    const auto &m = client.view.match();
    require(client.ready() && m.map == Match::Map::fissure, "Fissure client admission");
    birch::DrawList lobby;
    RoundPanel(m, renderer).draw(lobby, renderer, 0, false);
    require(lobby.backdrop != 0, "Fissure loading artwork");
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, lobby);
    renderer.capture(out / "lobby.bmp");
    Input ready;
    ready.loadout = Loadout{}.packed();
    client.send(ready);
    const auto step = [&] {
        host->pump();
        host->pump();
        client.poll();
    };
    for (int n = 0; n < 420 && !m.live(); ++n)
        step();
    require(m.live(), "Fissure opening");
    views.render(client.view, "ready");
    for (int n = 0; n < 520; ++n) {
        const auto &p = client.view.player();
        Input move;
        move.forward = 1;
        move.sprint = true;
        if (p.feet.x > -249.F) {
            // Continue through the open bay, then turn toward the A ring.
            const float targetZ = p.feet.x < -239.F ? -15.F : 0.F;
            const float targetX = p.feet.x < -239.F ? -235.F : -188.F;
            const float heading = std::atan2(targetX - p.feet.x, p.feet.z - targetZ);
            move.yawDelta = std::clamp(p.yaw - heading, -.07F, .07F);
        }
        client.send(move);
        step();
        if (n == 128)
            views.render(client.view, "spawn-exit");
        if (length(client.view.player().feet - fissure::objectives[0]) < 11.F)
            break;
    }
    const auto at = client.view.player().feet;
    std::cout << "Fissure client reached (" << at.x << ", " << at.y << ", " << at.z << ") at "
              << m.elapsed << " ticks\n";
    require(length(at - fissure::objectives[0]) < 11.F, "Fissure route from west spawn to A");
    views.render(client.view, "intake-live");
    // Inspect the multiplayer sheet over a live frame from the connected client.
    PauseMenu pause;
    pause.online = pause.downtown = true;
    pause.open(Screen::pause);
    auto camera = client.view.camera();
    birch::DrawList world, alpha, ui, weapon;
    draw_game(client.view, camera, world, alpha, ui, weapon, renderer.width(), renderer.height());
    ui.clear_geometry();
    pause.draw(ui, renderer, defaults(), client.view, pause.bindings.prompts);
    present(renderer, client.view, camera, world, alpha, ui, weapon);
    renderer.capture(out / "match-pause.bmp");
#endif
}

#include "first_light_checks.inc"

void capture_heavenfall(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::heavenfall);
    upload_arena(renderer, arena);
    Game game(arena);
    game.start_match();
    Captures views{renderer, out};
    const auto shot = [&](const char *name, Vec3 eye, Vec3 target, float fov = 75.F) {
        views.render(game, name, false, birch::CameraView{eye, target, fov, 1550.F});
    };
    shot("map-heavenfall", {-18, 14, -14}, {-5, 12, 10});
    shot("train", {-32, 7, -14}, {4, 8, 0});
    shot("clock", {4, 11, 9}, {-29, 16, -2});
    shot("exit", {-26, -6, -13}, {19, 1, -4});
    shot("arcade", {13, 22.6F, -14}, {-13, 13, 3});
    shot("platform", {5, -6, -14}, {15, -4, -21});
    shot("escalade", {3, -4, -19}, {-2, 13, -61});
    shot("departure", {-28, 12, -15}, {2, 11, 4});
    shot("panorama", {-36, 17, -12}, {8, 16, 10}, 73);
    shot("portico", {-8, 12, -51}, {-33, 14, -40});
    shot("junction", {5, 20, -12}, {-5, 11, 7});
    shot("impact", {-19, -5.5F, -12.4F}, {-6, -3, -3});
    shot("north", {19, 20, 6}, {-9, 24, -24});
    shot("coffee", {-46, 11.65F, -25}, {-37, 11, -16});
    shot("skygarden", {-11, 15, -54}, {-26, 19, -74});
    shot("orbital", {-28, 46, -78}, {9, 19, 67});
    shot("waterside", {13, 12, -61}, {-16, 16, -69});
    shot("transfer", {-39, 16.5F, -1}, {7, 7, -1});
    shot("coach", {-24, -5, -4.4F}, {-4, 3, -1});
    shot("canopy", {-34, 12, -16}, {3, 9, 2});
    shot("hall", {21, 12, 10}, {-22, 13, -6});
    shot("bridge", {12, 20.7F, -10}, {-18, 5, 4});
    shot("live-cut", {-30, -6, -13}, {7, 3, 0});
    shot("market", {-52, 11.75F, -25}, {-39, 11.5F, -31});
    shot("air", {-67, 18, 51}, {12, 43, 232});
    shot("terrace", {-12, 22, -85}, {0, 13, -53});
    shot("gardens", {-35, 12, -52}, {-2, 15, -69});
    shot("falls", {-14, 11, -54}, {-1, 16, -72});
    shot("aqueduct", {-47, 15.8F, -81}, {-16, 23, -75});
    shot("dock", {-46, -6, 59}, {-6, 8, 72});
    shot("hold", {33, -6, 78}, {-8, -3, 84});
    shot("hull", {-49, 3, 83}, {2, 16, 86});
    shot("earth", {47, 9, 82}, {-6, 17, 99});
    shot("crane", {-31, 27, 51}, {9, 7, 78});
    shot("overview", {0, 178, 26}, {0, 0, 0}, 65);
    // Record the camera bank and upcoming landing from the pilot's own view.
    game.match_.stage = DominationMatch::Stage::live;
    game.match_.local = 1;
    const auto ride = [&](const char *name, Vec3 start, Vec3 along, bool elevated) {
        game.spawn_actor(1, Chassis::pilot, start);
        auto &slot = game.squad_.at(1);
        game.exchange(slot);
        game.player_.yaw = std::atan2(along.x, -along.z);
        game.motor_->add_impulse(along * 9.8F);
        for (int i = 0; i < 54; ++i, ++game.tick_)
            game.advance_player({.forward = 1, .jump = !elevated && i == 8, .sprint = true});
        require(game.player_.traversal.wallSide && game.player_.traversal.wallTicks > 32,
                "Heavenfall wall contact lost");
        views.render(game, name);
        game.exchange(slot);
    };
    ride("wall-gardens", {-55.5F, 9.12F, -74.51F}, {1, 0, 0}, false);
    ride("wall-transfer", {-35.22F, 15.57F, -12}, {0, 0, 1}, true);
    ride("wall-track", {-30, -7.88F, 3.73F}, {1, 0, 0}, false);
    ride("wall-hold", {8, -2.68F, 90.38F}, {-1, 0, 0}, false);
#if defined(_WIN32) || defined(__linux__)
    // Drive a real local client past the west screen and into the terminal.
    // Reuse the uploaded client mesh, while the server owns a separate physics-only layout.
    auto host = std::make_unique<BasinHost>("127.0.0.1", 0, HarborTime::day, true,
                                            DominationMatch::Map::heavenfall);
    BasinClient client(arena, host->invite());
    for (int n = 0; n < 250 && !client.ready(); ++n) {
        host->pump();
        client.poll();
        SDL_Delay(1);
    }
    require(client.ready() && client.view.match().station(), "Heavenfall client admission");
    const auto &m = client.view.match();
    birch::DrawList lobby;
    RoundPanel(m, renderer).draw(lobby, renderer, 0, false);
    renderer.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, lobby);
    renderer.capture(out / "lobby.bmp");
    Input ready;
    ready.loadout = Loadout{}.packed();
    client.send(ready);
    const auto step = [&] {
        host->pump();
        host->pump();
        client.poll();
    };
    for (int n = 0; n < 420 && !m.live(); ++n)
        step();
    require(m.live(), "Heavenfall countdown");
    float furthest = -139;
    for (int n = 0; n < 725; ++n) {
        const auto &p = client.view.player();
        Input in;
        in.sprint = true;
        in.forward = 1;
        if (p.feet.z < -12 || p.feet.x > -126) {
            in.yawDelta = std::clamp(p.yaw - 1.5707963F, -.08F, .08F);
            // Follow the descent into the lower platform.
            const float goal = orbital::street(p.feet.x+3,0,-1);
            in.right = std::clamp((p.feet.z - goal) * .6F, -1.F, 1.F);
        }
        furthest = std::max(furthest, p.feet.x);
        client.send(in);
        step();
        if (n == 165)
            views.render(client.view, "west-exit");
        if (n == 599)
            views.render(client.view, "live");
    }
    std::cout << "West pilot reached x=" << furthest << "\n";
    require(furthest > -55, "West approach blocked");
    std::cout << "PASS lobby, opening, live pilot traversal at " << m.elapsed << " ticks\n";
    // Capture the first live Titan engagements from the lane sidelines.
    // The camera never moves actors or grants them a vehicle for the shot.
    std::array<bool, 3> captured{};
    for (int tick = 0;
         tick < 8100 && !m.results() && !std::ranges::all_of(captured, std::identity{}); ++tick) {
        if (tick % 6 == 0)
            client.send(Input{});
        step();
        for (const auto &[id, walker] : client.view.allies()) {
            if (walker.chassis != Chassis::pilot && walker.gait.initialized && !walker.parked)
                for (int leg = 0; leg < (walker.chassis == Chassis::heavy ? 4 : 2); ++leg)
                    require(length(walker.gait.sole[leg] - walker.feet) <=
                                frame(walker.chassis).height,
                            "Heavenfall remote walker lost foot contact");
            if (!walker.muzzleFlash || walker.chassis == Chassis::pilot || walker.parked ||
                walker.armor <= 0 || std::abs(walker.feet.x) > 58)
                continue;
            const int lane = walker.feet.z < -47 ? 1 : walker.feet.z > 47 ? 2 : 0;
            if (captured[lane])
                continue;
            const auto at = walker.feet + Vec3{0, 3.1F, 0};
            const float back = DominationMatch::team(int(id)) ? 1.F : -1.F;
            const float lateral = at.z < orbital::laneZ[lane] ? -1.F : 1.F;
            for (float side : {lateral, -lateral}) {
                const Vec3 offset{back * 12, 3.4F, 7 * side};
                if (arena.physics().sweep_sphere(at, at + offset, .6F))
                    continue;
                views.render(client.view,
                             lane == 0   ? "battle-station"
                             : lane == 1 ? "battle-gardens"
                                         : "battle-freight",
                             false,
                             birch::CameraView{at + offset, at - Vec3{back * 8, 0, 0}, 70, 1550});
                captured[lane] = true;
                break;
            }
        }
    }
    std::cout << "Titan engagements photographed in " << std::ranges::count(captured, true)
              << " lanes\n";
#endif
    std::cout << "Heavenfall: " << arena.geometry().vertices.size() << " vertices, "
              << arena.sections().size() << " sections\n";
}

void capture_eden(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::eden);
    upload_arena(renderer, arena);
    Game game(arena);
    game.match_.map = DominationMatch::Map::eden;
    Captures views{renderer, out};
    const auto view = [&](const char *name, Vec3 eye, Vec3 target, float fov = 61.F) {
        views.render(game, name, false, birch::CameraView{eye, target, fov, 1550.F});
    };
    view("colony", {-237, 63, 59}, {0, 12, -3}, 54);
    view("street", {-254, 30, -9}, {-20, 20, 0}, 72);
    view("bridge", {-176, 17, 24}, {-10, 22, 0});
    // A small camera step exposes competing faces on the lander and apartment stairs.
    view("viaduct", {-184, 15.8F, 12}, {0, 14, -7}, 76);
    view("viaduct-step", {-184, 15.8F, 12.02F}, {0, 14, -6.98F}, 76);
    view("crossing", {-212, 49, -46}, {-21, 11, -2}, 58);
    view("ravine", {-194, -14, 47}, {-150, 8, 2}, 71);
    view("landing", {-248.3F, 40, -21.7F}, {-11, 12, -27}, 66);
    view("maintenance", {37, -16, 252}, {40, -19, 191}, 65);
    view("headworks", {66, 59, -255}, {37, 47, -202}, 66);
    view("climb", {-118, 40, -114}, {-80, 38, -165}, 64);
    view("bend", {-230, 47, -9}, {-54, 15, -23}, 66);
    view("switchback", {-303, 83, -155}, {-313, 39, -42}, 60);
    view("perch", {-248.6F, 40.1F, -23}, {-8, 14, 4}, 59);
    view("walkway", {133, 4, 1}, {14, 12, 0}, 72);
    view("ore-line", {-358, 71, -121}, {-244, 56, -191}, 71);
    view("veranda", {-104, 22, -45}, {-48, 19, 1}, 72);
    view("gorge", {-224, 53, 44}, {-2, 9, -2}, 55);
    view("overlook", {-248, 37, 29}, {0, 14, -8}, 54);
    view("solar", {-181, 49, 228}, {-16, 4, 85}, 62);
    view("descent", {-16, 68, -212}, {8, 9, -10}, 60);
    view("skyline", {-175, 476, 279}, {0, 14, -18}, 75);
    view("garden", {-42, 2, -6}, {2, 10, -19}, 71);
    view("orchard", {-33, 3, -25}, {5, 8, -24});
    view("gallery", {-16, 9, -48}, {0, 6, 0});
    view("habitat", {-114, 3, -23}, {-95, 10, -64});
    view("terrace", {-118, 14, -36}, {-29, 17, -16});
    view("ridge", {-136, 51, -180}, {0, 4, 2});
    view("hillside", {-114, 24, -91}, {-94, 37, -168});
    view("berth", {-131, 6, 62}, {-96, 5, 85});
    view("garage", {-292, 31, -36}, {-279, 36, -65}, 74);
    view("hoist", {-284, 31, -55}, {-271, 35, -74}, 68);
    view("apron", {258, 31, 56}, {224, 34, 72}, 61);
    view("gantry", {-312, 34, -70}, {-281, 37, -49}, 67);
    view("receiver", {93, -14, 274}, {126, -6, 294}, 75);
    view("flag-c", {-17, 3, 9}, {0, 6, -1}, 75);
    view("tram", {-195, 90, -271}, {-80, 57, -287}, 60);
    view("flight", {347, 305, 173}, {8, 15, -34}, 76);
    view("dock", {245, 30, 59}, {212, 34, 71}, 68);
    view("motor-yard", {-344, 50, -19}, {-286, 35, -57}, 62);
    view("habitat-street", {166, 14, 1}, {30, 17, 0}, 66);
    view("west-landing", {-259, 34, 34}, {-28, 16, 3}, 56);
    view("refinery", {-145, 220, -390}, {-201, 226, -677}, 60);
    view("launch", {-416, 139, 66}, {-650, 150, 166}, 60);
    view("shop", {-292, 30, 86}, {-303, 29, 70});
    view("iceworks", {-83, 51, -266}, {-99, 56, -300}, 74);
    view("towers", {-50, 68, -196}, {-88, 78, -288}, 66);
    view("clinic", {106, 18, -138}, {97, 18, -155});
    view("market", {108, 2, 64}, {121, 2, 45});
    view("power", {89, -10, 238}, {119, -2, 294}, 70);
    view("relay", {98, -16, 307}, {87, -16, 301}, 72);
    view("solar-yard", {134, -14, 283}, {100, -12, 294}, 71);
    view("canteen", {-88, -6, 162}, {-97, -6, 143});
    view("terminal", {231, 32, 39}, {267, 46, 67}, 71);
    view("spaceport", {180, 63, 21}, {262, 39, 66}, 62);
    view("concourse", {290, 31, 45}, {300, 34, 75}, 72);
    view("apartment-upper", {-104, 14, -48}, {-95, 14, -63});
    view("crew", {-78, 26, -143}, {-87, 25, -151});
    view("pioneer", {-146, 50, -192}, {-156, 50, -204});
    view("tunnel", {40, -10, 51}, {40, -10, 0});
    game.harborTime = HarborTime::night;
    view("night", {105, 34, 86}, {-10, 15, 0});
}

void capture_streets(birch::Renderer &renderer, const std::filesystem::path &out) {
    std::filesystem::create_directories(out);
    Arena arena(Arena::Layout::roam);
    upload_arena(renderer, arena);
    renderer.set_terrain_layer(5);
    const auto view = [&](const char *file, Vec3 eye, Vec3 target, HarborTime time,
                          int elapsed = 76) {
        birch::CameraView camera{eye, target, 68.F, 1350.F};
        basin_sky(camera, .74F, 0, time);
        birch::DrawList scene, alpha;
        harbor_lights(camera, arena, alpha);
        if (time == HarborTime::night)
            require(!alpha.vertices.empty(), "missing night lighting");
        else
            require(alpha.vertices.empty(), "lights remain on at midday");
        draw_headquarters_lifts(scene, alpha, elapsed);
        renderer.draw(camera, scene, {}, alpha.vertices);
        renderer.capture(out / file);
    };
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
    view("hq-elevator.bmp", {hq::carX, ride + 1.7F, 0}, {hq::carX + 3, ride - 2, 10}, day, mid);
    view("hq-boardroom.bmp", {6.9F, top + 1.8F, -4.4F}, {-4, top + 1.5F, 1}, day);
    view("hq-stairs.bmp", {20.4F, top + 1.7F, 10.6F}, {20.4F, top + 4, 0}, day);
    view("hq-roof.bmp", {-30, hq::rooftop + 27, -37}, {0, hq::rooftop, 0}, day);
    view("hq-view.bmp", {12, hq::rooftop + 1.7F, -3}, {0, top - 15, -155}, day);
    view("hq-subway.bmp", {27.65F, -4.3F, 9}, {27.65F, 3.4F, 19}, day);
    const auto citadel = DominationMatch::flag(1);
    view("hq-citadel.bmp", citadel + Vec3{22, 56, 43}, citadel + Vec3{0, 2, 0}, day);
    view("downtown.bmp", {-324, 5.7F, 0}, {-246, 11, 0}, HarborTime::day);
    view("exchange.bmp", {-297, 5.7F, 3}, {-270, 10, -22}, HarborTime::night);
    view("skyline.bmp", {-248, 154, 84}, {-14, 53, -141}, day);
    view("downtown-night.bmp", {-248, 154, 84}, {-14, 53, -141}, HarborTime::night);
    renderer.set_terrain_layer(0);
}

void capture_city(birch::Renderer &renderer, const std::filesystem::path &out) {
    capture_streets(renderer, out);
}
void capture_run(birch::Renderer &renderer, Arena &arena, const std::filesystem::path &out) {
    require(renderer.window() == nullptr, "Offscreen capture unexpectedly created a window");
    std::filesystem::create_directories(out);
    Captures capture{renderer, out};
    Game game(arena);
    // Same camera and terrain submission on both sides of each tile comparison.
    const auto assets = birch::path_from_utf8(SDL_GetBasePath()) / "bittitan-foundry-assets";
    {
        game.start_gauntlet();
        const auto close = birch::CameraView{course::point(26, 2.1F, -126),
                                             course::point(28, 1, -129), 69};
        const auto normal =
            birch::CameraView{course::point(26, 3.2F, -121), course::point(26, 1, -138), 72};
        for (bool textured : {false, true}) {
            if (textured)
                load_materials(renderer, assets);
            else
                renderer.set_voxel_texture_files({});
            const std::string prefix = std::string("gauntlet") + (textured ? "-tile-" : "-base-");
            capture.render(game, prefix + "near", false, close);
            capture.render(game, prefix + "normal", false, normal);
        }
        for (const char *distance : {"near", "normal"}) {
            std::string name = "gauntlet";
            compare_surface_pixels(out / (name + "-tile-" + distance + ".bmp"),
                                   out / (name + "-base-" + distance + ".bmp"), true);
        }
    }
    capture.render(game, "gauntlet-start");
    game.step({.fire = true});
    require(game.sounds().primary, "missing gauntlet muzzle flash shot");
    capture.render(game, "gauntlet-muzzle");
    for (int slot : {1, lightARSlot, 2, railDmrSlot}) {
        game.start_gauntlet();
        game.step({.weapon = slot});
        for (int i = 0; i < 45; ++i)
            game.step({});
        require(game.player().selected == slot && !game.player().equipTicks, "capture equip");
        if (slot == 1 || slot == lightARSlot) {
            game.step({.fire = true});
            require(game.sounds().primary, "capture carbine shot");
            capture.render(game, slot == 1 ? "smg-muzzle" : "light-ar-muzzle");
            if (slot == lightARSlot) {
                for (int i = 0; i < 30; ++i)
                    game.step({.focus = true});
                require(game.player().pilot_ads() == 1.F, "capture light AR aim");
                capture.render(game, "light-ar-aim");
            }
        } else {
            const std::string name = slot == 2 ? "sniper" : "rail-dmr";
            capture.render(game, name + "-hip");
            if (slot == railDmrSlot) {
                game.step({.fire = true});
                require(game.sounds().primary, "capture rail shot");
                capture.render(game, "rail-dmr-muzzle");
            }
            for (int i = 0; i < 30; ++i)
                game.step({.focus = true});
            require(game.player().pilot_ads() == 1.F, "capture rifle aim");
            capture.render(game, name + "-aim");
            if (slot == railDmrSlot) {
                game.step({.focus = true, .fire = true});
                require(game.sounds().primary, "capture aimed rail shot");
                capture.render(game, "rail-dmr-aim-fire");
            }
        }
    }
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

} // namespace bittitan
