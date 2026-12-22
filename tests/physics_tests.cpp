#include "birch/content.hpp"
#include "birch/physics.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using namespace birch;
constexpr float tick = 1.0F / 120.0F;
void require(bool pass, const std::string &message) {
    if (!pass)
        throw std::runtime_error(message);
}
void near(float actual, float expected, float tolerance, const std::string &message) {
    require(std::abs(actual - expected) <= tolerance, message +
                                                          ": actual=" + std::to_string(actual) +
                                                          " expected=" + std::to_string(expected));
}
void quad(SectionMesh &mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal) {
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    for (Vec3 p : {a, b, c, d})
        mesh.vertices.push_back({p, normal, {}, 1});
    for (auto index : {0U, 1U, 2U, 0U, 2U, 3U})
        mesh.indices.push_back(base + index);
    for (Vec3 p : {a, b, c, d})
        mesh.collisionVertices.push_back(p);
    for (auto index : {0U, 1U, 2U, 0U, 2U, 3U})
        mesh.collisionIndices.push_back(base + index);
}
SectionMesh box(Vec3 low, Vec3 high, SectionCoord section = {}) {
    SectionMesh mesh;
    mesh.section = section;
    mesh.revision = 1;
    const float x = low.x, y = low.y, z = low.z;
    const float X = high.x, Y = high.y, Z = high.z;
    quad(mesh, {x, Y, z}, {x, Y, Z}, {X, Y, Z}, {X, Y, z}, {0, 1, 0});
    quad(mesh, {x, y, z}, {X, y, z}, {X, y, Z}, {x, y, Z}, {0, -1, 0});
    quad(mesh, {x, y, z}, {x, y, Z}, {x, Y, Z}, {x, Y, z}, {-1, 0, 0});
    quad(mesh, {X, y, z}, {X, Y, z}, {X, Y, Z}, {X, y, Z}, {1, 0, 0});
    quad(mesh, {x, y, z}, {x, Y, z}, {X, Y, z}, {X, y, z}, {0, 0, -1});
    quad(mesh, {x, y, Z}, {X, y, Z}, {X, Y, Z}, {x, Y, Z}, {0, 0, 1});
    return mesh;
}
SectionMesh ramp(float run, float rise, SectionCoord section) {
    SectionMesh mesh;
    mesh.section = section;
    mesh.revision = 1;
    quad(mesh, {0, 0, -3}, {0, 0, 3}, {run, rise, 3}, {run, rise, -3}, normalized({-rise, run, 0}));
    quad(mesh, {0, -1, -3}, {run, -1, -3}, {run, -1, 3}, {0, -1, 3}, {0, -1, 0});
    quad(mesh, {0, -1, -3}, {0, -1, 3}, {0, 0, 3}, {0, 0, -3}, {-1, 0, 0});
    quad(mesh, {run, -1, -3}, {run, rise, -3}, {run, rise, 3}, {run, -1, 3}, {1, 0, 0});
    quad(mesh, {0, -1, -3}, {0, 0, -3}, {run, rise, -3}, {run, -1, -3}, {0, 0, -1});
    quad(mesh, {0, -1, 3}, {run, -1, 3}, {run, rise, 3}, {0, 0, 3}, {0, 0, 1});
    return mesh;
}
void floor(PhysicsWorld &world) {
    world.set_section_mesh(box({-64, -1, -16}, {64, 0, 16}));
}
void advance(CharacterMotor &motor, int count, MotorInput input = {}) {
    for (int i = 0; i < count; ++i)
        motor.fixed_step(input);
}
void floor_acceleration_braking() {
    PhysicsWorld world;
    floor(world);
    CharacterMotor motor(world, {}, {0, 4, 0});
    advance(motor, 240);
    near(motor.position().y, 0, 0.04F, "capsule settles on floor");
    require(motor.grounded(), "capsule is grounded after falling");
    advance(motor, 120, {{1, 0, 0}, false});
    require(motor.position().x > 6.0F, "ground acceleration reaches useful speed");
    near(motor.velocity().x, 7.0F, 0.05F, "ground maximum speed");
    advance(motor, 120);
    near(motor.velocity().x, 0, 0.01F, "braking stops motion");
    require(motor.teleport({0, 0, 0}), "restart destination accepts floor contact");
    require(motor.velocity() == Vec3{}, "restart clears velocity");
}
void local_gravity() {
    PhysicsWorld world;
    floor(world);
    CharacterMotor first(world, {}, {0, 0, 0}), second(world, {}, {5, 0, 0});
    constexpr float dt = 1.F / 120;
    MotorMedium lighter;
    lighter.gravity_scale = .8F;
    first.fixed_step({{}, true}, dt, {}, lighter);
    second.fixed_step({{}, true});
    auto previous = first.velocity().y;
    auto reference = second.velocity().y;
    first.fixed_step({}, dt, {}, lighter);
    second.fixed_step({});
    const float delta = reference - second.velocity().y;
    near(previous - first.velocity().y, .8F * delta, .001F, "local gravity affects one actor");
    previous = first.velocity().y;
    first.fixed_step({});
    near(previous - first.velocity().y, delta, .001F,
         "crossing keeps momentum and restores gravity");
}
void jump_and_buffer() {
    PhysicsWorld world;
    floor(world);
    CharacterMotor motor(world, {}, {0, 0, 0});
    motor.fixed_step({{}, true});
    require(motor.velocity().y > 7.0F && !motor.grounded(), "jump launches immediately");
    float apex = motor.position().y;
    for (int i = 0; i < 150; ++i) {
        motor.fixed_step({{}, i == 15}); // A second air press must not double-jump.
        apex = std::max(apex, motor.position().y);
    }
    near(apex, 1.3F, 0.08F,
         "jump height derives from configured gravity; air presses cannot double-jump");
    require(motor.grounded(), "jump lands");
    require(motor.teleport({0, 0.10F, 0}), "buffer test start");
    motor.fixed_step({{}, true});
    bool launched = false;
    for (int i = 0; i < 30; ++i) {
        motor.fixed_step({});
        if (motor.velocity().y > 5.0F)
            launched = true;
    }
    require(launched, "jump press before landing is buffered");
}
void seams_wall_and_stairs() {
    PhysicsWorld world;
    world.set_section_mesh(box({-24, -1, -8}, {0, 0, 8}, {-1, 0, 0}));
    world.set_section_mesh(box({0, -1, -8}, {24, 0, 8}, {0, 0, 0}));
    CharacterMotor motor(world, {}, {-4, 0, 0});
    advance(motor, 180, {{1, 0, 0}, false});
    require(motor.position().x > 5.0F, "character traverses section seam");
    near(motor.position().y, 0, 0.04F, "seam does not lift or drop character");

    world.set_section_mesh(box({9, 0, -3}, {10, 3, 3}, {1, 0, 0}));
    advance(motor, 180, {{1, 0, 0}, false});
    require(motor.position().x <= 8.67F, "wall blocks capsule radius");
    const auto before = motor.position();
    require(!motor.teleport({9.5F, 0, 0}), "teleport inside a wall rejected");
    require(motor.position() == before, "blocked teleport preserves position");

    world.remove_section({1, 0, 0});
    world.set_section_mesh(box({3, 0, -3}, {8, 0.25F, 3}, {1, 0, 0}));
    require(motor.teleport({0, 0, 0}), "reset for step");
    advance(motor, 96, {{1, 0, 0}, false});
    require(motor.position().x > 4.0F,
            "small step is climbable x=" + std::to_string(motor.position().x) +
                " y=" + std::to_string(motor.position().y));
    near(motor.position().y, 0.25F, 0.05F, "small step has correct height");
    world.remove_section({1, 0, 0});
    world.set_section_mesh(box({3, 0, -3}, {8, 1, 3}, {1, 0, 0}));
    require(motor.teleport({0, 0, 0}), "reset for meter block");
    advance(motor, 180, {{1, 0, 0}, false});
    require(motor.position().x <= 2.67F && motor.position().y < 0.10F,
            "one-meter block is not silently auto-stepped");
    motor.fixed_step({{1, 0, 0}, true});
    advance(motor, 55, {{1, 0, 0}, false});
    require(motor.position().x > 3.2F && motor.position().y > 0.95F,
            "one-meter block can be deliberately jumped onto x=" +
                std::to_string(motor.position().x) + " y=" + std::to_string(motor.position().y) +
                " vy=" + std::to_string(motor.velocity().y));
}
void swim_bank_clearance() {
    PhysicsWorld world;
    world.set_section_mesh(box({0, -2, -8}, {8, 1, 8}));
    MotorConfig config;
    config.flat_foot = true;
    config.step_height = .42F;
    const auto approach = [&](float reach, MotorMovementGuard guard = {}) {
        CharacterMotor motor(world, config, {-1, 0, 0});
        for (int i = 0; i < 150; ++i) {
            const auto start = motor.position();
            MotorMedium medium;
            if (start.y < .3F) {
                medium.speed_scale = .56F;
                medium.vertical_target = 0.F;
            }
            if (start.y < .94F)
                medium.bank_reach = std::max(0.F, reach - start.y);
            motor.fixed_step({.direction = {1, 0, .5F}}, tick, guard, medium);
            require(motor.position().y - start.y < .09F, "bank exit skips collision steps");
            require(motor.position().y < 1.15F, "bank exit overshoots the landing");
        }
        return motor.position();
    };
    near(approach(0.F).y, 0, .01F, "no bank impulse by default");
    near(approach(.8F).y, 0, .01F, "high wall stays out of reach");
    const MotorMovementGuard guard{nullptr, [](void *, Vec3, Vec3 to, float) {
                                      return to.x < 0.F;
                                  }};
    near(approach(1.2F, guard).y, 0, .01F, "bank beyond loaded terrain");
    world.set_section_mesh(box({-2, 2.2F, -8}, {4, 3, 8}, {1, 0, 0}));
    near(approach(1.2F).y, 0, .01F, "low roof over swimmer");
    world.remove_section({1, 0, 0});
    const auto feet = approach(1.2F);
    require(feet.x > 0 && feet.z > 0, "diagonal swim crosses a reachable bank");
    near(feet.y, 1, .04F, "diagonal swimmer lands on bank");
}
void oblique_world_step() {
    PhysicsWorld world;
    floor(world);
    const SectionCoord ledge{1, 0, 0};
    world.set_section_mesh(box({3, 0, -6}, {12, 1.F / 3.F, 6}, ledge));
    MotorConfig config;
    config.flat_foot = true;
    config.step_height = .42F;
    CharacterMotor motor(world, config, {0, 0, -2});
    const auto direction = normalized(Vec3{1, 0, .5F});
    for (int i = 0; i < 110; ++i) {
        const auto start = motor.position();
        motor.fixed_step({direction, false});
        if (i >= 30) {
            const float forward = dot(motor.position() - start, direction);
            require(forward > .040F && forward < .080F,
                    "oblique one-voxel step interrupts walking pace: " + std::to_string(forward));
        }
    }
    near(motor.position().y, 1.F / 3.F, .04F, "oblique walk reaches the tread");
    const SectionCoord beam{2, 0, 0};
    world.set_section_mesh(box({2, 2.F, -6}, {5, 2.3F, 6}, beam));
    require(motor.teleport({0, 0, 0}), "reset under the beam");
    advance(motor, 100, {{1, 0, 0}, false, true});
    require(motor.position().x < 3 && motor.position().y < .05F,
            "a low beam blocks a one-voxel climb");
    world.remove_section(beam);
    advance(motor, 35, {{1, 0, 0}, false});
    require(motor.position().x > 3 && motor.position().y > .30F,
            "the same held input crosses once the beam is gone");
    world.remove_section(ledge);
    world.set_section_mesh(box({3, 0, -6}, {12, 2.F / 3.F, 6}, ledge));
    require(motor.teleport({0, 0, 0}), "reset for two-voxel ledge");
    advance(motor, 100, {{1, 0, 0}, false});
    require(motor.position().x < 3 && motor.position().y < .05F, "two voxels still require a jump");
}

