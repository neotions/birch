#pragma once

#include "birch/animation.hpp"
#include "birch/hit_query.hpp"
#include "birch/world_play.hpp"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <vector>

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

inline constexpr std::string_view dangerous_item_name(DangerousItem kind, bool alternateWeapons) noexcept {
    if (alternateWeapons && kind == DangerousItem::bow) return "Shortbow";
    return dangerous_item_spec(kind).name;
}

inline constexpr std::optional<DangerousItem> dangerous_item_named(std::string_view name) noexcept {
    if (name == dangerous_item_name(DangerousItem::bow, true)) return DangerousItem::bow;
    for (std::size_t n = 0; n < dangerousItemSpecs.size(); ++n)
        if (dangerousItemSpecs[n].name == name)
            return static_cast<DangerousItem>(n);
    return {};
}

namespace dangerous_item_detail {
inline constexpr ItemAttributeId cooling{0}, lit{1}, serving{2};
inline constexpr GrowthTick wandCastTicks = 40; // 333.3 ms at 120 Hz.
inline constexpr GrowthTick wandGlowFadeTicks = 24; // 200 ms of afterglow.
// Cooldown after a committed use, from the commit tick.
inline constexpr GrowthTick wandRecoveryTicks = 58, bowRecoveryTicks = 43;
inline constexpr float wandBaseDamage = 12.F, bowBaseDamage = 18.F, swordBaseDamage = 36.F;
inline constexpr float potionHealing = 42.F, damageBoostMultiplier = 1.5F, torchRadius = 12.F;
inline constexpr GrowthTick damageBoostSeconds = 12;
inline constexpr HitProcs attackProcs{.critical = {1500}}; // Demo policy: 15%.
inline constexpr float wandBoltSpeed = 27.5F;
inline constexpr float bowArrowSpeed = 19.F;
inline constexpr Vec3 arrowAcceleration{0.F,-2.8F,0.F};
inline constexpr GrowthTick bowDrawTicks = 48; // 400 ms on the fixed simulation clock.
inline constexpr std::uint32_t arrowVisual = 1U; // Demo presentation tag, not an engine projectile type.
inline constexpr float wandBoltRange = 30.F;
inline constexpr GrowthTick swordWindupTicks = 14;
inline constexpr GrowthTick swordCycleTicks = 74;
inline constexpr GrowthTick scimitarWindupTicks = 10;
inline constexpr GrowthTick scimitarCycleTicks = 54;
inline constexpr GrowthTick heavySwordWindup = 38;
inline constexpr GrowthTick heavySwordCycle = 108;
inline constexpr HitProcs heavySwordProcs{.critical = {4000}};
inline constexpr float swordReach = 3.05F;
inline constexpr Vec3 swordContactLocal{0.F,.46F,0.F}; // Upper third of the blade.
inline constexpr float swordImpactPhase = static_cast<float>(
    static_cast<double>(swordWindupTicks) /
    (kWorldTicksPerSecond * dangerous_item_spec(DangerousItem::sword).seconds));

inline constexpr bool single_serving(DangerousItem kind) noexcept {
    return kind == DangerousItem::healingPotion || kind == DangerousItem::damagePotion;
}

// A nearby pool for reading the ground. The crystal and flying bolt can
// shine independently without lending their peak brightness to the room.
inline constexpr SpotEmitter wandlight(Color crystal) noexcept {
    return {.radius = 3.5F, .color = Vec3{crystal.r, crystal.g, crystal.b} * .75F,
            .outerCos = -1.F, .innerCos = -.56F, .priority = 10};
}

inline constexpr GrowthTick sword_recovery(bool sweepingSlash, bool heavy) noexcept {
    if (heavy) return heavySwordCycle - heavySwordWindup;
    return sweepingSlash ? scimitarCycleTicks - scimitarWindupTicks : swordCycleTicks - swordWindupTicks;
}

template<bool sweepingSlash>
inline bool swing(ItemInstanceAttributes &values, WorldItemAction action) noexcept {
    const auto recovery = sword_recovery(sweepingSlash, action == WorldItemAction::secondary);
    return !values.effective<bool>(cooling).value_or(true) &&
           values.add_override(cooling, true, values.tick(), recovery).has_value();
}

inline WorldItemDefinition definition(DangerousItem kind, bool alternateWeapons = false) {
    using Att = ItemAttributeSpec;
    static const auto weapon = ItemAttributeSchema::create({
        Att::boolean(cooling, "birch_demo:action_recovery", false),
    });
    static const auto lightWand = ItemAttributeSchema::create({
        Att::boolean(cooling, "birch_demo:action_recovery", false),
        Att::boolean(lit, "cavern:wand_light", false),
    });
    static const auto torch = ItemAttributeSchema::create({
        Att::boolean(lit, "birch_demo:torch_lit", false),
    });
    static const auto potion = ItemAttributeSchema::create({
        Att::scalar(serving, "birch_demo:servings", {0, 1, 1}, 0, true),
    });
    const auto &spec = dangerous_item_spec(kind);
    WorldItemDefinition def{
        .id = std::string(spec.id), .name = std::string(dangerous_item_name(kind, alternateWeapons)),
        .schema = weapon,
        .emitter = {},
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
                   values.add_override(cooling, true, values.tick(), wandRecoveryTicks).has_value();
        };
        if (alternateWeapons) {
            def.schema = lightWand;
            def.secondaryAction = ItemSecondaryAction{"Wandlight", 0, false};
            def.emitter = wandlight(spec.color);
            def.light = [](const ItemInstanceAttributes &values, SpotEmitter emitter) noexcept {
                emitter.enabled = values.effective<bool>(lit).value_or(false);
                return emitter;
            };
            def.stow = [](ItemInstanceAttributes &values) noexcept { (void)values.set(lit, false); };
            def.action = [](ItemInstanceAttributes &values, WorldItemAction action) noexcept {
                if (action == WorldItemAction::secondary)
                    return values.set(lit, !values.base<bool>(lit).value_or(false));
                return !values.effective<bool>(cooling).value_or(true) &&
                       values.add_override(cooling, true, values.tick(), wandRecoveryTicks).has_value();
            };
        }
        break;
    case DangerousItem::bow:
        def.requiresAim = true;
        def.castLabel = "Draw " + def.name;
        def.castTicks = bowDrawTicks;
        def.releasePrimary = true;
        def.action = [](ItemInstanceAttributes &values, WorldItemAction action) noexcept {
            return action == WorldItemAction::primary &&
                   !values.effective<bool>(cooling).value_or(true) &&
                   values.add_override(cooling,true,values.tick(),bowRecoveryTicks).has_value();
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
        if (alternateWeapons) {
            def.secondaryAction = ItemSecondaryAction{"Heavy Swing", heavySwordWindup, true};
            def.action = swing<false>;
        }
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
        def.emitter = SpotEmitter{.radius = torchRadius, .color = {2.26F, 1.28F, .55F},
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

// Local -X is the cutting edge. Turn the grip so the spine faces the
// player and the edge faces forward, keeping the blade on the right.
inline constexpr HandFrame scimitarRest{{.48F,-.334F,.83F},{1.46F,.886F,1.55F}};

// Lift the grip above eye level, then cut down with nearly constant
// hand depth. Mirror the draw across contact so the edge leads at speed.
inline HandFrame slash_frame(float tick) noexcept {
    constexpr HandFrame draw{{.424F,.19F,.76F},{.97F,.64F,.78F}};
    constexpr HandFrame finish{{-.04F,-.55F,.77F},{.99F,-.56F,1.57F}};
    constexpr HandFrame low{{.545F,-.575F,.775F},{.975F,.32F,1.6F}};
    constexpr Vec3 angles{.97F,.09F,1.08F};
    const Vec3 grip = Vec3{0.F,0.F,1.145F} - rotate(swordContactLocal, angles);
    const HandFrame follow{grip*2.F-draw.position, angles*2.F-draw.angles};
    constexpr float start = 4.5F, end = 2.F * scimitarWindupTicks - start;
    constexpr float settle = 20.F, reset = 36.F;
    if (tick < start) return blend(scimitarRest, draw, tick/start);
    if (tick < end) return blend(draw, follow, (tick-start)/(end-start));
    if (tick < settle) return blend(follow, finish, (tick-end)/(settle-end));
    if (tick < reset) return blend(finish, low, (tick-settle)/(reset-settle));
    return blend(low, scimitarRest, (tick-reset)/(scimitarCycleTicks-reset));
}

// Resolve against one snapshot, starting at the crosshair so a shield or
// shell directly under the reticle takes priority over that actor's flank.
inline std::vector<PointHit> blade_contacts(const ColumnRuntime &terrain, Vec3 origin, Vec3 aim,
    float reach, bool sweep, std::span<const HitBox> boxes, EntityHandle actor) {
    std::vector<PointHit> hits;
    if (boxes.empty()) return hits;
    const std::array exclude{actor};
    const auto trace = [&](Vec3 direction) {
        const auto hit = cast_point(origin, origin + direction * reach, HitTime::snapshot,
                                    terrain.solid_ray(origin, direction, reach), boxes, exclude);
        if (hit.entity && std::ranges::none_of(hits, [&](const PointHit &h){return h.entity == hit.entity;}))
            hits.push_back(hit);
    };
    trace(aim);
    if (sweep) {
        auto right = normalized(cross(Vec3{0.F,1.F,0.F}, aim));
        if (right == Vec3{}) right = {1.F,0.F,0.F};
        // Two degrees per sample, under 12 cm apart at the far edge.
        for (int degrees = 2; degrees <= 30; degrees += 2) {
            const float radians = static_cast<float>(degrees) * (std::numbers::pi_v<float>/180.F);
            const auto forward = aim * std::cos(radians), side = right * std::sin(radians);
            trace(forward + side);
            trace(forward - side);
        }
    }
    return hits;
}
} // namespace dangerous_item_detail

// Variants inherit their base item's behavior unless they opt into a timing
// or attack override. A silhouette selects presentation only.
enum class HeldSilhouette { standard, scimitar, longbow, prismatic, splitStone };

struct HeldAppearance {
    DangerousItem item;
    std::string_view name;
    HeldSilhouette silhouette;
};
inline constexpr std::array prismColors{
    Color{.36F,.21F,.68F,1.F}, Color{.54F,.34F,.95F,1.F}, Color{.53F,.48F,1.F,1.F},
    Color{.40F,.63F,1.F,1.F}, Color{.42F,.87F,1.F,1.F}, Color{.77F,.95F,1.F,1.F}};
struct DangerousWeaponVariant {
    DangerousItem base;
    std::size_t slot;
    std::string_view id, name, castLabel;
    Color accent;
    float damageScale{1.F};
    std::optional<PointLight> boltLight{};
    void (*onDamage)(EntityRegistry &, EntityHandle, GrowthTick, std::uint64_t){};
    float speedScale{1.F}, rangeScale{1.F};
    std::optional<SoundCue> primarySound{};
    HeldSilhouette silhouette{};
    std::uint32_t visualTag{};
    bool freeCast{};
    GrowthTick bowDrawTicks{dangerous_item_detail::bowDrawTicks};
    bool sweepingSlash{};
};

// Share the launch parameters with the aiming preview, before weapon bonuses.
struct ArrowFlight {
    float speed{dangerous_item_detail::bowArrowSpeed};
    Vec3 acceleration{dangerous_item_detail::arrowAcceleration};
};

struct DangerousHeldPose {
    DangerousItem kind;
    EntityHandle handle;
    dangerous_item_detail::HandFrame hand;
    float glow{};
    float bowDraw{};
    bool bowNocked{};
    float lampGain{};
    std::optional<Color> accent{};
    HeldSilhouette silhouette{};
    float prismPhase{};
    [[nodiscard]] Vec3 transform(Vec3 local) const noexcept {
        return hand.position + dangerous_item_detail::rotate(local, hand.angles);
    }
    [[nodiscard]] std::optional<LightAttachmentPose> light(Vec3 eye, Vec3 aim) const noexcept {
        if (kind != DangerousItem::torch && kind != DangerousItem::wand)
            return {};
        const auto f = normalized(aim);
        auto r = normalized(cross(Vec3{0.F, 1.F, 0.F}, f));
        if (r == Vec3{}) r = {1.F, 0.F, 0.F};
        const auto u = cross(f, r);
        const auto tip = transform({0.F, .46F, 0.F});
        return LightAttachmentPose{handle, eye + r * tip.x + u * tip.y + f * tip.z, f, u, kind == DangerousItem::wand ? lampGain : glow};
    }
};

// Fixed-clock facts about the selected item, independent of where they were
// sampled. A local simulation reads them from its own WorldPlay; a remote
// presentation rebuilds them from replicated ages. Times are whole fixed
// ticks; subTick is the fraction of the next tick at presentation.
struct HeldItemClock {
    struct Cast {
        GrowthTick elapsed{}, duration{}; // A pending cast of the selected, owned item.
    };
    struct Use {
        DangerousItem kind{};
        GrowthTick age{};
        bool heavy{};
        bool matchesHeld{}; // Same item as the selected one, or none is owned (a spent potion).
    };
    DangerousItem kind{};
    bool owned{}, inHand{};
    std::optional<Cast> cast;
    std::optional<Use> lastUse;
    float subTick{};
    double clipSeconds{2.0}; // Presentation seconds since lastUse began its one-shot clip.
    float torchGain{}, flamePhase{}, lampGain{};
    EntityHandle handle{};
    std::optional<Color> accent;
    HeldSilhouette silhouette{};
};

// One hand pose for every caller, so remote presentation can't drift from
// solo timing: wand charge stays in its windup, release follows the commit,
// and sword/bow phases follow the same fixed clock that resolves them.
[[nodiscard]] inline std::optional<DangerousHeldPose> held_item_pose(const HeldItemClock &clock) noexcept {
    using namespace dangerous_item_detail;
    const auto kind = clock.kind;
    const auto &use = clock.lastUse;
    const auto duration = dangerous_item_spec(kind).seconds;
    const bool useClip = use && use->kind == kind && clock.clipSeconds < duration && use->matchesHeld;
    // A consumed potion leaves no owned entity. Its final hand motion may
    // finish in the selected slot, but cannot submit another action.
    const bool finishingDrink = useClip && single_serving(kind) && !clock.owned;
    if (!finishingDrink && !clock.inHand)
        return {};
    const auto &cast = clock.cast;
    const auto castTicks = [&](float sub) {
        return (static_cast<float>(cast->elapsed) + sub) / static_cast<float>(cast->duration);
    };
    const float subTick = std::clamp(clock.subTick, 0.F, 1.F);
    float phase = useClip ? static_cast<float>(clock.clipSeconds / duration) : 1.F;
    const bool winding = kind == DangerousItem::wand && cast;
    const auto wandCharge = winding ? castTicks(subTick) : 0.F;
    if (winding) {
        phase = .23F * std::clamp(wandCharge, 0.F, 1.F);
    } else if (kind == DangerousItem::wand && useClip) {
        phase = .23F + .77F * phase;
    }
    if (kind == DangerousItem::sword) {
        // Both halves are timed by the same fixed clock that commits
        // damage, regardless of how often the app draws the held item.
        if (cast) {
            phase = swordImpactPhase * castTicks(clock.subTick);
        } else if (clock.owned && use && use->kind == kind && use->matchesHeld) {
            const auto recovery = sword_recovery(clock.silhouette == HeldSilhouette::scimitar, use->heavy);
            phase = std::lerp(swordImpactPhase, 1.F,
                std::clamp((static_cast<float>(use->age) + clock.subTick) / static_cast<float>(recovery), 0.F, 1.F));
        } else {
            phase = 1.F;
        }
    }
    float bowDraw = 0.F;
    const bool bowNocked = kind == DangerousItem::bow && cast;
    if (kind == DangerousItem::bow) {
        if (cast) {
            const float t = castTicks(0.F);
            phase = .45F * std::clamp(t,0.F,1.F);
            bowDraw = AnimationTrack<float>{0.F,1.F,AnimationCurve::smooth}.sample(t);
        } else if (clock.owned && useClip) {
            phase = .45F+.55F*phase;
            bowDraw = AnimationTrack<float>{1.F,0.F,AnimationCurve::smooth}.sample(
                static_cast<float>(clock.clipSeconds/.075));
        }
    }
    auto hand = hand_frame(kind, phase);
    if (clock.silhouette == HeldSilhouette::scimitar) {
        const bool lastSwing = use && use->matchesHeld && use->kind == kind;
        const bool heavy = cast ? cast->duration == heavySwordWindup : lastSwing && use->heavy && phase < 1.F;
        if (heavy) {
            const float rest = std::abs(phase-swordImpactPhase) /
                (phase < swordImpactPhase ? swordImpactPhase : 1.F-swordImpactPhase);
            constexpr auto base = sword_frame(0.F);
            hand.position += (scimitarRest.position - base.position) * rest;
            hand.angles += (scimitarRest.angles - base.angles) * rest;
        } else {
            const float tick = cast ? static_cast<float>(cast->elapsed) + subTick :
                lastSwing ? static_cast<float>(use->age) + subTick + scimitarWindupTicks : scimitarCycleTicks;
            hand = slash_frame(std::min(tick, static_cast<float>(scimitarCycleTicks)));
        }
    } else if (clock.silhouette == HeldSilhouette::longbow) {
        hand.position += Vec3{-.042F,-.012F,.083F} * (1.F - bowDraw);
        hand.angles.y += .52F * (1.F - bowDraw);
        hand.angles.z -= .11F * (1.F - bowDraw);
        if (useClip && !bowNocked) {
            const float t = std::min(1.F, static_cast<float>(clock.clipSeconds / .21));
            hand.angles.x += .095F * std::sin(3.F * std::numbers::pi_v<float> * t) * (1.F - t);
        }
    } else if (kind == DangerousItem::bow) {
        // Expose the gap between string and grip at rest, then square the
        // bow to the shot as the player draws back.
        hand.angles.y += .54F * (1.F - bowDraw);
    }
    if (finishingDrink)
        hand.position.y -= AnimationTrack<float>{0.F, .64F, AnimationCurve::smooth}
            .sample((phase - .68F) / .32F);
    float glow = 0.F;
    if (kind == DangerousItem::torch) {
        // A quick repeat reverses the hand movement in progress instead
        // of snapping to the start of another one-shot clip.
        hand = hand_frame(kind, .66F * clock.torchGain);
        constexpr float turn = 2.F * std::numbers::pi_v<float>;
        const auto t = clock.flamePhase * turn;
        glow = clock.torchGain * (.91F + .05F * std::sin(t) + .035F * std::sin(t * 3.F));
        hand.angles.z += .013F * glow * std::sin(t);
    } else if (winding) {
        glow = AnimationTrack<float>{0.F, 1.F, AnimationCurve::smooth}.sample(wandCharge);
    } else if (kind == DangerousItem::wand && clock.owned && use && use->matchesHeld) {
        // The successful ItemUsed event anchors the afterglow to the same
        // tick that launched the bolt, independently of the hand clip.
        const float age = static_cast<float>(use->age) + subTick;
        glow = AnimationTrack<float>{1.F, 0.F, AnimationCurve::smooth}.sample(
            age / static_cast<float>(wandGlowFadeTicks));
    }
    const float lamp = kind == DangerousItem::wand ? clock.lampGain : 0.F;
    return DangerousHeldPose{kind, clock.handle, hand, std::max(glow, lamp*.84F), bowDraw, bowNocked, lamp,
                             clock.accent, clock.silhouette, clock.flamePhase};
}

class DangerousItems {
  public:
    // The latest committed use by one actor. Presentation-only callers read
    // it; the simulation remains its only writer.
    struct Commit {
        DangerousItem kind;
        EntityHandle handle;
        GrowthTick tick{};
        bool heavy{};
    };

    // The borrowed span is queried immediately on the simulation thread. The
    // game owns the eligible hit regions; presentation never registers one.
    using Targets = std::function<std::span<const HitBox>()>;

    using Placements = std::array<Vec3, dangerousItemSpecs.size()>;
    struct AttackModifier {
        float damageScale = 1.F;
        std::optional<EffectDefinition> onHit{};
        std::optional<PointLight> projectileLight{};
        std::optional<Color> projectileColor{};
        std::optional<HitProcs> swordProcs{};
        std::function<void()> afterSwordDamage{};
        std::optional<HitProcs> bowProcs{};
        ArrowFlight arrowFlight{};
    };
    using ModifyAttack = std::function<AttackModifier(DangerousItem)>;
    // World clocks are independent. Only the unspent part of a dose travels.
    struct DamageBoost {
        GrowthTick until{};
        [[nodiscard]] GrowthTick remaining(GrowthTick now) const noexcept {
            return until > now ? until - now : 0;
        }
        void rebase(GrowthTick from, GrowthTick to) noexcept {
            until = to + remaining(from);
        }
    };
    struct ActorCombat {
        std::function<bool(EntityHandle)> active;
        std::function<AttackModifier(EntityHandle, DangerousItem)> modifyAttack;
        // Return true when game-specific blocker feedback replaces an
        // ordinary contact. Never credits damage to the blocked shot.
        std::function<bool(const PointHit &, Vec3)> onBlocked;
        std::shared_ptr<DamageBoost> localBoost;
        std::function<void(EntityHandle, std::string_view, const PointHit &, Vec3)> onVariantContact;
        // Select on release. A projectile keeps this query for its entire flight.
        std::function<Targets(EntityHandle)> attackTargets;
    };
    using WandContact = std::function<void(const PointHit &, Vec3, Color, GrowthTick)>;
    // Narrow game-supplied wand-cast policy. Games that gate or charge wand casts
    // supply validate-on-commit and post-launch hooks while keeping item IDs,
    // timings, and the unmodified no-policy Demo path unchanged.
    struct WandCastPolicy {
        bool deferReleaseSound{};
        std::function<bool(const WorldPlay &, EntityHandle actor)> canLaunch;
        std::function<void(WorldPlay &, EntityHandle actor, Vec3 origin,
                           const std::optional<DangerousWeaponVariant> &variant)> onLaunched;
    };

    explicit DangerousItems(WorldPlay &play, Vec3 pickupOrigin, Targets targets = {})
        : DangerousItems(play, row_placements(pickupOrigin), std::move(targets)) {}

    explicit DangerousItems(WorldPlay &play, const Placements &placements, Targets targets = {},
                            ModifyAttack modify = {}, bool alternateWeapons = false,
                            std::span<const DangerousWeaponVariant> variants = {}, bool placeStarter = true,
                            WandContact wandContact = {}, WandCastPolicy wandCastPolicy = {false, {}, {}},
                            ActorCombat actors = {})
        : localActor_(play.player_handle()), state_(std::make_shared<State>()),
          remoteStates_(std::make_shared<RemoteStates>()), variants_(variants.begin(), variants.end()),
          alternateWeapons_(alternateWeapons) {
        if (actors.localBoost)
            state_->boost = std::move(actors.localBoost);
        for (const auto &variant : variants_) {
            if (at_slot(variant.slot) || variant.slot >= 10 || variant.id.empty())
                throw std::logic_error("Invalid weapon variant slot");
            auto definition = dangerous_item_detail::definition(variant.base, alternateWeapons);
            definition.id = variant.id;
            definition.name = variant.name;
            definition.castLabel = variant.castLabel;
            definition.pickupColor = variant.accent;
            if (variant.base == DangerousItem::bow)
                definition.castTicks = variant.bowDrawTicks;
            if (variant.base == DangerousItem::sword && variant.sweepingSlash) {
                definition.castTicks = dangerous_item_detail::scimitarWindupTicks;
                definition.action = dangerous_item_detail::swing<true>;
            }
            if (variant.damageScale == 0.F)
                definition.repeatPrimary = false;
            if (variant.primarySound)
                definition.primaryUseSound = *variant.primarySound;
            // Deferred-cue games emit their release cue only once the projectile actually launches.
            if (wandCastPolicy.deferReleaseSound && variant.base == DangerousItem::wand)
                definition.primaryUseSound = SoundCue::none;
            if (variant.base == DangerousItem::wand && definition.emitter)
                definition.emitter = dangerous_item_detail::wandlight(variant.accent);
            if (!play.register_world_item(std::move(definition)))
                throw std::logic_error("Could not register weapon variant");
        }
        for (std::size_t n = 0; n < dangerousItemSpecs.size(); ++n) {
            const auto &spec = dangerousItemSpecs[n];
            const auto kind = static_cast<DangerousItem>(n);
            auto definition = dangerous_item_detail::definition(kind, alternateWeapons);
            if (wandCastPolicy.deferReleaseSound && kind == DangerousItem::wand)
                definition.primaryUseSound = SoundCue::none;
            if (!play.register_world_item(std::move(definition)) ||
                (placeStarter && !play.spawn_world_item(spec.id, placements[n])))
                throw std::logic_error("Could not install Dangerous Realm starter items");
        }
        const std::weak_ptr<State> weak = state_;
        const std::weak_ptr<RemoteStates> remote = remoteStates_;
        play.on_item_used([weak, &play, targets = std::move(targets), modify = std::move(modify), alternateWeapons,
                           variants = variants_, wandContact = std::move(wandContact),
                           wandCastPolicy = std::move(wandCastPolicy), remote, actors = std::move(actors)](
                            const EntityRegistry &, const ItemUsed &event, GameplayRules::Commands &out) {
            if (play.entity_dead(event.actor) ||
                (actors.active ? !actors.active(event.actor) : event.actor != play.player_handle()))
                return;
            const auto it = std::ranges::find(dangerousItemSpecs, event.definition, &DangerousItemSpec::id);
            const auto variantIt = std::ranges::find(variants, event.definition, &DangerousWeaponVariant::id);
            const auto variant = variantIt == variants.end() ? std::optional<DangerousWeaponVariant>{}
                                                            : std::optional{*variantIt};
            if (it == dangerousItemSpecs.end() && !variant)
                return;
            const auto kind = variant ? variant->base : static_cast<DangerousItem>(it - dangerousItemSpecs.begin());
            if (alternateWeapons && kind == DangerousItem::wand &&
                event.action == WorldItemAction::secondary)
                return; // Wandlight is a state change, not an attack/animation restart.
            auto state = weak.lock();
            if (event.actor != play.player_handle()) {
                const auto states = remote.lock();
                state = states ? states->get(event.actor) : nullptr;
            }
            if (!state)
                return;
            const auto amount = state->boost->remaining(play.time())
                ? dangerous_item_detail::damageBoostMultiplier : 1.F;
            const auto query = actors.attackTargets ? actors.attackTargets(event.actor) : Targets{};
            const auto &attackTargets = query ? query : targets;
            std::vector<PointHit> contacts;
            if (kind == DangerousItem::sword) {
                if (!event.aim)
                    return;
                // Sample the camera ray on the contact tick, not on mouse-down.
                // The engine supplies the commit origin and gates the action.
                const auto origin = event.aim->origin;
                const auto direction = state->swordAim.value_or(event.aim->direction);
                const float reach = dangerous_item_detail::swordReach * (variant ? variant->rangeScale : 1.F);
                const auto boxes = attackTargets ? attackTargets() : std::span<const HitBox>{};
                contacts = dangerous_item_detail::blade_contacts(play.terrain(), origin, direction, reach,
                    variant && variant->sweepingSlash && event.action == WorldItemAction::primary, boxes, event.actor);
            }
            out.emplace_back([state, &play, event, kind, amount, contacts=std::move(contacts), targets=attackTargets, modify, actors, alternateWeapons,
                              variant, wandContact, wandCastPolicy](EntityRegistry &write) {
                // Validate-on-commit: a game policy may reject a wand cast if resources
                // changed during the windup (e.g. an instant ability spent Mana).
                const bool gatedWand = kind == DangerousItem::wand &&
                                       (wandCastPolicy.canLaunch || wandCastPolicy.onLaunched ||
                                        wandCastPolicy.deferReleaseSound);
                if (gatedWand && !(variant && variant->freeCast) && wandCastPolicy.canLaunch &&
                    !wandCastPolicy.canLaunch(play, event.actor))
                    return;
                // Ability and item commits share the same ordered fact batch.
                // Consume an armed attack here, not while collecting commands.
                const auto bonus = actors.modifyAttack ? actors.modifyAttack(event.actor, kind) :
                                   modify ? modify(kind) : AttackModifier{};
                const auto damageScale = amount * bonus.damageScale * (variant ? variant->damageScale : 1.F);
                const bool heavy = alternateWeapons && kind == DangerousItem::sword &&
                    event.action == WorldItemAction::secondary;
                const auto markUse = [&] {
                    state->last = Commit{kind, event.item, play.time(), heavy};
                    ++state->serial;
                };
                if (!gatedWand)
                    markUse();
                switch (kind) {
                case DangerousItem::bow:
                case DangerousItem::wand:
                    if (event.aim) {
                        using namespace dangerous_item_detail;
                        const auto &aim = *event.aim;
                        const bool arrow = kind == DangerousItem::bow;
                        const auto speed = (arrow ? bonus.arrowFlight.speed : wandBoltSpeed) *
                                           (variant ? variant->speedScale : 1.F);
                        const auto range = wandBoltRange * (variant ? variant->rangeScale : 1.F);
                        const std::optional<PointLight> light = arrow ? bonus.projectileLight :
                            variant && variant->boltLight ? variant->boltLight :
                            std::optional{PointLight{{},4.1F,{1.55F,.48F,2.6F}}};
                        const Color bolt = arrow ? bonus.projectileColor.value_or(
                            variant ? variant->accent : Color{.85F,.73F,.54F,1.F}) :
                            variant ? variant->accent : Color{.74F,.42F,1.F,1.F};
                        const auto procs = arrow ? bonus.bowProcs.value_or(attackProcs) : attackProcs;
                        const auto launched = play.launch_projectile({.actor = event.actor, .position = aim.origin,
                            .velocity = aim.direction * speed,
                            .acceleration = arrow ? bonus.arrowFlight.acceleration : Vec3{},
                            .lifetime = range / speed,
                            .color = bolt,
                            .light = light, .visualTag = arrow ? arrowVisual : variant ? variant->visualTag : 0U},
                            targets, [actor = event.actor, &play, effect = bonus.onHit, variant, state,
                                      contact = arrow ? WandContact{} : wandContact, blocked = actors.onBlocked,
                                      onContact = actors.onVariantContact,
                                      incoming = aim.direction, bolt, procs,
                                      damageAmount = (arrow ? bowBaseDamage : wandBaseDamage) * damageScale](
                                         const PointHit &impact, EntityRegistry &entities) {
                                if (impact.status != HitStatus::target && impact.status != HitStatus::blocked)
                                    return;
                                if (variant && onContact)
                                    onContact(actor, variant->id, impact, incoming);
                                if (damageAmount > 0.F && impact.status == HitStatus::blocked && impact.entity &&
                                    blocked && blocked(impact, incoming))
                                    return;
                                if (contact)
                                    contact(impact, incoming, bolt, play.time());
                                if (damageAmount <= 0.F || impact.status != HitStatus::target || !impact.entity)
                                    return;
                                const auto before = entities.health(*impact.entity);
                                if (!before || *before <= 0.F ||
                                    !entities.applyHit(actor, *impact.entity, Attribute::health, -damageAmount, procs))
                                    return;
                                const auto after = entities.health(*impact.entity).value_or(0.F);
                                // Absorbed contact does not light the target on fire.
                                if (after > 0.F && after < *before) {
                                    if (effect)
                                        (void)entities.applyEffect(*impact.entity, *effect, play.time());
                                    if (variant && variant->onDamage)
                                        variant->onDamage(entities, *impact.entity, play.time(), ++state->variantHitSerial);
                                }
                            });
                        if (gatedWand && launched) {
                            // Same fixed-tick owner as validate-on-commit; commit game spend and release cue once.
                            if (wandCastPolicy.onLaunched)
                                wandCastPolicy.onLaunched(play, event.actor, aim.origin, variant);
                            markUse();
                        }
                    }
                    break;
                case DangerousItem::sword: {
                    bool damaged = false;
                    for (const auto &hit : contacts) {
                        if (hit.status == HitStatus::blocked && actors.onBlocked)
                            (void)actors.onBlocked(hit, hit.point - event.aim->origin);
                        if (hit.status != HitStatus::target || play.entity_dead(*hit.entity))
                            continue;
                        const auto before = write.health(*hit.entity).value_or(0.F);
                        if (before > 0.F &&
                            write.applyHit(event.actor, *hit.entity, Attribute::health,
                                -dangerous_item_detail::swordBaseDamage * damageScale,
                                bonus.swordProcs.value_or(heavy ? dangerous_item_detail::heavySwordProcs
                                                              : dangerous_item_detail::attackProcs)) &&
                            write.health(*hit.entity).value_or(before) < before)
                            damaged = true;
                    }
                    if (damaged && bonus.afterSwordDamage) bonus.afterSwordDamage();
                    break;
                }
                case DangerousItem::healingPotion:
                    if (play.destroy_world_item(event.item))
                        write.changeHealth(event.actor, dangerous_item_detail::potionHealing);
                    break;
                case DangerousItem::damagePotion:
                    if (play.destroy_world_item(event.item))
                        state->boost->until = play.time() + dangerous_item_detail::damageBoostSeconds * kWorldTicksPerSecond;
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

    [[nodiscard]] const DangerousWeaponVariant *slot_variant(std::size_t slot) const noexcept {
        const auto found = std::ranges::find(variants_, slot, &DangerousWeaponVariant::slot);
        return found == variants_.end() ? nullptr : &*found;
    }
    [[nodiscard]] std::optional<DangerousItem> slot_kind(std::size_t slot) const noexcept {
        if (const auto variant = slot_variant(slot))
            return variant->base;
        return at_slot(slot);
    }
    // Session-local cosmetics preserve the owned definition and all action requests.
    void set_appearance(HeldAppearance look) {
        appearances_.at(static_cast<std::size_t>(look.item)) = {std::string(look.name), look.silhouette};
    }
    [[nodiscard]] std::string_view slot_name(std::size_t slot) const noexcept {
        if (const auto variant = slot_variant(slot))
            return variant->name;
        const auto kind = at_slot(slot);
        if (!kind) return {};
        const auto &look = appearances_[static_cast<std::size_t>(*kind)];
        return look.name.empty() ? dangerous_item_name(*kind, alternateWeapons_) : std::string_view{look.name};
    }
    [[nodiscard]] std::optional<ItemUseRequest> request_for_slot(const WorldPlay &play, std::size_t slot) const noexcept {
        return request_for_slot(play, play.player_handle(), slot);
    }

    [[nodiscard]] std::optional<ItemUseRequest> request_for_slot(const WorldPlay &play, EntityHandle actor,
                                                                 std::size_t slot) const noexcept {
        if (const auto variant = slot_variant(slot))
            return play.world_item_request(actor, variant->id);
        const auto kind = at_slot(slot);
        return kind ? play.world_item_request(actor, dangerous_item_spec(*kind).id) : std::nullopt;
    }

    [[nodiscard]] float damage_boost_seconds(const WorldPlay &play) const noexcept {
        return static_cast<float>(state_->boost->remaining(play.time())) / static_cast<float>(kWorldTicksPerSecond);
    }

    [[nodiscard]] DamageBoost &actor_damage_boost(EntityHandle actor) {
        return *(actor == localActor_ ? state_ : remoteStates_->get(actor))->boost;
    }

    // The native demo forwards the current view each simulation tick, even
    // when the click is no longer held. Non-camera callers can use request aim.
    void set_sword_aim(Vec3 direction) noexcept {
        set_state_aim(*state_, direction);
    }

    void set_sword_aim(EntityHandle actor, Vec3 direction) {
        if (actor == localActor_)
            set_sword_aim(direction);
        else
            set_state_aim(*remoteStates_->get(actor), direction);
    }

    void retire_actor(EntityHandle actor) noexcept {
        remoteStates_->actors.erase(actor);
    }

    void update(const WorldPlay &play, double seconds) noexcept {
        if (!std::isfinite(seconds) || seconds < 0.0)
            return;
        seconds_ = std::min(2.0, seconds_ + seconds);
        if (seen_ != state_->serial) {
            seen_ = state_->serial;
            seconds_ = 0.0;
        }
        auto wand = play.world_item_request(dangerous_item_spec(DangerousItem::wand).id);
        for (const auto &variant : variants_) {
            if (variant.base != DangerousItem::wand)
                continue;
            if (const auto active = play.world_item_request(variant.id); active && active->item == play.equipped_world_item())
                wand = active;
        }
        if (!wand || wand->item != play.equipped_world_item() || play.player_dead()) {
            wandLight_.reset();
        } else {
            const auto *attrs = play.world_item_attributes(wand->item);
            wandLight_.retarget(attrs && attrs->effective<bool>(dangerous_item_detail::lit).value_or(false));
            wandLight_.advance(seconds);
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
        const auto kind = slot_kind(selectedSlot);
        if (!kind || play.player_dead())
            return {};
        const auto active = request_for_slot(play, selectedSlot);
        const auto &last = state_->last;
        HeldItemClock clock{.kind = *kind, .owned = active.has_value(),
            .inHand = active && active->item == play.equipped_world_item(), .subTick = subTick,
            .clipSeconds = seconds_, .torchGain = torchGain_.phase(), .flamePhase = flame_.phase(),
            .lampGain = wandLight_.phase(),
            .handle = active ? active->item : last ? last->handle : EntityHandle{},
            .accent = slot_variant(selectedSlot) ? std::optional{slot_variant(selectedSlot)->accent}
                                                 : std::nullopt,
            .silhouette = slot_variant(selectedSlot) ? slot_variant(selectedSlot)->silhouette
                                                     : appearances_[static_cast<std::size_t>(*kind)].silhouette};
        if (const auto cast = play.item_cast(); active && cast && cast->item == active->item)
            clock.cast = HeldItemClock::Cast{play.time() - cast->started, cast->completes - cast->started};
        if (last)
            clock.lastUse = HeldItemClock::Use{last->kind, play.time() - last->tick, last->heavy,
                                               !active || last->handle == active->item};
        return held_item_pose(clock);
    }

    [[nodiscard]] std::optional<Commit> last_use(EntityHandle actor) const noexcept {
        if (actor == localActor_)
            return state_->last;
        const auto found = remoteStates_->actors.find(actor);
        return found == remoteStates_->actors.end() || !found->second ? std::nullopt : found->second->last;
    }

  private:
    [[nodiscard]] static Placements row_placements(Vec3 origin) noexcept {
        Placements result{};
        for (std::size_t n = 0; n < result.size(); ++n)
            result[n] = origin + Vec3{(static_cast<float>(n) - 2.F) * .70F, 0.F, 0.F};
        return result;
    }

    struct State {
        std::uint64_t serial{}, variantHitSerial{};
        std::shared_ptr<DamageBoost> boost{std::make_shared<DamageBoost>()};
        std::optional<Commit> last;
        std::optional<Vec3> swordAim;
    };
    static void set_state_aim(State &state, Vec3 direction) noexcept {
        const auto aim = normalized(direction);
        state.swordAim = lengthSquared(aim) > 0.F ? std::optional{aim} : std::nullopt;
    }
    struct RemoteStates {
        std::map<EntityHandle, std::shared_ptr<State>> actors;

        std::shared_ptr<State> get(EntityHandle actor) {
            auto &state = actors[actor];
            if (!state)
                state = std::make_shared<State>();
            return state;
        }
    };
    EntityHandle localActor_;
    std::shared_ptr<State> state_;
    std::shared_ptr<RemoteStates> remoteStates_;
    std::vector<DangerousWeaponVariant> variants_;
    struct Appearance { std::string name; HeldSilhouette silhouette{}; };
    std::array<Appearance, dangerousItemSpecs.size()> appearances_{};
    bool alternateWeapons_{};
    std::uint64_t seen_{};
    double seconds_{2.0};
    AnimationPlayback torchGain_{24.0}, wandLight_{20.0};
    AnimationLoop flame_{.67};
};

} // namespace birch_demo

