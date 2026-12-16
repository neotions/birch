#include "../games/dangerous_cavern/knockwater_combat.hpp"
#include "../games/dangerous_cavern/aim_feedback.hpp"
#include "../games/dangerous_cavern/class_equipment.hpp"
#include "../games/dangerous_cavern/class_equipment_visual.hpp"
#include "../games/dangerous_cavern/dungeon_items.hpp"
#include "../games/dangerous_cavern/knockwater_runtime.hpp"
#include "../games/dangerous_cavern/knockwater_scene.hpp"
#include "../games/dangerous_cavern/level_combat.hpp"
#include "../games/dangerous_cavern/progression.hpp"
#include "../games/dangerous_cavern/title_menu.hpp"
#include "birch/path.hpp"

#include <chrono>
#include <gtest/gtest.h>
#include <iostream>
#include <thread>

namespace {
using namespace birch;
namespace kw = dangerous_cavern::knockwater;
using namespace std::chrono_literals;

TEST(Knockwater, HartHeadAndAntlersFollowTheVisibleWindupAndCharge) {
    const EntityHandle id{7, 1};
    for (const auto state : {std::pair{kw::prowl, 0.F}, std::pair{kw::loadRush, .33F},
                             std::pair{kw::rush, .5F}, std::pair{kw::recover, .62F}, std::pair{kw::sweep, .5F}}) {
        const auto [action, progress] = state;
        const auto pose = kw::HartPose::sample(action, progress, .3F);
        std::vector<HitBox> boxes;
        kw::append_hit_regions(boxes, id, kw::Species::hart, {}, {1.F, 0.F, 0.F}, action, progress, .3F);
        const auto nose = pose.head + pose.noseOffset;
        const auto contact = cast_point(nose + Vec3{.19F, 0.F, 0.F}, nose, HitTime::snapshot, {}, boxes);
        EXPECT_EQ(contact.status, HitStatus::target);
        EXPECT_EQ(contact.entity, id);
        EXPECT_EQ(contact.region, 3U);

        const auto branch = pose.antlers(-1.F)[2].to;
        const auto antler = cast_point(branch - Vec3{0.F, 0.F, .24F}, branch, HitTime::snapshot, {}, boxes);
        EXPECT_EQ(antler.status, HitStatus::blocked);
        EXPECT_EQ(antler.entity, id);
        EXPECT_EQ(antler.region, 2U);

        // The old wide torso box counted a bolt alongside the visible flank.
        EXPECT_EQ(cast_point({1.F, pose.back, .8F}, {-1.F, pose.back, .8F}, HitTime::snapshot, {}, boxes).status,
                  HitStatus::clear);
    }
}

TEST(Knockwater, HartContactFollowsTheDroppedHeadAndLeavesRoomToDodge) {
    const auto raised = kw::HartPose::sample(kw::prowl, 0.F, 0.F);
    const auto charge = kw::HartPose::sample(kw::rush, .5F, 0.F);
    const auto sweep = kw::HartPose::sample(kw::sweep, .5F, 0.F);
    EXPECT_FALSE(kw::hart_contact(raised, false, {1.65F, 0.F, 0.F}));
    EXPECT_TRUE(kw::hart_contact(charge, true, {2.F, 0.F, 0.F}));
    EXPECT_FALSE(kw::hart_contact(charge, true, {.45F, 0.F, 1.2F}));
    EXPECT_TRUE(kw::hart_contact(sweep, false, {2.F, 0.F, -.63F}));
    EXPECT_FALSE(kw::hart_contact(sweep, false, {2.F, 0.F, .63F}));
    EXPECT_FALSE(kw::hart_contact(sweep, false, {2.F, 2.1F, -.63F}));
}

TEST(CavernProgression, CumulativeCurveIsInclusiveAtEveryPaidLevel) {
    using namespace dangerous_cavern;
    constexpr std::array costs{166.F, 236.F, 340.F, 480.F, 660.F, 860.F, 1060.F, 1260.F, 1460.F};
    float total = 0.F;
    for (std::size_t i = 0; i < costs.size(); ++i) {
        total += costs[i];
        EXPECT_EQ(levelThresholds[i + 1U], total);
        EXPECT_EQ(progression(std::nextafter(total, 0.F)).level, i + 1U);
        EXPECT_EQ(progression(total).level, i + 2U);
        EXPECT_EQ(progression(std::nextafter(total, experienceRange.maximum)).level, i + 2U);
    }
    EXPECT_EQ(progression(-1.F).level, 1U);
    EXPECT_EQ(progression(experienceRange.maximum).level, 10U);
}

ColumnRuntimeConfig hunt_config() {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    cfg.resident_bytes = 640U * 1024U * 1024U;
    return cfg;
}

struct Hunt {
    WorldPlay world;
    std::vector<EntityHandle> party{world.player_handle()};
    kw::ExpeditionState state;
    unsigned missed{};
    bool award{true};
    kw::Combat combat{
        world, state, [this] { return std::span<const EntityHandle>{party}; },
        [this](EntityHandle p) -> kw::PlayerId {
            return 1 + static_cast<kw::PlayerId>(std::ranges::find(party, p) - party.begin());
        },
        [this](EntityHandle) { ++missed; }};
    explicit Hunt(PlayerContent content = {.experience = dangerous_cavern::experienceRange})
        : world{kw::load_pack(path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK)), nullptr,
                hunt_config(), std::move(content)} {
        world.on_hit_confirmed(
            [this](const EntityRegistry &, const EntityHitConfirmed &hit,
                   GameplayRules::Commands &commands) { combat.confirmed(hit, commands, award); });
    }
    bool arrive(Vec3 feet) {
        world.teleport(feet);
        const auto timeout = std::chrono::steady_clock::now() + 30s;
        while (!world.ready() && std::chrono::steady_clock::now() < timeout) {
            world.pump();
            std::this_thread::sleep_for(1ms);
        }
        if (!world.ready())
            return false;
        step();
        return true;
    }
    void step() {
        if (world.time() % 12 == 0)
            world.pump();
        world.tick({});
        combat.step();
    }
    template <class Predicate> bool until(Predicate reached, unsigned ticks) {
        for (unsigned i = 0; i < ticks; ++i) {
            if (reached())
                return true;
            step();
        }
        return reached();
    }
    std::optional<EntityHandle> body(kw::Species kind) const {
        for (const auto &box : combat.hit_boxes())
            if (combat.name(box.entity) == kw::enemy_name(kind))
                return box.entity;
        return {};
    }
    std::optional<kw::Enemy> pose(kw::Species kind) const {
        const auto &all = state.view.enemies;
        auto i = std::ranges::find(all, kind, &kw::Enemy::species);
        if (i != all.end())
            return *i;
        return {};
    }
    float xp(EntityHandle actor) const {
        return world.entities().attribute(actor, Attribute::experience).value_or(-1.F);
    }
    PointHit trace(Vec3 from, Vec3 to) const {
        return cast_point(from, to, HitTime::snapshot, kw::sightline(world.terrain(), from, to),
                          combat.hit_boxes());
    }
};

class EquipmentCoverRoom final : public WorldSceneProvider {
    MaterialRegistry materials_;
    const MaterialId rock_ = materials_.add({"equipment:stone", {.4F, .4F, .4F, 1.F}, true, true});

