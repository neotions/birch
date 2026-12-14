#include "../games/birch_demo/demo_world_play.hpp"
#include "../app/animated_demo_visuals.hpp"
#include "../app/dangerous_item_visual.hpp"
#include "../app/lab_night_shade_visual.hpp"
#include "../games/birch_demo/lab_burst.hpp"
#include "birch/script.hpp"
#include "birch/particles.hpp"
#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace {
using namespace birch;
using namespace birch_demo;

bool ready(WorldPlay &play) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    do {
        play.pump();
        if (play.ready())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}

class ItemTestRoom final : public WorldSceneProvider {
  public:
    [[nodiscard]] WorldBounds bounds() const noexcept override { return {{0,0,0},{64,32,64}}; }
    [[nodiscard]] SceneBiome biome() const noexcept override { return {"item_test", "Item Test"}; }
    [[nodiscard]] const MaterialRegistry &materials() const noexcept override { return materials_; }
    [[nodiscard]] Vec3 spawn() const noexcept override { return {6.F, .34F, 5.F}; }
    [[nodiscard]] std::size_t plant_capacity() const noexcept override { return 0; }
    [[nodiscard]] SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                                   std::span<MaterialId> cells) const override {
        if (!bounds().contains({x,0,z}))
            return {};
        const int top = z == 28 ? 10 : 1;
        std::fill_n(cells.begin(), top, solid_);
        return {.top = top};
    }
    [[nodiscard]] MaterialId material(CellCoord cell) const override {
        return bounds().contains(cell) && (cell.y == 0 || (cell.z == 28 && cell.y < 10)) ? solid_ : 0;
    }
    [[nodiscard]] DistantSurface navigation_surface(std::int64_t, std::int64_t) const override {
        return {1, {.30F,.25F,.25F,1.F}};
    }
  private:
    MaterialRegistry materials_;
    MaterialId solid_ = materials_.add({"test:solid", {.30F,.25F,.25F,1.F}});
};