void slope_limits() {
    PhysicsWorld world;
    floor(world);
    world.set_section_mesh(ramp(6, 2, {1, 0, 0}));
    CharacterMotor motor(world, {}, {-2, 0, 0});
    advance(motor, 120, {{1, 0, 0}, false});
    require(motor.position().x > 3 && motor.position().y > 1,
            "walkable slope permits upward movement");
    world.remove_section({1, 0, 0});
    world.set_section_mesh(ramp(3, 6, {1, 0, 0}));
    require(motor.teleport({-2, 0, 0}), "reset for steep slope");
    advance(motor, 180, {{1, 0, 0}, false});
    require(motor.position().x < 0.5F && motor.position().y < 0.5F,
            "slope above configured angle blocks climbing");
}
void ceiling_and_camera() {
    PhysicsWorld world;
    floor(world);
    world.set_section_mesh(box({-2, 2.4F, -2}, {2, 3.4F, 2}, {0, 1, 0}));
    CharacterMotor motor(world, {}, {0, 0, 0});
    motor.fixed_step({{}, true});
    float apex = 0;
    for (int i = 0; i < 120; ++i) {
        motor.fixed_step({});
        apex = std::max(apex, motor.position().y);
    }
    require(apex < 0.63F && motor.grounded(),
            "ceiling collision cancels upward velocity and lands");
    world.set_section_mesh(box({3, 0, -4}, {4, 6, 4}, {1, 0, 0}));
    const Vec3 safe = world.camera_sweep({0, 1.5F, 0}, {6, 1.5F, 0}, 0.25F);
    require(safe.x > 2.5F && safe.x < 2.76F,
            "camera sphere stops before wall with radius clearance");
    const Vec3 unobstructed = world.camera_sweep({0, 1.5F, 0}, {-6, 1.5F, 0});
    near(unobstructed.x, -6, 0.001F, "camera gets full distance when unobstructed");
    const auto hit = world.raycast({0, 1.5F, 0}, {6, 0, 0});
    require(hit.has_value(), "native ray hits wall");
    near(hit->position.x, 3, 0.001F, "native ray reports surface");
    near(hit->normal.x, -1, 0.001F, "native ray reports outward normal");
}
void sphere_sweep_reports_blocking_geometry() {
    PhysicsWorld world;
    floor(world);
    const auto ground = world.sweep_sphere({0,1,.7F}, {0,-1,.7F}, .25F);
    require(ground.has_value(), "sphere sweeps against a voxel collider");
    near(ground->fraction, .375F, .002F, "fraction measures center travel");
    near(ground->position.y, 0, .002F, "hit point lies on collider surface");
    require(ground->normal.y > .99F, "support reports an upward outward normal");

    require(world.set_section_mesh(box({2,0,-2}, {3,3,2}, {1,0,0})),
            "wall fixture is separate from the floor collider");
    const auto sweep = world.sweep_sphere({0,.249F,.7F}, {4,.249F,.7F}, .25F);
    require(sweep && sweep->normal.x < -.99F,
            "a shallow starting support contact does not mask a later wall hit");
    near(sweep->fraction, .4375F, .002F, "wall stops the leading edge of the sphere");
    require(!world.sweep_sphere({0,.249F,.7F}, {0,1,.7F}, .25F),
            "a shallow starting support contact allows separation");
    const auto inward = world.sweep_sphere({0,.249F,.7F}, {0,-1,.7F}, .25F);
    require(inward && inward->fraction <= 1.e-5F && inward->normal.y > .99F,
            "a shallow starting support contact blocks motion farther into the floor");
    const auto overlap = world.sweep_sphere({0,.22F,.7F}, {0,1,.7F}, .25F);
    require(overlap && overlap->fraction <= 1.e-5F,
            "a deeper starting overlap is not suppressed by the approach filter");
}