  public:
    WorldBounds bounds() const noexcept override {
        return {{0,0,0},{2 * kColumnWidth, kChunkSize, 2 * kColumnWidth}};
    }
    SceneBiome biome() const noexcept override { return {"test", "Equipment cover"}; }
    Vec3 spawn() const noexcept override { return {8.F, 4.01F, 8.F}; }
    const MaterialRegistry &materials() const noexcept override { return materials_; }
    MaterialId material(CellCoord cell) const override {
        const bool wall = cell.x == 32 && cell.z >= 16 && cell.z < 32;
        return bounds().contains(cell) && cell.y < (wall ? 24 : 12) ? rock_ : MaterialId{};
    }
    SceneColumnSample sample_column(std::int64_t x, std::int64_t z,
                                    std::span<MaterialId> cells) const override {
        int top{};
        for (std::size_t y = 0; y < cells.size(); ++y) {
            cells[y] = material({x, static_cast<std::int64_t>(y), z});
            if (cells[y])
                top = static_cast<int>(y + 1);
        }
        return {top, {}};
    }
    DistantSurface navigation_surface(std::int64_t x, std::int64_t z) const override {
        return {x == 32 && z >= 16 && z < 32 ? 24 : 12, {.4F, .4F, .4F, 1.F}};
    }
};

class ScimitarSweep : public ::testing::Test {
  protected:
    WorldPlay world{WorldDefinition{std::make_shared<EquipmentCoverRoom>()}, nullptr, hunt_config(),
                    PlayerContent{}};
    std::vector<HitBox> boxes;
    unsigned contacts{};
    birch_demo::DangerousItems items{
        world, birch_demo::DangerousItems::Placements{}, [this] { return std::span<const HitBox>{boxes}; },
        [](birch_demo::DangerousItem) {
            return birch_demo::DangerousItems::AttackModifier{.swordProcs = HitProcs{}};
        },
        true, dangerous_cavern::dungeonWeaponVariants, false};
    static constexpr auto scimitar = dangerous_cavern::dungeonWeaponIds[1];
    static constexpr float damage = 36.F * 1.15F;

    void SetUp() override {
        const auto timeout = std::chrono::steady_clock::now() + 12s;
        while (!world.ready() && std::chrono::steady_clock::now() < timeout) {
            world.pump();
            std::this_thread::sleep_for(1ms);
        }
        ASSERT_TRUE(world.ready());
        world.tick({});
        world.on_hit_confirmed([this](const EntityRegistry &, const EntityHitConfirmed &hit,
                                      GameplayRules::Commands &) {
            if (hit.actor == world.player_handle() && hit.appliedDelta < 0.F)
                ++contacts;
        });
    }

    EntityHandle target(float x, float z, float halfWidth = .12F) {
        const auto foot = world.position() + Vec3{x, 0.F, z};
        const auto id = world.spawn_mortal_entity(foot, {0.F, 100.F, 100.F});
        EXPECT_TRUE(id);
        if (!id) return {};
        boxes.push_back({*id, 0, {foot - Vec3{halfWidth, 0.F, halfWidth},
                                  foot + Vec3{halfWidth, 2.F, halfWidth}}});
        return *id;
    }

    void swing(std::string_view id, WorldItemAction action, Vec3 aim = {0.F, 0.F, 1.F}) {
        const auto item = world.grant_world_item(id);
        ASSERT_TRUE(item);
        ASSERT_TRUE(world.set_equipped_world_item(*item));
        // Turn during windup. Only the view on the contact tick should score.
        const Vec3 initial{0.F, 0.F, -1.F};
        items.set_sword_aim(initial);
        world.tick({}, {}, ItemUseRequest{*item, initial, action});
        ASSERT_TRUE(world.item_cast());
        const auto commit = world.item_cast()->completes;
        ASSERT_LE(commit, world.time() + kWorldTicksPerSecond);
        for (auto tick = world.time() + 1; tick < commit; ++tick) world.tick({});
        ASSERT_EQ(world.time() + 1, commit);
        for (const auto &box : boxes)
            EXPECT_EQ(world.entity_health(box.entity), 100.F);
        items.set_sword_aim(aim);
        world.tick({});
        EXPECT_FALSE(world.item_cast());
        world.tick({}); // Dispatch the damage facts emitted by the item commit.
    }
};

TEST_F(ScimitarSweep, PrimaryHitsBothEdgesAndCentreOncePerVisibleEnemyAtCommit) {
    // Start with the hidden enemy so input order cannot stand in for nearest contact.
    const auto hidden = target(0.F, 2.8F);
    const auto left = target(-1.65F, 2.86F, .08F);
    const auto front = target(0.F, 1.8F, .26F);
    auto secondRegion = boxes.back();
    secondRegion.region = 1;
    secondRegion.start.min.x += .2F;
    secondRegion.start.max.x += .2F;
    boxes.push_back(secondRegion);
    const auto right = target(1.65F, 2.86F, .08F);
    const auto behind = target(0.F, -1.8F);
    const auto outside = target(-1.55F, 2.1F);
    const auto distant = target(-1.05F, 3.55F, .08F);
    swing(scimitar, WorldItemAction::primary);
    EXPECT_EQ(contacts, 3U);
    for (auto id : {left, front, right})
        EXPECT_EQ(world.entity_health(id), 100.F - damage);
    for (auto id : {hidden, behind, outside, distant})
        EXPECT_EQ(world.entity_health(id), 100.F);
}

TEST_F(ScimitarSweep, EachRayStopsAtTerrain) {
    // The wall is 2.67 m east. Only the off-centre ray reaches it.
    const auto exposed = target(1.7F, 1.7F);
    const auto covered = target(3.13F, .92F, .09F);
    swing(scimitar, WorldItemAction::primary, normalized(Vec3{1.F, 0.F, 1.F}));
    EXPECT_EQ(world.entity_health(exposed), 100.F - damage);
    EXPECT_EQ(world.entity_health(covered), 100.F);
}

TEST_F(ScimitarSweep, AimedShellBlocksTheSameEnemysExposedSide) {
    const auto crab = target(0.F, 2.2F, .48F);
    const auto shell = world.position() + Vec3{0.F, 0.F, 1.5F};
    boxes.push_back({crab, 1, {shell - Vec3{.12F, 0.F, .08F}, shell + Vec3{.12F, 2.F, .08F}}, {}, true});
    const auto flank = target(.95F, 2.F);
    swing(scimitar, WorldItemAction::primary);
    EXPECT_EQ(world.entity_health(crab), 100.F);
    EXPECT_EQ(world.entity_health(flank), 100.F - damage);
}

TEST_F(ScimitarSweep, HeavySwingKeepsTheSingleForwardHit) {
    const auto front = target(0.F, 2.F);
    const auto flank = target(.85F, 2.F);
    swing(scimitar, WorldItemAction::secondary);
    EXPECT_EQ(world.entity_health(front), 100.F - damage);
    EXPECT_EQ(world.entity_health(flank), 100.F);
}

TEST_F(ScimitarSweep, OrdinarySwordKeepsTheSingleForwardHit) {
    const auto front = target(0.F, 2.F);
    const auto flank = target(.85F, 2.F);
    swing(birch_demo::dangerous_item_spec(birch_demo::DangerousItem::sword).id, WorldItemAction::primary);
    EXPECT_EQ(world.entity_health(front), 64.F);
    EXPECT_EQ(world.entity_health(flank), 100.F);
}

