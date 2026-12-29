#include "birch/content.hpp"
#include "birch/path.hpp"
#include "birch/script.hpp"
#include "birch/world.hpp"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
namespace {
int assertions = 0;
void require(bool value, const std::string &message) {
    ++assertions;
    if (!value)
        throw std::runtime_error(message);
}
std::string read(const fs::path &path) {
    std::ifstream in(path);
    return {(std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()};
}
void write(const fs::path &path, const std::string &text) {
    std::ofstream out(path);
    out << text;
    if (!out)
        throw std::runtime_error("cannot write test fixture");
}
void replace(const fs::path &path, const std::string &old_text, const std::string &new_text) {
    auto text = read(path);
    const auto pos = text.find(old_text);
    require(pos != std::string::npos, "fixture edit target exists: " + old_text);
    text.replace(pos, old_text.size(), new_text);
    write(path, text);
}
struct Fixture {
    fs::path root;
    explicit Fixture(const fs::path &source) {
        static std::size_t counter = 0;
        root = fs::temp_directory_path() /
               birch::path_from_utf8(
                   "birch-content-naïve-日本-" +
                   std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                   "-" + std::to_string(counter++));
        fs::create_directories(root);
        fs::copy(source, root, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    ~Fixture() {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};
void invalid(const fs::path &source, const std::string &code,
             const std::function<void(const fs::path &)> &edit) {
    Fixture f(source);
    edit(f.root);
    try {
        (void)birch::load_game(f.root);
        throw std::runtime_error("expected content failure " + code);
    } catch (const birch::ContentError &e) {
        require(e.diagnostic.code == code, "expected " + code + ", got " + e.what());
        require(!e.diagnostic.path.empty(), "diagnostic has schema path");
        require(!e.diagnostic.file.empty(), "diagnostic has source file");
        require(e.diagnostic.line > 0, "diagnostic has one-based source line");
        require(e.diagnostic.json().find("\"code\":\"" + code + "\"") != std::string::npos,
                "diagnostic supports JSON");
    }
}
void script_failure(const fs::path &source, const std::string &script,
                    const std::string &expected) {
    Fixture f(source);
    write(f.root / "scripts/game.lua", script);
    const auto config = birch::load_game(f.root);
    try {
        birch::ScriptRuntime runtime(config);
        throw std::runtime_error("expected script failure " + expected);
    } catch (const birch::ScriptError &e) {
        require(std::string(e.what()).find(expected) != std::string::npos,
                "script error contains " + expected + ", got " + e.what());
    }
}
} // namespace
int main(int argc, char **argv) {
    try {
#ifdef BIRCH_SOURCE_DIR
        const fs::path source =
            argc > 1 ? fs::path(argv[1])
                     : birch::path_from_utf8(BIRCH_SOURCE_DIR) / "tests/fixtures/content";
#else
        const fs::path source = argc > 1 ? fs::path(argv[1]) : fs::path("tests/fixtures/content");
#endif
        const auto game = birch::load_game(source);
        require(game.id == (argc > 1 ? "birch:fabric" : "birch:fixture"), "package identity");
        require(game.fixed_hz == 120, "120 Hz fixed simulation");
        require(game.voxel_size == 1, "meter scale");
        require(game.checkpoints.size() == (argc > 1 ? 6U : 2U), "ordered checkpoints");
        require(game.materials.size() == 8, "eight authored materials");
        require(game.pickups.size() == (argc > 1 ? 7U : 2U), "prefab instances");
        require(game.motor.standing_height > 2 * game.motor.radius, "capsule relationship");
        require(game.spawn.y > game.kill_y, "spawn above death plane");
        require(game.entry_script.is_absolute(), "script resolves canonically");
        const auto explicit_file = birch::load_game(source / "game.yaml");
        require(explicit_file.id == game.id, "directory and file loading agree");
        invalid(source, "E_UNKNOWN", [](const auto &p) {
            replace(p / "game.yaml", "fixed_hz: 120", "fixed_hz: 120\n  fixed_hzz: 120");
        });
        invalid(source, "E_DUPLICATE", [](const auto &p) {
            replace(p / "game.yaml", "fixed_hz: 120", "fixed_hz: 120\n  fixed_hz: 120");
        });
        invalid(source, "E_REQUIRED",
                [](const auto &p) { replace(p / "game.yaml", "  fixed_hz: 120", "  {}"); });
        invalid(source, "E_RANGE", [](const auto &p) {
            replace(p / "game.yaml", "api_version: 1", "api_version: 2");
        });
        invalid(source, "E_RANGE",
                [](const auto &p) { replace(p / "game.yaml", "fixed_hz: 120", "fixed_hz: 0"); });
        invalid(source, "E_NUMBER",
                [](const auto &p) { replace(p / "game.yaml", "fov_deg: 78", "fov_deg: .nan"); });
        for (const std::string text : {"+78", " 78", "78 ", "78x", "1e", "1e+", "1e999", "1e-999",
                                       "nan", "inf", "0x1p2", "78,0", "."}) {
            invalid(source, "E_NUMBER", [&](const auto &p) {
                replace(p / "game.yaml", "fov_deg: 78", "fov_deg: \"" + text + "\"");
            });
        }
        for (const std::string text : {"78", "78.", "7.8e1", "7.8E+1", ".78e2", "780e-1"}) {
            Fixture f(source);
            replace(f.root / "game.yaml", "fov_deg: 78", "fov_deg: \"" + text + "\"");
            require(birch::load_game(f.root).camera.fov_deg == 78, "decimal grammar: " + text);
        }
        {
            struct CommaDecimal final : std::numpunct<char> {
                char do_decimal_point() const override {
                    return ',';
                }
            };
            struct LocaleGuard {
                std::locale saved = std::locale();
                LocaleGuard() {
                    std::locale::global(std::locale(std::locale::classic(), new CommaDecimal));
                }
                ~LocaleGuard() {
                    std::locale::global(saved);
                }
            } guard;
            require(birch::load_game(source).camera.follow_distance == 5.5F,
                    "numbers ignore the global decimal locale");
        }
        {
            Fixture f(source);
            const std::string unicode_script = "scripts/naïve_日本.lua";
            fs::rename(f.root / "scripts/game.lua", f.root / birch::path_from_utf8(unicode_script));
            replace(f.root / "game.yaml", "scripts/game.lua", unicode_script);
            const auto config = birch::load_game(f.root);
            require(birch::path_to_utf8(config.entry_script.filename()) == "naïve_日本.lua",
                    "YAML UTF-8 path round trip");
            birch::ScriptRuntime unicode_rules(config);
            require(!unicode_rules.snapshot().started,
                    "script loads through Unicode directory/file");
            write(config.entry_script, "return !");
            try {
                birch::ScriptRuntime broken(config);
                throw std::runtime_error("expected Unicode script diagnostic");
            } catch (const birch::ScriptError &e) {
                require(std::string(e.what()).find("naïve_日本.lua") != std::string::npos,
                        "script diagnostics preserve UTF-8");
            }
        }
        invalid(source, "E_INTEGER", [](const auto &p) {
            replace(p / "game.yaml", "fixed_hz: 120", "fixed_hz: 120.5");
        });
        invalid(source, "E_PATH", [](const auto &p) {
            replace(p / "game.yaml", "scripts/game.lua", "../outside.lua");
        });
        invalid(source, "E_IO", [](const auto &p) {
            replace(p / "game.yaml", "scripts/game.lua", "scripts/missing.lua");
        });
        invalid(source, "E_YAML_ANCHOR", [](const auto &p) {
            replace(p / "game.yaml", "fixed_hz: 120", "fixed_hz: &rate 120");
        });
        invalid(source, "E_YAML_TAG", [](const auto &p) {
            replace(p / "game.yaml", "fixed_hz: 120", "fixed_hz: !!int 120");
        });
        invalid(source, "E_YAML_DOCUMENT", [](const auto &p) {
            write(p / "game.yaml", read(p / "game.yaml") + "\n---\nfoo: 1\n");
        });
        invalid(source, "E_RELATION", [](const auto &p) {
            replace(p / "definitions/player_motor.yaml", "standing_height_m: 1.8",
                    "standing_height_m: 0.5");
        });
        invalid(source, "E_UNKNOWN", [](const auto &p) {
            replace(p / "definitions/player_motor.yaml", "acceleration_mps2: 38.0",
                    "accelaration_mps2: 38.0");
        });
        invalid(source, "E_RANGE", [](const auto &p) {
            replace(p / "definitions/player_motor.yaml", "gravity_mps2: 24.0", "gravity_mps2: -1");
        });
        invalid(source, "E_RANGE", [](const auto &p) {
            replace(p / "definitions/player_motor.yaml", "acceleration_mps2: 12.0",
                    "acceleration_mps2: 0");
        });
        invalid(source, "E_RANGE", [](const auto &p) {
            replace(p / "definitions/player_motor.yaml", "step_height_m: 0.35",
                    "step_height_m: 0.51");
        });
        invalid(source, "E_RANGE", [](const auto &p) {
            replace(p / "definitions/player_motor.yaml", "max_slope_deg: 45.0", "max_slope_deg: 0");
        });
        invalid(source, "E_MATERIAL_ORDER", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "id: 8, name: cream_shell",
                    "id: 9, name: cream_shell");
        });
        invalid(source, "E_MATERIAL_ORDER", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "id: 1, name: lagoon", "id: 9, name: lagoon");
        });
        invalid(source, "E_RESERVED_NAME", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "name: lagoon", "name: birch:air");
        });
        invalid(source, "E_RANGE", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "name: lagoon", "name: " + std::string(129, 'a'));
        });
        {
            Fixture f(source);
            replace(f.root / "maps/reef_run.yaml", "name: lagoon",
                    "name: " + std::string(128, 'a'));
            const auto boundary = birch::load_game(f.root);
            birch::MaterialRegistry native;
            for (const auto &material : boundary.materials) {
                const auto c = material.color;
                require(native.add({material.name, {c.x, c.y, c.z, 1}, true, true}) == material.id,
                        "validated material accepted by native registry, including 128-byte name");
            }
        }
        {
            Fixture f(source);
            replace(f.root / "definitions/player_motor.yaml", "step_height_m: 0.35",
                    "step_height_m: 0.5");
            replace(f.root / "definitions/player_motor.yaml", "acceleration_mps2: 12.0",
                    "acceleration_mps2: 0.001");
            replace(f.root / "definitions/player_motor.yaml", "max_slope_deg: 45.0",
                    "max_slope_deg: 0.1");
            const auto boundary = birch::load_game(f.root);
            require(boundary.motor.step_height == 0.5F && boundary.motor.air_acceleration > 0 &&
                        boundary.motor.max_slope_deg > 0,
                    "native-compatible motor boundaries accepted");
        }
        invalid(source, "E_BOUNDS", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "max: [28, -9, 92]", "max: [-29, -9, 92]");
        });
        invalid(source, "E_REFERENCE", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "material: 1}", "material: 99}");
        });
        invalid(source, "E_DUPLICATE_ID", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "id: 2, name: reef_turquoise",
                    "id: 1, name: reef_turquoise");
        });
        invalid(source, "E_REFERENCE", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "prefab: reef_pearl", "prefab: missing_pearl");
        });
        invalid(source, "E_ENUM", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "shape: sphere", "shape: torus");
        });
        invalid(source, "E_SPAWN_BLOCKED", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "spawn: [0.5, 1.0, 1.5]", "spawn: [0.5, 0.0, 1.5]");
        });
        invalid(source, "E_LIMIT", [](const auto &p) {
            replace(p / "maps/reef_run.yaml", "max: [28, -9, 92]", "max: [1024, 32, 1024]");
        });
        {
            Fixture f(source), other(source);
            fs::remove(f.root / "scripts/game.lua");
            std::error_code error;
            fs::create_symlink(other.root / "scripts/game.lua", f.root / "scripts/game.lua", error);
#ifdef _WIN32
            // Windows can require Developer Mode or a symlink privilege. This
            // optional fixture must not make ordinary non-admin builds fail.
            const bool unavailable = error.value() == 1314 || // ERROR_PRIVILEGE_NOT_HELD
                                     error == std::errc::permission_denied ||
                                     error == std::errc::operation_not_permitted;
#else
            const bool unavailable = false;
#endif
            if (unavailable) {
                std::cout << "SKIP: symlink escape fixture requires Windows symlink privilege\n";
            } else {
                if (error)
                    throw fs::filesystem_error("create symlink fixture", error);
                try {
                    (void)birch::load_game(f.root);
                    throw std::runtime_error("symlink escaped package");
                } catch (const birch::ContentError &e) {
                    require(e.diagnostic.code == "E_PATH", "symlink escape rejected");
                }
            }
        }
        birch::ScriptRuntime rules(game);
        require(!rules.snapshot().started, "run starts idle");
        require(rules.snapshot().elapsed == 0, "initial timer zero");
        rules.tick(1.0 / 120.0, false);
        require(rules.snapshot().elapsed == 0, "idle does not advance timer");
        rules.tick(1.0 / 120.0, true, 2, 1);
        require(rules.snapshot().started, "movement starts timer");
        require(rules.snapshot().checkpoint == 0, "out-of-order checkpoint ignored");
        require(rules.snapshot().score == 1 && rules.snapshot().collected[0],
                "Lua pickup score and collected state");
        rules.tick(1.0 / 120.0, true, 1, 1);
        require(rules.snapshot().checkpoint == 1, "first checkpoint accepted");
        require(rules.snapshot().score == 1, "pickup cannot score twice");
        const double before = rules.snapshot().elapsed;
        const auto respawn = rules.respawn();
        require(respawn == game.checkpoints[0].position, "respawn uses last checkpoint");
        require(rules.snapshot().elapsed == before, "respawn preserves timer");
        require(rules.snapshot().respawns == 1, "respawn count");
        rules.invalidate("orbit inspection");
        require(!rules.snapshot().valid, "inspection invalidates timed run");
        require(rules.snapshot().hud_status.find("TRAINING") != std::string::npos,
                "Lua reports training mode");
        for (std::size_t i = 2; i <= game.checkpoints.size(); ++i)
            rules.tick(1.0 / 120.0, true, i, 0);
        require(rules.snapshot().finished, "last ordered checkpoint finishes run");
        const auto finished = rules.snapshot().elapsed;
        rules.tick(1.0 / 120.0, true, 0, 2);
        require(rules.snapshot().elapsed == finished, "finish freezes timer");
        require(rules.snapshot().score == 1, "finish freezes score");
        rules.restart();
        require(rules.snapshot().valid && !rules.snapshot().started && !rules.snapshot().finished,
                "restart resets run flags");
        require(rules.snapshot().elapsed == 0 && rules.snapshot().score == 0 &&
                    rules.snapshot().checkpoint == 0,
                "restart resets rules");
        require(!rules.snapshot().collected[0], "restart restores pickups");
        require(rules.respawn() == game.spawn, "fresh run respawns at initial spawn");
        try {
            rules.tick(std::numeric_limits<double>::quiet_NaN(), true);
            throw std::runtime_error("accepted NaN dt");
        } catch (const birch::ScriptError &) {
            ++assertions;
        }
        try {
            rules.tick(0.01, true, 99, 0);
            throw std::runtime_error("accepted invalid trigger");
        } catch (const birch::ScriptError &) {
            ++assertions;
        }
        for (int i = 0; i < 20000; ++i)
            rules.tick(1.0 / 120.0, true);
        require(rules.memory_bytes() < 4 * 1024 * 1024, "long run stays inside allocation bound");
        script_failure(source, "while true do end", "E_SCRIPT_BUDGET");
        script_failure(source, "local huge = string.rep('x', 16000000)", "memory");
        script_failure(source, "return {}", "E_SCRIPT_CALLBACK");
        script_failure(source, "this is not lua", "E_SCRIPT_COMPILE");
        {
            Fixture f(source);
            write(f.root / "scripts/game.lua",
                  "assert(os == nil and io == nil and package == nil and debug == nil and "
                  "coroutine == nil)\nassert(load == nil and dofile == nil and require == nil and "
                  "pcall == nil)\n" +
                      read(f.root / "scripts/game.lua"));
            birch::ScriptRuntime safe(birch::load_game(f.root));
            require(!safe.snapshot().started, "unsafe libraries omitted");
        }
        {
            Fixture f(source);
            replace(f.root / "scripts/game.lua", "if state.finished then return end",
                    "while true do end");
            birch::ScriptRuntime broken(birch::load_game(f.root));
            try {
                broken.tick(0.01, true);
                throw std::runtime_error("callback escaped instruction budget");
            } catch (const birch::ScriptError &e) {
                require(std::string(e.what()).find("E_SCRIPT_BUDGET") != std::string::npos,
                        "callback instruction budget enforced");
            }
        }
        std::cout << "PASS content/script: " << assertions << " assertions\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL content/script: " << e.what() << '\n';
        return 1;
    }
}
