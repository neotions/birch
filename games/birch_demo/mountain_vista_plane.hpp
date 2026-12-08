#pragma once

#include "birch/flight_motion.hpp"
#include "birch/world_play.hpp"
#include "mountain_vista_airfield_layout.hpp"
#include "mountain_vista_zipline_layout.hpp"

#include <array>
#include <stdexcept>

namespace birch_demo {

// Mountain Vista authors the airframe, tuning, and runway placement. The
// engine supplies the flight movement path, static queries, and actual seat.
class VistaPlane {
  public:
    using Input = birch::FlightControls;
    enum class Blocked { none, streaming, terrain, rider };
    struct Pose {
        birch::Vec3 position, forward, right, up;
        float throttle{}, speed{}, heading{};
        bool grounded{};
        Blocked blocked{};
    };

    static constexpr birch::CellCoord parking = vista_airfield::parkingFeet;
    static constexpr float bodyHeight = .77F;
    static constexpr birch::Vec3 seatOffset{0.F, .32F, .12F};

    // Readable and game-owned: the demo chooses a small, short-field plane.
    static constexpr birch::FlightTuning tuning{
        .powerResponse = 3.2F,
        .thrust = 6.8F, .gravity = 9.81F, .maxSpeed = 34.F,
        .pitchLimit = .33F, .groundPitchLimit = .16F, .bankLimit = .78F,
        .pitchResponse = 3.2F, .bankResponse = 3.3F, .stallPitchDrop = .19F, .stallRecoveryPitchLimit = 1.F,
        .liftScale = .083F, .liftAtZero = .39F, .liftSlope = 4.2F, .maxLiftCoefficient = 1.35F,
        .stallAngle = .27F, .detachedAngle = .53F, .stallLiftFactor = .27F,
        .parasiticDrag = .0125F, .inducedDrag = .006F, .stalledDrag = .034F, .sideDamping = 3.8F,
        .rollFriction = 1.1F, .brakeDeceleration = 5.6F, .taxiTurnRate = 1.25F, .taxiTurnSpeed = 7.5F,
        .coordinationSpeed = 12.F, .liftoffPitch = .052F,
        .yawRate = .68F, .yawBankAssist = .38F,
    };

    explicit VistaPlane(birch::WorldPlay &play)
        : current_{.position = parking_pose(), .heading = vista_airfield::parkingHeading}, previous_(current_) {
        const auto carrier = play.spawn_passive_entity(current_.position);
        if (!carrier)
            throw std::logic_error("Could not create the Mountain Vista plane");
        carrier_ = *carrier;
    }

    [[nodiscard]] static constexpr birch::Vec3 parking_pose() noexcept {
        return vista_zipline::world_position(parking) + birch::Vec3{0.F, bodyHeight + gearSkin, 0.F};
    }

    [[nodiscard]] birch::EntityHandle entity() const noexcept { return carrier_; }
    [[nodiscard]] bool riding(const birch::WorldPlay &play) const noexcept {
        return play.mounted_on() == carrier_;
    }

    // The interaction target moves with the seat, including after landing.
    // F still goes to normal world interaction when the plane was not aimed at.
    bool interact(birch::WorldPlay &play, birch::Vec3 eye, birch::Vec3 aim) {
        using namespace birch;
        if (riding(play)) {
            (void)dismount(play);
            return true;
        }
        if (!play.ready() || play.mounted_on() || !current_.grounded || length(current_.velocity) > .35F ||
            !finite(eye) || !finite(aim) || lengthSquared(eye - current_.position) > 20.F)
            return false;
        aim = normalized(aim);
        const auto distance = boarding_ray(eye, aim);
        if (!distance || !terrain_ready(play, eye, current_.position, .4F))
            return false;
        const auto obstruction = play.mount_ground_ray(eye, aim * *distance);
        if (obstruction && obstruction->fraction < .99F)
            return false;
        if (play.try_mount(carrier_, seat(current_)))
            blocked_ = Blocked::none;
        return true;
    }

    bool dismount(birch::WorldPlay &play) {
        using namespace birch;
        if (!riding(play) || !current_.grounded || length(current_.velocity) > .45F)
            return false;
        const auto right = flight_frame(current_).right;
        for (const auto sign : {1.F, -1.F}) {
            const auto side = current_.position + right * (sign * 1.20F);
            if (!terrain_ready(play, current_.position, side, .4F))
                continue;
            const auto ground = play.mount_ground_ray(side + Vec3{0.F, .10F, 0.F}, {0.F, -1.4F, 0.F});
            if (ground && ground->normal.y >= .70F &&
                play.try_dismount(carrier_, ground->position + Vec3{0.F, .035F, 0.F})) {
                current_.velocity = {};
                current_.throttle = 0.F;
                previous_ = current_;
                blocked_ = Blocked::none;
                return true;
            }
        }
        return false;
    }