TEST(DangerousItems, ChamberUsesWitnessedAimObeysWallsAndConsumesPotionsOnce) {
    WorldPlay play{WorldDefinition{std::make_shared<ItemTestRoom>()}};
    std::array<HitBox, 2> targets;
    constexpr Vec3 exposed{6.F, 2.F, 7.75F}, occluded{7.35F, 2.F, 10.25F};
    const auto pickupOrigin = play.definition().spawn() + Vec3{0.F, .53F, 1.65F};
    const auto one = play.spawn_mortal_entity(exposed, {});
    const auto two = play.spawn_mortal_entity(occluded, {});
    ASSERT_TRUE(one && two);
    constexpr Vec3 extents{.28F,.48F,.24F};
    targets = {{{*one,0,{exposed-extents,exposed+extents}},
                {*two,0,{occluded-extents,occluded+extents}}}};
    DangerousItems items(play, pickupOrigin, [&] { return std::span<const HitBox>{targets}; });
    std::optional<ItemUsed> fact;
    play.on_item_used([&](const EntityRegistry &, const ItemUsed &event, GameplayRules::Commands &) { fact = event; });
    ASSERT_TRUE(ready(play));
    constexpr auto wandSlot = firstDangerousItemSlot;
    constexpr auto healSlot = wandSlot + 1;
    constexpr auto swordSlot = wandSlot + 2;
    constexpr auto torchSlot = wandSlot + 3;
    constexpr auto damageSlot = wandSlot + 4;
    for (std::size_t n = 0; n < dangerousItemSpecs.size(); ++n) {
        const auto center = pickupOrigin + Vec3{(static_cast<float>(n) - 2.F) * .70F, 0.F, 0.F};
        const auto aim = center - play.eye();
        const auto hovered = play.hover(play.eye(), aim);
        ASSERT_TRUE(hovered);
        ASSERT_EQ(hovered->name, dangerousItemSpecs[n].name);
        play.tick({}, aim);
        ASSERT_TRUE(DangerousItems::request(play, wandSlot + n));
    }

    auto wand = DangerousItems::request(play, wandSlot).value();
    ASSERT_TRUE(play.set_equipped_world_item(wand.item));
    play.tick({}, {}, wand); // missing aim cannot consume this use
    EXPECT_FALSE(fact);
    wand.aim = Vec3{};
    play.tick({}, {}, wand);
    EXPECT_FALSE(fact);
    const auto witness = play.eye();
    wand.aim = (exposed - witness) * 2.F;
    play.tick({}, {}, wand);
    ASSERT_TRUE(play.item_cast());
    for (unsigned i = 0; i < dangerous_item_detail::wandCastTicks; ++i)
        play.tick({});
    ASSERT_TRUE(fact && fact->aim);
    EXPECT_LT(length(fact->aim->origin-witness), 1.e-4F);
    EXPECT_EQ(fact->aim->direction, normalized(*wand.aim));
    for (int i = 0; i < 22; ++i) play.tick({});
    const auto firstImpact = play.entities().health(*one).value();
    EXPECT_TRUE(firstImpact == 88.F || firstImpact == 82.F);
    fact.reset();
    play.tick({}, {}, wand); // held trigger immediately after a legitimate use
    EXPECT_FALSE(fact);
    EXPECT_FALSE(play.item_cast());
    for (int i = 0; i < 60; ++i) play.tick({});
    wand.aim = occluded - play.eye();
    play.tick({}, {}, wand);
    for (int i = 0; i < 85; ++i) play.tick({});
    EXPECT_FLOAT_EQ(play.entities().health(*two).value(), 100.F);

    const auto boost = DangerousItems::request(play, damageSlot).value();
    ASSERT_TRUE(play.set_equipped_world_item(boost.item));
    play.tick({}, {}, boost);
    EXPECT_FALSE(play.owns_world_item(boost.item));
    EXPECT_NEAR(items.damage_boost_seconds(play), 12.F, .01F);
    items.update(play, .0);
    EXPECT_TRUE(items.held(play, damageSlot)); // visual tail only, no live serving
    play.tick({}, {}, boost);
    EXPECT_FALSE(DangerousItems::request(play, damageSlot));
    auto sword = DangerousItems::request(play, swordSlot).value();
    ASSERT_TRUE(play.set_equipped_world_item(sword.item));
    sword.aim = exposed - play.eye();
    play.tick({}, {}, sword);
    for (unsigned i=0; i<dangerous_item_detail::swordWindupTicks; ++i) play.tick({});
    const auto swordDamage = firstImpact - play.entities().health(*one).value();
    EXPECT_TRUE(swordDamage == 54.F || swordDamage == 81.F);

    ASSERT_TRUE(play.change_entity_health(play.player_handle(), -60.F));
    const auto heal = DangerousItems::request(play, healSlot).value();
    ASSERT_TRUE(play.set_equipped_world_item(heal.item));
    play.tick({}, {}, heal);
    EXPECT_FLOAT_EQ(play.health(), 82.F);
    EXPECT_FALSE(play.owns_world_item(heal.item));
    play.tick({}, {}, heal);
    EXPECT_FLOAT_EQ(play.health(), 82.F);

    const auto torch = DangerousItems::request(play, torchSlot).value();
    ASSERT_TRUE(play.set_equipped_world_item(torch.item));
    play.tick({}, {}, torch);
    items.update(play, .0);
    items.update(play, .15);
    const auto lit = items.held(play, torchSlot);
    ASSERT_TRUE(lit);
    const auto beam = play.world_spotlight(play.eye(), {0.F,0.F,1.F}, lit->light(play.eye(), {0.F,0.F,1.F}));
    EXPECT_TRUE(beam);
    EXPECT_GT(lit->glow, .5F);
    play.tick({}, {}, torch);
    items.update(play, .0);
    const auto reverses = items.held(play, torchSlot);
    ASSERT_TRUE(reverses);
    EXPECT_EQ(reverses->hand.position, lit->hand.position);
    EXPECT_FLOAT_EQ(reverses->glow, lit->glow);
    ASSERT_TRUE(play.set_equipped_world_item({}));
    items.update(play, .0);
    EXPECT_FALSE(items.held(play, torchSlot));
    EXPECT_FALSE(play.world_spotlight(play.eye(), {0.F,0.F,1.F}));
}

