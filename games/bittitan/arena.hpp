#pragma once
#include "assault.hpp"
#include "eden.hpp"
#include "fissure.hpp"
#include "heavenfall.hpp"
#include "uplink.hpp"

#include "birch/physics.hpp"
#include "birch/render.hpp"
#include "downtown.hpp"

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace bittitan {

class Arena {
  public:
    enum class Layout {
        title,
        training,
        fixture,
        basin,
        basinHost,
        downtown,
        downtownHost,
        mountain,
        mountainHost,
        roam,
        roamHost,
        eden,
        edenHost,
        edenRoam,
        edenRoamHost,
        fissure,
        fissureHost,
        heavenfall,
        heavenfallHost,
        range,
        olympus,
        assault,
        assaultView,
        olympusMatch,
        olympusHost,
        uplink,
        uplinkHost,
        superflat,
        firstLight
    };
    explicit Arena(Layout layout = Layout::fixture);
    Layout layout() const noexcept {
        return layout_;
    }
    struct Section {
        size_t begin, count;
        birch::Vec3 center;
        float halfSize;
    };
    // Flat facade lights have a normal. Bulbs face the viewer and can
    // illuminate nearby surfaces through Birch's world-space light slots.
    struct Lamp {
        enum class Kind { panel, window, bulb, street, beacon };
        birch::Vec3 center, normal;
        birch::Color color;
        float width, height, radius;
        Kind kind;
    };
    std::span<const Lamp> lamps() const {
        return lamps_;
    }
    enum class Landmark { building, rail, park, water, pier };
    struct Footprint {
        float x, z, width, depth;
        Landmark kind;
    };
    std::span<const Footprint> footprints() const {
        return footprints_;
    }
    const auto &sections() const {
        return sections_;
    }
    static constexpr float extent = 4096.F / 6.F;
    static constexpr int grid = 9;
    static constexpr float spacing = 2 * extent / grid;
    static constexpr int steps = 28, intervals = grid * steps;
    static constexpr float cell = spacing / steps;
    static std::string_view district(birch::Vec3 pos);
    static float downtown_ground(float x, float z) noexcept;
    // Throws if any Downtown facade board stands outside its wall-run collision hull.
    static void check_facade_skins();
    float ground(float x, float z) const;
    static float wetness(float x, float z);
    bool basin() const {
        return basin_;
    }
    static birch::Vec3 outpost(int x, int z);
    static bool in_bounds(birch::Vec3 p, float margin) {
        return std::max(std::abs(p.x), std::abs(p.z)) < extent - margin;
    }
    static constexpr float downtownExtent = city_layout::extent, rangeExtent = 395.F;
    bool downtown() const {
        return downtown_;
    }
    bool mountain() const {
        return mountain_;
    }
    bool domination() const {
        return layout_ == Layout::olympusMatch || layout_ == Layout::olympusHost || heavenfall() ||
               uplink() || fissure() || ((downtown_ || eden()) && !roam()) || mountain_;
    }
    bool uplink() const noexcept {
        return layout_ == Layout::uplink || layout_ == Layout::uplinkHost;
    }
    bool fissure() const {
        return layout_ == Layout::fissure || layout_ == Layout::fissureHost;
    }
    bool heavenfall() const {
        return layout_ == Layout::heavenfall || layout_ == Layout::heavenfallHost;
    }
    bool first_light() const noexcept {
        return layout_ == Layout::firstLight;
    }
    bool eden() const {
        return layout_ == Layout::eden || layout_ == Layout::edenHost ||
               layout_ == Layout::edenRoam || layout_ == Layout::edenRoamHost;
    }
    bool roam() const {
        if (layout_ == Layout::edenRoam || layout_ == Layout::edenRoamHost)
            return true;
        return layout_ == Layout::roam || layout_ == Layout::roamHost;
    }
    bool range() const {
        return range_;
    }
    bool superflat() const noexcept {
        return layout_ == Layout::superflat;
    }
    bool assault() const {
        return layout_ == Layout::assault || layout_ == Layout::assaultView;
    }
    bool olympus() const noexcept {
        return layout_ == Layout::olympus || layout_ == Layout::olympusMatch ||
               layout_ == Layout::olympusHost;
    }
    static constexpr float olympusExtent = 1024.F;
    static constexpr float olympusYaw = 0.F, olympusPitch = -.34F;
    static constexpr birch::Vec3 olympus_spawn() noexcept {
        return {0, 1110.12F, 0};
    }
    static float assault_east(float z) {
        return 305 + 120 * std::clamp((z - 551) / 64, 0.F, 1.F);
    }
    bool inside(birch::Vec3 p, float margin) const {
        if (assault())
            return p.z > -1255 + margin && p.z < 1005 - margin && p.x > -85 + margin &&
                   p.x < assault_east(p.z) - margin;
        if (olympus())
            return std::max(std::abs(p.x), std::abs(p.z)) < olympusExtent - margin;
        if (fissure())
            return fissure::in_bounds(p, margin, true);
        if (uplink())
            return std::abs(p.x) < uplink::halfLength - margin &&
                   std::abs(p.z) < uplink::halfWidth - margin;
        if (heavenfall() || first_light())
            return std::abs(p.x) < orbital::halfLength - margin &&
                   std::abs(p.z) < orbital::halfWidth - margin;
        return std::max(std::abs(p.x), std::abs(p.z)) < (eden()      ? eden::flightLimit
                                                         : downtown_ ? downtownExtent
                                                         : range_    ? rangeExtent
                                                                     : extent) -
                                                            margin;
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

    std::span<const assault::TankSite> crossing_tanks() const {
        return crossingTanks_;
    }

    static birch::Vec3 player_spawn() noexcept {
        return {0, .12F, 12};
    }
    static constexpr std::array<float, 3> gateX{-8.F, 8.F, 0.F};
    static constexpr std::array<float, 3> checkpoints{-31.F, -76.F, -122.F};
    static std::span<const birch::Vec3> positions(int sector);
    static bool on_deck(birch::Vec3 feet, float radius) noexcept;
    // Returns a straight, ground-level leg around the authored machinery to the target.
    birch::Vec3 next_waypoint(birch::Vec3 from, birch::Vec3 to) const;

  private:
    Layout layout_{Layout::fixture};
    bool downtown_{}, mountain_{}, range_{};
    void build_downtown(bool render);
    void build_city(bool render);
    void build_mountain(bool render);
    void build_heavenfall(bool render);
    void build_first_light();
    void build_uplink(bool render);
    void build_fissure(bool render);
    void build_eden(bool render);
    void build_range();
    void build_assault();
    void build_olympus();
    float olympus_height(float x, float z) const;
    float mountain_height(float x, float z) const;
    std::vector<float> heights_;
    std::vector<Section> sections_;
    std::vector<Footprint> footprints_;
    std::vector<Lamp> lamps_;
    std::vector<assault::TankSite> crossingTanks_;
    bool basin_{};
    struct Navigation;
    birch::PhysicsWorld physics_;
    birch::DrawList geometry_, training_;
    std::vector<std::unique_ptr<birch::SolidBox>> solids_;
    std::unique_ptr<Navigation> navigation_;
};

} // namespace bittitan
