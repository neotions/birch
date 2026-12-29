#pragma once
#include "birch/entities.hpp"
#include "birch/physics.hpp"
#include "birch/render.hpp"
#include <array>
#include <string_view>
#include <vector>

namespace bittitan::assault {
using birch::Vec3;
struct Point {
    float x, z;
};
struct Feature {
    std::string_view name, kind;
    int floor;
    float y;
    int count;
    Point p[64];
    birch::Aabb bounds() const;
    Vec3 center() const;
};
std::span<const Feature> features();
const Feature &feature(std::string_view name);
float surface(float x, float z);
Vec3 center(int floor);
Vec3 spawn(int floor, int team);
enum class Part { lift, cage, returnCar, gate, shuttle, shutter, vent, cable };
struct Device {
    Part part;
    Vec3 start, end, size, pos;
    int until{}, delay{};
    std::unique_ptr<birch::SolidBox> solid;
};
enum class Kind { turret, gunship, core };
struct Target {
    Kind kind;
    int team, stage;
    Vec3 pos, half, home, aim;
    float hp;
    birch::EntityHandle entity;
};
struct Shot {
    Vec3 from, to;
    int tick, team;
};
struct Brain {
    int death{}, nextThink{}, target{}, acquired{}, lastSpawn{}, waypoint{};
    int lastSeen{}, bearingTick{}, nextMove{}, clearUntil{};
    Vec3 evade{}, sample{};
    Vec3 goal{}, aim{}, trackedVelocity{};
    bool firing{}, walkerTarget{};
};
struct Flow {
    int left{}, bottom{}, width{}, depth{};
    std::vector<int> next;
    void build(const birch::PhysicsWorld &world, int floor, Vec3 goal);
    Vec3 route(Vec3 goal);
    Vec3 steer(Vec3 feet, Vec3 goal) const;
};
struct MatchState {
    static constexpr int pilots = 12, gruntsPerTeam = 30;
    int respawn_delay(int team) const {
        return team ? (stage == 4 ? 630 : 300) : 195;
    }
    bool clear_drop(Vec3 at, float radius) const;
    std::array<Flow, 7> paths;
    Flow boarding, headExit;
    std::array<Flow, 6> lanes;
    std::array<Vec3, 6> laneGoals;
    // One shared route for each five-grunt fireteam on each side.
    std::array<Flow, 24> support;
    std::array<Vec3, 24> posts;
    int stageStart{};
    void deploy(int tick);

    // Number of approach positions before each existing permanent objective.
    static constexpr int approaches[] = {1, 2, 3, 0, 2, 2, 0};
    static constexpr int startTicks = 7 * 60 * 60, bonusTicks = 150 * 60;
    int stage{}, line{}, time = startTicks, breachTick = -1;
    bool forward() const {
        return line < approaches[stage];
    }
    bool paired() const {
        return stage == 2 && !forward();
    }
    bool battery() const {
        return stage == 2 && line >= 1;
    }
    const Feature &zone(int floor) const;
    Vec3 goal(int floor) const;
    Vec3 base(int floor, int team, int offset = 0) const;
    bool open{}, lower{}, upper{}, interact{}, autoplay{};
    int dock{};
    std::array<float, 6> progress{};
    std::array<Brain, 185> brains{};
    std::vector<Device> devices;
    std::vector<Target> targets;
    std::vector<Shot> shots;
    int pad(int team, int id) const;
    bool active(int floor) const;
    bool inside(Vec3 pos, int floor) const;
    int advance(const std::array<int, 6> &weight, bool present);
};
} // namespace bittitan::assault