TEST(ClassEquipment, ImpactAndFluxBombsCheckMovingTargetsAndCoverOnTheirOwnDamageTicks) {
    using namespace dangerous_cavern;
    WorldPlay world{WorldDefinition{std::make_shared<EquipmentCoverRoom>()}, nullptr, hunt_config(),
                    PlayerContent{.experience = experienceRange}};
    const auto readyUntil = std::chrono::steady_clock::now() + 12s;
    while (!world.ready() && std::chrono::steady_clock::now() < readyUntil) {
        world.pump();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(world.ready());
    const auto ranger = world.player_handle();
    const auto mage = world.spawn_mortal_entity({8.F, 4.01F, 7.75F}, {0.F, 100.F, 100.F});
    const Vec3 near{9.6F, 4.F, 9.1F}, behind{11.4F, 4.F, 8.F};
    const auto exposed = world.spawn_mortal_entity(near, {0.F, 100.F, 100.F});
    const auto hidden = world.spawn_mortal_entity(behind, {0.F, 100.F, 100.F});
    const auto leaving = world.spawn_mortal_entity({10.F, 4.F, 10.2F}, {0.F, 100.F, 100.F});
    const auto entering = world.spawn_mortal_entity({10.F, 4.F, 4.5F}, {0.F, 100.F, 100.F});
    ASSERT_TRUE(mage && exposed && hidden && leaving && entering);
    auto levelFiveXp = experienceRange;
    levelFiveXp.initial = levelThresholds[4];
    ASSERT_TRUE(world.attach_actor_experience(*mage, levelFiveXp));
    ASSERT_TRUE(world.grant_player_experience(levelThresholds[4]));
    ASSERT_TRUE(ClassEquipment::grant(world, ranger, Discipline::ranged));
    ASSERT_TRUE(ClassEquipment::grant(world, *mage, Discipline::magic));
    std::array boxes{HitBox{*exposed}, HitBox{*hidden}, HitBox{*leaving}, HitBox{*entering}};
    const auto targets = [&] {
        for (auto &box : boxes) {
            const auto feet = world.entities().get(box.entity)->position;
            box.start = {feet - Vec3{.2F, 0.F, .2F}, feet + Vec3{.2F, 1.8F, .2F}};
        }
        return std::span<const HitBox>{boxes};
    };
    const auto eligible = [](EntityHandle, EntityHandle, bool stun) { return !stun; };
    unsigned rangerHits{}, mageHits{};
    world.on_hit_confirmed([&](const EntityRegistry &, const EntityHitConfirmed &hit, GameplayRules::Commands &) {
        if (hit.target == *exposed && hit.appliedDelta < 0.F) {
            rangerHits += hit.actor == ranger;
            mageHits += hit.actor == *mage;
        }
    });
    ClassEquipment equipment;
    ASSERT_TRUE(equipment.cast(world, ranger, Discipline::ranged, {1.F, 0.F, 0.F}, targets, eligible));
    ASSERT_TRUE(equipment.cast(world, *mage, Discipline::magic, {1.F, 0.F, 0.F}, targets, eligible));
    unsigned steps{};
    for (unsigned tick = 0; tick < fluxChargeTicks + second; ++tick) {
        world.tick({});
        if (world.entity_health(*leaving) == 70.F && steps < 28U) {
            for (const auto body : {*leaving, *entering})
                ASSERT_TRUE(world.try_grounded_actor_step(body, {0.F, 0.F, .05F}, .15F, 1.F));
            ++steps;
        }
        equipment.step(world, targets, eligible);
    }
    EXPECT_EQ(steps, 28U);
    EXPECT_EQ(world.entity_health(*exposed), 30.F);
    EXPECT_EQ(world.entity_health(*hidden), 100.F);
    EXPECT_EQ(world.entity_health(*leaving), 70.F);
    EXPECT_EQ(world.entity_health(*entering), 60.F);
    EXPECT_EQ(rangerHits, 1U);
    EXPECT_EQ(mageHits, 1U);
}

TEST(Knockwater, DensHaveClearSolidHomesAndMatchTheAuthoredProgression) {
    const auto scene = kw::scene();
    float xp{};
    for (unsigned i = 0; i < kw::formations.size(); ++i) {
        const auto group = kw::formations[i];
        for (unsigned j = 0; j < group.count; ++j) {
            SCOPED_TRACE(i * 10 + j);
            const auto p = kw::camps[i] + kw::denOffsets[j];
            const auto voxel = [](float v) { return static_cast<int>(std::floor(v * 3.F)); };
            for (float dx : {-.29F, .29F})
                for (float dz : {-.29F, .29F}) {
                    const CellCoord c{voxel(p.x + dx), voxel(p.y), voxel(p.z + dz)};
                    EXPECT_TRUE(scene->materials()[scene->material({c.x, c.y - 1, c.z})].solid);
                    for (int y = 0; y < 6; ++y)
                        EXPECT_FALSE(
                            scene->materials()[scene->material({c.x, c.y + y, c.z})].solid);
                }
            xp += kw::profile(group.members[j]).health;
        }
        if (i == 4)
            EXPECT_EQ(xp, 363.F);
        if (i == 7)
            EXPECT_EQ(xp, 746.F);
    }
    EXPECT_EQ(xp, 1499.F);
    EXPECT_EQ(dangerous_cavern::progression(xp).level, 5U);
}

TEST(Knockwater, AlertDoesNotRequireXpAndClosesALongSightline) {
    Hunt h;
    h.award = false;
    // The horizontal run along the pale shelf has no room membership.
    for (const float range : {39.F, 30.F}) {
        SCOPED_TRACE(range);
        ASSERT_TRUE(h.arrive(kw::camps[9] + Vec3{range, 0, 0}));
        std::vector<Vec3> observers;
        h.combat.append_observers(observers);
        EXPECT_LE(observers.size(), 1U);
        h.world.stream_actor_positions(observers);
        const auto deadline = std::chrono::steady_clock::now() + 12s;
        while (!h.body(kw::Species::shade) && std::chrono::steady_clock::now() < deadline) {
            h.world.pump();
            h.step();
            std::this_thread::sleep_for(1ms);
        }
        ASSERT_TRUE(h.body(kw::Species::shade));
        const auto id = *h.body(kw::Species::shade);
        const auto start = h.world.entities().get(id)->position;
        const auto open = h.trace(h.world.eye(), start + Vec3{0, 1.15F, 0});
        ASSERT_EQ(open.status, HitStatus::target);
        ASSERT_EQ(open.entity, id);
        ASSERT_TRUE(h.world.apply_entity_hit(h.party[0], id, Attribute::health, -11.F));
        ASSERT_TRUE(h.until(
            [&] { return length(h.world.entities().get(id)->position - start) > .35F; }, 120));
        EXPECT_EQ(h.xp(h.party[0]), 0.F);
        ASSERT_TRUE(h.until(
            [&] { return length(h.world.entities().get(id)->position - start) > 4.F; }, 240));
        EXPECT_EQ(h.world.entity_health(id), 34.F);
        h.combat.reset();
    }
}

TEST(Knockwater, CreelbackBasketBlocksTheFacingLaneButExposesItsFlank) {
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[4] + Vec3{-4.F, 0, 0}));
    const auto id = h.body(kw::Species::creelback);
    ASSERT_TRUE(id);
    const auto pose = *h.pose(kw::Species::creelback);
    const Vec3 ahead{std::cos(pose.yaw), 0, std::sin(pose.yaw)};
    const auto heart = pose.feet + Vec3{0, .61F, 0};
    const auto front = h.trace(heart + ahead * 2.5F, heart);
    EXPECT_EQ(front.status, HitStatus::blocked);
    EXPECT_TRUE(h.combat.shell_contact(front));
    const auto back = h.trace(heart - ahead * 2.5F, heart);
    EXPECT_EQ(back.status, HitStatus::target);
    EXPECT_EQ(back.entity, id);
    EXPECT_FALSE(h.combat.shell_contact(back));
}

TEST(Knockwater, CreelbackSweepFollowsBothClawsAndLeavesRoomOutsideThePincers) {
    for (const float side : {-1.F, 1.F}) {
        bool crosses = false;
        for (unsigned i = 1; i <= kw::CreelbackPose::sweepTicks / 2; ++i) {
            const float t = static_cast<float>(i) / kw::CreelbackPose::sweepTicks;
            const float before = t - 1.F / kw::CreelbackPose::sweepTicks;
            crosses |= kw::creelback_contact({2.64F, 0, side * .3F}, before, t).has_value();
            EXPECT_FALSE(kw::creelback_contact({.25F, 0, side * 2.5F}, before, t));
            EXPECT_FALSE(kw::creelback_contact({1.8F, 1.4F, side * .5F}, before, t));
            EXPECT_FALSE(kw::creelback_contact({-.7F, 0, 0}, before, t));
        }
        EXPECT_TRUE(crosses);
    }
}