TEST(Animation, TypedTracksClampAndUseDiscreteEndpoints) {
    constexpr AnimationTrack<float> rotation{-1.F, 1.F, AnimationCurve::smooth};
    constexpr AnimationTrack<Vec3> tint{{1, 0, 0}, {0, 0, 1}};
    constexpr AnimationTrack<bool> visibility{false, true, AnimationCurve::step};
    EXPECT_FLOAT_EQ(rotation.sample(.25F), -.6875F);
    EXPECT_EQ(tint.sample(.25F), (Vec3{.75F, 0, .25F}));
    EXPECT_FALSE(visibility.sample(.99F));
    EXPECT_TRUE(visibility.sample(1.F));
    EXPECT_FLOAT_EQ(rotation.sample(-1.F), -1.F);
    EXPECT_FLOAT_EQ(rotation.sample(2.F), 1.F);
}

TEST(Animation, SameTimelineAt30_60_144FpsAndContinuousVelocityAtReversal) {
    const auto run = [](int fps) {
        AnimationPlayback animation(28.0);
        animation.retarget(true);
        for (int i = 0; i < fps / 6; ++i)
            animation.advance(1.0 / fps);
        const auto before = animation.phase();
        animation.retarget(false);
        EXPECT_FLOAT_EQ(animation.phase(), before);
        for (int i = 0; i < fps / 6; ++i)
            animation.advance(1.0 / fps);
        return animation.phase();
    };
    EXPECT_NEAR(run(30), run(60), 1.e-7F);
    EXPECT_NEAR(run(30), run(144), 1.e-7F);
    EXPECT_LT(run(30), .1F);

    AnimationPlayback oldClip(28.0);
    oldClip.retarget(true);
    oldClip.advance(.040);
    auto newClip = oldClip;
    newClip.retarget(false);
    oldClip.advance(.00001);
    newClip.advance(.00001);
    EXPECT_NEAR(oldClip.phase(), newClip.phase(), 1.e-7F);
    newClip.advance(2.0);
    EXPECT_FLOAT_EQ(newClip.phase(), 0.F);
}