    // Once before each WorldPlay fixed tick. WorldPlay remains the owner of
    // rider position; none of the flight proposal is published until accepted.
    void step(birch::WorldPlay &play, Input input) {
        using namespace birch;
        previous_ = current_;
        if (!play.ready())
            return;
        if (!riding(play)) {
            // A forced detach (for example, returning to spawn) must not
            // strand an unreachable plane in mid-air. Ordinary exits park it.
            if (!current_.grounded && play.try_reset_unoccupied_mount(carrier_, parking_pose())) {
                previous_ = current_ = {.position = parking_pose(), .heading = vista_airfield::parkingHeading};
                blocked_ = Blocked::none;
            }
            return;
        }
        input.power = std::isfinite(input.power) ? std::clamp(input.power, 0.F, 1.F) : 0.F;
        input.pitch = std::isfinite(input.pitch) ? std::clamp(input.pitch, -1.F, 1.F) : 0.F;
        if (current_.grounded && current_.throttle == 0.F && input.power == 0.F &&
            lengthSquared(current_.velocity) < 1.e-5F && std::abs(current_.pitch) < .001F)
            return;

        // This little bush plane can rotate on W alone. Downward mouse input
        // can hold it on the strip; power release only brakes on the ground.
        if (current_.grounded) {
            const auto speed = std::hypot(current_.velocity.x, current_.velocity.z);
            const auto takeoff = std::clamp((speed - 7.F) / 5.F, 0.F, 1.F);
            input.pitch += .65F * input.power * takeoff * takeoff * (3.F - 2.F * takeoff);
            input.brake = input.power == 0.F;
            if (input.brake && speed < .45F)
                input.pitch = 0.F;
        } else {
            input.pitch += .18F * current_.throttle;
        }
        auto next = step_flight_motion(current_, input, tuning, kWorldFixedStep);
        if (!terrain_ready(play, current_.position, next.position, hullExtent)) {
            // Don't put an impulse into a later tick when a column finally arrives.
            blocked_ = Blocked::streaming;
            return;
        }

        // The gear is tested independently of the body. A level surface can
        // catch firm approaches; side walls, steps, and unsupported wheels
        // can't snap the plane into a grounded state.
        if (next.velocity.y <= 0.F) {
            const auto gear = ground_under_gear(play, next, current_.grounded ? .13F : .025F);
            if (gear && (current_.grounded || (std::abs(next.bank) < .32F &&
                std::abs(next.pitch) < .30F && next.velocity.y >= -5.8F &&
                length(next.velocity) <= 24.F))) {
                if (!current_.grounded) {
                    next.pitch *= .68F;
                    next.bank = 0.F;
                    next.velocity *= .84F;
                    const auto settled = ground_under_gear(play, next, .42F);
                    if (settled)
                        next.position.y = *settled;
                    else
                        next.position.y = *gear;
                } else {
                    next.position.y = *gear;
                }
                next.velocity.y = 0.F;
                next.grounded = true;
            } else {
                next.grounded = false;
            }
        }

        const auto hit = swept_hull(play, current_, next);
        if (hit) {
            // Keep the last clear pose. Lose into-surface velocity instead of
            // bouncing through a hill; gravity and pilot input can recover.
            auto velocity = current_.velocity;
            const auto into = dot(velocity, hit->normal);
            if (into < 0.F)
                velocity -= hit->normal * into;
            current_.velocity = velocity * .25F;
            current_.throttle = next.throttle;
            blocked_ = Blocked::terrain;
            return;
        }
        if (!play.try_step_mount_pose(carrier_, next.position, seat(next))) {
            current_.velocity *= .35F;
            current_.throttle = next.throttle;
            blocked_ = Blocked::rider;
            return;
        }
        current_ = next;
        blocked_ = Blocked::none;
    }

    [[nodiscard]] Pose pose() const noexcept { return pose_from(current_); }
    [[nodiscard]] Pose previous_pose() const noexcept { return pose_from(previous_); }
    [[nodiscard]] Pose sample(float alpha) const noexcept {
        return pose_from(interpolate(previous_, current_, std::clamp(alpha, 0.F, 1.F)));
    }