void coyote_and_revision() {
    PhysicsWorld world;
    auto ledge = box({-8, -1, -8}, {0, 0, 8});
    world.set_section_mesh(ledge);
    CharacterMotor motor(world, {}, {-2, 0, 0});
    bool left_floor = false;
    for (int i = 0; i < 120; ++i) {
        motor.fixed_step({{1, 0, 0}, false});
        if (!motor.grounded()) {
            left_floor = true;
            break;
        }
    }
    require(left_floor, "coyote test leaves ledge");
    advance(motor, 2, {{1, 0, 0}, false});
    motor.fixed_step({{1, 0, 0}, true});
    require(motor.velocity().y > 7, "coyote jump succeeds shortly after leaving ground");
    require(motor.teleport({-2, 0, 0}), "reset for expired coyote window");
    for (int i = 0; i < 120; ++i) {
        motor.fixed_step({{1, 0, 0}, false});
        if (!motor.grounded())
            break;
    }
    advance(motor, 20, {{1, 0, 0}, false});
    motor.fixed_step({{1, 0, 0}, true});
    require(motor.velocity().y < 0, "coyote jump expires instead of granting midair jumps");
    auto replacement = box({-8, -1, -8}, {0, 1, 8});
    replacement.revision = 2;
    require(world.set_section_mesh(replacement), "new collider revision is accepted");
    require(!world.set_section_mesh(ledge), "stale collider revision is rejected");
    auto hit = world.raycast({-2, 4, 0}, {0, -8, 0});
    require(hit.has_value(), "replacement ray hits");
    near(hit->position.y, 1, 0.001F, "ray sees same committed replacement terrain");
    const auto before = motor.position();
    require(!motor.teleport({-2, -0.8F, 0}), "enclosed or overlapping terrain spawn rejected");
    require(motor.position() == before, "invalid teleport is atomic");
}
Vec3 render_rate_run(double render_dt) {
    PhysicsWorld world;
    floor(world);
    CharacterMotor motor(world, {}, {0, 0, 0});
    double accumulator = 0;
    int ticks = 0;
    while (ticks < 480) {
        accumulator += render_dt;
        while (accumulator + 1.0e-12 >= 1.0 / 120.0 && ticks < 480) {
            MotorInput input{{ticks < 300 ? 1.0F : 0.0F, 0, 0}, ticks == 60 || ticks == 200};
            motor.fixed_step(input, tick);
            accumulator -= 1.0 / 120.0;
            ++ticks;
        }
    }
    return motor.position();
}
void voxel_collision_materials_and_edits() {
    auto materials = MaterialRegistry::defaults();
    const auto decoration = materials.add({"test:decoration", {}, false, true});
    const auto invisible = materials.add({"test:invisible_wall", {}, true, false});
    World voxels(materials);
    std::vector<VoxelEdit> edits;
    for (int x = -20; x <= 40; ++x)
        for (int z = -3; z <= 3; ++z)
            edits.push_back({{x, -1, z}, 1, {}});
    require(voxels.edit(edits).ok, "voxel test floor commit");
    PhysicsWorld physics;
    for (const auto &[key, mesh] : voxels.meshes()) {
        (void)key;
        physics.set_section_mesh(mesh);
    }
    CharacterMotor motor(physics, {}, {-4, 0, 0});
    advance(motor, 660, {{1, 0, 0}, false});
    require(motor.position().x > 32 && motor.grounded(),
            "actual voxel meshes cross zero/16/32 section and chunk seams");
    near(motor.position().y, 0, 0.04F, "actual voxel section seams remain level");
    edits.clear();
    for (int y = 0; y < 4; ++y)
        for (int z = -2; z <= 2; ++z) {
            edits.push_back({{2, y, z}, decoration, {}});
            edits.push_back({{3, y, z}, invisible, {}});
        }
    auto result = voxels.edit(edits);
    require(result.ok, "mixed solidity edit commit");
    for (const auto key : result.rebuiltSections) {
        if (const auto *mesh = voxels.mesh(key))
            physics.set_section_mesh(*mesh);
        else
            physics.remove_section(key);
    }
    require(motor.teleport({0, 0, 0}), "mixed materials reset");
    advance(motor, 120, {{1, 0, 0}, false});
    require(motor.position().x > 2.5F && motor.position().x < 2.67F,
            "visible decoration is traversable and invisible solid wall still blocks");
    for (auto &edit : edits)
        edit.material = 0;
    result = voxels.edit(edits);
    require(result.ok, "wall removal commits");
    for (const auto key : result.rebuiltSections) {
        if (const auto *mesh = voxels.mesh(key))
            physics.set_section_mesh(*mesh);
        else
            physics.remove_section(key);
    }
    advance(motor, 120, {{1, 0, 0}, false});
    require(motor.position().x > 8, "removed collision section no longer blocks motion");
}
void slide_off_ledge() {
    PhysicsWorld world;
    require(world.set_section_mesh(box({-5, -1, -3}, {0, 0, 3})), "slide ledge");
    require(world.set_section_mesh(box({0, -1, -3}, {5, -.38F, 3}, {1, 0, 0})), "lower floor");
    CharacterMotor motor(world, MotorConfig{}, {-1, 0, 0}, SlideConfig{});
    motor.add_impulse({22, 0, 0});
    bool leftFloor = false;
    for (int i = 0; i < 7; ++i) {
        motor.fixed_step({.slide_pressed = i == 0}, 1.F / 60.F, {},
                         {.catch_slide = true, .slide_acceleration = 0.F});
        leftFloor |= !motor.grounded();
    }
    require(leftFloor && !motor.sliding(), "slide followed a ledge onto a lower floor");
}