TEST(Animation, HeldLensAndWorldBeamSharePoseAndStowOrDepletionCutsImmediately) {
    DemoWorldPlay play(WorldMode::laboratory);
    const auto owner = birch_demo::place_flashlight(play, birch_demo::labFlashlightPickup,
                                                   birch_demo::labFlashlightId);
    ASSERT_TRUE(owner);
    play.teleport(play.definition().laboratory_lighting()->viewer);
    ASSERT_TRUE(ready(play));
    play.tick({}, birch_demo::labFlashlightPickup - play.eye());
    ASSERT_TRUE(play.set_equipped_world_item(owner));
    const auto req = birch_demo::flashlight_use(play);
    ASSERT_TRUE(req);
    const Vec3 aim{.2F, -.14F, .9F};

    birch_demo::AnimationPresentation animation;
    play.tick({}, {}, req);
    animation.update(play, 0.);
    ASSERT_TRUE(animation.flashlight());
    EXPECT_EQ(animation.flashlight()->gain, 0.F);
    animation.update(play, .08);
    const auto visible = animation.flashlight();
    ASSERT_TRUE(visible);
    EXPECT_GT(visible->gain, .5F);
    EXPECT_LT(visible->gain, 1.F);
    const auto pose = visible->world(play.eye(), aim);
    const auto beam = play.world_spotlight(play.eye(), aim, pose);
    ASSERT_TRUE(beam);
    EXPECT_EQ(beam->light.position, pose.origin);
    EXPECT_NEAR(dot(beam->direction, normalized(pose.forward)), 1.F, 1.e-6F);
    EXPECT_NEAR(beam->light.color.x, 1.50F * visible->gain, 1.e-6F);
    DrawList screen, scratch;
    app::draw_held_flashlight(screen, scratch, 960.F, 600.F, 80.F, *visible);
    ASSERT_FALSE(screen.vertices.empty());
    EXPECT_TRUE(std::ranges::all_of(screen.vertices, [](const auto &v) { return finite(v.position); }));

    play.tick({}, {}, req);
    animation.update(play, 0.);
    EXPECT_FALSE(birch_demo::flashlight_on(play));
    EXPECT_FLOAT_EQ(animation.flashlight()->gain, visible->gain);
    EXPECT_TRUE(play.world_spotlight(play.eye(), aim, animation.flashlight()->world(play.eye(), aim)));
    animation.update(play, .6);
    EXPECT_FALSE(play.world_spotlight(play.eye(), aim, animation.flashlight()->world(play.eye(), aim)));

    play.tick({}, {}, req);
    animation.update(play, 0.);
    animation.update(play, .1);
    EXPECT_GT(animation.flashlight()->gain, .5F);
    ASSERT_TRUE(play.set_equipped_world_item({}));
    EXPECT_FALSE(play.world_spotlight(play.eye(), aim, pose)); // No stale reattachment.
    animation.update(play, 0.);
    EXPECT_FALSE(animation.flashlight());

    ASSERT_TRUE(play.set_equipped_world_item(owner));
    ASSERT_TRUE(play.override_world_item(*owner, birch_demo::flashlightRate, ItemScalar{10000}, 260));
    play.tick({}, {}, req);
    animation.update(play, 0.);
    animation.update(play, .15);
    ASSERT_GT(animation.flashlight()->gain, .5F);
    for (int i = 0; i < 245; ++i)
        play.tick({});
    animation.update(play, 0.);
    ASSERT_TRUE(animation.flashlight());
    EXPECT_EQ(animation.flashlight()->gain, 0.F);
    EXPECT_FALSE(play.world_spotlight(play.eye(), aim, animation.flashlight()->world(play.eye(), aim)));
}

TEST(Animation, RealLeverCommitsOnceAndPivotsIndependentlyOfSimulation) {
    DemoWorldPlay play(WorldMode::laboratory);
    const auto link = play.lever_link();
    const auto placement = play.definition().laboratory_lever();
    ASSERT_TRUE(link && placement);
    play.teleport(placement->lever + Vec3{-1.2F, 0.F, 0.F});
    ASSERT_TRUE(ready(play));
    const auto press = [&] {
        const auto aim = placement->lever + Vec3{0.F, .3F, 0.F} - play.eye();
        const auto hover = play.hover(play.eye(), aim);
        ASSERT_TRUE(hover);
        ASSERT_EQ(hover->entity, link->lever);
        play.tick({}, aim);
    };
    birch_demo::AnimationPresentation animation;
    animation.update(play, 0.);
    const auto atRest = animation.lever_angle();
    press();
    ASSERT_TRUE(play.lever_snapshot()->leverOn);
    EXPECT_TRUE(play.lever_snapshot()->lampOn);
    const auto tick = play.time();
    animation.update(play, 0.);
    EXPECT_FLOAT_EQ(animation.lever_angle(), atRest);
    animation.update(play, .08);
    EXPECT_GT(animation.lever_angle(), atRest);
    EXPECT_GT(animation.indicator(), 0.F);
    EXPECT_LT(animation.indicator(), 1.F);
    const auto figure = std::ranges::find(play.figures(), link->lever, &WorldFigure::entity);
    ASSERT_NE(figure, play.figures().end());
    DrawList scene;
    EXPECT_TRUE(app::draw_animated_lab_fixture(scene, *figure, *link, animation));
    EXPECT_EQ(scene.vertices.size(), 144U);
    EXPECT_EQ(play.time(), tick);
    const auto mid = animation.lever_angle();
    press();
    ASSERT_FALSE(play.lever_snapshot()->leverOn);
    EXPECT_FALSE(play.lever_snapshot()->lampOn);
    animation.update(play, 0.);
    EXPECT_FLOAT_EQ(animation.lever_angle(), mid);
    animation.update(play, .7);
    EXPECT_FLOAT_EQ(animation.lever_angle(), atRest);
}
TEST(Animation, LoopMatchesPartitionedTimeAndWrapsWithoutChangingThePose) {
    AnimationLoop one(3.6), many(3.6);
    one.advance(7.65);
    for (int i = 0; i < 765; ++i)
        many.advance(.01);
    EXPECT_NEAR(one.phase(), .125F, 1.e-6F);
    EXPECT_NEAR(one.phase(), many.phase(), 1.e-6F);
    many.advance(0.);
    many.advance(-2.);
    EXPECT_NEAR(one.phase(), many.phase(), 1.e-6F);
}

