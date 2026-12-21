#pragma once
#include "arena.hpp"
#include "capture.hpp"
#include "round_view.hpp"
#include <SDL3/SDL.h>
#include <future>

namespace bittitan {
// A dropped request owns no renderer or game pointers. Let its CPU work finish
// off-thread, then discard the result. Only the foreground request can publish.
class Loading {
  public:
    struct Cancelled {};
    explicit Loading(birch::Renderer &renderer, bool &running)
        : renderer_(renderer), running_(running) {}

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

    void show(std::string_view map, std::string_view status) {
        draw_loading_screen(renderer_, map, status, float(SDL_GetTicks() % 1000000) * .001F);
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
        const auto upload = [&] { service(map, "Uploading terrain", poll); };
        upload();
        auto last = SDL_GetTicks();
        upload_arena(renderer_, *arena, [&] {
            if (SDL_GetTicks() - last >= 12) {
                upload();
                last = SDL_GetTicks();
            }
        });
        return arena;
    }

  private:
    void service(std::string_view map, std::string_view status, const std::function<void()> &poll) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                running_ = false;
            if (!running_ ||
                (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) ||
                (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                 e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST))
                throw Cancelled{};
        }
        if (poll)
            poll();
        show(map, status);
    }

    birch::Renderer &renderer_;
    bool &running_;
    std::vector<std::future<void>> jobs_;
};
} // namespace bittitan
