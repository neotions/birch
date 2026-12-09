#pragma once

#include "birch/animation.hpp"
#include "birch/hit_query.hpp"
#include "birch/world_play.hpp"

#include <array>
#include <functional>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace birch_demo {
using namespace birch;

enum class DangerousItem : std::size_t { wand, healingPotion, sword, torch, damagePotion, bow };

struct DangerousItemSpec {
    std::string_view id, name;
    Color color;
    double seconds;
};

inline constexpr std::array dangerousItemSpecs{
    DangerousItemSpec{"danger_wand", "Wand", {.55F, .31F, .87F, 1.F}, .48},
    DangerousItemSpec{"danger_heal", "Healing Potion", {.31F, .89F, .49F, 1.F}, .92},
    DangerousItemSpec{"danger_sword", "Sword", {.76F, .82F, .93F, 1.F}, .61},
    DangerousItemSpec{"danger_torch", "Torch", {.99F, .59F, .21F, 1.F}, .50},
    DangerousItemSpec{"danger_damage", "Damage Potion", {.97F, .27F, .37F, 1.F}, .76},
    DangerousItemSpec{"danger_bow", "Bow", {.81F,.57F,.32F,1.F}, .81},
};
inline constexpr std::size_t firstDangerousItemSlot = 2;

inline constexpr const DangerousItemSpec &dangerous_item_spec(DangerousItem kind) noexcept {
    return dangerousItemSpecs[static_cast<std::size_t>(kind)];
}

inline constexpr std::optional<DangerousItem> dangerous_item_named(std::string_view name) noexcept {
    for (std::size_t n = 0; n < dangerousItemSpecs.size(); ++n)
        if (dangerousItemSpecs[n].name == name)
            return static_cast<DangerousItem>(n);
    return {};
}