TEST(Animation, NightShadeStaysPassiveBehindSolidGlassWithSeparateEntityIdentity) {
    namespace shade = birch_demo::lab_night_shade;
    auto definition = birch_demo::lab_burst::definition();
    shade::add_room(definition);
    EXPECT_THROW(shade::add_room(definition), std::invalid_argument);
    EXPECT_EQ(definition.laboratory_room(shade::viewer), shade::name);
    EXPECT_EQ(definition.laboratory_room(birch_demo::lab_burst::entrance), birch_demo::lab_burst::name);
    const auto glass = definition.materials().find("world:glass");
    ASSERT_TRUE(glass);
    EXPECT_LT(definition.materials()[*glass].color.a, 1.F);
    ASSERT_TRUE(definition.materials()[*glass].solid);

    WorldPlay play(std::move(definition), nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory), {});
    shade::Exhibit exhibit(play);
    ASSERT_NE(exhibit.figure(), exhibit.swarm());
    play.teleport(shade::viewer);
    ASSERT_TRUE(ready(play));
    const auto pane = play.terrain().read_terrain({shade::glassX, 16, 166});
    ASSERT_EQ(pane.status, CellStatus::resident);
    EXPECT_EQ(pane.material, *glass);
    const auto before = exhibit.sample(play);
    ASSERT_TRUE(before);
    const auto originalPosition = play.entities().get(exhibit.figure())->position;
    exhibit.advance(play, .9);
    const auto moved = exhibit.sample(play);
    ASSERT_TRUE(moved);
    EXPECT_NE((*before)[0].center, (*moved)[0].center);
    EXPECT_NE((*before)[7].center, (*moved)[7].center);
    EXPECT_NEAR((*before)[12].center.y - (*before)[0].center.y,
                (*moved)[12].center.y - (*moved)[0].center.y, 1.e-5F);
    EXPECT_GT((*before)[12].color.r, (*before)[0].color.r);
    EXPECT_EQ(play.entities().get(exhibit.figure())->position, originalPosition);
    EXPECT_LT((*moved)[0].color.a, 1.F);
    DrawList scene;
    app::draw_lab_night_shade(scene, play, exhibit, play.eye());
    EXPECT_FALSE(scene.vertices.empty());

    const auto hp = play.health();
    for (int i = 0; i < 360; ++i)
        play.tick({{-1.F, 0.F, 0.F}});
    EXPECT_GT(play.position().x, (static_cast<float>(shade::glassX) + 1.F) * kWorldVoxelSize);
    EXPECT_LT(play.position().x, shade::viewer.x - 1.F);
    EXPECT_FLOAT_EQ(play.health(), hp);
    EXPECT_EQ(play.entities().get(exhibit.figure())->position, originalPosition);
}

