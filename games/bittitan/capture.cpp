#include "capture.hpp"
#include "arena.hpp"
#include "birch/chunk_streamer.hpp"
#include "birch/content.hpp"
#include "birch/path.hpp"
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
    for (auto layer : {0, 3}) {
        renderer.set_terrain_layer(layer);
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
                                                         : "rivet-") +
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
        capture.render(game, std::string(frame(chassis).name) + "-third");
        game.step({.toggleCamera = true});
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
