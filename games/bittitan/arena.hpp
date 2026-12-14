#pragma once

#include "birch/physics.hpp"
#include "birch/render.hpp"

#include <memory>
#include <span>
#include <vector>

namespace bittitan {

class Arena {
  public:
    enum class Layout { missions, basin, basinHost };
    explicit Arena(Layout layout = Layout::missions);
    struct Section {
        size_t begin, count;
        birch::Vec3 center;
    };
    const auto &sections() const {
        return sections_;
    }
    static constexpr float extent = 4096.F / 6.F;
    static constexpr int grid = 9;
    static constexpr float spacing = 2 * extent / grid;
    static constexpr int steps = 28, intervals = grid * steps;
    static constexpr float cell = spacing / steps;
    float ground(float x, float z) const;
    static float wetness(float x, float z);
    bool basin() const {
        return basin_;
    }
    static birch::Vec3 outpost(int x, int z);
    static bool in_bounds(birch::Vec3 p, float margin) {
        return std::max(std::abs(p.x), std::abs(p.z)) < extent - margin;
    }
    ~Arena();
    Arena(const Arena &) = delete;
    Arena &operator=(const Arena &) = delete;

    birch::PhysicsWorld &physics() noexcept {
        return physics_;
    }
    const birch::PhysicsWorld &physics() const noexcept {
        return physics_;
    }
    const birch::DrawList &geometry(bool training = false) const noexcept {
        return training ? training_ : geometry_;
    }

    static birch::Vec3 player_spawn() noexcept {
        return {0, .12F, 12};
    }
    static constexpr std::array<float, 3> gateX{-8.F, 8.F, 0.F};
    static constexpr std::array<float, 3> checkpoints{-31.F, -76.F, -122.F};
    static constexpr std::array<std::string_view, 3> sectors{"Intake trench", "Rolling mill",
                                                             "Furnace head"};
    static std::span<const birch::Vec3> positions(int sector);
    static bool on_deck(birch::Vec3 feet, float radius) noexcept;
    void reset_gates();
    void lift_gate(int index);
    void draw_gates(birch::DrawList &draw) const;
    float gate_height(int index) const {
        return lifts_.at(index);
    }
    // Returns a straight, ground-level leg around the authored machinery to the target.
    birch::Vec3 next_waypoint(birch::Vec3 from, birch::Vec3 to) const;

  private:
    std::vector<float> heights_;
    std::vector<Section> sections_;
    bool basin_{};
    struct Navigation;
    birch::PhysicsWorld physics_;
    birch::DrawList geometry_, training_;
    std::vector<std::unique_ptr<birch::SolidBox>> solids_;
    std::unique_ptr<Navigation> navigation_;
    std::array<std::unique_ptr<birch::SolidBox>, 2> gates_;
    std::array<float, 2> lifts_{};
};

} // namespace bittitan