TEST(Knockwater, CreelbackRecoveryMovesArmorBehindTheBodyAfterOneContact) {
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[4] + Vec3{-1.6F, 0, -1.6F}));
    ASSERT_TRUE(h.until(
        [&] {
            const auto crab = h.pose(kw::Species::creelback);
            return crab && crab->action == kw::recover;
        },
        210));
    EXPECT_EQ(h.world.health(), 78.F);
    const auto pose = *h.pose(kw::Species::creelback);
    const Vec3 ahead{std::cos(pose.yaw), 0, std::sin(pose.yaw)};
    const auto heart = pose.feet + Vec3{0, .61F, 0};
    const auto front = h.trace(heart + ahead * 2.5F, heart);
    EXPECT_EQ(front.status, HitStatus::target);
    EXPECT_EQ(front.entity, h.body(kw::Species::creelback));
    EXPECT_TRUE(h.combat.shell_contact(h.trace(heart - ahead * 2.5F, heart)));
}

TEST(Knockwater, ShadeFiresOnceAtItsLockedPointAndTheProjectileCanBeDodged) {
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[1] + Vec3{-5.F, 0, 0}));
    const auto windup = [&] {
        const auto a = h.pose(kw::Species::shade);
        return a && a->action == kw::loadBolt;
    };
    ASSERT_TRUE(h.until(windup, 180));
    const auto old = h.pose(kw::Species::shade)->locked;
    ASSERT_TRUE(h.arrive(kw::camps[1] + Vec3{-6.F, 0, 2.5F}));
    ASSERT_TRUE(windup());
    EXPECT_EQ(h.pose(kw::Species::shade)->locked, old);
    ASSERT_TRUE(h.until([&] { return !h.world.game_projectiles().empty(); }, 100));
    ASSERT_TRUE(h.until([&] { return h.missed; }, 190));
    EXPECT_EQ(h.missed, 1U);
    EXPECT_EQ(h.world.health(), 100.F);
}

TEST(Knockwater, WardStopsARealSkipperForOneSecondAndItAttacksAgain) {
    Hunt h;
    using namespace dangerous_cavern;
    ASSERT_TRUE(h.arrive(kw::camps[0] + Vec3{-4.F,0,0}));
    DisciplineActions mage(h.world,Discipline::magic);
    const auto actor = h.body(kw::Species::skipper);
    ASSERT_TRUE(actor);
    ASSERT_TRUE(h.world.use_ability(mage.request()));
    ASSERT_TRUE(h.until([&]{return ward_stunned(h.world,*actor);}, 400));
    const auto at = h.world.entities().get(*actor)->position;
    for (unsigned i=0;i<second;++i) {
        ASSERT_TRUE(ward_stunned(h.world,*actor));
        ASSERT_EQ(h.world.entities().get(*actor)->position, at);
        ASSERT_EQ(h.world.health(),100.F);
        h.step();
    }
    EXPECT_FALSE(ward_stunned(h.world,*actor));
    EXPECT_TRUE(h.until([&]{return h.world.health() < 100.F;},480));
}

TEST(Knockwater, DropCueTracksBothArrowsAndStopsAtCover) {
    using namespace dangerous_cavern;
    using namespace birch_demo::dangerous_item_detail;
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[0] + Vec3{-4.F,0,0}));
    const auto eye = h.world.eye();
    const auto direction = normalized(Vec3{1.F,-.14F,0});
    const auto ray = [&](Vec3 a,Vec3 b){return kw::sightline(h.world.terrain(),a,b);};
    for (const auto flight : {birch_demo::ArrowFlight{},bullseyeFlight})
    for (const auto &v : std::array<const birch_demo::DangerousWeaponVariant*,2>{nullptr,&dungeonWeaponVariants[2]}) {
        const auto preview = aim::predict(eye,direction,v,{},ray,flight);
        ASSERT_TRUE(preview.voxel);
        const auto speed = flight.speed * (v ? v->speedScale : 1.F);
        if (flight.acceleration == Vec3{}) {
            EXPECT_NEAR(speed,v ? 85.5F : 57.F,.001F);
            EXPECT_LT(length(cross(preview.point-eye,direction)),.001F);
        } else {
            EXPECT_NEAR(speed,v ? 28.5F : 19.F,.001F);
            EXPECT_LT(preview.point.y,eye.y+direction.y*(preview.point.x-eye.x)/direction.x);
        }
        const auto range = wandBoltRange * (v ? v->rangeScale : 1.F);
        std::optional<PointHit> hit;
        ASSERT_TRUE(h.world.launch_projectile({h.world.player_handle(),eye,direction*speed,
            flight.acceleration,range/speed},{},[&](const PointHit &p,EntityRegistry &){hit=p;}));
        for (unsigned i=0;i<240 && !hit;++i) h.world.tick({});
        ASSERT_TRUE(hit && hit->voxel);
        EXPECT_LT(length(hit->point-preview.point),.015F);
    }
    const Vec3 front = eye+direction*2.F, extent{.4F,.4F,.4F};
    std::array targets{HitBox{{1,1},0,{front-extent,front+extent}}};
    EXPECT_TRUE(aim::predict(eye,direction,nullptr,targets,ray).entity);
    const auto missing = [](Vec3,Vec3){return RayQuery{QueryStatus::missingWorld,{},0.F};};
    EXPECT_EQ(aim::predict(eye,direction,nullptr,targets,missing).status, HitStatus::unavailable);
    aim::Feedback feedback;
    const std::span<const Entity> pickups{};
    EXPECT_EQ(feedback.query(h.world,true,eye,direction,targets,pickups),aim::Focus::hostile);
    const auto behind = eye+direction*24.F;
    targets[0].start={behind-extent,behind+extent};
    EXPECT_EQ(feedback.query(h.world,true,eye,direction,targets,pickups),aim::Focus::none);
    EXPECT_FALSE(aim::tint(aim::Focus::none));
    EXPECT_EQ(aim::station_focus(kw::Use::ice),aim::Focus::friendly);
    EXPECT_EQ(aim::station_focus(kw::Use::supper),aim::Focus::friendly);
    EXPECT_EQ(aim::station_focus(kw::Use::berry),aim::Focus::world);
    EXPECT_EQ(aim::station_focus(kw::Use::board),aim::Focus::interact);
}

TEST(ClassEquipment, DungeonTestStartsEachClassAtLevelFiveWithImmediateEquipment) {
    using namespace dangerous_cavern;
    const auto button = std::ranges::find(titleChoices, TitleChoice::dungeonTest);
    ASSERT_NE(button, titleChoices.end());
    auto cursor = static_cast<std::size_t>(button - titleChoices.begin());
    const auto mode = title_key(cursor, SDL_SCANCODE_RETURN, SDL_KMOD_NONE);
    ASSERT_EQ(mode, TitleChoice::dungeonTest);
    EXPECT_TRUE(character_profile(*mode, "existing-player").empty());
    EXPECT_TRUE(character_profile(*mode, {}).empty());
    EXPECT_EQ(character_profile(TitleChoice::play, "existing-player"), "existing-player");
    EXPECT_FLOAT_EQ(title_experience(TitleChoice::play).initial, 0.F);
    const auto xp = title_experience(*mode);
    ASSERT_FLOAT_EQ(xp.initial, levelThresholds.at(classEquipmentLevel - 1U));
    for (const auto &spec : disciplineSpecs) {
        SCOPED_TRACE(spec.key);
        const auto base = discipline_health({}, spec.id);
        Hunt hunt{PlayerContent{.health = base, .experience = xp}};
        auto &world = hunt.world;
        ASSERT_TRUE(hunt.arrive(kw::spawn));
        ASSERT_EQ(combat_level(world), 5U);
        ASSERT_TRUE(sync_level_health(world, base));
        EXPECT_FLOAT_EQ(world.health(), level_maximum_health(base, 5U));
        EXPECT_FLOAT_EQ(world.health(), world.maximum_health());
        DisciplineActions actions{world, spec.id};
        ASSERT_TRUE(actions.resource());
        EXPECT_EQ(actions.resource()->current, spec.id == Discipline::ranged ? resourceCap / 2U : resourceCap);
        const auto actor = world.player_handle();
        ASSERT_TRUE(ClassEquipment::grant(world, actor, spec.id));
        EXPECT_EQ(ClassEquipment::remaining(world, actor, spec.id), 0U);
        ClassEquipment equipment;
        ASSERT_TRUE(equipment.cast(world, actor, spec.id, {1.F, -.7F, 0.F},
                                   [] { return std::span<const HitBox>{}; },
                                   [](EntityHandle, EntityHandle, bool) { return false; }));
    }
}

