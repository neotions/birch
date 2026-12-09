#include "tideglass_atoll_play.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace birch_demo {
namespace {

using namespace birch;

constexpr float kTwoPi = 2.F * std::numbers::pi_v<float>;

WorldItemDefinition sunstone_torch_definition() {
    using Spec = ItemAttributeSpec;
    static const auto schema = ItemAttributeSchema::create({
        Spec::scalar(kSunstoneCharge, "tideglass:sunstone_charge", {0, 120000, 120000}, 3, true),
        Spec::scalar(kSunstoneDrainRate, "tideglass:sunstone_drain", {0, 10000, 25}, 3),
        Spec::boolean(kSunstoneLit, "tideglass:sunstone_lit", false),
        Spec::vector(kSunstoneTint, "tideglass:sunstone_tint", {1.90F, 1.38F, .68F}),
    });
    return {
        .id = std::string{kSunstoneTorchId},
        .name = std::string{kSunstoneTorchName},
        .schema = schema,
        .action = [](ItemInstanceAttributes &values, WorldItemAction) noexcept {
            const bool lit = values.base<bool>(kSunstoneLit).value_or(false);
            if (!lit && values.base<ItemScalar>(kSunstoneCharge).value_or(ItemScalar{}).raw <= 0)
                return false;
            return values.set(kSunstoneLit, !lit);
        },
        .tick = [](ItemInstanceAttributes &values,
                   ItemDrainAccumulator &drain) noexcept -> std::optional<ItemAttributeId> {
            if (values.effective<bool>(kSunstoneLit).value_or(false) &&
                values.drain(kSunstoneCharge, kSunstoneDrainRate, drain) ==
                    ItemDrainResult::depleted) {
                (void)values.set(kSunstoneLit, false);
                return kSunstoneCharge;
            }
            return {};
        },
        .stow = [](ItemInstanceAttributes &values) noexcept {
            (void)values.set(kSunstoneLit, false);
        },
        .emitter = SpotEmitter{.radius = 18.F,
                               .color = {1.90F, 1.38F, .68F},
                               .outerCos = .86F,
                               .innerCos = .96F,
                               .priority = 10},
        .light = [](const ItemInstanceAttributes &values, SpotEmitter emitter) noexcept {
            emitter.enabled =
                values.effective<bool>(kSunstoneLit).value_or(false) &&
                values.base<ItemScalar>(kSunstoneCharge).value_or(ItemScalar{}).raw > 0;
            emitter.color = values.effective<Vec3>(kSunstoneTint).value_or(emitter.color);
            return emitter;
        },
        .heldOriginOffset = {.12F, -.08F, .10F},
        .pickupHalf = {.16F, .26F, .16F},
        .pickupColor = {.96F, .70F, .25F, 1.F},
    };
}

} // namespace

TideglassGlider::TideglassGlider(WorldPlay &play)
    : current_{.position = parking_pose(), .heading = kTideglassGliderHeading},
      previous_(current_) {
    const auto carrier = play.spawn_passive_entity(current_.position);
    if (!carrier)
        throw std::logic_error("Could not create the Tideglass Glider");
    carrier_ = *carrier;
}

Vec3 TideglassGlider::seat(const State &state) noexcept {
    return state.position + flight_frame(state).transform(kSeatOffset);
}

TideglassGlider::Pose TideglassGlider::pose_from(const State &state) const noexcept {
    const auto frame = flight_frame(state);
    return {state.position, frame.forward, frame.right, frame.up,
            state.throttle, length(state.velocity), state.heading, state.grounded, blocked_};
}

TideglassGlider::Pose TideglassGlider::sample(float alpha) const noexcept {
    const float f = std::clamp(alpha, 0.F, 1.F);
    State s = current_;
    s.position = lerp(previous_.position, current_.position, f);
    s.velocity = lerp(previous_.velocity, current_.velocity, f);
    s.heading = previous_.heading + std::remainder(current_.heading - previous_.heading, kTwoPi) * f;
    s.pitch = std::lerp(previous_.pitch, current_.pitch, f);
    s.bank = std::lerp(previous_.bank, current_.bank, f);
    s.throttle = std::lerp(previous_.throttle, current_.throttle, f);
    return pose_from(s);
}