  private:
    using State = birch::FlightState;
    struct Probe { birch::Vec3 local; float radius; };
    static constexpr float wheelRadius = .16F;
    static constexpr float gearSkin = .018F; // skin beyond the checked wheel leaves
    static constexpr float hullExtent = 3.25F;
    static constexpr float twoPi = 2.F * std::numbers::pi_v<float>;
    static constexpr std::array gearLocal{
        birch::Vec3{-.55F, -bodyHeight, -.23F},
        birch::Vec3{.55F, -bodyHeight, -.23F},
        birch::Vec3{0.F, -bodyHeight, 1.32F},
    };
    // Adjacent main wing probes overlap; don't just sweep the body center
    // and let a wingtip phase through a voxel at the edge of the screen.
    static constexpr std::array hull{
        Probe{{0.F, .01F, 1.62F}, .30F}, Probe{{0.F, .02F, 1.10F}, .38F},
        Probe{{0.F, .02F, .50F}, .42F}, Probe{{0.F, .04F, -.20F}, .42F},
        Probe{{0.F, .10F, -.84F}, .36F}, Probe{{0.F, .19F, -1.37F}, .31F},
        Probe{{0.F, .24F, -1.81F}, .28F}, Probe{{0.F, .35F, -2.10F}, .24F},
        Probe{{-.51F, .29F, -1.93F}, .23F}, Probe{{.51F, .29F, -1.93F}, .23F},
        Probe{{0.F, .70F, -2.04F}, .26F},
        Probe{{0.F, .79F, .16F}, .29F},
        Probe{{-.49F, .79F, .16F}, .29F}, Probe{{.49F, .79F, .16F}, .29F},
        Probe{{-.98F, .79F, .16F}, .29F}, Probe{{.98F, .79F, .16F}, .29F},
        Probe{{-1.47F, .79F, .16F}, .29F}, Probe{{1.47F, .79F, .16F}, .29F},
        Probe{{-1.96F, .79F, .16F}, .29F}, Probe{{1.96F, .79F, .16F}, .29F},
        Probe{{-2.43F, .79F, .16F}, .27F}, Probe{{2.43F, .79F, .16F}, .27F},
        Probe{{-2.74F, .79F, .16F}, .18F}, Probe{{2.74F, .79F, .16F}, .18F},
    };

    [[nodiscard]] static birch::Vec3 seat(const State &state) noexcept {
        return state.position + birch::flight_frame(state).transform(seatOffset);
    }

    [[nodiscard]] Pose pose_from(const State &state) const noexcept {
        const auto frame = birch::flight_frame(state);
        return {state.position, frame.forward, frame.right, frame.up, state.throttle,
                birch::length(state.velocity), state.heading, state.grounded, blocked_};
    }

    [[nodiscard]] static State interpolate(const State &a, const State &b, float fraction) noexcept {
        State pose = b;
        pose.position = birch::lerp(a.position, b.position, fraction);
        pose.velocity = birch::lerp(a.velocity, b.velocity, fraction);
        pose.heading = a.heading + std::remainder(b.heading - a.heading, twoPi) * fraction;
        pose.pitch = std::lerp(a.pitch, b.pitch, fraction);
        pose.bank = std::lerp(a.bank, b.bank, fraction);
        pose.throttle = std::lerp(a.throttle, b.throttle, fraction);
        return pose;
    }

    [[nodiscard]] std::optional<float> boarding_ray(birch::Vec3 eye, birch::Vec3 aim) const noexcept {
        using namespace birch;
        const auto frame = flight_frame(current_);
        const auto offset = eye - current_.position;
        // Slab test against the cabin/fuselage, not a huge box over the wings.
        const std::array origin{dot(offset, frame.right), dot(offset, frame.up), dot(offset, frame.forward)};
        const std::array ray{dot(aim, frame.right), dot(aim, frame.up), dot(aim, frame.forward)};
        constexpr std::array lo{-.46F, -.45F, -.83F};
        constexpr std::array hi{.46F, .76F, 1.60F};
        float start = 0.F, end = 3.15F;
        if (lengthSquared(aim) < .5F)
            return {};
        for (std::size_t axis = 0; axis < origin.size(); ++axis) {
            if (std::abs(ray[axis]) < 1.e-6F) {
                if (origin[axis] < lo[axis] || origin[axis] > hi[axis])
                    return {};
                continue;
            }
            auto entry = (lo[axis] - origin[axis]) / ray[axis];
            auto exit = (hi[axis] - origin[axis]) / ray[axis];
            if (entry > exit)
                std::swap(entry, exit);
            start = std::max(start, entry);
            end = std::min(end, exit);
            if (start > end)
                return {};
        }
        return start;
    }