TEST(Behavior, SchedulesOnlyAttachedActorsAndIgnoresStaleHandlesAndInvalidIntents) {
    EntityRegistry registry;
    const auto actor = registry.spawn({});
    const auto observed = registry.spawn({{1.F, 0.F, 2.F}});
    BehaviorRuntime behavior(registry);
    int decisions = 0;
    bool invalid = false, targetSeen = false;
    ASSERT_TRUE(behavior.attach(actor, observed, 6, [&](const BehaviorObservation &view) {
        ++decisions;
        targetSeen = view.targetPosition.has_value();
        return std::optional{FaceIntent{invalid ? Vec3{0.F, 1.F, 0.F} : Vec3{0.F, 2.F, 4.F}}};
    }, {1.F, 0.F, 0.F}));
    EXPECT_FALSE(behavior.facing(observed));
    const auto active = [](EntityHandle) { return true; };
    for (std::uint64_t t = 1; t <= 12; ++t)
        behavior.advance(t, active);
    ASSERT_EQ(decisions, 2);
    ASSERT_TRUE(targetSeen);
    EXPECT_EQ(behavior.facing(actor), (Vec3{0.F, 0.F, 1.F}));
    ASSERT_TRUE(registry.destroy(observed));
    const auto replacement = registry.spawn({{0.F, 0.F, -3.F}});
    ASSERT_EQ(observed.index, replacement.index);
    invalid = true;
    behavior.advance(18, active);
    EXPECT_FALSE(targetSeen);
    EXPECT_EQ(behavior.facing(actor), (Vec3{0.F, 0.F, 1.F}));
    ASSERT_TRUE(registry.destroy(actor));
    behavior.advance(24, active);
    EXPECT_FALSE(behavior.facing(actor));
    EXPECT_EQ(decisions, 3);
}

TEST(Behavior, GazeStaysEngagedBetweenEnterAndExitRangesAndAngleTakesShortArc) {
    GazeBehavior behavior(GazeBehaviorDefinition{.enterRange = 4.F, .exitRange = 5.F});
    BehaviorObservation observation{0, {}, {}, Vec3{0.F, 0.F, 3.F}};
    EXPECT_GT(behavior(observation).direction.z, 0.F);
    observation.targetPosition = Vec3{0.F, 0.F, 4.5F};
    EXPECT_GT(behavior(observation).direction.z, 0.F);
    observation.targetPosition = Vec3{0.F, 0.F, 5.5F};
    EXPECT_EQ(behavior(observation).direction, (Vec3{1.F, 0.F, 0.F}));
    observation.targetPosition = Vec3{0.F, 0.F, 4.5F};
    EXPECT_EQ(behavior(observation).direction, (Vec3{1.F, 0.F, 0.F}));
    AnimatedAngle turn(3.1F);
    turn.advance_towards(-3.1F, .03);
    EXPECT_GT(std::abs(turn.value()), 3.F);
    turn.advance_towards(-3.1F, .9);
    EXPECT_FLOAT_EQ(turn.value(), -3.1F);
}

TEST(Behavior, LabUsesLuaDefinitionAndTracksRealPlayerMotionWithoutAttacking) {
    namespace shade = birch_demo::lab_night_shade;
    auto definition = birch_demo::lab_burst::definition();
    shade::add_room(definition);
    auto config = load_gaze_behavior(std::filesystem::path(BIRCH_SOURCE_DIR) /
                                     "games/birch_demo/night_shade_behavior.lua");
    EXPECT_EQ(config.interval, 6U);
    EXPECT_LT(config.enterRange, config.exitRange);
    WorldPlay play(std::move(definition), nullptr, birch_demo::demo_streaming_config(WorldMode::laboratory), {});
    shade::Exhibit exhibit(play, config);
    play.teleport(shade::viewer);
    ASSERT_TRUE(ready(play));
    const auto original = play.entities().get(exhibit.figure())->position;
    const float hp = play.health();
    for (int tick = 0; tick < 120 && play.position().z < shade::viewer.z + 1.30F; ++tick)
        play.tick({{0.F, 0.F, 1.F}});
    for (int tick = 0; tick < 12; ++tick)
        play.tick({});
    EXPECT_EQ(play.aggro_target(exhibit.figure()), play.player_handle());
    EXPECT_FALSE(play.aggro_profile(exhibit.swarm()));
    const auto target = play.behavior_facing(exhibit.figure());
    ASSERT_TRUE(target);
    EXPECT_GT(target->z, .18F);
    EXPECT_FLOAT_EQ(exhibit.visual_yaw(), 0.F); // A committed intent is not a snapped render pose.
    exhibit.advance(play, .04);
    EXPECT_GT(exhibit.visual_yaw(), 0.F);
    EXPECT_LT(exhibit.visual_yaw(), std::atan2(target->z, target->x));
    exhibit.advance(play, 1.0);
    EXPECT_NEAR(exhibit.visual_yaw(), std::atan2(target->z, target->x), 1.e-5F);
    for (int tick = 0; tick < 180; ++tick)
        play.tick({{0.F, 0.F, 1.F}});
    EXPECT_EQ(play.behavior_facing(exhibit.figure()), config.idle_facing());
    EXPECT_FALSE(play.aggro_target(exhibit.figure()));
    exhibit.advance(play, 1.);
    EXPECT_FLOAT_EQ(exhibit.visual_yaw(), 0.F);
    EXPECT_EQ(play.entities().get(exhibit.figure())->position, original);
    EXPECT_FLOAT_EQ(play.health(), hp);
}