TEST(ClassEquipment, RequiresLevelFiveAndMatchesTheActualImpactBombContact) {
    using namespace dangerous_cavern;
    Hunt hunt;
    ASSERT_TRUE(hunt.arrive(kw::spawn));
    auto &world = hunt.world;
    const auto actor = world.player_handle();
    constexpr auto kind = Discipline::ranged;
    ASSERT_TRUE(ClassEquipment::grant(world, actor, kind));
    ClassEquipment equipment;
    const auto aim = normalized(Vec3{1.F, -.7F, 0.F});
    const auto eye = *world.actor_eye(actor);
    const auto velocity = equipmentSpeed * aim;
    const auto hit = trace_class_equipment(world, eye, velocity, equipment_flight_time(velocity), {}, actor);
    ASSERT_TRUE(hit.voxel);
    const auto point = equipment_landing(world, kind, hit);
    ASSERT_TRUE(point);
    const auto dummy = world.spawn_mortal_entity(*point + Vec3{0.F, 0.F, 1.F}, {0.F, 100.F, 100.F});
    ASSERT_TRUE(dummy);
    const auto d = *point + Vec3{0.F, .9F, 1.F};
    constexpr Vec3 half{.18F, .6F, .18F};
    const std::array boxes{HitBox{*dummy, 0, {d - half, d + half}}, HitBox{*dummy, 1, {d - half, d + half}}};
    const auto targets = [&]() { return std::span<const HitBox>{boxes}; };
    const auto eligible = [&](EntityHandle source, EntityHandle target, bool stun) {
        return source == actor && target == *dummy && !stun;
    };
    ASSERT_TRUE(world.grant_player_experience(levelThresholds[4] - 1.F));
    EXPECT_FALSE(equipment.cast(world, actor, kind, aim, targets, eligible));
    EXPECT_TRUE(world.game_projectiles().empty());
    ASSERT_TRUE(world.grant_player_experience(1.F));
    ASSERT_TRUE(equipment.cast(world, actor, kind, aim, targets, eligible));
    ASSERT_EQ(world.game_projectiles().size(), 1U);
    EXPECT_FALSE(equipment.cast(world, actor, kind, aim, targets, eligible));
    EXPECT_EQ(world.entity_health(*dummy), 100.F);
    for (int i = 0; i < 120 && equipment.view(world.time()).empty(); ++i)
        world.tick({});
    const auto effects = equipment.view(world.time());
    ASSERT_EQ(effects.size(), 1U);
    EXPECT_LT(length(effects.front().point - *point), .02F);
    EXPECT_EQ(world.entity_health(*dummy), 70.F); // Two hit regions, one hit.
    EXPECT_GT(ClassEquipment::remaining(world, actor, kind), 11U * second);
}

TEST(ClassEquipment, FluxBombChargesThenHitsEachBodyOnceAndLeavesNoDamageField) {
    using namespace dangerous_cavern;
    Hunt hunt;
    ASSERT_TRUE(hunt.arrive(kw::spawn));
    auto &world = hunt.world;
    const auto actor = world.player_handle();
    constexpr auto kind = Discipline::magic;
    ASSERT_TRUE(ClassEquipment::grant(world, actor, kind));
    ASSERT_TRUE(world.grant_player_experience(levelThresholds[4]));
    ClassEquipment equipment;
    const auto aim = normalized(Vec3{1.F, -.7F, 0.F});
    const auto eye = *world.actor_eye(actor);
    const auto velocity = equipmentSpeed * aim;
    const auto hit = trace_class_equipment(world, eye, velocity, equipment_flight_time(velocity), {}, actor);
    const auto point = equipment_landing(world, kind, hit);
    ASSERT_TRUE(point);
    const auto dummy = world.spawn_mortal_entity(*point + Vec3{0.F, 0.F, 1.F}, {0.F, 100.F, 100.F});
    ASSERT_TRUE(dummy);
    const auto d = *point + Vec3{0.F, .9F, 1.F};
    constexpr Vec3 half{.18F, .6F, .18F};
    const auto late = world.spawn_mortal_entity(*point + Vec3{0.F, 0.F, -1.F}, {0.F, 100.F, 100.F});
    ASSERT_TRUE(late);
    const auto other = d - Vec3{0.F, 0.F, 2.F};
    const std::array boxes{HitBox{*dummy, 0, {d - half, d + half}}, HitBox{*dummy, 1, {d - half, d + half}},
                           HitBox{*late, 0, {other - half, other + half}}};
    bool arrived{};
    const auto targets = [&]() { return std::span<const HitBox>{boxes}.first(arrived ? 3U : 2U); };
    const auto eligible = [&](EntityHandle source, EntityHandle target, bool stun) {
        return source == actor && (target == *dummy || target == *late) && !stun;
    };
    ASSERT_TRUE(equipment.cast(world, actor, kind, aim, targets, eligible));
    ASSERT_EQ(world.game_projectiles().size(), 1U);
    EXPECT_TRUE(world.game_projectiles().front().light);
    EXPECT_EQ(ClassEquipment::remaining(world, actor, kind), 16U * second);
    for (int i = 0; i < 120 && equipment.view(world.time()).empty(); ++i)
        world.tick({});
    const auto effects = equipment.view(world.time());
    ASSERT_EQ(effects.size(), 1U);
    EXPECT_LT(length(effects.front().point - *point), .02F);
    EXPECT_EQ(effects.front().age, 0U);
    EXPECT_EQ(world.entity_health(*dummy), 100.F);
    const auto landed = world.time();
    for (unsigned i = 0; i < 7U * second; ++i) {
        world.tick({});
        equipment.step(world, targets, eligible);
        const auto age = world.time() - landed;
        if (age < 5U * second) {
            const auto charging = equipment.view(world.time());
            ASSERT_EQ(charging.size(), 1U);
            EXPECT_EQ(charging.front().point, effects.front().point);
            EXPECT_EQ(charging.front().age, age);
        }
        if (age == 5U * second) {
            arrived = true;
            equipment.step(world, targets, eligible); // Duplicate tick cannot commit another hit.
        }
        EXPECT_EQ(world.entity_health(*dummy), age >= 5U * second ? 60.F : 100.F);
        EXPECT_EQ(world.entity_health(*late), 100.F);
        EXPECT_EQ(equipment.view(world.time()).empty(), age >= equipment_effect_duration(kind));
    }
    EXPECT_TRUE(equipment.view(world.time()).empty());
    EXPECT_FALSE(equipment.cast(world, actor, kind, aim, targets, eligible));
}

