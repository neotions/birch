#include "birch/path.hpp"
#include "visuals.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <deque>
#include <iostream>
#include <stdexcept>

namespace johnmon {
namespace fs = std::filesystem;
Key command(SDL_Scancode code) {
    switch (code) {
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_W:
        return Key::up;
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_S:
        return Key::down;
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_A:
        return Key::left;
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_D:
        return Key::right;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_SPACE:
        return Key::confirm;
    case SDL_SCANCODE_ESCAPE:
        return Key::back;
    case SDL_SCANCODE_1:
        return Key::one;
    case SDL_SCANCODE_2:
        return Key::two;
    case SDL_SCANCODE_3:
        return Key::three;
    case SDL_SCANCODE_4:
        return Key::four;
    case SDL_SCANCODE_C:
        return Key::catchMon;
    case SDL_SCANCODE_R:
        return Key::run;
    case SDL_SCANCODE_P:
        return Key::party;
    case SDL_SCANCODE_G:
        return Key::guide;
    case SDL_SCANCODE_F5:
        return Key::save;
    case SDL_SCANCODE_F9:
        return Key::load;
    default:
        return Key::none;
    }
}
// Don't inherit OS repeat timing or carry a held walk into another room or menu.
class Input {
    std::deque<Key> queue;
    Key held = Key::none;
    int delay = 0;