TEST(Behavior, AggroProfilesArePerEntityAndHonorBothBoundariesAndReacquireDelay) {
    EntityRegistry registry;
    // Same tags and positions, different range definitions. An equally
    // aggressive-looking entity without a profile must never acquire a target.
    const auto shortRange = registry.spawn({{}, 1U});
    const auto longRange = registry.spawn({{}, 1U});
    const auto unconfigured = registry.spawn({{}, 1U});
    const auto target = registry.spawn({{4.5F, 0.F, 0.F}});
    BehaviorRuntime runtime(registry);
    const auto passive = [](const BehaviorObservation &) { return std::optional<FaceIntent>{}; };
    for (auto actor : {shortRange, longRange, unconfigured})
        ASSERT_TRUE(runtime.attach(actor, target, 1, passive, {1.F, 0.F, 0.F}));
    EXPECT_FALSE(runtime.configure_aggro(shortRange, {6.F, 4.F, 8.F, 0}));
    ASSERT_TRUE(runtime.configure_aggro(shortRange, {4.F, 6.F, 8.F, 3}));
    ASSERT_TRUE(runtime.configure_aggro(longRange, {6.F, 7.F, 9.F, 0}));
    const auto active = [](EntityHandle) { return true; };
    runtime.advance(1, active);
    EXPECT_FALSE(runtime.aggro_target(shortRange));
    EXPECT_EQ(runtime.aggro_target(longRange), target);
    EXPECT_FALSE(runtime.aggro_target(unconfigured));
    ASSERT_TRUE(registry.setPosition(target, {4.F, 0.F, 0.F}));
    runtime.advance(2, active);
    EXPECT_EQ(runtime.aggro_target(shortRange), target); // Inclusive acquire edge.
    ASSERT_TRUE(registry.setPosition(target, {6.F, 0.F, 0.F}));
    runtime.advance(3, active);
    EXPECT_EQ(runtime.aggro_target(shortRange), target); // Inclusive release edge.
    ASSERT_TRUE(registry.setPosition(target, {6.01F, 0.F, 0.F}));
    runtime.advance(4, active);
    EXPECT_FALSE(runtime.aggro_target(shortRange));
    EXPECT_EQ(runtime.aggro_target(longRange), target);
    ASSERT_TRUE(registry.setPosition(target, {3.F, 0.F, 0.F}));
    runtime.advance(5, active);
    runtime.advance(6, active);
    EXPECT_FALSE(runtime.aggro_target(shortRange));
    runtime.advance(7, active);
    EXPECT_EQ(runtime.aggro_target(shortRange), target);
    ASSERT_TRUE(registry.setPosition(shortRange, {9.F, 0.F, 0.F}));
    ASSERT_TRUE(registry.setPosition(target, {9.1F, 0.F, 0.F}));
    runtime.advance(8, active);
    EXPECT_FALSE(runtime.aggro_target(shortRange)); // Close to candidate, outside home leash.
    ASSERT_TRUE(registry.setPosition(target, {1.F, 0.F, 0.F}));
    runtime.advance(9, active);
    ASSERT_TRUE(runtime.aggro_target(longRange));
    ASSERT_TRUE(registry.destroy(target));
    const auto reused = registry.spawn({{1.F, 0.F, 0.F}});
    ASSERT_EQ(reused.index, target.index);
    EXPECT_FALSE(runtime.aggro_target(longRange));
    runtime.advance(10, active);
    EXPECT_FALSE(runtime.aggro_target(longRange));
}