void downhill_slide() {
    constexpr float dt = 1.F / 60.F;
    for (float rise : {14.11F, 21.61F}) {
        PhysicsWorld world;
        require(world.set_section_mesh(ramp(39.F, rise, {1, 0, 0})), "ramp fixture");
        MotorConfig tune{};
        tune.step_height = .45F;
        CharacterMotor motor(world, tune, {30, rise * 30 / 39 + .5F, 0}, SlideConfig{});
        for (int i = 0; i < 60 && !motor.grounded(); ++i)
            motor.fixed_step({}, dt);
        require(motor.grounded() && motor.ground_normal().x < -.3F, "walkable ramp normal");
        motor.add_impulse({-22.F, 0, 0});
        const float height = motor.position().y;
        for (int tickIndex = 0; tickIndex <= 18; ++tickIndex) {
            motor.fixed_step({.slide_pressed = tickIndex == 0}, dt, {},
                             {.catch_slide = true, .sustain_slide = true, .slide_acceleration = 3.5F});
            require(motor.sliding() && motor.grounded(), "lost downhill contact");
        }
        require(motor.position().y < height - 2.F && motor.velocity().x < -22.9F,
                "steep slide did not descend and accelerate");
        motor.fixed_step({.jump_pressed = true}, dt);
        require(!motor.grounded() && motor.velocity().y > 1.F, "slope stuck on jump");
    }
}

