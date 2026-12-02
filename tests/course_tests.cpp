#include "../app/session.hpp"
#include "birch/path.hpp"
#include <iostream>
using namespace birch;
using birch::app::Session;
int main() {
    Session s(path_from_utf8(BIRCH_SOURCE_DIR) / "games/fabric");
    const Vec3 waypoints[] = {{.5, 0, 11.5},   {2.5, 0, 13},    {2.5, 0, 17},    {4.5, 0, 24.5},
                              {2.5, 0, 29.5},  {2.5, 0, 31},    {.5, 0, 36.5},   {-3.5, 0, 40.5},
                              {-3.5, 0, 44.5}, {-4.5, 0, 48.5}, {-3.5, 0, 55.5}, {.5, 0, 61.5},
                              {.5, 0, 74.5}};
    size_t next = 0, lastcp = 0;
    bool jumped1 = false, jumped2 = false;
    for (int t = 0; t < 120 * 50 && !s.script.snapshot().finished; ++t) {
        auto p = s.motor->position();
        auto delta = waypoints[next] - p;
        delta.y = 0;
        if (length(delta) < .45F && next + 1 < std::size(waypoints)) {
            ++next;
            delta = waypoints[next] - p;
            delta.y = 0;
        }
        bool jump = false;
        if (!jumped1 && p.z > 16.6 && s.motor->grounded()) {
            jump = true;
            jumped1 = true;
        }
        if (!jumped2 && p.z > 30.6 && s.motor->grounded()) {
            jump = true;
            jumped2 = true;
        }
        s.tick({normalized(delta), jump}, 1.0F / 120);
        if (s.script.snapshot().checkpoint != lastcp) {
            lastcp = s.script.snapshot().checkpoint;
            std::cout << "checkpoint=" << lastcp << " tick=" << t << " pos=" << p.x << "," << p.y
                      << "," << p.z << "\n";
        }
        if (t % 120 == 0)
            std::cout << "tick=" << t << " waypoint=" << next << " pos=" << p.x << "," << p.y << ","
                      << p.z << " respawns=" << s.script.snapshot().respawns << "\n";
    }
    auto state = s.script.snapshot();
    std::cout << "Finished=" << state.finished << " checkpoint=" << state.checkpoint
              << " time=" << state.elapsed << " score=" << state.score
              << " respawns=" << state.respawns << " valid=" << state.valid << "\n";
    if (!state.finished || state.respawns != 0 || state.checkpoint != 6 || !state.valid)
        return 1;
    s.reset(true);
    const auto restarted = s.script.snapshot();
    if (restarted.started || restarted.finished || restarted.elapsed != 0 ||
        restarted.checkpoint != 0 || restarted.score != 0 || !restarted.valid ||
        length(s.motor->velocity()) > .001F)
        return 2;
    for (int i = 0; i < 160; ++i)
        s.tick({{0, 0, 1}, false}, 1.0F / 120);
    if (s.script.snapshot().checkpoint != 1)
        return 3;
    const auto before = s.script.snapshot();
    if (!s.motor->teleport({35, -7, 35}))
        return 4;
    s.tick({}, 1.0F / 120);
    const auto after = s.script.snapshot();
    if (after.checkpoint != before.checkpoint || after.elapsed < before.elapsed ||
        after.respawns != 1 || length(s.motor->velocity()) > .001F ||
        length(s.motor->position() - s.config.checkpoints[0].position) > .01F)
        return 5;
    s.script.invalidate("integration pause");
    if (s.script.snapshot().valid)
        return 6;
    s.reset(true);
    if (!s.script.snapshot().valid || s.script.snapshot().respawns != 0)
        return 7;
    std::cout
        << "Course completion, death/checkpoint recovery, restart and timing validity passed\n";
    return 0;
}