TEST(ClassEquipment, FluxBombRequiresSupportAndCancelsBeforeTheFlash) {
    using namespace dangerous_cavern;
    Hunt hunt;
    ASSERT_TRUE(hunt.arrive(kw::spawn));
    auto &world = hunt.world;
    const auto actor = world.player_handle();
    constexpr auto kind = Discipline::magic;
    ASSERT_TRUE(ClassEquipment::grant(world, actor, kind));
    ASSERT_TRUE(world.grant_player_experience(levelThresholds[4]));
    ClassEquipment equipment;
    const auto dummy = world.spawn_mortal_entity(world.position() + Vec3{.5F,0.F,.5F}, {0.F,100.F,100.F});
    ASSERT_TRUE(dummy);
    const auto eye = *world.actor_eye(actor);
    const std::array boxes{HitBox{*dummy, 0, {eye + Vec3{.4F,-.1F,.4F}, eye + Vec3{.6F,.1F,.6F}}}};
    const auto targets = [&] { return std::span<const HitBox>{boxes}; };
    const auto eligible = [](EntityHandle, EntityHandle, bool) { return true; };
    EXPECT_FALSE(equipment_landing(world, kind, PointHit{HitStatus::clear, 1.F, eye}));
    EXPECT_FALSE(equipment_landing(world, kind, PointHit{HitStatus::target, .5F,
                                  world.position() - Vec3{0.F,.01F,0.F}, *dummy}));
    EXPECT_FALSE(equipment.cast(world, actor, kind, {}, targets, eligible));
    EXPECT_EQ(ClassEquipment::remaining(world, actor, kind), 0U);
    ASSERT_TRUE(equipment.cast(world, actor, kind, {1.F,0.F,1.F}, targets, eligible));
    for (unsigned i = 0; i < second && equipment.view(world.time()).empty(); ++i)
        world.tick({});
    const auto effects = equipment.view(world.time());
    ASSERT_EQ(effects.size(), 1U);
    EXPECT_NEAR(effects.front().point.y, world.position().y, .12F);
    equipment.cancel(world, actor);
    EXPECT_TRUE(equipment.view(world.time()).empty());
    for (unsigned i = 0; i <= fluxChargeTicks; ++i) {
        world.tick({});
        equipment.step(world, targets, eligible);
    }
    EXPECT_EQ(world.entity_health(*dummy), 100.F);
}

TEST(ClassEquipment, FluxOrbSitsLowBurstsOnceAndGoesDark) {
    using namespace dangerous_cavern;
    Hunt hunt;
    ASSERT_TRUE(hunt.arrive(kw::spawn));
    const auto &world = hunt.world;
    constexpr auto kind = Discipline::magic;
    const auto point = world.position() + Vec3{0.F,.035F,0.F};
    const std::array effects{EquipmentEffectView{point, kind, 0}};
    const auto eye = world.eye();
    DrawList scene, air;
    std::optional<PointLight> light;
    const auto draw = [&](double age) {
        scene.vertices.clear();
        air.vertices.clear();
        light.reset();
        draw_equipment_effects(scene, air, eye, effects, age, light, world);
    };
    draw(0);
    ASSERT_TRUE(light && !scene.vertices.empty() && !air.vertices.empty());
    const auto charging = light->color;
    for (const auto &v : scene.vertices) {
        EXPECT_EQ(v.normal, kEmissiveWorldNormal);
        EXPECT_LT(v.position.y - point.y, .4F);
    }
    draw(fluxChargeTicks);
    ASSERT_TRUE(light);
    EXPECT_GT(light->color.z, charging.z);
    draw(fluxChargeTicks + equipmentBurstTicks / 2U);
    EXPECT_TRUE(light && scene.vertices.empty() && !air.vertices.empty());
    draw(equipment_effect_duration(kind));
    EXPECT_TRUE(!light && scene.vertices.empty() && air.vertices.empty());
}

TEST(ClassEquipment, StunBombStopsARealSlateSkipper) {
    using namespace dangerous_cavern;
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[0] + Vec3{-4.F, 0.F, 0.F}));
    const auto enemy = h.body(kw::Species::skipper);
    ASSERT_TRUE(enemy);
    const auto caster = h.world.player_handle();
    ASSERT_TRUE(ClassEquipment::grant(h.world, caster, Discipline::melee));
    ASSERT_TRUE(h.world.grant_player_experience(levelThresholds[4]));
    ClassEquipment equipment;
    const auto old = h.world.entities().get(*enemy)->position;
    const auto eye = *h.world.actor_eye(caster);
    const auto targets = [&] { return h.combat.hit_boxes(); };
    const auto eligible = [&](EntityHandle source, EntityHandle target, bool stun) {
        return h.combat.equipment_target(source, target, stun);
    };
    ASSERT_TRUE(equipment.cast(h.world, caster, Discipline::melee,
                                normalized(old + Vec3{0.F, .18F, 0.F} - eye), targets, eligible));
    for (unsigned i = 0; i < second && !ward_stunned(h.world, *enemy); ++i)
        h.world.tick({});
    ASSERT_TRUE(ward_stunned(h.world, *enemy));
    for (unsigned i = 0; i + 1 < equipmentStunTicks; ++i) {
        ASSERT_TRUE(ward_stunned(h.world, *enemy));
        h.step();
        EXPECT_EQ(h.world.entities().get(*enemy)->position, old);
    }
    EXPECT_FALSE(ward_stunned(h.world, *enemy));
    EXPECT_EQ(h.world.health(), 100.F);
}

TEST(Knockwater, SkipperWarnsBeforeLeapingAndCanHitAStationaryPlayer) {
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[0] + Vec3{-4.F, 0, 0}));
    ASSERT_TRUE(h.until(
        [&] {
            auto a = h.pose(kw::Species::skipper);
            return a && a->action == kw::loadRush;
        },
        180));
    EXPECT_EQ(h.world.health(), 100.F);
    ASSERT_TRUE(h.until([&] { return h.world.health() < 100.F; }, 180));
    EXPECT_EQ(h.world.health(), 84.F);
}

TEST(Knockwater, SkipperFlanksAnOverhangThatClearsItsEyesButBlocksItsBody) {
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[0] + Vec3{-4.5F, 0, 0}));
    // Real streamed collision. At 1.33 m the ledge clears the sight ray but
    // catches the motor even before the leaper reaches the top of its arc.
    const auto rock = h.world.definition().material({249, 482, 255});
    ASSERT_TRUE(h.world.definition().materials()[rock].solid);
    std::vector<VoxelEdit> wall;
    for (int y = 487; y < 495; ++y)
        for (int z = 249; z < 261; ++z)
            wall.push_back({{242, y, z}, rock, MaterialId{}});
    auto status = TerrainEditStatus::idle;
    const auto deadline = std::chrono::steady_clock::now() + 6s;
    do {
        h.world.pump();
        h.world.tick({});
        if (status == TerrainEditStatus::idle || status == TerrainEditStatus::unavailable)
            status = h.world.submit_terrain_edit(wall, [&](auto result) { status = result; });
        std::this_thread::sleep_for(1ms);
    } while ((status == TerrainEditStatus::preparing || status == TerrainEditStatus::ready ||
              status == TerrainEditStatus::unavailable) &&
             std::chrono::steady_clock::now() < deadline);
    ASSERT_EQ(status, TerrainEditStatus::committed);
    ASSERT_TRUE(h.body(kw::Species::skipper));
    unsigned blockedRushes{};
    float flank{};
    for (unsigned tick = 0; tick < 750 && h.world.health() == 100.F; ++tick) {
        h.step();
        auto a = h.pose(kw::Species::skipper);
        ASSERT_TRUE(a);
        if (a->action == kw::rush && a->phaseTick == 0 && a->feet.x > 81.F &&
            std::abs(a->feet.z - 85.F) < 2.F)
            ++blockedRushes;
        flank = std::max(flank, std::abs(a->feet.z - 85.F));
    }
    EXPECT_EQ(blockedRushes, 0U);
    EXPECT_GT(flank, 2.3F);
    EXPECT_EQ(h.world.health(), 84.F);
}

