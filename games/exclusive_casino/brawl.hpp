#pragma once
#include "../dangerous_cavern/incoming_hit.hpp"
#include "floor.hpp"

namespace casino {
// Two guests at the panoramic windows. Combat owns its own entities and facts,
// so other visitors and the casino wallet are never eligible targets.
struct Brawl {
    static constexpr Vec3 date{-3.52F, 0, 10.35F}, home{-2.22F, 0, 10.35F};
    static constexpr unsigned stareLimit = 420, warningAt = 90;
    enum class State { idle, chase, windup, recover, returning };
    enum class End { none, won, lost, escaped };
    State state{};
    End outcome{};
    unsigned stare{}, timer{}, speech{}, swing{}, hit{}, clock{};
    Vec3 at = home, heading{0, 0, -1};
    float angle = .48F, stride{}, power{1};
    bool walking{}, left{};
    dangerous_cavern::IncomingHit incoming;
    explicit Brawl(birch::PhysicsWorld &physics);
    bool active() const {
        return state == State::chase || state == State::windup || state == State::recover;
    }
    bool visible() const {
        return active() || stare >= warningAt || speech;
    }
    float player_health() const;
    float rival_health() const;
    unsigned stamina() const;
    bool ready() const;
    bool inRange(Vec3 eye, Vec3 aim) const;
    Cue step(Vec3 feet, Vec3 eye, Vec3 aim, bool watching, Action action);

  private:
    birch::PhysicsWorld &world;
    birch::SolidBox woman, man;
    birch::EntityRegistry actors{2};
    birch::EntityHandle player, rival;
    birch::AbilityResource pool{};
    unsigned cooldown{};
    std::vector<birch::GameplayFact> facts;
    bool gaze(Vec3 eye, Vec3 aim) const;
    void move(Vec3 goal, Vec3 feet);
    void start(Vec3 feet);
    Cue finish(End end);
};
} // namespace casino