std::optional<float> TideglassGlider::boarding_ray(Vec3 eye, Vec3 aim) const noexcept {
    const auto frame = flight_frame(current_);
    const auto offset = eye - current_.position;
    const std::array origin{dot(offset, frame.right), dot(offset, frame.up),
                            dot(offset, frame.forward)};
    const std::array ray{dot(aim, frame.right), dot(aim, frame.up), dot(aim, frame.forward)};
    constexpr std::array lo{-.65F, -.48F, -.95F};
    constexpr std::array hi{.65F, .68F, 1.25F};
    float start = 0.F;
    float end = 3.5F;
    if (lengthSquared(aim) < .5F)
        return {};
    for (std::size_t axis = 0; axis < origin.size(); ++axis) {
        if (std::abs(ray[axis]) < 1.e-6F) {
            if (origin[axis] < lo[axis] || origin[axis] > hi[axis])
                return {};
            continue;
        }
        float entry = (lo[axis] - origin[axis]) / ray[axis];
        float exit = (hi[axis] - origin[axis]) / ray[axis];
        if (entry > exit)
            std::swap(entry, exit);
        start = std::max(start, entry);
        end = std::min(end, exit);
        if (start > end)
            return {};
    }
    return start;
}

bool TideglassGlider::terrain_ready(const WorldPlay &play, Vec3 from, Vec3 to, float halo) {
    const Vec3 low{std::min(from.x, to.x) - halo, std::min(from.y, to.y) - std::max(1.2F, halo),
                   std::min(from.z, to.z) - halo};
    const Vec3 high{std::max(from.x, to.x) + halo, std::max(from.y, to.y) + std::max(2.5F, halo),
                    std::max(from.z, to.z) + halo};
    if (!finite(low) || !finite(high))
        return false;
    const auto cell = [](Vec3 p) {
        return CellCoord{static_cast<std::int64_t>(std::floor(p.x / kWorldVoxelSize)),
                         static_cast<std::int64_t>(std::floor(p.y / kWorldVoxelSize)),
                         static_cast<std::int64_t>(std::floor(p.z / kWorldVoxelSize))};
    };
    const auto a = cell(low);
    const auto b = cell(high);
    const auto bounds = play.definition().bounds();
    if (!bounds.contains(a) || !bounds.contains(b))
        return false;
    const auto minimum = columnOf(a);
    const auto maximum = columnOf(b);
    for (auto z = minimum.z; z <= maximum.z; ++z)
        for (auto x = minimum.x; x <= maximum.x; ++x)
            if (!play.terrain().collision_ready({x, z}))
                return false;
    return true;
}

std::optional<float> TideglassGlider::ground_under_gear(const WorldPlay &play, const State &state,
                                                        float tolerance) {
    const auto frame = flight_frame(state);
    float lowest = state.position.y + 1.F;
    float highest = state.position.y - 1.F;
    float bodyY = state.position.y - 1.F;
    for (const auto local : kGearLocal) {
        const auto offset = frame.transform(local);
        const auto point = state.position + offset;
        const auto hit = play.swept_mount_sphere(point + Vec3{0.F, kWheelRadius + .20F, 0.F},
                                                 point - Vec3{0.F, tolerance + .02F, 0.F},
                                                 kWheelRadius);
        if (!hit || hit->normal.y < .78F)
            return {};
        const float surfaceY = hit->position.y;
        const float requiredBody = surfaceY - offset.y + kGearSkin;
        if (requiredBody > state.position.y + .22F)
            return {};
        lowest = std::min(lowest, surfaceY);
        highest = std::max(highest, surfaceY);
        bodyY = std::max(bodyY, requiredBody);
    }
    if (highest - lowest > .38F)
        return {};
    return bodyY;
}

std::optional<PhysicsRayHit> TideglassGlider::swept_hull(const WorldPlay &play, const State &from,
                                                         const State &to) {
    const auto a = flight_frame(from);
    const auto b = flight_frame(to);
    std::optional<PhysicsRayHit> earliest;
    for (const auto &probe : kHull) {
        const auto start = from.position + a.transform(probe.local);
        const auto end = to.position + b.transform(probe.local);
        if (const auto hit = play.swept_mount_sphere(start, end, probe.radius)) {
            if (!earliest || hit->fraction < earliest->fraction)
                earliest = hit;
        }
    }
    return earliest;
}

