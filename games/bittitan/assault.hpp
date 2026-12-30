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
enum class Deployment { fixed, windScoop, freight, lastStand };
inline constexpr float gunshipScale = 2.35F, gunshipBlastRadius = 26.F;
inline constexpr float cannonLength = 10.5F;
inline constexpr int cannonReload = 3 * 60;
inline constexpr float cannonRadius = 16.F;
struct Target {
    Kind kind;
    int team, stage;
    Vec3 pos, half, home, aim;
    float hp;
    birch::EntityHandle entity;
    Deployment deployment = Deployment::fixed;
    int volleys{}, lastVolley = -100;
    int lastCannon = -cannonReload;
    // Both valleys run towards +Z. The chin guns traverse independently
    // from their pivots, with the same muzzle positions used for tracers.
    Vec3 pivot(float side) const {
        return pos + Vec3{side * 5.6F, -2.6F, 5.F} * gunshipScale;
    }
    Vec3 muzzle(float side) const {
        const auto joint = pivot(side);
        const auto dir = volleys ? birch::normalized(aim - joint) : Vec3{0, -.6F, .8F};
        return joint + dir * (10.F * gunshipScale);
    }
    Vec3 breech() const {
        return pos + Vec3{0, -10.F, -.5F} * gunshipScale;
    }
    Vec3 cannon() const {
        const auto dir = volleys ? birch::normalized(aim - breech()) : Vec3{0, -.6F, .8F};
        return breech() + dir * (cannonLength * gunshipScale);
    }
};
// The gallery foundations and overhead plumbing survive the pressure vessel.
struct TankSite {
    Vec3 pos;
    birch::DrawList shell;
};
struct Tank {
    static constexpr float health = 480.F, blastRadius = 75.F, blastDamage = 5200.F;
    static constexpr float blastScale = 6.F;
    static constexpr Vec3 half{5, 7, 5};
    const TankSite &site;
    birch::EntityHandle entity;
    std::unique_ptr<birch::SolidBox> solid;
    float hp = health;
};
struct Shot {
    Vec3 from, to;
    int tick, team;
    bool cannon{};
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
    bool deployed(const Target &target) const {
        switch (target.deployment) {
        case Deployment::windScoop:
            return stage == 0 && line == 0;
        case Deployment::freight:
            return battery();
        case Deployment::lastStand:
            return stage == 6;
        case Deployment::fixed:
            return true;
        }
        return false;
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
    std::vector<Tank> tanks;
    std::vector<Shot> shots;
    int pad(int team, int id) const;
    bool active(int floor) const;
    bool inside(Vec3 pos, int floor) const;
    int advance(const std::array<int, 6> &weight, bool present,
                std::array<int, 2> airLead = {-1, -1});
};
} // namespace bittitan::assault