TEST(Knockwater, SharedCreditIsEarnedByActiveParticipantsAndClampsOverkill) {
    Hunt h;
    ASSERT_TRUE(h.arrive(kw::camps[1] + Vec3{-5.F, 0, 0}));
    const auto friendId = h.world.spawn_mortal_entity(kw::camps[1] + Vec3{4, 0, -1}, {0, 100, 100});
    ASSERT_TRUE(friendId &&
                h.world.attach_actor_experience(*friendId, dangerous_cavern::experienceRange));
    h.party.push_back(*friendId);
    const auto id = h.body(kw::Species::shade);
    ASSERT_TRUE(id);
    ASSERT_TRUE(h.world.apply_entity_hit(h.party[0], *id, Attribute::health, -10.F));
    h.step();
    EXPECT_EQ(h.xp(h.party[0]), 10.F);
    EXPECT_EQ(h.xp(*friendId), 0.F);
    ASSERT_TRUE(h.world.apply_entity_hit(*friendId, *id, Attribute::health, -8.F));
    h.step();
    EXPECT_EQ(h.xp(h.party[0]), 18.F);
    EXPECT_EQ(h.xp(*friendId), 8.F);
    h.party.pop_back();
    ASSERT_TRUE(h.world.apply_entity_hit(h.party[0], *id, Attribute::health, -1000.F));
    h.step();
    EXPECT_EQ(h.xp(h.party[0]), 45.F);
    EXPECT_EQ(h.xp(*friendId), 8.F);
    EXPECT_FALSE(h.world.entity_alive(*id));
}

TEST(Knockwater, TwoBankRescueNeedsRecoveriesAndDoesNotStartTheTarn) {
    Hunt h;
    h.state.view.fishery = 2;
    ASSERT_TRUE(h.arrive(kw::knockBanks[0] + Vec3{-1, 0, 1.8F}));
    ASSERT_FALSE(h.combat.unsnag(h.party[0]));
    for (unsigned i = 0; i < 2; ++i) {
        if (i)
            ASSERT_TRUE(h.arrive(kw::knockBanks[i] + Vec3{1, 0, 1.8F}));
        h.combat.call_knock(i);
        ASSERT_TRUE(h.until([&] { return kw::gill_exposed(h.state.view, i); }, 970));
        EXPECT_FALSE(kw::gill_exposed(h.state.view, 1U-i));
        ASSERT_TRUE(h.combat.unsnag(h.party[0]));
        EXPECT_FALSE(kw::gill_exposed(h.state.view, i));
        if (i == 0) {
            const auto boss = h.body(kw::Species::knock);
            ASSERT_TRUE(boss);
            EXPECT_TRUE(h.combat.equipment_target(h.party[0], *boss, false));
            EXPECT_FALSE(h.combat.equipment_target(h.party[0], *boss, true));
        }
        EXPECT_FALSE(h.combat.unsnag(h.party[0]));
    }
    h.step();
    EXPECT_EQ(h.state.view.snags, 3);
    EXPECT_EQ(h.state.view.fishery, 3);
    EXPECT_FALSE(h.body(kw::Species::knock));
    EXPECT_EQ(h.state.view.phase, 0);
    EXPECT_FALSE(h.state.view.cleared);
}

TEST(Knockwater, HangingWoodRequiresAnAlignedEmptyLaneAndNeverSpawnsASecondBoss) {
    Hunt h;
    const auto bait = kw::roots - Vec3{4.F, 0, 0};
    ASSERT_TRUE(h.arrive(bait));
    ASSERT_TRUE(h.until([&] { return h.state.view.charge; }, 120));
    EXPECT_FALSE(h.body(kw::Species::hart));
    ASSERT_TRUE(h.until([&] { return h.world.health() < 100.F; }, 300));
    EXPECT_EQ(h.world.health(), 68.F);
    ASSERT_TRUE(h.until([&] { return !h.state.view.charge; }, 40));
    EXPECT_FALSE(h.state.breakRoots);
    ASSERT_TRUE(h.until([&] { return h.state.view.charge; }, 240));
    ASSERT_TRUE(h.arrive(bait + Vec3{0, 0, 2.5F}));
    ASSERT_TRUE(h.until([&] { return h.state.breakRoots; }, 300));
    EXPECT_EQ(h.state.view.phase, 0);
    EXPECT_EQ(h.world.health(), 68.F);
}

TEST(Knockwater, TheHartCircuitsPastTheFinsAndThreatensTheLanding) {
    Hunt h;
    h.state.view.phase = 1;
    h.state.players[1].entered = true;
    ASSERT_TRUE(h.arrive(kw::huntLanding));
    ASSERT_TRUE(h.until(
        [&] {
            const auto e = h.pose(kw::Species::hart);
            return e && (e->action == kw::loadRush || e->action == kw::loadSweep);
        },
        1200));
    EXPECT_EQ(h.world.health(), 100.F);
    ASSERT_TRUE(h.until([&] { return h.world.health() < 100.F; }, 1600));
    EXPECT_LT(h.world.health(), 80.F);
}

TEST(Knockwater, TrueTracksTradeRiskForAFreeOpening) {
    Hunt h;
    h.state.view.phase = 1;
    h.state.players[1].entered = h.state.trueTrack = true;
    ASSERT_TRUE(h.arrive(kw::huntLanding));
    ASSERT_TRUE(h.until([&] { return h.body(kw::Species::hart).has_value(); }, 360));
    const auto pose = *h.pose(kw::Species::hart);
    EXPECT_EQ(pose.action, kw::recover);
    EXPECT_EQ(pose.feet, kw::circuit[5]);
    EXPECT_LT(length(pose.feet - kw::huntLanding), 7.F);
    ASSERT_TRUE(h.until([&] { return h.pose(kw::Species::hart)->action != kw::recover; }, 280));
    EXPECT_EQ(h.world.health(), 100.F);
}

TEST(Knockwater, HartStagesAddOneRealShadeAndAHarmlessEchoThenCreditEntrants) {
    Hunt h;
    h.state.view.phase = 1;
    h.state.players[1].entered = h.state.players[2].entered = true;
    ASSERT_TRUE(h.arrive(kw::huntLanding));
    ASSERT_TRUE(h.until([&] { return h.body(kw::Species::hart).has_value(); }, 360));
    const auto id = *h.body(kw::Species::hart);
    EXPECT_TRUE(h.combat.equipment_target(h.party[0], id, false));
    EXPECT_FALSE(h.combat.equipment_target(h.party[0], id, true));
    EXPECT_EQ(h.world.entity_health(id), 1180.F);
    ASSERT_TRUE(h.world.apply_entity_hit(h.party[0], id, Attribute::health, -423.F));
    h.step();
    EXPECT_EQ(h.state.view.phase, 2);
    ASSERT_TRUE(h.body(kw::Species::shade));
    ASSERT_TRUE(h.world.apply_entity_hit(h.party[0], id, Attribute::health, -411.F));
    h.step();
    EXPECT_EQ(h.state.view.phase, 3);
    EXPECT_TRUE(h.pose(kw::Species::echo));
    EXPECT_FALSE(h.body(kw::Species::echo));
    ASSERT_TRUE(h.world.apply_entity_hit(h.party[0], id, Attribute::health, -1000.F));
    h.step();
    EXPECT_EQ(h.state.view.phase, 4);
    EXPECT_TRUE(h.state.view.complete && h.state.view.cleared);
    EXPECT_TRUE(h.state.players[1].eligible && h.state.players[2].eligible);
    EXPECT_FALSE(h.body(kw::Species::hart));
    EXPECT_FALSE(h.body(kw::Species::shade));
    EXPECT_EQ(h.xp(h.party[0]), 1180.F);
}