namespace dangerous_item_detail {
inline constexpr ItemAttributeId cooling{0}, lit{1}, serving{2};
inline constexpr GrowthTick wandCastTicks = 40; // 333.3 ms at 120 Hz.
inline constexpr GrowthTick wandGlowFadeTicks = 24; // 200 ms of afterglow.
inline constexpr float wandBaseDamage = 12.F;
inline constexpr HitProcs attackProcs{.critical = {1500}}; // Demo policy: 15%.
inline constexpr float wandBoltSpeed = 27.5F;
inline constexpr float bowArrowSpeed = 19.F;
inline constexpr GrowthTick bowDrawTicks = 48; // 400 ms on the fixed simulation clock.
inline constexpr std::uint32_t arrowVisual = 1U; // Demo presentation tag, not an engine projectile type.
inline constexpr float wandBoltRange = 30.F;
inline constexpr GrowthTick swordWindupTicks = 14;
inline constexpr GrowthTick swordCycleTicks = 74;
inline constexpr float swordReach = 3.05F;
inline constexpr Vec3 swordContactLocal{0.F,.46F,0.F}; // Upper third of the blade.
inline constexpr float swordImpactPhase = static_cast<float>(
    static_cast<double>(swordWindupTicks) /
    (kWorldTicksPerSecond * dangerous_item_spec(DangerousItem::sword).seconds));

inline constexpr bool single_serving(DangerousItem kind) noexcept {
    return kind == DangerousItem::healingPotion || kind == DangerousItem::damagePotion;
}

inline WorldItemDefinition definition(DangerousItem kind) {
    using Att = ItemAttributeSpec;
    static const auto weapon = ItemAttributeSchema::create({
        Att::boolean(cooling, "birch_demo:action_recovery", false),
    });
    static const auto torch = ItemAttributeSchema::create({
        Att::boolean(lit, "birch_demo:torch_lit", false),
    });
    static const auto potion = ItemAttributeSchema::create({
        Att::scalar(serving, "birch_demo:servings", {0, 1, 1}, 0, true),
    });
    const auto &spec = dangerous_item_spec(kind);
    WorldItemDefinition def{
        .id = std::string(spec.id), .name = std::string(spec.name),
        .schema = weapon,
        .pickupHalf = {.24F, .27F, .15F},
        .pickupColor = spec.color,
    };
    const auto take = [](ItemInstanceAttributes &values, WorldItemAction) noexcept {
        return values.spend(serving, 1);
    };
    switch (kind) {
    case DangerousItem::wand:
        def.requiresAim = true;
        def.castLabel = "Arc Bolt";
        def.castTicks = wandCastTicks;
        def.primaryUseSound = SoundCue::gameAction1;
        def.repeatPrimary = true;
        def.action = [](ItemInstanceAttributes &values, WorldItemAction) noexcept {
            return !values.effective<bool>(cooling).value_or(true) &&
                   values.add_override(cooling, true, values.tick(), 58).has_value();
        };
        break;
    case DangerousItem::bow:
        def.requiresAim = true;
        def.castLabel = "Draw Bow";
        def.castTicks = bowDrawTicks;
        def.releasePrimary = true;
        def.action = [](ItemInstanceAttributes &values, WorldItemAction action) noexcept {
            return action == WorldItemAction::primary &&
                   !values.effective<bool>(cooling).value_or(true) &&
                   values.add_override(cooling,true,values.tick(),43).has_value();
        };
        break;
    case DangerousItem::sword:
        def.requiresAim = true;
        def.castLabel = "Sword swing";
        def.castTicks = swordWindupTicks;
        def.repeatPrimary = true;
        def.action = [](ItemInstanceAttributes &values, WorldItemAction) noexcept {
            return !values.effective<bool>(cooling).value_or(true) &&
                   values.add_override(cooling, true, values.tick(),
                                       swordCycleTicks - swordWindupTicks).has_value();
        };
        break;
    case DangerousItem::healingPotion:
    case DangerousItem::damagePotion:
        def.schema = potion;
        def.action = take;
        def.pickupHalf = {.18F, .21F, .15F};
        break;
    case DangerousItem::torch:
        def.schema = torch;
        def.action = [](ItemInstanceAttributes &values, WorldItemAction) noexcept {
            return values.set(lit, !values.base<bool>(lit).value_or(false));
        };
        def.stow = [](ItemInstanceAttributes &values) noexcept { (void)values.set(lit, false); };
        // The current held-light slot is a spotlight. An almost-undirected
        // cone falls off only behind the hand, making a pool, not a beam.
        def.emitter = SpotEmitter{.radius = 12.F, .color = {2.26F, 1.28F, .55F},
                                  .outerCos = -1.F, .innerCos = -.76F, .priority = 10};
        def.light = [](const ItemInstanceAttributes &values, SpotEmitter emitter) noexcept {
            emitter.enabled = values.effective<bool>(lit).value_or(false);
            return emitter;
        };
        break;
    }
    return def;
}

struct HandFrame {
    Vec3 position, angles; // Pitch, yaw, roll around the grip, radians.
};

inline constexpr HandFrame blend(HandFrame a, HandFrame b, float t) noexcept {
    return {AnimationTrack<Vec3>{a.position, b.position, AnimationCurve::smooth}.sample(t),
            AnimationTrack<Vec3>{a.angles, b.angles, AnimationCurve::smooth}.sample(t)};
}

inline constexpr auto hand_phase(HandFrame idle, HandFrame windup, HandFrame release, float phase,
                                 float onset, float releasePoint) noexcept {
    // At each joint, both adjacent smooth tracks have zero velocity.
    if (phase < onset) return blend(idle, windup, phase / onset);
    if (phase < releasePoint) return blend(windup, release, (phase - onset) / (releasePoint - onset));
    return blend(release, idle, (phase - releasePoint) / (1.F - releasePoint));
}

inline constexpr HandFrame sword_frame(float phase) noexcept {
    constexpr HandFrame idle{{.37F,-.35F,.76F},{.32F,-.09F,.43F}};
    constexpr HandFrame drawn{{.432F,-.310F,.69F},{.28F,-.17F,-.08F}};
    // At this pitch and roll, the contact point on the blade is offset
    // (-.26152, +.24402) from the grip. Center it by mirroring the drawn
    // pose across contact, so the blade is still moving when damage lands.
    constexpr HandFrame impact{{.26151876F,-.24401924F,.70F},{.68F,0.F,.82F}};
    constexpr HandFrame through{impact.position*2.F-drawn.position,
                                impact.angles*2.F-drawn.angles};
    constexpr float start = .45F * swordImpactPhase;
    constexpr float end = 2.F * swordImpactPhase - start;
    if (phase < start)
        return blend(idle, drawn, phase / start);
    if (phase < end)
        return blend(drawn, through, (phase-start) / (end-start));
    return blend(through, idle, (phase-end) / (1.F-end));
}

inline constexpr HandFrame hand_frame(DangerousItem kind, float phase) noexcept {
    switch (kind) {
    case DangerousItem::wand:
        return hand_phase({{.35F,-.34F,.74F},{.31F,.02F,.48F}},
                          {{.39F,-.28F,.65F},{-.35F,.24F,.31F}},
                          {{.22F,-.29F,.90F},{.82F,-.08F,.71F}}, phase,.23F,.44F);
    case DangerousItem::healingPotion:
        return hand_phase({{.32F,-.32F,.73F},{.02F,0.F,.18F}},
                          {{.19F,-.20F,.62F},{-.16F,.1F,-.29F}},
                          {{.06F,-.17F,.49F},{-.99F,-.1F,.57F}}, phase,.27F,.70F);
    case DangerousItem::sword:
        return sword_frame(phase);
    case DangerousItem::bow:
        return hand_phase({{-.30F,-.30F,.80F},{.18F,0.F,-.17F}},
                          {{-.16F,-.19F,.81F},{.04F,0.F,-.10F}},
                          {{-.22F,-.22F,.85F},{-.07F,0.F,-.13F}},phase,.45F,.60F);
    case DangerousItem::torch:
        return hand_phase({{.36F,-.34F,.74F},{.38F,.10F,.37F}},
                          {{.39F,-.42F,.74F},{.61F,.15F,.51F}},
                          {{.30F,-.26F,.68F},{.18F,.10F,-.01F}}, phase,.31F,.66F);
    case DangerousItem::damagePotion:
        return hand_phase({{.33F,-.32F,.73F},{.16F,0.F,.24F}},
                          {{.36F,-.21F,.78F},{.67F,.75F,-.37F}},
                          {{.10F,-.18F,.48F},{-.72F,.27F,1.19F}}, phase,.29F,.63F);
    }
    return {};
}

inline Vec3 rotate(Vec3 p, Vec3 angles) noexcept {
    const float cx = std::cos(angles.x), sx = std::sin(angles.x);
    const float cy = std::cos(angles.y), sy = std::sin(angles.y);
    const float cz = std::cos(angles.z), sz = std::sin(angles.z);
    p = {p.x, cx * p.y - sx * p.z, sx * p.y + cx * p.z};
    p = {cy * p.x + sy * p.z, p.y, -sy * p.x + cy * p.z};
    return {cz * p.x - sz * p.y, sz * p.x + cz * p.y, p.z};
}
} // namespace dangerous_item_detail