  public:
    void event(const SDL_Event &e) {
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            held = Key::none;
            queue.clear();
        }
        if (e.type != SDL_EVENT_KEY_DOWN && e.type != SDL_EVENT_KEY_UP)
            return;
        const auto key = command(e.key.scancode);
        if (e.type == SDL_EVENT_KEY_UP) {
            if (held == key)
                held = Key::none;
            return;
        }
        if (e.key.repeat || key == Key::none || queue.size() >= 4)
            return;
        queue.push_back(key);
        if (key >= Key::up && key <= Key::right) {
            held = key;
            delay = 14;
        }
    }
    void step(Game &game) {
        const auto page = game.page();
        const auto area = game.state().pos.area;
        Key key = Key::none;
        if (!queue.empty()) {
            key = queue.front();
            queue.pop_front();
        } else if (page == Page::field && held != Key::none && --delay == 0) {
            key = held;
            delay = 8;
        }
        game.tick(key);
        if (page != game.page() || area != game.state().pos.area) {
            held = Key::none;
            queue.clear();
        }
    }
};
void play(birch::Renderer &renderer) {
    auto *path = SDL_GetPrefPath("Birch", "JohnMon");
    if (!path)
        throw std::runtime_error(SDL_GetError());
    auto file = birch::path_from_utf8(path) / "journey.sqlite";
    SDL_free(path);
    Game game(file, unsigned(SDL_GetTicksNS()));
    birch::DrawList ui;
    unsigned ticks = 0;
    Input input;
    constexpr Uint64 step = 1000000000 / 60;
    auto next = SDL_GetTicksNS();
    while (true) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT)
                return;
            input.event(event);
        }
        const auto now = SDL_GetTicksNS();
        if (now < next) {
            SDL_Delay(1);
            continue;
        }
        if (now - next > step * 5)
            next = now;
        while (next <= now) {
            input.step(game);
            ++ticks;
            next += step;
        }
        if (renderer.window())
            renderer.prepare_window_targets();
        draw(renderer, ui, game, ticks);
    }
}
// Replay mapped inputs against a fresh slot, never the player's preferences.
void playcheck(birch::Renderer &renderer, const fs::path &dir) {
    if (!fs::create_directories(dir))
        throw std::runtime_error("Use a new playcheck directory");
    const auto file = dir / "journey.sqlite";
    Game game(file, 1);
    birch::DrawList ui;
    unsigned ticks = 0;
    auto check = [](bool ok, const char *step) {
        if (!ok)
            throw std::runtime_error(step);
        std::cout << "PASS " << step << '\n';
    };
    auto frame = [&](const char *name = nullptr) {
        SDL_PumpEvents();
        if (renderer.window())
            renderer.prepare_window_targets();
        draw(renderer, ui, game, ticks);
        if (name)
            renderer.capture(dir / name);
    };
    Input input;
    auto send = [&](SDL_Scancode code, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = code;
        input.event(e);
    };
    auto press = [&](SDL_Scancode code, int count = 1) {
        while (count-- > 0) {
            send(code, true);
            send(code, false);
            input.step(game);
            ++ticks;
            frame();
        }
    };
    auto wait = [&](int duration = 70) {
        for (int i = 0; i < duration; ++i) {
            input.step(game);
            ++ticks;
            if (i % 5 == 0)
                frame();
        }
    };
    frame("opening.bmp");
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_LEFT);
    check(game.state().pos == Position{}, "home bed blocks movement");
    frame("home.bmp");
    send(SDL_SCANCODE_DOWN, true);
    wait(38);
    send(SDL_SCANCODE_DOWN, false);
    check(game.state().pos == Position{Area::town, 4, 5}, "held movement stops on changing rooms");
    press(SDL_SCANCODE_D, 6);
    check(game.state().pos == Position{Area::town, 10, 5}, "walk from home to lab");
    frame("town.bmp");
    press(SDL_SCANCODE_W, 3);
    press(SDL_SCANCODE_RETURN);
    check(game.page() == Page::choose, "talk to Rowan");
    frame("starters.bmp");
    press(SDL_SCANCODE_RETURN, 2);
    check(game.fight() && game.fight()->enemy.id == 4 && game.state().devices == 5,
          "Alex counters Emberfox; five devices");
    frame("rival.bmp");
    for (int i = 0; i < 3 && game.page() == Page::battle; ++i) {
        press(SDL_SCANCODE_2);
        wait();
    }
    check(game.state().cleared && game.state().team[0].level == 6, "win rival battle and level up");
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_DOWN, 3);
    press(SDL_SCANCODE_RIGHT, 6);
    press(SDL_SCANCODE_UP, 4);
    check(game.state().pos.area == Area::center &&
              game.state().team[0].hp == game.state().team[0].maxHp(),
          "Center heals party");
    press(SDL_SCANCODE_DOWN, 4);
    press(SDL_SCANCODE_RIGHT, 4);
    press(SDL_SCANCODE_LEFT);
    check(game.state().pos == Position{Area::town, 19, 6}, "return from Route 1");
    press(SDL_SCANCODE_RIGHT, 5);
    press(SDL_SCANCODE_UP, 2);
    frame("meadow.bmp");
    press(SDL_SCANCODE_UP);
    check(game.fight() && game.fight()->enemy.id == 19, "three grass steps start encounter");
    frame("wild.bmp");
    press(SDL_SCANCODE_2);
    wait(13);
    frame("attack.bmp");
    wait();
    press(SDL_SCANCODE_C);
    wait(18);
    frame("prism.bmp");
    wait();
    check(game.state().caught[19] && game.state().team.size() == 2 && game.state().devices == 4,
          "caught Puddlepop");
    frame("caught.bmp");
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_P);
    press(SDL_SCANCODE_DOWN);
    frame("party.bmp");
    press(SDL_SCANCODE_RETURN);
    press(SDL_SCANCODE_F5);
    const auto saved = encode(game.state());
    game = Game(file, 42);
    press(SDL_SCANCODE_F9);
    check(game.page() == Page::field && encode(game.state()) == saved &&
              game.state().team[0].id == 19,
          "fresh session reload including lead and progress");
    frame("reload.bmp");
    press(SDL_SCANCODE_G);
    frame("guide.bmp");
    check(game.page() == Page::guide && game.selection() == 18 && game.state().seen[4] &&
              !game.state().caught[4],
          "guide distinguishes rival from captures");
    for (int id = 1; id <= speciesCount; ++id) {
        ui.vertices.clear();
        // Inspect every individual plate through the same guide renderer.
        drawPlate(renderer, ui, id);
        renderer.capture(dir / (number(id) + ".bmp"));
    }
    std::cout << "Rendered 19 plates and opening route via " << renderer.driver() << '\n';
}
} // namespace johnmon
int main(int argc, char **argv) try {
    auto assets = birch::path_from_utf8(SDL_GetBasePath()) / "johnmon-assets";
    birch::Renderer renderer("JohnMon 0.1 - The Playable Beginning", assets, 1008, 648, false,
                             birch::Antialiasing::off);
    if (argc == 3 && std::string_view(argv[1]) == "--playcheck")
        johnmon::playcheck(renderer, birch::path_from_utf8(argv[2]));
    else if (argc == 3 && std::string_view(argv[1]) == "--capture") {
        birch::DrawList ui;
        johnmon::Game opening({}, 1);
        johnmon::draw(renderer, ui, opening, 0);
        renderer.capture(birch::path_from_utf8(argv[2]));
    } else if (argc == 1)
        johnmon::play(renderer);
    else
        throw std::runtime_error("Usage: johnmon [--playcheck NEW_DIRECTORY | --capture FILE.bmp]");
    return 0;
} catch (const std::exception &error) {
    std::cerr << "JohnMon: " << error.what() << '\n';
    return 1;
}
