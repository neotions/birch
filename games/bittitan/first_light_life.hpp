#pragma once

#include "birch/entities.hpp"
#include "first_light_delivery.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace bittitan {

// These passengers have spatial identities but deliberately never enter a weapon query,
// a hit volume, or a roster. Leaving the camera frustum has no effect on their journey.
struct StationLife {
    using Vec3 = birch::Vec3;
    struct Pose {
        Vec3 origin;
        float roll;
        Vec3 point(Vec3 local) const {
            const float c = std::cos(roll), s = std::sin(roll);
            return origin + Vec3{local.x * c - local.y * s, local.x * s + local.y * c, local.z};
        }
    };
    static Pose car(float trainX, int strike) {
        // The bogies clear the platform before the leading end bites into the street.
        const float t = std::clamp(float(strike - 30) / 90.F, 0.F, 1.F);
        return {{std::lerp(trainX, -24.F, t), 10 + t * (22 - 26.85F * t), 52 - 22 * t * (2 - t)},
                .523598776F * t * t * t};
    }

    enum class Route { cabin, platform, bridge, freight };
    struct Visitor {
        birch::EntityHandle id;
        Vec3 feet{}, goal{};
        Route route{};
        int serial{}, wait{}, flinch{};
        float yaw{}, pace{}, gait{}, lane{}, seat{}, crouch{};
        bool medic{}, marshal{}, safe{}, returning{};
        float bridge_lane() const {
            return std::copysign(1.18F + 2.12F * std::abs(lane), lane);
        }
    };
    static constexpr int count = 108;
    std::array<Visitor, count> people{};
    std::array<delivery::Courier, delivery::lanes.size()> couriers{};
    birch::EntityRegistry passengers{count + delivery::lanes.size()};
    bool eastOpen{true}, westOpen{true};

    // A short at the west airlock closes that route to passengers. Its beacon and
    // path selection both follow the supply recovering, even with the east exit closed.
    float shortCircuit{};
    bool west_clear() const {
        return westOpen && shortCircuit < .47F;
    }

    void reset() {
        eastOpen = westOpen = true;
        shortCircuit = 0;
        lastTrainX = 88;
        for (size_t i = 0; i < couriers.size(); ++i) {
            auto &c = couriers[i];
            passengers.destroy(c.id);
            c = {};
            c.phase = delivery::lanes[i].offset - 1;
            c.update(delivery::lanes[i], false);
            c.id = passengers.spawn({c.position});
        }
        for (int i = 0; i < count; ++i) {
            auto &p = people[i];
            passengers.destroy(p.id);
            p = {};
            p.serial = i;
            p.lane = float((i * 17) % 23 - 11) / 11.F;
            p.gait = float(i) * 1.3F;
            p.returning = i % 2 == 0;
            p.yaw = float(i % 9) * .71F;
            if (i < 8) {
                p.route = Route::cabin;
                p.feet = {88 + (i % 2 ? -1 : 1) * (3.28F + float(i / 4) * 2.76F), 10,
                          52 + (i % 4 < 2 ? 1 : -1) * 1.42F};
                p.yaw = i % 4 < 2 ? 0.F : 3.14159F;
                p.seat = 1;
            } else if (i < 48) {
                p.route = Route::platform;
                p.marshal = i == 8;
                p.medic = i == 9 || i == 10;
                p.feet = p.marshal ? Vec3{-2.4F, 10, 46.5F}
                                   : Vec3{float(i * 47 % 59) - 26.F, 10, 43 + p.lane * 5.3F};
                p.wait = i * 37 % 425;
                if (p.marshal)
                    p.yaw = 3.14159F;
            } else if (i < 78) {
                p.route = Route::bridge;
                p.feet = {p.bridge_lane(), 10, 33.F - float(i - 48) * 1.53F};
                p.medic = i == 71;
            } else {
                p.route = Route::freight;
                p.feet = {1.6F + float(i - 78) * 2.1F, 0, -54 + p.lane * 3.5F};
                p.medic = i == 86 || i == 103;
            }
            p.goal = p.feet;
            p.id = passengers.spawn({p.feet});
        }
    }

    void alarm(Vec3 position) {
        for (auto &p : people)
            if (!p.safe && birch::lengthSquared(p.feet - position) < 64)
                p.flinch = std::max(p.flinch, 14 + p.serial % 30);
    }