void catch_slide() {
    PhysicsWorld world;
    floor(world);
    constexpr float dt = 1.F / 60.F;
    const MotorConfig tune{};
    const MotorInput request{.slide_pressed = true};
    const MotorMedium carry{.catch_slide = true, .slide_acceleration = 3.5F};
    CharacterMotor motor(world, tune, {0, 0, 0}, SlideConfig{});
    motor.fixed_step(request, dt, {}, carry);
    require(!motor.sliding(), "stationary catch rejected");
    motor.add_impulse({22, 0, 0});
    motor.fixed_step(request, dt, {}, carry);
    require(motor.sliding() && motor.lowered(), "fast catch without sprint or steering");
    near(motor.velocity().x, 22.F, .05F, "no free boost on catch");
    const auto sample = motor.state();
    for (int i = 0; i < 18; ++i)
        motor.fixed_step(request, dt, {}, carry);
    near(motor.velocity().x, 23.05F, .05F, "signed slide acceleration");
    const auto end = motor.position();
    require(motor.restore(sample), "restore fast slide");
    for (int i = 0; i < 18; ++i)
        motor.fixed_step(request, dt, {}, carry);
    near(length(motor.position() - end), 0.F, .01F, "fast slide replay");
    motor.fixed_step({.jump_pressed = true}, dt, {}, carry);
    near(motor.velocity().x, 23.05F, .05F, "takeoff retained slide speed");
    require(!motor.grounded() && !motor.sliding(), "jump ended slide");
    require(motor.teleport({0, 0, 0}), "reset catch");
    motor.add_impulse({22, 0, 0});
    motor.fixed_step({.jump_pressed = true, .slide_pressed = true}, dt, {}, carry);
    require(!motor.grounded() && !motor.lowered() && motor.velocity().y > 0.F,
            "same-tick catch and jump");
    near(motor.velocity().x, 22.F, .05F, "catch jump skipped braking and boost");
    require(motor.teleport({0, 0, 0}), "reset ordinary slide");
    motor.add_impulse({22, 0, 0});
    motor.fixed_step({.direction = {1, 0, 0}, .sprint = true, .slide_pressed = true}, dt);
    require(!motor.sliding(), "ordinary slide still rejects surplus speed");
}

