#include "birch/content.hpp"
#include "birch/path.hpp"
#include "birch/physics.hpp"
#include "birch/render.hpp"
#include "birch/script.hpp"
#include "session.hpp"
#include "world_ui.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
using namespace birch;
using birch::app::Session;
namespace {
std::string jsonQuote(const std::string &value) {
    std::string out = "\"";
    for (char ch : value) {
        const auto c = static_cast<unsigned char>(ch);
        if (c == '"')
            out += "\\\"";
        else if (c == '\\')
            out += "\\\\";
        else if (c < 32) {
            const char *hex = "0123456789abcdef";
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 15];
        } else
            out += static_cast<char>(c);
    }
    return out + '"';
}
struct Options {
    std::filesystem::path game, capture;
    bool validate = false, json = false, headless = false, smoke = false;
    int ticks = 600, frames = 240, camera = 1;
};
std::filesystem::path defaultAsset(const std::string &part, bool *development = nullptr) {
    // SDL returns UTF-8 even on Windows. The build-only marker points straight
    // at editable source assets; installed packages deliberately omit it.
    const auto *base = SDL_GetBasePath();
    auto root = base ? path_from_utf8(base) : std::filesystem::current_path();
    std::ifstream marker(root / "birch-development-root.txt", std::ios::binary);
    if (development)
        *development = static_cast<bool>(marker);
    if (marker) {
        std::string source;
        std::getline(marker, source);
        if (!source.empty() && source.back() == '\r')
            source.pop_back();
        const auto sourceRoot = path_from_utf8(source);
        if (sourceRoot.empty() || !sourceRoot.is_absolute())
            throw std::runtime_error("BIRCH_ASSET: invalid development asset root marker");
        root = sourceRoot;
    }
    return root / part;
}
int positive(const std::string &s) {
    std::size_t p = 0;
    int n = std::stoi(s, &p);
    if (p != s.size() || n < 1 || n > 1000000)
        throw std::runtime_error("BIRCH_CLI: integer must be within 1..1000000");
    return n;
}
Options options(int argc, char **argv) {
    Options o;
    o.game = defaultAsset("games/fabric");
    for (int a = 1; a < argc; ++a) {
        std::string arg = argv[a];
        auto value = [&]() {
            if (a + 1 >= argc)
                throw std::runtime_error("BIRCH_CLI: missing value for " + arg);
            return std::string(argv[++a]);
        };
        if (arg == "--game")
            o.game = path_from_utf8(value());
        else if (arg == "--validate")
            o.validate = true;
        else if (arg == "--json")
            o.json = true;
        else if (arg == "--headless")
            o.headless = true;
        else if (arg == "--smoke")
            o.smoke = true;
        else if (arg == "--ticks")
            o.ticks = positive(value());
        else if (arg == "--frames")
            o.frames = positive(value());
        else if (arg == "--capture")
            o.capture = path_from_utf8(value());
        else if (arg == "--camera")
            o.camera = positive(value());
        else if (arg == "--version") {
            std::cout << "birch " BIRCH_VERSION " | fabric | game API 1 | schema 1\n";
            std::exit(0);
        } else if (arg == "--help") {
            std::cout
                << "fabric powered by birch " BIRCH_VERSION
                   "\nUsage: fabric [--game PATH] [--validate --json] [--headless --ticks N]\n     "
                   "  [--smoke --frames N --camera 1|2|3 --capture FILE.bmp]\nControls: WASD move, "
                   "mouse look, Space jump, V first/third-person, O orbit,\n          R respawn, "
                   "Backspace restart, Esc pause/capture, F3 diagnostics, F5 reload\nArrow keys "
                   "also look. Orbit: mouse/arrows rotate, wheel zoom.\n";
            std::exit(0);
        } else
            throw std::runtime_error("BIRCH_CLI: unknown option " + arg);
    }
    if (o.camera > 3)
        throw std::runtime_error("BIRCH_CLI: camera must be1,2,3");
    return o;
}
std::string timeText(double seconds) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%05.2f", int(seconds) / 60, std::fmod(seconds, 60));
    return buf;
}
Color color(Vec3 c, float alpha = 1) {
    return {c.x, c.y, c.z, alpha};
}
void sceneDraw(DrawList &d, const Session &s, int mode, double time) {
    // Stylized ocean is presentation only; its kill plane is separately authored.
    d.box({-260, -5.5F, -160}, {520, .12F, 520}, {.035F, .35F, .47F, 1});
    for (int j = -5; j < 12; ++j)
        for (int k = -5; k < 9; ++k) {
            const float x = float(k) * 22 + std::sin(float(j) * 1.7F) * 5, z = float(j) * 21;
            d.box({x, -5.34F, z}, {7, .015F, .08F}, {.16F, .60F, .65F, .62F});
        }
    const auto &run = s.script.snapshot();
    for (std::size_t n = 0; n < s.config.checkpoints.size(); ++n) {
        const auto &p = s.config.checkpoints[n];
        const bool active = n == run.checkpoint, done = n < run.checkpoint;
        Color c = done     ? Color{.34F, .88F, .61F, 1}
                  : active ? Color{1, .78F, .30F, 1}
                           : Color{.40F, .76F, .78F, 1};
        d.ring(p.position + Vec3{0, 1.6F, 0}, 1.7F, .19F, c);
        d.ring(p.position + Vec3{0, .025F, 0}, 1.6F, .12F, c, false);
        if (active) {
            const float pulse = .85F + .15F * std::sin(float(time) * 2);
            d.box(p.position + Vec3{-.10F, 3.9F + std::sin(float(time) * 2) * .15F, -.10F},
                  {.2F, .35F, .2F}, {1, pulse, .36F, 1});
        }
    }
    for (std::size_t n = 0; n < s.config.pickups.size(); ++n) {
        if (n < run.collected.size() && run.collected[n])
            continue;
        const auto &p = s.config.pickups[n];
        Vec3 q = p.position + Vec3{0, .15F * std::sin(float(time) * 2 + float(n)), 0};
        d.box(q - Vec3{.2F, .2F, .2F}, {.4F, .4F, .4F}, color(p.color));
        d.box(q - Vec3{.065F, .38F, .065F}, {.13F, .76F, .13F}, {1, .95F, .70F, 1});
    }
    if (mode != 1) {
        Vec3 p = s.motor->position();
        float speed = length(s.motor->velocity());
        float stride = std::sin(float(time) * 12) * std::min(speed / 7, 1.0F) * .17F;
        d.box(p + Vec3{-.28F, .64F, -.18F}, {.56F, .65F, .36F}, {.93F, .87F, .65F, 1});
        d.box(p + Vec3{-.24F, 1.30F, -.22F}, {.48F, .43F, .44F}, {.96F, .92F, .75F, 1});
        d.box(p + Vec3{-.19F, 1.43F, .221F}, {.38F, .17F, .05F}, {.04F, .22F, .30F, 1});
        d.box(p + Vec3{-.22F, .07F + std::max(stride, 0.0F), -.13F}, {.18F, .58F, .25F},
              {.08F, .28F, .36F, 1});
        d.box(p + Vec3{.04F, .07F + std::max(-stride, 0.0F), -.13F}, {.18F, .58F, .25F},
              {.08F, .28F, .36F, 1});
        d.box(p + Vec3{-.40F, .72F, -.1F}, {.15F, .53F, .22F}, {.98F, .58F, .36F, 1});
        d.box(p + Vec3{.25F, .72F, -.1F}, {.15F, .53F, .22F}, {.98F, .58F, .36F, 1});
        d.box(p + Vec3{-.20F, .79F, -.31F}, {.40F, .44F, .15F}, {.18F, .55F, .56F, 1});
    }
}
void hud(DrawList &d, const Session &s, const Renderer &r, int mode, bool paused, bool diagnostics,
         float fps) {
    const float w = float(r.width()), h = float(r.height()), margin = 30;
    Color ink{.025F, .12F, .16F, .91F}, cream{.99F, .95F, .82F, 1}, muted{.55F, .77F, .78F, 1},
        gold{1, .78F, .34F, 1};
    const auto &run = s.script.snapshot();
    d.rect(margin, margin, 280, 91, ink);
    d.rect(margin, margin, 4, 91, gold);
    d.text(margin + 20, margin + 15, "FABRIC", 4, cream);
    d.text(margin + 21, margin + 54, "THE TIDELINE / 001", 1.5F, muted);
    d.rect(w - 262, margin, 232, 113, ink);
    d.text(w - 242, margin + 15, run.finished ? "COURSE COMPLETE" : "RUN TIME", 1.5F, muted);
    d.text(w - 242, margin + 37, timeText(run.elapsed), 3.2F, cream);
    d.text(w - 242, margin + 78,
           "GATES " + std::to_string(run.checkpoint) + " / " +
               std::to_string(s.config.checkpoints.size()),
           1.6F, gold);
    const float bw = std::min(w - 60, 950.0F);
    d.rect((w - bw) / 2, h - 78, bw, 48, ink);
    d.text((w - bw) / 2 + 18, h - 63,
           "WASD MOVE  SPACE JUMP  V VIEW  O ORBIT  R RESPAWN  ESC PAUSE", 1.5F, cream);
    d.text(32, h - 105,
           mode == 1   ? "01 FIRST PERSON"
           : mode == 2 ? "02 FOLLOW CAMERA"
                       : "03 ORBIT INSPECT",
           1.5F, ink);
    if (mode != 3 && !paused) {
        d.rect(w / 2 - 6, h / 2 - 1, 12, 2, {1, 1, 1, .75F});
        d.rect(w / 2 - 1, h / 2 - 6, 2, 12, {1, 1, 1, .75F});
    }
    if (!run.started && !paused && mode != 3) {
        d.rect(w / 2 - 244, h * .73F, 488, 43, ink);
        d.text(w / 2 - 226, h * .73F + 14, "FOLLOW THE GOLDEN GATES. FIND YOUR FLOW.", 1.8F, cream);
    }
    if (!run.valid) {
        d.text(w - 261, 153, "PRACTICE / TIMER UNRANKED", 1.3F, ink);
        d.text(w - 261, 169, run.invalid_reason.substr(0, 29), 1.1F, ink);
    }
    d.text(32, 139, run.hud_status, 1.4F, ink);
    if (run.finished) {
        d.rect(w / 2 - 290, h / 2 - 92, 580, 170, ink);
        d.text(w / 2 - 260, h / 2 - 66, "TIDELINE COMPLETE", 3, cream);
        d.text(w / 2 - 260, h / 2 - 20,
               "TIME " + timeText(run.elapsed) + "  PEARLS " + std::to_string(run.score), 2, gold);
        d.text(w / 2 - 260, h / 2 + 33, "BACKSPACE TO START A FRESH RUN", 1.7F, muted);
    }
    if (paused) {
        d.rect(0, 0, w, h, {.015F, .08F, .11F, .36F});
        d.rect(w / 2 - 285, h / 2 - 105, 570, 210, ink);
        d.text(w / 2 - 250, h / 2 - 72, "TAKE A BREATH", 3.6F, cream);
        d.text(w / 2 - 250, h / 2 - 18, "ESC OR CLICK TO RESUME", 2, gold);
        d.text(w / 2 - 250, h / 2 + 23, "BACKSPACE RESTART / F5 RELOAD PACKAGE", 1.5F, muted);
        d.text(w / 2 - 250, h / 2 + 60, "VIEWS KEEP YOUR BODY AND MOMENTUM", 1.5F, muted);
    }
    if (mode == 3 && !paused) {
        d.rect(w / 2 - 190, 30, 380, 49, ink);
        d.text(w / 2 - 170, 45, "ORBIT / O TO RETURN TO PLAYER", 1.6F, cream);
    }
    char fpsLabel[32]{}, coordinates[96]{};
    if (diagnostics) {
        const auto p = s.motor->position();
        std::snprintf(fpsLabel, sizeof(fpsLabel), "%.1f FPS", double(fps));
        std::snprintf(coordinates, sizeof(coordinates), "X %.2f  Y %.2f  Z %.2f", double(p.x),
                      double(p.y), double(p.z));
        char buf[300];
        std::snprintf(buf, sizeof(buf),
                      "SDL GPU %s  |  TICK %d HZ  TRI %zu\n"
                      "CHUNKS %zu  SECTIONS %zu  REV %llu\n"
                      "GROUND %s  |  LUA %zu BYTES / API 1 / SCHEMA 1",
                      r.driver(), s.config.fixed_hz, r.triangles(), s.world.chunkCount(),
                      s.world.meshes().size(), static_cast<unsigned long long>(s.world.revision()),
                      s.motor->grounded() ? "YES" : "NO", s.script.memory_bytes());
        d.rect(30, 186, 620, 107, ink);
        d.text(42, 198, buf, 1.6F, muted);
    }
    app::draw_status_hud(d, w, app::status_title("Fabric", BIRCH_HUD_VERSION), fpsLabel, coordinates);
}
} // namespace
int main(int argc, char **argv) {
    bool json = false;
    for (int n = 1; n < argc; ++n)
        if (std::string(argv[n]) == "--json")
            json = true;
    try {
        const auto o = options(argc, argv);
        json = o.json;
        if (o.validate) {
            Session validated(o.game);
            const auto &cfg = validated.config;
            std::cout << (json ? "{\"ok\":true,\"engine\":\"" BIRCH_VERSION "\",\"game\":" + jsonQuote(cfg.id) +
                                     ",\"schema\":1,\"api\":1}"
                               : "VALID: " + cfg.id +
                                     " (YAML, Lua, world budgets and native startup checked)")
                      << '\n';
            return 0;
        }
        auto s = std::make_unique<Session>(o.game);
        float dt = 1.0F / float(s->config.fixed_hz);
        if (o.headless) {
            for (int tick = 0; tick < o.ticks; ++tick)
                s->tick({}, dt);
            auto p = s->motor->position();
            if (!finite(p) || std::abs(p.y - s->config.spawn.y) > .12F || !s->motor->grounded())
                throw std::runtime_error("BIRCH_TEST: resting spawn is not stable");
            std::cout << "{\"ok\":true,\"ticks\":" << o.ticks
                      << ",\"grounded\":true,\"chunks\":" << s->world.chunkCount()
                      << ",\"sections\":" << s->world.meshes().size()
                      << ",\"vertices\":" << s->world.vertexCount() << "}\n";
            return 0;
        }
        bool development = false;
        const auto assets = defaultAsset("", &development);
        if (development)
            app::load_development_hud_font(assets);
        Renderer renderer("fabric / birch " BIRCH_VERSION, assets / "engine/shaders");
        renderer.set_world(s->world);
        float yaw = s->config.spawn_yaw, pitch = .12F, orbitYaw = -.65F, orbitPitch = .55F,
              orbitDistance = 24;
        int mode = o.camera, lastPlayable = mode == 3 ? 2 : mode;
        bool running = true, paused = false, diagnostics = false, jump = false;
        double acc = 0, visualTime = 0;
        auto previous = std::chrono::steady_clock::now();
        int frame = 0;
        float fps = 60;
        std::string reloadError;
        Vec3 smoothedEye = s->motor->position() + Vec3{0, 1.6F, 0};
        if (renderer.window())
            SDL_SetWindowRelativeMouseMode(renderer.window(), !o.smoke);
        while (running) {
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT)
                    running = false;
                else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST && !o.smoke) {
                    paused = true;
                    acc = 0;
                    jump = false;
                    s->invalidate_active("window focus lost");
                    if (renderer.window())
                        SDL_SetWindowRelativeMouseMode(renderer.window(), false);
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    switch (ev.key.scancode) {
                    case SDL_SCANCODE_ESCAPE:
                        paused = !paused;
                        acc = 0;
                        jump = false;
                        if (paused)
                            s->invalidate_active("paused");
                        if (renderer.window())
                            SDL_SetWindowRelativeMouseMode(renderer.window(), !paused && !o.smoke);
                        break;
                    case SDL_SCANCODE_SPACE:
                        if (!paused && mode != 3)
                            jump = true;
                        break;
                    case SDL_SCANCODE_V:
                        if (mode != 3) {
                            mode = mode == 1 ? 2 : 1;
                            lastPlayable = mode;
                        }
                        break;
                    case SDL_SCANCODE_O:
                        if (mode != 3) {
                            lastPlayable = mode;
                            mode = 3;
                            s->invalidate_active("orbit inspection");
                        } else
                            mode = lastPlayable;
                        acc = 0;
                        jump = false;
                        break;
                    case SDL_SCANCODE_R:
                        s->reset(false);
                        smoothedEye = s->motor->position() + Vec3{0, 1.6F, 0};
                        acc = 0;
                        jump = false;
                        break;
                    case SDL_SCANCODE_BACKSPACE:
                        s->reset(true);
                        smoothedEye = s->motor->position() + Vec3{0, 1.6F, 0};
                        yaw = s->config.spawn_yaw;
                        pitch = .12F;
                        acc = 0;
                        jump = false;
                        break;
                    case SDL_SCANCODE_F3:
                        diagnostics = !diagnostics;
                        break;
                    case SDL_SCANCODE_F5: {
                        try {
                            auto replacement = std::make_unique<Session>(o.game);
                            renderer.set_world(replacement->world);
                            s = std::move(replacement);
                            dt = 1.0F / float(s->config.fixed_hz);
                            yaw = s->config.spawn_yaw;
                            smoothedEye = s->motor->position() + Vec3{0, 1.6F, 0};
                            reloadError.clear();
                        } catch (const std::exception &error) {
                            reloadError = error.what();
                            s->invalidate_active("failed content reload");
                            std::cerr << "BIRCH_RELOAD: kept last valid package: " << reloadError
                                      << '\n';
                        }
                        acc = 0;
                        jump = false;
                        previous = std::chrono::steady_clock::now();
                        break;
                    }
                    default:
                        break;
                    }
                } else if (ev.type == SDL_EVENT_MOUSE_MOTION && !paused) {
                    if (mode == 3) {
                        orbitYaw -= ev.motion.xrel * .004F;
                        orbitPitch = std::clamp(orbitPitch + ev.motion.yrel * .004F, .12F, 1.35F);
                    } else {
                        yaw += ev.motion.xrel * s->config.camera.mouse_sensitivity;
                        pitch =
                            std::clamp(pitch + ev.motion.yrel * s->config.camera.mouse_sensitivity,
                                       -1.45F, 1.45F);
                    }
                } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && mode == 3)
                    orbitDistance = std::clamp(orbitDistance - ev.wheel.y * 2, 5.0F, 90.0F);
                else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && paused) {
                    paused = false;
                    acc = 0;
                    jump = false;
                    if (renderer.window())
                        SDL_SetWindowRelativeMouseMode(renderer.window(), true);
                }
            }
            const auto now = std::chrono::steady_clock::now();
            double elapsed = std::chrono::duration<double>(now - previous).count();
            previous = now;
            if (o.smoke)
                elapsed = 1.0 / 60;
            fps = fps * .96F + float(1 / std::max(elapsed, .001)) * .04F;
            visualTime += std::min(elapsed, .1);
            if (elapsed > .1) {
                s->invalidate_active("simulation discontinuity");
                elapsed = .1;
            }
            const auto *keys = SDL_GetKeyboardState(nullptr);
            const float look = float(elapsed) * 1.5F;
            if (!paused) {
                if (mode == 3) {
                    orbitYaw +=
                        (float(keys[SDL_SCANCODE_LEFT]) - float(keys[SDL_SCANCODE_RIGHT])) * look;
                    orbitPitch = std::clamp(
                        orbitPitch +
                            (float(keys[SDL_SCANCODE_DOWN]) - float(keys[SDL_SCANCODE_UP])) * look,
                        .12F, 1.35F);
                } else {
                    yaw +=
                        (float(keys[SDL_SCANCODE_RIGHT]) - float(keys[SDL_SCANCODE_LEFT])) * look;
                    pitch = std::clamp(
                        pitch +
                            (float(keys[SDL_SCANCODE_DOWN]) - float(keys[SDL_SCANCODE_UP])) * look,
                        -1.45F, 1.45F);
                }
            }
            Vec3 direction{};
            if (!paused && mode != 3) {
                const float x = float(keys[SDL_SCANCODE_D]) - float(keys[SDL_SCANCODE_A]),
                            z = float(keys[SDL_SCANCODE_W]) - float(keys[SDL_SCANCODE_S]);
                direction = {x * std::cos(yaw) + z * std::sin(yaw), 0,
                             z * std::cos(yaw) - x * std::sin(yaw)};
                if (length(direction) > 1)
                    direction = normalized(direction);
                acc += elapsed;
                int steps = 0;
                while (acc >= dt && steps++ < 16) {
                    s->tick({direction, jump}, dt);
                    jump = false;
                    acc -= dt;
                }
                if (acc >= dt) {
                    s->invalidate_active("simulation backlog");
                    acc = 0;
                }
            } else
                acc = 0;
            const auto body = s->motor->position();
            CameraView cam;
            cam.fov_deg = s->config.camera.fov_deg;
            const Vec3 aim{std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                           std::cos(yaw) * std::cos(pitch)};
            if (mode == 1) {
                cam.eye = body + Vec3{0, 1.64F, 0};
                cam.target = cam.eye + aim;
                smoothedEye = cam.eye;
            } else if (mode == 2) {
                const Vec3 pivot = body + Vec3{0, 1.35F, 0};
                const Vec3 desired = pivot - aim * s->config.camera.follow_distance +
                                     Vec3{0, s->config.camera.follow_height - 1.35F, 0};
                const auto safe = s->physics.camera_sweep(pivot, desired);
                float t = 1 - std::exp(-float(elapsed) * 12);
                smoothedEye = lerp(smoothedEye, safe, t);
                cam.eye = s->physics.camera_sweep(pivot, smoothedEye);
                cam.target = pivot + aim * 4;
            } else {
                cam.target = body + Vec3{0, 1, 14};
                cam.eye = cam.target + Vec3{std::sin(orbitYaw) * std::cos(orbitPitch),
                                            std::sin(orbitPitch),
                                            -std::cos(orbitYaw) * std::cos(orbitPitch)} *
                                           orbitDistance;
            }
            DrawList scene, ui;
            sceneDraw(scene, *s, mode, visualTime);
            hud(ui, *s, renderer, mode, paused, diagnostics, fps);
            if (!reloadError.empty()) {
                ui.rect(30, float(renderer.height()) - 175, float(renderer.width()) - 60, 55,
                        {.4F, .10F, .12F, .96F});
                ui.text(43, float(renderer.height()) - 160,
                        "RELOAD REJECTED: " + reloadError.substr(0, 85), 1.3F, {1, .95F, .85F, 1});
            }
            renderer.draw(cam, scene, ui);
            ++frame;
            if (o.smoke && frame >= o.frames)
                running = false;
        }
        if (!o.capture.empty())
            renderer.capture(o.capture);
        std::cout << "{\"ok\":true,\"frames\":" << frame << ",\"renderer\":\"" << renderer.driver()
                  << "\",\"triangles\":" << renderer.triangles() << "}\n";
        return 0;
    } catch (const ContentError &e) {
        std::cerr << (json ? e.diagnostic.json() : e.what()) << '\n';
        return 2;
    } catch (const std::exception &e) {
        std::cerr << (json ? "{\"ok\":false,\"code\":\"E_RUNTIME\",\"message\":" +
                                 jsonQuote(e.what()) + "}"
                           : e.what())
                  << '\n';
        return 1;
    }
}
