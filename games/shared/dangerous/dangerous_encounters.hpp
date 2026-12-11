#pragma once

#include "dangerous_giant_behavior.hpp"
#include "encounter_visual_pose.hpp"
#include "birch/hit_query.hpp"
#include "birch/world_play.hpp"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace birch_demo {
namespace dangerous_dungeon { enum class Mob; struct EnemySpec; }

inline constexpr birch::Vec3 kDangerousSpawn =
    birch::Vec3{128.5F, 44.F, 128.5F} * birch::kWorldVoxelSize;

struct DangerousPart {
    birch::Vec3 center, size;
    birch::Color color;
    float yaw{};
};

inline birch::HitBox shade_hit_box(birch::EntityHandle actor, birch::Vec3 feet) {
    const auto center = feet + birch::Vec3{0.F,1.15F,0.F};
    constexpr birch::Vec3 half{.28F,.765F,.28F};
    return {actor,0,{center-half,center+half}};
}
void append_shade_figure(std::vector<DangerousPart> &, birch::Vec3 feet, float yaw, float seconds,
                         float phase, float charge);

// The game owning the player may observe a proved miss of an actual attack.
// A streaming abort and a nearby actor idling are not attack outcomes.
using AttackAvoided = std::function<void()>;
using EncounterPlayers = std::function<std::span<const birch::EntityHandle>()>;
using PlayerAttackAvoided = std::function<void(birch::EntityHandle)>;

template <class Eligible>
[[nodiscard]] std::optional<birch::EntityHandle>
closest_encounter_player(const birch::WorldPlay &play, std::span<const birch::EntityHandle> players,
                         birch::Vec3 origin, const Eligible &eligible) {
    std::optional<birch::EntityHandle> closest;
    float distance{};
    for (const auto actor : players) {
        const auto *body = play.entities().get(actor);
        if (!body || play.entity_dead(actor) || play.entities().health(actor).value_or(0.F) <= 0.F ||
            !eligible(body->position))
            continue;
        const auto d = birch::lengthSquared(body->position - origin);
        if (!closest || d < distance || (d == distance && actor < *closest)) {
            closest = actor;
            distance = d;
        }
    }
    return closest;
}
[[nodiscard]] inline bool resolved_projectile_miss(const birch::PointHit &hit) noexcept {
    return hit.status == birch::HitStatus::clear || hit.status == birch::HitStatus::blocked;
}

class DangerousEncounters {
  public:
    explicit DangerousEncounters(birch::WorldPlay &);
    // Reuse the Night Shade encounter without the original map, props or quest.
    DangerousEncounters(birch::WorldPlay &, std::span<const birch::Vec3> nightShadeHomes);
    void step(birch::WorldPlay &);
    // Opt-in authored combat (no Realm quest, ambient fliers or night sync).
    // Return the exact guard identities for the caller's own encounter gates.
    [[nodiscard]] std::vector<birch::EntityHandle> add_room(
        birch::WorldPlay &, std::span<const dangerous_dungeon::EnemySpec>);
    void set_action_inhibited(
        std::function<bool(const birch::WorldPlay &, birch::EntityHandle)> predicate) {
        actionInhibited_ = std::move(predicate);
    }
    void set_attack_avoided(AttackAvoided onMiss) { attackAvoided_ = std::move(onMiss); }
    // The owner supplies the active actors in this world. A committed strike
    // holds its original target until it resolves or that actor leaves.
    void set_player_targets(EncounterPlayers players, PlayerAttackAvoided onMiss = {},
                            std::function<bool(birch::EntityHandle enemy, birch::Vec3 feet)> eligible = {}) {
        players_ = std::move(players);
        playerAttackAvoided_ = std::move(onMiss);
        targetEligible_ = std::move(eligible);
    }
    // Standalone hosts can present their own committed tells without changing
    // the combat rules or requiring audio in the original realm.
    using AttackTell = std::function<void(birch::WorldPlay &, birch::Vec3, bool)>;
    void set_attack_tell(AttackTell tell) { attackTell_ = std::move(tell); }
    void set_standalone_actors(birch::WorldPlay &, std::span<const birch::Vec3> shades,
                               std::optional<birch::Vec3> highwayman = {});
    [[nodiscard]] std::span<const birch::HitBox> hit_boxes(const birch::WorldPlay &) const noexcept;
    [[nodiscard]] std::vector<DangerousPart> sample(const birch::WorldPlay &,
                                                    float renderAlpha = 1.F) const;
    [[nodiscard]] std::optional<EnemyPose> visual_pose(const birch::WorldPlay &,
        birch::EntityHandle, float renderAlpha = 1.F) const;
    static void append_model(std::vector<DangerousPart> &, const EnemyPose &);

    [[nodiscard]] std::optional<birch::PointLight> cast_light(const birch::WorldPlay &, birch::Vec3 eye,
                                                              float renderAlpha = 1.F) const;
    [[nodiscard]] std::string_view name(birch::EntityHandle) const noexcept;
    [[nodiscard]] unsigned page_count() const noexcept;
    [[nodiscard]] birch::ObjectiveHandle page_objective() const noexcept;

  private:
    [[nodiscard]] std::optional<EnemyPose> visual_pose_at(const birch::WorldPlay &,
        std::size_t, float) const;
    struct PageQuest;
    birch::EntityHandle add_actor(birch::WorldPlay &, const dangerous_dungeon::EnemySpec &);
    struct Actor {
        birch::EntityHandle body;
        dangerous_dungeon::Mob kind{};
        birch::Vec3 home{};
        std::optional<birch::EntityHandle> swarm;
        birch::GrowthTick readyAt{}, auraReadyAt{};
        std::optional<birch::GrowthTick> strikeAt;
        std::optional<birch::EntityHandle> strikeTarget;
        std::optional<birch::EntityHandle> observed;
        birch::Vec3 lockedAim{};
        dangerous_dungeon::GiantBehavior giant;
        float previousYaw{}, yaw{};
        float intensity = 1.F;
        bool superior{};
        bool inhibited{};
        birch::GrowthTick inhibitedAt{};
    };
    std::array<Actor, 32> actors_{};
    std::size_t actorCount_{};
    std::array<birch::EntityHandle, 12> drifters_{};
    std::array<float, 12> scatter_{};
    mutable std::array<birch::HitBox, std::tuple_size_v<decltype(actors_)> * 2U> targetBoxes_{};
    std::shared_ptr<PageQuest> pages_;
    bool authoredRooms_{};
    std::function<bool(const birch::WorldPlay &, birch::EntityHandle)> actionInhibited_;
    AttackAvoided attackAvoided_;
    EncounterPlayers players_;
    PlayerAttackAvoided playerAttackAvoided_;
    std::function<bool(birch::EntityHandle, birch::Vec3)> targetEligible_;
    AttackTell attackTell_;
};

} // namespace birch_demo