    [[nodiscard]] static bool terrain_ready(const birch::WorldPlay &play,
                                             birch::Vec3 from, birch::Vec3 to, float halo) {
        using namespace birch;
        // One conservative footprint covers the full swept craft, including
        // rotational substeps, even when its extremities span several columns.
        const Vec3 low{std::min(from.x, to.x) - halo, std::min(from.y, to.y) - std::max(1.2F, halo),
                       std::min(from.z, to.z) - halo};
        const Vec3 high{std::max(from.x, to.x) + halo, std::max(from.y, to.y) + std::max(2.7F, halo),
                        std::max(from.z, to.z) + halo};
        const auto cell = [](Vec3 p) {
            return CellCoord{static_cast<std::int64_t>(std::floor(p.x / kWorldVoxelSize)),
                             static_cast<std::int64_t>(std::floor(p.y / kWorldVoxelSize)),
                             static_cast<std::int64_t>(std::floor(p.z / kWorldVoxelSize))};
        };
        if (!finite(low) || !finite(high))
            return false;
        const auto a = cell(low), b = cell(high);
        const auto bounds = play.definition().bounds();
        if (!bounds.contains(a) || !bounds.contains(b))
            return false;
        const auto minimum = columnOf(a), maximum = columnOf(b);
        for (auto z = minimum.z; z <= maximum.z; ++z)
            for (auto x = minimum.x; x <= maximum.x; ++x)
                if (!play.terrain().collision_ready({x, z}))
                    return false;
        return true;
    }

    [[nodiscard]] static std::optional<float> ground_under_gear(const birch::WorldPlay &play,
                                                               const State &state, float tolerance) {
        using namespace birch;
        const auto frame = flight_frame(state);
        float lowest = state.position.y + 1.F, highest = state.position.y - 1.F;
        float bodyY = state.position.y - 1.F;
        for (const auto local : gearLocal) {
            const auto offset = frame.transform(local);
            const auto point = state.position + offset;
            const auto hit = play.mount_ground_ray(point + Vec3{0.F, .48F, 0.F}, {0.F, -.96F, 0.F});
            if (!hit || hit->normal.y < .72F)
                return {};
            lowest = std::min(lowest, hit->position.y);
            highest = std::max(highest, hit->position.y);
            bodyY = std::max(bodyY, hit->position.y - offset.y + gearSkin + wheelRadius * (1.F - frame.up.y));
        }
        if (highest - lowest > .16F || bodyY < state.position.y - tolerance || bodyY > state.position.y + .25F)
            return {};
        return bodyY;
    }

    [[nodiscard]] static std::optional<birch::PhysicsRayHit> swept_hull(
        const birch::WorldPlay &play, const State &from, const State &to) {
        using namespace birch;
        const auto angle = std::abs(std::remainder(to.heading - from.heading, twoPi)) +
                           std::abs(to.pitch - from.pitch) + std::abs(to.bank - from.bank);
        const auto steps = std::clamp(static_cast<int>(std::ceil(angle / .027F)), 1, 32);
        auto before = from;
        auto frameBefore = flight_frame(before);
        // Arc sagitta at the wingtip for each chord is under .1 mm. Include
        // a 1 mm allowance so arcs don't slip through a geometry corner.
        for (int substep = 1; substep <= steps; ++substep) {
            const auto after = interpolate(from, to, static_cast<float>(substep) / static_cast<float>(steps));
            const auto frameAfter = flight_frame(after);
            std::optional<PhysicsRayHit> nearest;
            const auto sweep = [&](Vec3 local, float radius) {
                const auto begin = before.position + frameBefore.transform(local);
                const auto end = after.position + frameAfter.transform(local);
                if (lengthSquared(end - begin) < 1.e-10F)
                    return;
                const auto hit = play.swept_mount_sphere(begin, end, radius + .001F);
                if (hit && (!nearest || hit->fraction < nearest->fraction))
                    nearest = hit;
            };
            for (const auto &probe : hull)
                sweep(probe.local, probe.radius);
            // Rolling contacts keep the bottom of these spheres at gearSkin
            // above support, but wheel clearance still matters at voxel steps.
            for (const auto gear : gearLocal)
                sweep(gear + Vec3{0.F, wheelRadius, 0.F}, wheelRadius);
            if (nearest)
                return nearest;
            before = after;
            frameBefore = frameAfter;
        }
        return {};
    }

    birch::EntityHandle carrier_;
    State current_, previous_;
    Blocked blocked_{};
};

} // namespace birch_demo