bool TideglassGlider::interact(WorldPlay &play, Vec3 eye, Vec3 aim) {
    if (riding(play)) {
        (void)dismount(play);
        return true;
    }
    if (!play.ready() || play.mounted_on() || !current_.grounded ||
        length(current_.velocity) > .45F || !finite(eye) || !finite(aim) ||
        lengthSquared(eye - current_.position) > 22.F)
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

bool TideglassGlider::dismount(WorldPlay &play) {
    if (!riding(play) || !current_.grounded || length(current_.velocity) > .55F)
        return false;
    const auto right = flight_frame(current_).right;
    for (const auto sign : {1.F, -1.F}) {
        const auto side = current_.position + right * (sign * 1.15F);
        if (!terrain_ready(play, current_.position, side, .4F))
            continue;
        const auto ground =
            play.mount_ground_ray(side + Vec3{0.F, .15F, 0.F}, {0.F, -1.6F, 0.F});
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

void TideglassGlider::step(WorldPlay &play, Input input) {
    previous_ = current_;
    if (!play.ready())
        return;
    if (!riding(play)) {
        // Return stranded glider to the Lighthouse cliff launch ramp if abandoned mid-air.
        if (!current_.grounded && play.try_reset_unoccupied_mount(carrier_, parking_pose())) {
            previous_ = current_ = {.position = parking_pose(),
                                    .heading = kTideglassGliderHeading};
            blocked_ = Blocked::none;
        }
        return;
    }

    input.power = std::isfinite(input.power) ? std::clamp(input.power, 0.F, 1.F) : 0.F;
    input.pitch = std::isfinite(input.pitch) ? std::clamp(input.pitch, -1.F, 1.F) : 0.F;
    if (current_.grounded && current_.throttle == 0.F && input.power == 0.F &&
        lengthSquared(current_.velocity) < 1.e-5F && std::abs(current_.pitch) < .001F)
        return;

    if (current_.grounded) {
        const auto speed = std::hypot(current_.velocity.x, current_.velocity.z);
        const auto takeoff = std::clamp((speed - 4.5F) / 3.5F, 0.F, 1.F);
        input.pitch += .58F * input.power * takeoff * takeoff * (3.F - 2.F * takeoff);
        input.brake = input.power == 0.F;
        if (input.brake && speed < .45F)
            input.pitch = 0.F;
    } else {
        input.pitch += .12F * current_.throttle;
    }

    auto next = step_flight_motion(current_, input, kTuning, kWorldFixedStep);
    // Keep glider safely above the turquoise lagoon surface so water landings settle cleanly.
    const float waterSurfaceY = static_cast<float>(kTideglassWaterLevel) * kWorldVoxelSize;
    if (next.position.y < waterSurfaceY + kBodyHeight + .15F) {
        next.position.y = waterSurfaceY + kBodyHeight + .15F;
        if (next.velocity.y < 0.F)
            next.velocity.y = 0.F;
    }

    if (!terrain_ready(play, current_.position, next.position, kHullExtent)) {
        blocked_ = Blocked::streaming;
        return;
    }

    if (next.velocity.y <= 0.F) {
        const auto gear = ground_under_gear(play, next, current_.grounded ? .14F : .03F);
        if (gear &&
            (current_.grounded ||
             (std::abs(next.bank) < .35F && std::abs(next.pitch) < .32F &&
              next.velocity.y >= -6.2F && length(next.velocity) <= 22.F))) {
            if (!current_.grounded) {
                next.pitch *= .65F;
                next.bank = 0.F;
                next.velocity *= .82F;
                if (const auto settled = ground_under_gear(play, next, .40F))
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

    if (const auto hit = swept_hull(play, current_, next)) {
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

TideglassAtollPlay::TideglassAtollPlay(WorldPlay &play) : glider_(play) {
    if (!play.register_world_item(sunstone_torch_definition()))
        throw std::logic_error("Could not register Sunstone Torch");
    const auto spawnedTorch = play.spawn_world_item(kSunstoneTorchId, kTideglassTorchPickup);
    if (!spawnedTorch)
        throw std::logic_error("Could not spawn Sunstone Torch on Harbor Pier");
    torch_ = *spawnedTorch;

    for (std::size_t i = 0; i < kTideglassBeacons.size(); ++i) {
        const auto handle = play.spawn_passive_entity(kTideglassBeacons[i].world_position());
        if (!handle)
            throw std::logic_error("Could not spawn Tideglass Signal Beacon entity");
        beaconEntities_[i] = *handle;
    }

    const auto obj = play.create_objective(
        "Ignite the 3 Signal Beacons", ObjectiveState::active,
        ObjectiveMarker{kTideglassTorchPickup, "Pick up Sunstone Torch"});
    if (!obj)
        throw std::logic_error("Could not create Tideglass Atoll objective");
    objective_ = *obj;
}

std::optional<ItemUseRequest> TideglassAtollPlay::torch_request(
    const WorldPlay &play) const noexcept {
    return play.world_item_request(kSunstoneTorchId);
}

bool TideglassAtollPlay::owns_torch(const WorldPlay &play) const noexcept {
    return play.owns_world_item(torch_);
}

bool TideglassAtollPlay::torch_lit(const WorldPlay &play) const noexcept {
    const auto *attrs = play.world_item_attributes(torch_);
    return attrs && owns_torch(play) &&
           attrs->effective<bool>(kSunstoneLit).value_or(false) &&
           attrs->base<ItemScalar>(kSunstoneCharge).value_or(ItemScalar{}).raw > 0;
}

std::size_t TideglassAtollPlay::lit_count() const noexcept {
    return static_cast<std::size_t>(std::ranges::count(beaconsLit_, true));
}

std::optional<std::size_t> TideglassAtollPlay::aimed_unlit_beacon(
    Vec3 eye, Vec3 aim, float maxDistance) const noexcept {
    if (!finite(eye) || !finite(aim) || lengthSquared(aim) < 1.e-6F)
        return {};
    const auto dir = normalized(aim);
    std::optional<std::size_t> best;
    float bestDistance2 = maxDistance * maxDistance;
    for (std::size_t i = 0; i < kTideglassBeacons.size(); ++i) {
        if (beaconsLit_[i])
            continue;
        const Vec3 target = kTideglassBeacons[i].world_position() + Vec3{0.F, .45F, 0.F};
        const Vec3 delta = target - eye;
        const float d2 = lengthSquared(delta);
        if (d2 > bestDistance2)
            continue;
        const float dist = std::sqrt(d2);
        const bool closeRange = dist <= 3.0F;
        const bool aimed = dist > 1.e-4F && dot(delta * (1.F / dist), dir) >= .70F;
        if (closeRange || aimed) {
            bestDistance2 = d2;
            best = i;
        }
    }
    return best;
}

bool TideglassAtollPlay::ignite_beacon(WorldPlay &play, std::size_t index) {
    if (index >= beaconsLit_.size() || beaconsLit_[index])
        return false;
    beaconsLit_[index] = true;
    if (all_beacons_lit()) {
        (void)play.set_objective_marker(objective_, std::nullopt);
        (void)play.set_objective_state(objective_, ObjectiveState::completed);
        markedBeacon_.reset();
    } else {
        sync_objective_marker(play);
    }
    return true;
}

void TideglassAtollPlay::sync_objective_marker(WorldPlay &play) {
    if (all_beacons_lit())
        return;
    if (!owns_torch(play)) {
        if (!markedTorch_) {
            (void)play.set_objective_marker(
                objective_, ObjectiveMarker{kTideglassTorchPickup, "Pick up Sunstone Torch"});
            markedTorch_ = true;
            markedBeacon_.reset();
        }
        return;
    }

    const Vec3 playerPos = play.position();
    std::optional<std::size_t> nearest;
    float bestDistance2 = 1.e12F;
    for (std::size_t i = 0; i < kTideglassBeacons.size(); ++i) {
        if (beaconsLit_[i])
            continue;
        const float d2 = lengthSquared(kTideglassBeacons[i].world_position() - playerPos);
        if (d2 < bestDistance2) {
            bestDistance2 = d2;
            nearest = i;
        }
    }
    if (nearest && (markedTorch_ || markedBeacon_ != nearest)) {
        const auto &spec = kTideglassBeacons[*nearest];
        (void)play.set_objective_marker(
            objective_, ObjectiveMarker{spec.world_position(), std::string{spec.marker}});
        markedTorch_ = false;
        markedBeacon_ = nearest;
    }
}

void TideglassAtollPlay::step(WorldPlay &play) {
    if (!play.ready() || play.player_dead())
        return;
    sync_objective_marker(play);
}

bool TideglassAtollPlay::interact(WorldPlay &play, Vec3 eye, Vec3 aim) {
    if (glider_.interact(play, eye, aim))
        return true;
    if (owns_torch(play) && play.equipped_world_item() == torch_) {
        if (const auto beacon = aimed_unlit_beacon(eye, aim, 5.5F)) {
            if (ignite_beacon(play, *beacon))
                return true;
        }
    }
    return false;
}

std::optional<ItemUseRequest> TideglassAtollPlay::primary_use(WorldPlay &play, Vec3 eye, Vec3 aim) {
    const auto req = torch_request(play);
    if (!req || play.equipped_world_item() != torch_)
        return {};
    if (const auto beacon = aimed_unlit_beacon(eye, aim, 6.5F)) {
        (void)ignite_beacon(play, *beacon);
        // If torch was unlit, return the toggle request so it ignites simultaneously;
        // if already lit, consume the click so igniting a beacon doesn't snuff the torch.
        return torch_lit(play) ? std::nullopt : req;
    }
    return req;
}

} // namespace birch_demo