TEST(Behavior, AggroEligibilityDropsAnEngagedTargetAndCooldownBeginsAtDrop) {
    EntityRegistry registry;
    const auto actor = registry.spawn({});
    const auto target = registry.spawn({{2.F, 0.F, 0.F}});
    BehaviorRuntime runtime(registry);
    bool policySeesTarget = false, eligible = false;
    ASSERT_TRUE(runtime.attach(actor, target, 1, [&](const BehaviorObservation &view) {
        policySeesTarget = view.targetPosition.has_value();
        return std::optional<FaceIntent>{};
    }, {1.F, 0.F, 0.F}));
    ASSERT_TRUE(runtime.configure_aggro(actor, {4.F, 6.F, 8.F, 2},
        [&](const BehaviorObservation &) { return eligible; }));
    const auto active = [](EntityHandle) { return true; };
    runtime.advance(1, active);
    EXPECT_FALSE(policySeesTarget);
    eligible = true;
    runtime.advance(2, active);
    EXPECT_TRUE(policySeesTarget);
    eligible = false;
    runtime.advance(3, active);
    EXPECT_FALSE(policySeesTarget);
    eligible = true;
    runtime.advance(4, active);
    EXPECT_FALSE(policySeesTarget);
    runtime.advance(5, active);
    EXPECT_TRUE(policySeesTarget);
}
TEST(Particles, SeededGravityExpiryAndCallerBudget) {
    constexpr ParticleBurst sparks{.count = 6,
                                   .lifetime = 2,
                                   .minimumVelocity = {-3, 4, -5},
                                   .maximumVelocity = {3, 4, 5},
                                   .acceleration = {0, -10, 0},
                                   .size = {.5F, .1F},
                                   .tint = {{1, 1, 0}, {1, 0, 0}}};
    std::array<ParticleSample, 6> samples{}, replay{};
    auto result = sample_burst(sparks, {0, 10, 0}, 17, 1, samples);
    ASSERT_EQ(result.written, 6u);
    EXPECT_EQ(result.dropped, 0u);
    EXPECT_FLOAT_EQ(samples[0].position.y, 9);
    EXPECT_FLOAT_EQ(samples[0].velocity.y, -6);
    EXPECT_FLOAT_EQ(samples[0].size, .3F);
    EXPECT_FLOAT_EQ(samples[0].tint.y, .5F);
    result = sample_burst(sparks, {0, 10, 0}, 17, 1, std::span(replay).first(2));
    EXPECT_EQ(result.written, 2u);
    EXPECT_EQ(result.dropped, 4u);
    EXPECT_EQ(samples[1], replay[1]);
    EXPECT_EQ(sample_burst(sparks, {0, 10, 0}, 18, 1, replay).written, 6u);
    EXPECT_NE(samples[0], replay[0]);
    EXPECT_EQ(sample_burst(sparks, {}, 17, 2, replay).written, 0u);
    EXPECT_EQ(sample_burst(sparks, {}, 17, -1, replay).written, 0u);
    EXPECT_EQ(sample_burst(sparks, {}, 17, NAN, replay).written, 0u);
    std::array<ParticleSample, kMaxBurstParticles + 1> large{};
    auto saturated = sparks;
    saturated.count = large.size();
    EXPECT_EQ(sample_burst(saturated, {}, 0, 0, large).dropped, 1u);
    saturated.lifetime = 0;
    EXPECT_EQ(sample_burst(saturated, {}, 0, 0, large).written, 0u);
}
} // namespace