struct DangerousHeldPose {
    DangerousItem kind;
    EntityHandle handle;
    dangerous_item_detail::HandFrame hand;
    float glow{};
    float bowDraw{};
    bool bowNocked{};
    [[nodiscard]] Vec3 transform(Vec3 local) const noexcept {
        return hand.position + dangerous_item_detail::rotate(local, hand.angles);
    }
    [[nodiscard]] std::optional<LightAttachmentPose> light(Vec3 eye, Vec3 aim) const noexcept {
        if (kind != DangerousItem::torch)
            return {};
        const auto f = normalized(aim);
        auto r = normalized(cross(Vec3{0.F, 1.F, 0.F}, f));
        if (r == Vec3{}) r = {1.F, 0.F, 0.F};
        const auto u = cross(f, r);
        const auto tip = transform({0.F, .46F, 0.F});
        return LightAttachmentPose{handle, eye + r * tip.x + u * tip.y + f * tip.z, f, u, glow};
    }
};

class DangerousItems {
  public:
    // The borrowed span is queried immediately on the simulation thread. The
    // game owns the eligible hit regions; presentation never registers one.
    using Targets = std::function<std::span<const HitBox>()>;

    explicit DangerousItems(WorldPlay &play, Vec3 pickupOrigin, Targets targets = {})
        : state_(std::make_shared<State>()) {
        for (std::size_t n = 0; n < dangerousItemSpecs.size(); ++n) {
            const auto &spec = dangerousItemSpecs[n];
            const Vec3 offset{(static_cast<float>(n) - 2.F) * .70F, 0.F, 0.F};
            if (!play.register_world_item(dangerous_item_detail::definition(static_cast<DangerousItem>(n))) ||
                !play.spawn_world_item(spec.id, pickupOrigin + offset))
                throw std::logic_error("Could not install Dangerous Realm starter items");
        }
        const std::weak_ptr<State> weak = state_;
        play.on_item_used([weak, &play, targets = std::move(targets)](
                            const EntityRegistry &, const ItemUsed &event, GameplayRules::Commands &out) {
            if (event.actor != play.player_handle() || play.player_dead())
                return;
            const auto state = weak.lock();
            if (!state)
                return;
            const auto it = std::ranges::find(dangerousItemSpecs, event.definition, &DangerousItemSpec::id);
            if (it == dangerousItemSpecs.end())
                return;
            const auto kind = static_cast<DangerousItem>(it - dangerousItemSpecs.begin());
            const auto amount = play.time() < state->boostUntil ? 1.5F : 1.F;
            PointHit hit;
            if (kind == DangerousItem::sword) {
                if (!event.aim)
                    return;
                // Sample the camera ray on the contact tick, not on mouse-down.
                // The engine supplies the commit origin and gates the action.
                const auto origin = event.aim->origin;
                const auto direction = state->swordAim.value_or(event.aim->direction);
                constexpr float reach = dangerous_item_detail::swordReach;
                const auto terrain = play.terrain().solid_ray(origin, direction, reach);
                const auto boxes = targets ? targets() : std::span<const HitBox>{};
                const std::array exclude{event.actor};
                hit = cast_point(origin, origin + direction * reach, HitTime::snapshot,
                                 terrain, boxes, exclude);
            }
            out.emplace_back([state, &play, event, kind, amount, hit, targets](EntityRegistry &write) {
                state->last = Commit{kind, event.item, play.time()};
                ++state->serial;
                switch (kind) {
                case DangerousItem::bow:
                case DangerousItem::wand:
                    if (event.aim) {
                        using namespace dangerous_item_detail;
                        const auto &aim = *event.aim;
                        const bool arrow = kind == DangerousItem::bow;
                        const auto speed = arrow ? bowArrowSpeed : wandBoltSpeed;
                        const std::optional<PointLight> light = arrow ? std::nullopt :
                            std::optional{PointLight{{},4.1F,{1.55F,.48F,2.6F}}};
                        (void)play.launch_projectile({.actor = event.actor, .position = aim.origin,
                            .velocity = aim.direction * speed,
                            .acceleration = arrow ? Vec3{0.F,-2.8F,0.F} : Vec3{},
                            .lifetime = wandBoltRange / speed,
                            .color = arrow ? Color{.85F,.73F,.54F,1.F} : Color{.74F,.42F,1.F,1.F},
                            .light = light,.visualTag = arrow ? arrowVisual : 0U},
                            targets, [actor = event.actor, damageAmount = (arrow ? 18.F : wandBaseDamage) * amount](
                                         const PointHit &impact, EntityRegistry &entities) {
                                if (impact.status == HitStatus::target && impact.entity &&
                                    entities.health(*impact.entity).value_or(0.F) > 0.F)
                                    entities.applyHit(actor, *impact.entity, Attribute::health, -damageAmount, attackProcs);
                            });
                    }
                    break;
                case DangerousItem::sword:
                    if (hit.status == HitStatus::target && hit.entity &&
                        write.health(*hit.entity).value_or(0.F) > 0.F && !play.entity_dead(*hit.entity))
                        write.applyHit(event.actor, *hit.entity, Attribute::health,
                                       -36.F * amount, dangerous_item_detail::attackProcs);
                    break;
                case DangerousItem::healingPotion:
                    if (play.destroy_world_item(event.item))
                        write.changeHealth(event.actor, 42.F);
                    break;
                case DangerousItem::damagePotion:
                    if (play.destroy_world_item(event.item))
                        state->boostUntil = play.time() + 12U * kWorldTicksPerSecond;
                    break;
                case DangerousItem::torch: break;
                }
            });
        });
    }