TEST(Knockwater, HartPacingAndSharedXpAtFixedBowCadence) {
    namespace items = birch_demo::dangerous_item_detail;
    // Controlled DPS comparison, not a traversal or survival time. Model a successful, ordinary
    // bow hit every third draw/recovery cycle. Stagger the party, bypass aim, travel and crits,
    // and give stationary players enough health to keep attacking through every boss phase.
    constexpr auto cycle = 3 * (items::bowDrawTicks + items::bowRecoveryTicks);
    constexpr auto stagger = kWorldTicksPerSecond / 10;
    constexpr std::array lanes{0.F, 1.4F, -1.4F, 2.8F, -2.8F};
    constexpr AttributeRange health{0.F, 10000.F, 10000.F};
    auto xp = dangerous_cavern::experienceRange;
    xp.initial = 1499.F; // Main route, without the Fishery.
    auto previous = 90 * kWorldTicksPerSecond;
    for (const unsigned count : {1U, 2U, 5U}) {
        SCOPED_TRACE(count);
        Hunt h{{.health = health, .experience = xp}};
        ASSERT_TRUE(h.arrive(kw::huntLanding));
        for (unsigned i = 1; i < count; ++i) {
            const auto actor =
                h.world.spawn_mortal_entity(kw::huntLanding + Vec3{0, 0, lanes[i]}, health);
            ASSERT_TRUE(actor);
            ASSERT_TRUE(h.world.attach_actor_experience(*actor, xp));
            h.party.push_back(*actor);
        }
        for (unsigned i = 1; i <= count; ++i)
            h.state.players[i].entered = true;
        h.state.view.phase = 1;
        ASSERT_TRUE(h.until([&] { return h.body(kw::Species::hart).has_value(); }, 360));
        const auto boss = *h.body(kw::Species::hart);
        const float budget = 780.F + 400.F * static_cast<float>(count - 1);
        ASSERT_EQ(h.world.entity_health(boss), budget);
        const auto start = h.world.time();
        unsigned hits{};
        for (GrowthTick t = 0; t < 90 * kWorldTicksPerSecond && !h.state.view.complete; ++t) {
            for (unsigned i = 0; i < count; ++i) {
                const auto first = items::bowDrawTicks + i * stagger;
                if (t < first || (t - first) % cycle != 0)
                    continue;
                const auto actor = h.party[i];
                const auto attack = dangerous_cavern::scale_weapon_attack(
                    h.world, actor, birch_demo::DangerousItem::bow);
                ASSERT_TRUE(h.world.apply_entity_hit(actor, boss, Attribute::health,
                                                     -items::bowBaseDamage * attack.damageScale));
                ++hits;
            }
            h.step();
        }
        ASSERT_TRUE(h.state.view.complete);
        const auto duration = h.world.time() - start;
        EXPECT_LT(duration, previous);
        previous = duration;
        std::cout << "Hart " << count << "P, " << hits << " regular hits, "
                  << static_cast<double>(duration) / kWorldTicksPerSecond << " s, XP gained";
        const auto opening = items::bowBaseDamage *
            dangerous_cavern::level_scale(dangerous_cavern::progression(xp.initial).level);
        for (unsigned i = 0; i < count; ++i) {
            const auto gained = h.xp(h.party[i]) - xp.initial;
            std::cout << ' ' << gained;
            // A new participant can miss earlier hits before joining in the opening volley.
            EXPECT_GE(gained, budget - opening * static_cast<float>(i) - .05F);
            EXPECT_LE(gained, budget + .05F);
            EXPECT_TRUE(h.state.players.at(i + 1).eligible);
        }
        std::cout << '\n';
    }
}

TEST(Knockwater, WithdrawalDiscardsLiveTarnThreatsAndKeepsTheEarnedXp) {
    Hunt h;
    h.state.view.phase = 1;
    h.state.players[1].entered = true;
    ASSERT_TRUE(h.arrive(kw::huntLanding));
    ASSERT_TRUE(h.until([&] { return h.body(kw::Species::hart).has_value(); }, 360));
    const auto id = *h.body(kw::Species::hart);
    EXPECT_EQ(h.world.entity_health(id), 780.F);
    ASSERT_TRUE(h.world.apply_entity_hit(h.party[0], id, Attribute::health, -300.F));
    h.step();
    h.party.clear();
    h.step();
    EXPECT_EQ(h.state.view.phase, 0);
    EXPECT_FALSE(h.state.players[1].entered || h.state.players[1].eligible || h.state.view.cleared);
    EXPECT_FALSE(h.world.entity_alive(id));
    EXPECT_TRUE(h.world.game_projectiles().empty());
    EXPECT_EQ(h.xp(h.world.player_handle()), 300.F);
}

TEST(Knockwater, FiveAtTheTracksGetSeparateLandingsAndKeepTheirLockedBossBudget) {
    WorldPlay play{kw::load_pack(path_from_utf8(BIRCH_CAVERN_DUNGEON_TEST_PACK)), nullptr,
                   hunt_config(), PlayerContent{.experience = dangerous_cavern::experienceRange},
                   kw::bounds};
    std::vector<EntityHandle> party{play.player_handle()};
    kw::ExpeditionState state;
    const auto id = [](EntityHandle actor) { return kw::PlayerId{actor.index} + 1; };
    kw::ExpeditionRuntime run{
        play, state,       [](auto) {}, [&] { return std::span<const EntityHandle>{party}; },
        id,   [](auto) {}, true};
    play.teleport(kw::huntStart + Vec3{0, 0, 4.F});
    const auto deadline = std::chrono::steady_clock::now() + 30s;
    while (!play.ready() && std::chrono::steady_clock::now() < deadline) {
        play.pump();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_TRUE(play.ready());
    for (float dz : {-3.F, -1.5F, 0.F, 1.5F}) {
        const auto partner =
            play.spawn_mortal_entity(kw::huntStart + Vec3{0, 0, dz}, {0, 100, 100});
        ASSERT_TRUE(partner);
        ASSERT_TRUE(play.step_actor_motor(*partner, {}));
        party.push_back(*partner);
    }
    const auto target = kw::huntStart + Vec3{0, .48F, 2.5F};
    ASSERT_TRUE(play.interact(party[0], normalized(target - play.eye())));
    const auto step = [&] {
        play.pump();
        run.pre_tick();
        play.tick({});
        run.post_tick();
    };
    while (!state.view.phase && std::chrono::steady_clock::now() < deadline) {
        step();
        std::this_thread::sleep_for(1ms);
    }
    ASSERT_EQ(state.view.phase, 1);
    for (const auto p : party) {
        ASSERT_TRUE(state.players.at(id(p)).entered);
        const auto feet = play.entities().get(p)->position;
        EXPECT_LT(length(feet - kw::huntLanding), 3.F);
        for (const auto q : party)
            if (p != q)
                EXPECT_GT(length(feet - play.entities().get(q)->position), 1.F);
    }
    const auto boxes = run.combat().hit_boxes();
    ASSERT_FALSE(boxes.empty());
    const auto hart = boxes.front().entity;
    EXPECT_EQ(play.entity_health(hart), 2380.F);
    ASSERT_TRUE(play.apply_entity_hit(hart, party[3], Attribute::health, -200.F));
    step();
    EXPECT_EQ(play.entity_health(hart), 2380.F);
    ASSERT_TRUE(play.apply_entity_hit(party[0], hart, Attribute::health, -2500.F));
    step();
    EXPECT_TRUE(state.view.complete);
    for (const auto p : party)
        EXPECT_TRUE(state.players.at(id(p)).eligible);
}
} // namespace