void shared_slide() {
    PhysicsWorld world;
    floor(world);
    const MotorConfig tune{};
    const MotorInput sprint{.direction = {1.F, 0.F, 0.F}, .sprint = true};
    auto request = sprint;
    request.slide_pressed = true;
    const auto horizontal_speed = [](const CharacterMotor &m) {
        return std::hypot(m.velocity().x, m.velocity().z);
    };

    CharacterMotor m(world, tune, {0.F, 0.F, 0.F}, SlideConfig{});
    m.fixed_step(request);
    require(!m.sliding() && !m.lowered(), "standing still cannot start a slide");
    advance(m, 52, sprint);
    const auto entry = horizontal_speed(m);
    m.fixed_step(request);
    require(m.sliding() && m.lowered(), "sprint edge lowers and starts slide");
    const auto boost = horizontal_speed(m);
    near(boost, entry * 1.12F, .05F, "sprint entry raises speed by a bounded 12%");
    // Even erroneous consecutive edge requests must not stack an active boost.
    advance(m, 7, request);
    const auto exit = horizontal_speed(m);
    require(exit < boost && exit > entry, "slide sheds speed on repeated requests");
    auto jump = sprint;
    jump.jump_pressed = true;
    m.fixed_step(jump);
    require(!m.sliding() && !m.lowered() && m.velocity().y > 2.F, "slide jump restores standing");
    near(horizontal_speed(m), exit, .05F, "slide jump inherits actual horizontal speed");
    m.fixed_step(request);
    require(!m.sliding(), "airborne input cannot rearm a ground slide");
    advance(m, 104, sprint);
    m.fixed_step(request);
    require(m.sliding(), "landing and sprinting rearms slide");

    CharacterMotor unchanged(world, tune, {0.F, 0.F, 3.F});
    advance(unchanged, 60, sprint);
    unchanged.fixed_step(request);
    require(!unchanged.sliding() && !unchanged.lowered(), "slide is opt-in");
    near(horizontal_speed(unchanged), entry, .05F, "opt-out sprint speed is unchanged");

    const auto roof = box({2.6F, 1.28F, -1.F}, {8.4F, 3.F, 1.F}, {1,0,0});
    require(world.set_section_mesh(roof), "setup low test roof");
    CharacterMotor tunnel(world, tune, {-2.F, 0.F, 0.F}, SlideConfig{});
    advance(tunnel, 48, sprint);
    require(tunnel.position().x > .1F && tunnel.position().x < 2.1F, "sprint run-up stays before roof");
    tunnel.fixed_step(request);
    require(tunnel.sliding(), "slide starts before the tunnel");
    advance(tunnel, 80, sprint);
    require(tunnel.position().x > 3.F && tunnel.position().x < 8.F, "low body travels under roof");
    require(tunnel.lowered() && !tunnel.sliding(), "rooftop blocks standing after slide expires");
    advance(tunnel, 180, sprint);
    require(tunnel.position().x > 9.F && !tunnel.lowered(), "stand resumes once roof is clear");
    std::cout << "shared slide: " << entry << " to " << boost << " m/s, sprint/jump/rearm/headroom passed\n";
}
void repeatability_and_invalid_values() {
    const Vec3 slow = render_rate_run(1.0 / 30.0);
    const Vec3 normal = render_rate_run(1.0 / 60.0);
    const Vec3 fast = render_rate_run(1.0 / 144.0);
    require(length(slow - normal) < 1.0e-5F && length(slow - fast) < 1.0e-5F,
            "identical fixed-tick inputs agree at 30/60/144Hz render cadence");
    PhysicsWorld world;
    floor(world);
    CharacterMotor motor(world, {}, {0, 0, 0});
    bool rejected = false;
    try {
        motor.fixed_step({{std::numeric_limits<float>::quiet_NaN(), 0, 0}, false});
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected, "non-finite input is rejected");
    rejected = false;
    try {
        motor.fixed_step({}, 0.5F);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    require(rejected, "unbounded timestep is rejected");
}
// Client prediction depends on this: restore an authoritative sample, replay
// the same inputs, and land exactly where the uninterrupted motor did.
void restore_replays_identically() {
    PhysicsWorld world;
    floor(world);
    world.set_section_mesh(box({20, 0, -16}, {22, 3, 16}, {0, 0, 1}));
    CharacterMotor motor(world, {}, {0.F, 0.F, 0.F}, SlideConfig{});
    const MotorInput sprint{.direction = {1.F, 0.F, .2F}, .sprint = true};
    std::vector<MotorInput> inputs;
    for (int i = 0; i < 90; ++i) {
        auto input = sprint;
        input.slide_pressed = i == 55;
        input.jump_pressed = i == 70;
        inputs.push_back(input);
    }
    advance(motor, 30, sprint);
    const auto sample = motor.state();
    std::vector<MotorState> expected;
    for (const auto &input : inputs) {
        motor.fixed_step(input);
        expected.push_back(motor.state());
    }
    require(std::ranges::any_of(expected, &MotorState::lowered), "replay fixture includes a slide");
    require(std::ranges::any_of(expected, [](const MotorState &s) { return !s.grounded; }),
            "replay fixture includes a jump");
    require(motor.restore(sample), "authoritative sample restores");
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        motor.fixed_step(inputs[i]);
        const auto actual = motor.state();
        near(length(actual.feet - expected[i].feet), 0.F, 1e-5F, "replayed feet, step " + std::to_string(i));
        near(length(actual.velocity - expected[i].velocity), 0.F, 1e-5F,
             "replayed velocity, step " + std::to_string(i));
        require(actual.lowered == expected[i].lowered && actual.grounded == expected[i].grounded &&
                    actual.slide_armed == expected[i].slide_armed,
                "replayed flags, step " + std::to_string(i));
    }
    const auto before = motor.state();
    auto blocked = before;
    blocked.feet = {21.F, 1.F, 0.F};
    require(!motor.restore(blocked), "restore rejects a pose inside a wall");
    auto invalid = before;
    invalid.velocity.x = std::numeric_limits<float>::infinity();
    require(!motor.restore(invalid), "restore rejects non-finite velocity");
    require(length(motor.position() - before.feet) < 1e-6F, "rejected restore leaves the motor unchanged");
    CharacterMotor upright(world, {}, {0.F, 0.F, 4.F});
    auto lowered = upright.state();
    lowered.lowered = true;
    require(!upright.restore(lowered), "a motor without a slide cannot restore a lowered pose");
}
} // namespace

int main() {
    try {
        floor_acceleration_braking();
        local_gravity();
        jump_and_buffer();
        seams_wall_and_stairs();
        swim_bank_clearance();
        oblique_world_step();
        slope_limits();
        ceiling_and_camera();
        sphere_sweep_reports_blocking_geometry();
        coyote_and_revision();
        voxel_collision_materials_and_edits();
        repeatability_and_invalid_values();
        shared_slide();
        catch_slide();
        downhill_slide();
        slide_off_ledge();
        restore_replays_identically();
        std::cout << "physics tests passed: floor, acceleration, braking, jump, buffer, coyote, "
                     "seam, wall, step, slopes, ceiling, teleport, camera, revision, voxel "
                     "solidity/edit integration, render cadence\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "physics test failed: " << e.what() << '\n';
        return 1;
    }
}