    [[nodiscard]] static constexpr std::optional<DangerousItem> at_slot(std::size_t slot) noexcept {
        if (slot < firstDangerousItemSlot || slot - firstDangerousItemSlot >= dangerousItemSpecs.size())
            return {};
        return static_cast<DangerousItem>(slot - firstDangerousItemSlot);
    }

    [[nodiscard]] static std::optional<ItemUseRequest> request(const WorldPlay &play, std::size_t slot) noexcept {
        const auto kind = at_slot(slot);
        return kind ? play.world_item_request(dangerous_item_spec(*kind).id) : std::nullopt;
    }

    [[nodiscard]] float damage_boost_seconds(const WorldPlay &play) const noexcept {
        return play.time() < state_->boostUntil
            ? static_cast<float>(state_->boostUntil - play.time()) / static_cast<float>(kWorldTicksPerSecond)
            : 0.F;
    }

    // The native demo forwards the current view each simulation tick, even
    // when the click is no longer held. Non-camera callers can use request aim.
    void set_sword_aim(Vec3 direction) noexcept {
        const auto aim = normalized(direction);
        state_->swordAim = lengthSquared(aim) > 0.F ? std::optional{aim} : std::nullopt;
    }

    void update(const WorldPlay &play, double seconds) noexcept {
        if (!std::isfinite(seconds) || seconds < 0.0)
            return;
        seconds_ = std::min(2.0, seconds_ + seconds);
        if (seen_ != state_->serial) {
            seen_ = state_->serial;
            seconds_ = 0.0;
        }
        const auto torch = play.world_item_request(dangerous_item_spec(DangerousItem::torch).id);
        if (play.player_dead() || !torch || torch->item != play.equipped_world_item()) {
            torchGain_.reset();
            return;
        }
        const auto *attrs = play.world_item_attributes(torch->item);
        torchGain_.retarget(attrs && attrs->effective<bool>(dangerous_item_detail::lit).value_or(false));
        torchGain_.advance(seconds);
        flame_.advance(seconds);
    }