    void step(int tick, int strike, float trainX, std::optional<Vec3> observer = {}) {
        for (size_t i = 0; i < couriers.size(); ++i) {
            auto &c = couriers[i];
            c.update(delivery::lanes[i], strike >= 30);
            passengers.setPosition(c.id, c.position);
        }
        shortCircuit = std::clamp(std::min(float(strike - 36) / 36.F, float(720 - strike) / 60.F), 0.F, 1.F);
        for (auto &p : people) {
            if (p.safe)
                continue;
            if (p.route == Route::cabin) {
                const float x = (p.serial % 2 ? -1.F : 1.F) * (3.28F + float(p.serial / 4) * 2.76F);
                const float side = p.serial % 4 < 2 ? 1.F : -1.F;
                const int depart = 354 + 13 * (p.serial / 2);
                p.seat = std::clamp(float(depart - tick) / 28.F, 0.F, 1.F);
                if (tick <= depart) {
                    p.feet = {trainX + x, 10, 52 + side * 1.42F};
                    passengers.setPosition(p.id, p.feet);
                    continue;
                }
                if (p.feet.z < 49.35F) {
                    p.route = Route::platform;
                    p.returning = p.feet.x < trainX;
                } else
                    p.feet.x += trainX - lastTrainX;
            }
            const auto distance = std::max(0.F, p.feet.z - 15);
            const int shock = 30 + int(distance * .29F);
            if (strike == shock)
                p.flinch = p.medic ? 9 : 12 + p.serial * 13 % 51;
            if (p.flinch > 0)
                --p.flinch;
            const bool panic = strike >= shock;
            const bool cover = p.flinch > 0;
            p.crouch += .19F * (float(cover) - p.crouch);
            const float speed = choose_route(p, tick, trainX, panic);
            walk(p, cover ? 0.F : speed);
            if (observer)
                give_way(p, *observer, trainX);
            passengers.setPosition(p.id, p.feet);
        }
        lastTrainX = trainX;
    }

  private:
    float lastTrainX{88};

    // Visitors yield laterally even while waiting, without changing the pilot's
    // velocity or allowing a sidestep to take them through the carriage wall.
    static void give_way(Visitor &p, Vec3 pilot, float trainX) {
        const Vec3 delta = p.feet - pilot;
        const float r2 = birch::lengthSquared(delta);
        if (r2 >= 3.24F)
            return;
        const float step = std::min(.09F, (3.24F - r2) * .045F);
        if (p.route == Route::freight) {
            p.feet.z = std::clamp(p.feet.z + std::copysign(step, delta.z), -58.F, -50.F);
        } else if (p.route == Route::cabin) {
            const float x = p.feet.x - trainX;
            if (std::abs(x) < 1.4F)
                p.feet.x = trainX + std::copysign(std::min(1.4F, std::abs(x) + step), x);
        } else {
            p.feet.x += std::copysign(step, delta.x);
            if (p.route == Route::bridge && p.feet.z > -28)
                p.feet.x = std::clamp(p.feet.x, -3.6F, 3.6F);
        }
    }

