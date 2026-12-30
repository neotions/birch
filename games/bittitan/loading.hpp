#pragma once
#include "arena.hpp"
#include "capture.hpp"
#include "controls.hpp"
#include "round_view.hpp"
#include <SDL3/SDL.h>
#include <future>

namespace bittitan {
// A dropped request owns no renderer or game pointers. Let its CPU work finish
// off-thread, then discard the result. Only the foreground request can publish.
class Loading {
  public:
    struct Cancelled {};
    Loading(birch::Renderer &renderer, Controls &controls)
        : renderer_(renderer), controls_(controls) {}

    template <class Build> auto prepare(Build build) {
        std::erase_if(jobs_, [](auto &job) {
            return job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
        });
        std::packaged_task<std::invoke_result_t<Build>()> task(std::move(build));
        auto result = task.get_future();
        jobs_.push_back(std::async(std::launch::async, std::move(task)));
        return result;
    }

    auto prepare_map(Arena::Layout layout) {
        return prepare([layout] { return std::make_unique<Arena>(layout); });
    }

    void show(std::string_view map, std::string_view status, std::optional<float> upload = {}) {
        draw_loading_screen(renderer_, map, status, float(SDL_GetTicks() % 1000000) * .001F,
                            upload);
    }

    template <class T>
    T await(std::future<T> pending, std::string_view map, std::string_view status,
            const std::function<void()> &poll = {}) {
        do {
            service(map, status, poll);
        } while (pending.wait_for(std::chrono::milliseconds(8)) != std::future_status::ready);
        return pending.get();
    }

    std::unique_ptr<Arena> finish(std::future<std::unique_ptr<Arena>> pending, std::string_view map,
                                  const std::function<void()> &poll = {}) {
        auto arena = await(std::move(pending), map, "Building the map", poll);
        // Only the sectioned arenas report progress. Count submitted vertices,
        // not elapsed time or estimated GPU completion.
        const auto total = arena->geometry().vertices.size();
        const auto upload = [&](size_t submitted) {
            service(map, "Uploading terrain", poll,
                    (arena->basin() || arena->olympus() || arena->first_light()) && total ? std::optional{float(submitted) / float(total)}
                                            : std::nullopt);
        };
        upload(0);
        auto last = SDL_GetTicks();
        upload_arena(renderer_, *arena, [&](size_t submitted) {
            if (submitted == total || SDL_GetTicks() - last >= 12) {
                upload(submitted);
                last = SDL_GetTicks();
            }
        });
        return arena;
    }

  private:
    void service(std::string_view map, std::string_view status, const std::function<void()> &poll,
                 std::optional<float> upload = {}) {
        auto &menu = controls_.menu;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                controls_.running = false;
            if (!controls_.running)
                throw Cancelled{};
            controls_.translate_menu(e);
            if (menu.confirming_exit()) {
                menu.exit_event(e, renderer_);
                if (menu.quit) {
                    controls_.running = false;
                    throw Cancelled{};
                }
                if (menu.request == PauseMenu::Request::leave) {
                    menu.request = PauseMenu::Request::none;
                    throw Cancelled{};
                }
            } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat &&
                       e.key.scancode == SDL_SCANCODE_ESCAPE) {
                // Cancelling a rotation would also disconnect an admitted pilot.
                if (!menu.online)
                    throw Cancelled{};
                menu.ask_leave();
            }
        }
        if (poll)
            poll();
        if (menu.confirming_exit()) {
            birch::DrawList ui;
            ui.backdrop = map_image(map);
            menu.draw_exit(ui, renderer_, true, controls_.usingPad);
            renderer_.draw({{0, 0, 0}, {0, 0, 1}, 78, 48}, {}, ui);
            return;
        }
        show(map, status, upload);
    }

    birch::Renderer &renderer_;
    Controls &controls_;
    std::vector<std::future<void>> jobs_;
};
} // namespace bittitan