    [[nodiscard]] std::optional<DangerousHeldPose> held(const WorldPlay &play, std::size_t selectedSlot,
                                                       float subTick = 0.F) const noexcept {
        const auto kind = at_slot(selectedSlot);
        if (!kind || play.player_dead())
            return {};
        const auto active = request(play, selectedSlot);
        const auto &last = state_->last;
        const auto duration = dangerous_item_spec(*kind).seconds;
        const bool useClip = last && last->kind == *kind && seconds_ < duration;
        // A consumed potion leaves no owned entity. Its final hand motion may
        // finish in the selected slot, but cannot submit another action.
        const bool finishingDrink = useClip && dangerous_item_detail::single_serving(*kind) && !active;
        if (!finishingDrink && (!active || active->item != play.equipped_world_item()))
            return {};
        float phase = useClip ? static_cast<float>(seconds_ / duration) : 1.F;
        const auto cast = play.item_cast();
        const bool winding = *kind == DangerousItem::wand && active && cast && cast->item == active->item;
        const auto wandCharge = winding
            ? (static_cast<float>(play.time() - cast->started) + std::clamp(subTick, 0.F, 1.F)) /
                  static_cast<float>(cast->completes - cast->started)
            : 0.F;
        if (winding) {
            phase = .23F * std::clamp(wandCharge, 0.F, 1.F);
        } else if (*kind == DangerousItem::wand && useClip) {
            phase = .23F + .77F * phase;
        }
        if (*kind == DangerousItem::sword) {
            // Both halves are timed by the same fixed clock that commits
            // damage, regardless of how often the app draws the held item.
            if (active && cast && cast->item == active->item) {
                phase = dangerous_item_detail::swordImpactPhase *
                    (static_cast<float>(play.time() - cast->started) /
                     static_cast<float>(cast->completes - cast->started));
            } else if (active && last && last->kind == *kind && last->handle == active->item) {
                const auto elapsedTicks = dangerous_item_detail::swordWindupTicks + play.time() - last->tick;
                phase = static_cast<float>(static_cast<double>(elapsedTicks) /
                                          (kWorldTicksPerSecond * duration));
            } else {
                phase = 1.F;
            }
        }
        float bowDraw = 0.F;
        const bool bowNocked = *kind == DangerousItem::bow && active && cast && cast->item == active->item;
        if (*kind == DangerousItem::bow) {
            if (active && cast && cast->item == active->item) {
                const float t = static_cast<float>(play.time()-cast->started) /
                                static_cast<float>(cast->completes-cast->started);
                phase = .45F * std::clamp(t,0.F,1.F);
                bowDraw = AnimationTrack<float>{0.F,1.F,AnimationCurve::smooth}.sample(t);
            } else if (active && useClip && last->handle == active->item) {
                phase = .45F+.55F*phase;
                bowDraw = AnimationTrack<float>{1.F,0.F,AnimationCurve::smooth}.sample(
                    static_cast<float>(seconds_/.075));
            }
        }
        auto hand = dangerous_item_detail::hand_frame(*kind, phase);
        if (finishingDrink)
            hand.position.y -= AnimationTrack<float>{0.F, .64F, AnimationCurve::smooth}
                .sample((phase - .68F) / .32F);
        float glow = 0.F;
        if (*kind == DangerousItem::torch) {
            // A quick repeat reverses the hand movement in progress instead
            // of snapping to the start of another one-shot clip.
            hand = dangerous_item_detail::hand_frame(*kind, .66F * torchGain_.phase());
            constexpr float turn = 2.F * std::numbers::pi_v<float>;
            const auto t = flame_.phase() * turn;
            glow = torchGain_.phase() * (.91F + .05F * std::sin(t) + .035F * std::sin(t * 3.F));
            hand.angles.z += .013F * glow * std::sin(t);
        } else if (winding) {
            glow = AnimationTrack<float>{0.F, 1.F, AnimationCurve::smooth}.sample(wandCharge);
        } else if (*kind == DangerousItem::wand && active && last && last->handle == active->item) {
            // The successful ItemUsed event anchors the afterglow to the same
            // tick that launched the bolt, independently of the hand clip.
            const float age = static_cast<float>(play.time() - last->tick) + std::clamp(subTick, 0.F, 1.F);
            glow = AnimationTrack<float>{1.F, 0.F, AnimationCurve::smooth}.sample(
                age / static_cast<float>(dangerous_item_detail::wandGlowFadeTicks));
        }
        return DangerousHeldPose{*kind, active ? active->item : last->handle, hand, glow,bowDraw,bowNocked};
    }

  private:
    struct Commit {
        DangerousItem kind;
        EntityHandle handle;
        GrowthTick tick{};
    };
    struct State {
        std::uint64_t serial{};
        GrowthTick boostUntil{};
        std::optional<Commit> last;
        std::optional<Vec3> swordAim;
    };
    std::shared_ptr<State> state_;
    std::uint64_t seen_{};
    double seconds_{2.0};
    AnimationPlayback torchGain_{24.0};
    AnimationLoop flame_{.67};
};

} // namespace birch_demo