    float choose_route(Visitor &p, int tick, float trainX, bool panic) const {
        const float lane = p.lane;
        const float speed = (panic ? 4.8F : 1.48F) * (.84F + float(p.serial * 7 % 19) * .018F);
        const auto at = p.feet;
        if (p.route == Route::cabin) {
            const float side = p.serial % 2 ? -1.F : 1.F;
            // Feed the two edges of the door one pair at a time. The centre
            // stays clear for a pilot already standing at the threshold.
            const int pair = p.serial / 2;
            const int waiting = std::max(0, pair - std::max(0, tick - 517) / 17);
            const bool open = tick >= 517 && !waiting && std::abs(at.x - trainX) < 1.45F;
            p.goal = {trainX + side * (1.23F + .87F * float(waiting)), 10, open ? 47.F : 51.95F};
            return open ? 3.3F : 2.6F;
        }
        if (!panic) {
            if (p.marshal || p.wait > 0) {
                if (p.wait > 0)
                    --p.wait;
                return 0;
            }
            switch (p.route) {
            case Route::platform:
                p.goal = {p.returning ? -25.F : 30.F, 10, 43 + lane * 5.1F};
                break;
            case Route::bridge:
                p.goal = {p.bridge_lane(), 10, p.returning ? -12.F : 33.F};
                break;
            default:
                p.goal = {p.returning ? 2.F : 64.F, 0, -54 + lane * 3.4F};
            }
            if (birch::lengthSquared(at - p.goal) < .25F) {
                p.returning = !p.returning;
                p.wait = 43 + (p.serial * 13 % 128);
            }
            return speed;
        }
        if (p.route == Route::bridge) {
            if (p.medic || p.marshal) {
                p.goal = {p.marshal ? -3.1F : 3.1F, 10, p.marshal ? 22.F : -10.F};
                return speed;
            }
            if (at.z > 37)
                p.route = Route::platform;
            else if (at.z < -50.5F)
                p.route = Route::freight;
            else {
                // Converge on the transfer landing before picking the ramp
                // on this side of the lift. Both lead to the refuge below.
                const float rampX = std::copysign(9.05F + 1.61F * std::abs(lane), p.bridge_lane());
                if (at.z > -30.5F)
                    p.goal = {p.bridge_lane(), 10, at.z > 7 ? 39.F : -32.F};
                else if (at.z > -35 && std::abs(at.x) < 8.45F)
                    p.goal = {rampX, 6, -32};
                else
                    p.goal = {rampX, 0, -54};
                return speed;
            }
        }
        if (p.route == Route::platform) {
            if (p.marshal && std::abs(at.x) < 3 && at.z < 37) {
                p.route = Route::bridge;
                return speed;
            }
            if (p.marshal || p.medic) {
                p.goal =
                    p.marshal ? Vec3{-2.7F, 10, 30} : Vec3{p.serial == 9 ? -24.F : -14.F, 10, 38};
                return speed;
            }
            if (!eastOpen && !west_clear())
                return 0;
            const bool west = west_clear() && (at.x < 3 || !eastOpen);
            const float door = west ? -30.F : 36.F;
            // Don't cut the corner of the airlock when changing to the other exit.
            const float z = 43 + lane * 1.72F;
            const bool aligned = std::abs(at.z - 43) < 1.86F;
            p.goal = {door + (west ? -1 : 1) * (aligned ? 6.F : -2.F), 10, z};
            p.safe = at.x < -35 || at.x > 41;
        } else {
            p.goal = p.medic ? Vec3{p.serial == 86 ? 19.F : 39.F, 0, -50.35F}
                             : Vec3{-28, 0, -54 + lane * 2.68F};
            p.safe = at.x < -27;
        }
        return speed;
    }

    void walk(Visitor &p, float speed) const {
        Vec3 d = p.goal - p.feet;
        d.y = 0;
        const float distance = std::sqrt(birch::lengthSquared(d));
        if (speed == 0 || distance < .14F) {
            p.pace *= .78F;
            return;
        }
        d /= distance;
        // Light personal-space steering lets opposing traffic split around the medics.
        for (const auto &other : people) {
            if (&other == &p || other.safe)
                continue;
            const auto delta = p.feet - other.feet;
            const float r2 = birch::lengthSquared(delta);
            if (r2 < .69F && r2 > .0001F) {
                const float r = std::sqrt(r2);
                d += delta * ((.83F - r) * 2.2F / r);
            }
        }
        d.y = 0;
        const float turn = std::atan2(d.x, -d.z);
        p.yaw += std::clamp(std::remainder(turn - p.yaw, 6.283185F), -.19F, .19F);
        const float advance = std::min(distance, speed / 60.F);
        p.feet += d * (advance / std::max(1.F, std::sqrt(birch::lengthSquared(d))));
        if (p.route == Route::bridge) {
            if (p.feet.z > -28)
                p.feet.x = std::clamp(p.feet.x, -3.6F, 3.6F);
            if (p.feet.z < -35)
                p.feet.x =
                    std::copysign(std::clamp(std::abs(p.feet.x), 7.57F, 12.43F), p.bridge_lane());
            p.feet.y = 4 * std::clamp((p.feet.z + 28) / 14.F, 0.F, 1.F) +
                       6 * std::clamp((p.feet.z + 50) / 14.F, 0.F, 1.F);
        }
        p.pace += .24F * (speed - p.pace);
        p.gait += advance * (p.pace < 2.4F ? 4.9F : 3.F);
    }
};
} // namespace bittitan
