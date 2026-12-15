#pragma once

// The one place Dangerous Cavern decides what the player sees and hears.
//
// Solo and co-op are the same game. They differ only in where the facts come
// from: solo reads the live world, the co-op client reads the host's snapshot.
// Each mode fills in a CavernView and hands it to CavernPresentation; nothing
// else in either mode may draw these things. A feature added here exists in
// both modes by construction, and a CavernView field one mode forgets to fill
// is a compile error (see Required).

#include "ability_presentation.hpp"
#include "brook_visual.hpp"
#include "class_equipment_visual.hpp"
#include "aim_feedback.hpp"
#include "diagnostics.hpp"
#include "entity_hud.hpp"
#include "held_item_stats.hpp"
#include "incoming_hit.hpp"
#include "level_up.hpp"
#include "knockwater_visual.hpp"
#include "disciplines.hpp"
#include "flux_ward_visual.hpp"
#include "shield_visual.hpp"
#include "soundtrack.hpp"
#include "field_bag.hpp"
#include "conversation.hpp"
#include "loot_window.hpp"
#include "walk_bob.hpp"
#include "wand_impact_visual.hpp"
#include "../../app/world_host.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace dangerous_cavern {

// A field with no default. A producer that leaves one out fails to compile
// ("attempting to reference a deleted function"), so "I forgot co-op" can't
// happen quietly. Say what you mean: pass std::nullopt or false explicitly.
template <class T> struct Required {
    T value;
    Required() = delete;
    template <class U>
        requires std::is_constructible_v<T, U &&>
    constexpr Required(U &&source) : value(std::forward<U>(source)) {}
    constexpr operator const T &() const noexcept { return value; }
};

// Everything the shared presentation reads about the local player, at one
// instant. Plain data: no world, no network, no snapshot types.
struct CavernView {
    Required<bool> dead;
    // The viewer's feet in the world they are standing in. Empty until that
    // world is ready; the music and ward follow it.
    Required<std::optional<birch::Vec3>> feet;
    // Empty until a class has been chosen.
    Required<std::optional<AbilityView>> ability;
    Required<std::optional<birch::AbilityResource>> resource;
    // Fixed ticks since 'ability' was taken: zero for live solo state, the time
    // since the newest snapshot for a client rendering between updates.
    Required<double> abilityElapsedTicks;
    // Fixed-tick clock, fractional, on the same timeline as the events handed to
    // observe_wand_contact.
    Required<double> presentTick;
    // The selected action-bar slot's item kind, and whether the player owns it.
    Required<std::optional<birch_demo::DangerousItem>> selectedKind;
    Required<bool> selectedOwned;
    Required<bool> shieldEquipped;
    Required<bool> shieldRaised;
    // A hint shown on the pause screen. Empty in solo.
    Required<std::optional<std::string_view>> pauseHint;
    Required<const knockwater::ExpeditionView *> expedition;
    Required<const knockwater::Personal *> personal;
};

class CavernPresentation {
  public:
    CavernPresentation(bool dungeon, Soundtrack *soundtrack) noexcept
        : dungeon_(dungeon), soundtrack_(soundtrack) {}

    LevelUp advancement;
    FieldBag bag;
    Conversation conversation;
    LootWindow loot;
    birch::app::GameModal *modal() {
        if (loot.active()) return &loot;
        return &conversation;
    }
    WalkBob walking;

    void on_focus(bool online, birch::Vec3 eye, std::string_view name) const {
        observe_focus(online, dungeon_, eye, name);
    }
    void on_interaction_input() const { birch::app::diagnostics::event("interact"); }

    // The single sink for wand bolt contacts, whoever saw them.
    void observe_wand_contact(const birch::PointHit &hit, birch::Vec3 incoming, birch::Color tint,
                              birch::GrowthTick tick) noexcept {
        wandImpacts_.observe(hit, incoming, tint, tick);
    }

    [[nodiscard]] bool show_clouds() const noexcept { return !dungeon_; }

    void on_audio_update(const CavernView &view, const birch::AudioLevels &levels, double elapsed, float solarHour) {
        if (soundtrack_ && view.feet.value)
            soundtrack_->update(*view.feet.value, dungeon_, levels, elapsed, solarHour);
    }

    // Left-handed Warriors swing with the right button. The shared host asks this
    // each frame to decide which mouse button is "primary", so it must be cheap and
    // depend only on the class and the selected slot, never on a live world.
    [[nodiscard]] Uint8 primary_mouse_button(const birch::app::WorldSettings &settings,
                                             const CavernView &view) const noexcept {
        const auto &ability = view.ability.value;
        if (settings.cavernWarriorLeftHanded && ability && ability->discipline == Discipline::melee &&
            view.selectedKind.value == birch_demo::DangerousItem::sword)
            return SDL_BUTTON_RIGHT;
        return SDL_BUTTON_LEFT;
    }

    [[nodiscard]] float walk_offset(float stride) const noexcept {
        return walking.sample(stride);
    }
    [[nodiscard]] float update_aim_fov(const CavernView &view, bool playing, bool paused, bool barPointer,
                                       bool consoleOpen, birch::app::PlayerPanel panel, bool relativeMouse,
                                       bool rightMouseDown, double animationSeconds, float baseFov) {
        const auto &ability = view.ability.value;
        const auto ranged = static_cast<std::size_t>(Discipline::ranged) - 1U;
        bullseye_ = !view.dead.value && ability &&
            ability_remaining(ability->active[ranged], view.abilityElapsedTicks.value) > 0;
        showDrop_ = playing && !paused && !barPointer && !consoleOpen && !view.dead.value &&
            panel == birch::app::PlayerPanel::closed &&
            view.selectedKind.value == birch_demo::DangerousItem::bow && view.selectedOwned.value &&
            relativeMouse && rightMouseDown;
        const bool aimBow = showDrop_ && ability && ability->discipline == Discipline::ranged;
        const bool walk = playing && !paused && !view.dead.value && !barPointer && !consoleOpen &&
                          panel == birch::app::PlayerPanel::closed;
        walking.begin_frame(walk, rightMouseDown, animationSeconds);
        // Pausing snaps the zoom back so the paused screen isn't drawn mid-draw,
        // and resuming doesn't ease in from a stale value.
        if (paused)
            rangerAim_.reset();
        rangerAim_.retarget(aimBow);
        rangerAim_.advance(animationSeconds);
        return std::lerp(baseFov, baseFov * .68F, rangerAim_.phase());
    }

    struct AimState {
        bool dead;
        const Provisions *tools;
        double tick;
        std::optional<Discipline> equipment;
        birch::Vec3 launch;
        birch::EntityHandle caster;
    };

    template<class Pickups>
    std::optional<birch::Color> draw_aim_feedback(birch::DrawList &scene, birch::DrawList &air, const birch::WorldPlay &play,
        birch::Vec3 eye, birch::Vec3 direction, std::span<const birch::HitBox> boxes,
        const std::optional<birch_demo::DangerousHeldPose> &held, const Pickups &pickups, AimState state) {
        if (state.dead) return {};
        if (state.equipment)
            return draw_equipment_preview(air, play, *state.equipment, state.launch, direction, boxes, state.caster);
        eye.y = walking.aim_height(eye.y);
        if (state.tools) {
            brook::active(scene, eye, direction, static_cast<float>(state.tick * birch::kWorldFixedStep),
                          *state.tools, &play);
            return brook::foam;
        }
        direction = normalized(direction);
        if (showDrop_ && held && held->kind == birch_demo::DangerousItem::bow) {
            const auto variant = std::ranges::find_if(dungeonWeaponVariants, [&](const auto &weapon) {
                return weapon.base == held->kind && weapon.silhouette == held->silhouette;
            });
            const auto hit = aim::predict(eye, direction,
                variant == dungeonWeaponVariants.end() ? nullptr : &*variant, boxes,
                [&](birch::Vec3 a, birch::Vec3 b) { return play.terrain().solid_ray(a,b-a,length(b-a)); },
                bullseye_ ? bullseyeFlight : birch_demo::ArrowFlight{});
            if (bullseye_) aim::draw_drop(air,eye,hit,bullseyeTint);
            else aim::draw_drop(air,eye,hit);
        }
        return aim::tint(feedback_.query(play,dungeon_,eye,direction,boxes,pickups));
    }

    [[nodiscard]] std::optional<birch::Color> arrow_glow() const noexcept {
        if (bullseye_) return bullseyeTint;
        return {};
    }

    [[nodiscard]] float update_sword_glow(const CavernView &view, double animationSeconds) {
        // The blade glows while Special Attack is primed. That is "the Melee ability has
        // time left", whichever class the viewer is, so it reads the ability's
        // remaining ticks, not the discipline.
        const auto &ability = view.ability.value;
        if (!ability)
            return 0.F;
        const auto melee = static_cast<std::size_t>(Discipline::melee) - 1U;
        powerStrikeBlade_.retarget(ability_remaining(ability->active[melee], view.abilityElapsedTicks.value) > 0);
        powerStrikeBlade_.advance(animationSeconds);
        return powerStrikeBlade_.phase();
    }

    void draw_offhand_held(const CavernView &view, birch::DrawList &foreground,
                           const std::optional<birch_demo::DangerousHeldPose> &held, float width, float height,
                           bool playing, bool barPointer, double animationSeconds) {
        // The shield eases up and down on its own clock. It is only *drawn* with a
        // sword in hand, but it keeps easing otherwise so switching weapons doesn't
        // pop the shield into place.
        shieldLift_.retarget(view.shieldRaised.value);
        shieldLift_.advance(animationSeconds);
        if (held && held->kind == birch_demo::DangerousItem::sword && view.shieldEquipped.value && playing &&
            !barPointer)
            draw_held_shield(foreground, width, height, shieldLift_.phase());
    }

    // Wand contact bursts, then the Flux Stun pulse; either may claim the
    // single dynamic light slot if a projectile hasn't.
    void draw_effects(const CavernView &view, birch::DrawList &scene, birch::DrawList &behindTransparent,
                      birch::Vec3 eye, std::optional<birch::PointLight> &projectileLight) const {
        // Contact bursts are stamped in whole fixed ticks; the fractional part is the
        // sub-tick used to animate them smoothly between simulation steps.
        const auto whole = std::floor(view.presentTick.value);
        const auto impactLight = wandImpacts_.draw(scene, behindTransparent, eye,
                                                   static_cast<birch::GrowthTick>(whole),
                                                   static_cast<float>(view.presentTick.value - whole));
        if (impactLight && !projectileLight)
            projectileLight = impactLight;
        const auto &ability = view.ability.value;
        // Flux Stun pulses around the viewer's own feet. It takes the light slot only
        // if no projectile or burst has, because the renderer has one dynamic light.
        if (ability && view.feet.value) {
            const auto wardLight = draw_flux_ward(
                behindTransparent, *view.feet.value,
                ability_ward_pulse(*ability, static_cast<float>(view.abilityElapsedTicks.value)));
            if (!projectileLight)
                projectileLight = wardLight;
        }
    }

    struct BuffTiming { birch::GrowthTick damageBoost; std::uint64_t supper; bool breathCard; };

    void draw_ability_badge(const CavernView &view, birch::DrawList &ui, const birch::ui::Viewport &viewport,
                            const birch::ui::ActionBar &bar, float bottom, bool diagnostics,
                            const std::optional<birch::Vec3> &pointer, std::string_view key, BuffTiming buffs) const {
        const auto &ability = view.ability.value;
        if (!ability || diagnostics || view.dead.value)
            return;
        dangerous_cavern::draw_ability_badge(ui, viewport, bar, bottom, *ability, view.abilityElapsedTicks.value,
                                             view.resource.value, pointer, key);
        const auto row = birch::app::vitals_above_action_bar(viewport, bar, bottom);
        const float vitalCards = row ? 0.F : view.resource.value ? 2.F : 1.F;
        const float top = birch::app::vitalsY + (vitalCards + (buffs.breathCard ? 1.F : 0.F)) *
            (birch::app::vitalsHeight + birch::app::vitalsGap);
        draw_active_buffs(ui, active_buffs(ability, view.abilityElapsedTicks.value, buffs.damageBoost, buffs.supper),
                         top, bar.top(viewport, bottom).value_or(viewport.height) - 6.F);
    }

    void populate_player_vitals(const CavernView &view,
                                std::optional<birch::app::ResourceMeter> &meter) const {
        if (view.ability.value && view.resource.value) {
            const auto &spec = discipline_spec(view.ability.value->discipline);
            meter = birch::app::ResourceMeter{spec.resourceName, *view.resource.value, spec.resourceInk};
        }
    }

    void draw_incoming_hit(const IncomingHit &hit, birch::DrawList &ui, float width, float height,
                           birch::Vec3 eye, birch::Vec3 aim, birch::GrowthTick tick) const {
        hit.draw(ui, width, height, eye, aim, tick);
    }

    void clear_inspection() noexcept { inspection_.clear(); }

    template<class Describe>
    void draw_held_item_panel(birch::DrawList &ui, const birch::WorldPlay &play, birch::ui::Viewport viewport,
                             std::optional<float> minimapBottom, birch::Vec3 eye, birch::Vec3 aim,
                             std::span<const birch::HitBox> targets, bool pressed, bool visible,
                             const std::optional<HeldItemStats> &held, Describe describe) {
        if (!visible) {
            clear_inspection();
            return;
        }
        std::optional<MonsterStats> target;
        if (!targets.empty() && (pressed || inspection_.open())) {
            constexpr float reach = 22.F;
            const auto end = eye + aim * reach;
            const auto sight = play.terrain().solid_ray(eye, aim, reach);
            if (const auto id = inspection_target(eye, end, sight, targets))
                target = describe(*id);
        }
        birch::ui::HeldItemPanelArea area{14.F, minimapBottom ? *minimapBottom + 8.F : 80.F,
                                         213.F, viewport.height - 98.F};
        if (held)
            if (const auto bottom = birch::ui::HeldItemPanel{}.draw(ui, viewport, area, held->name, held->view()))
                area.top = *bottom + 8.F;
        if (inspection_.update(pressed, target))
            draw_monster_stats(ui, viewport, area, *target);
    }

    void draw_brook_props(birch::DrawList &scene, birch::Vec3 eye, bool eligible) const {
        knockwater::art::brook(scene, eye, eligible);
    }

    void draw_expedition(const CavernView &view, birch::DrawList &scene, birch::DrawList &air, birch::Vec3 eye,
                         const Rewards &rewards) {
        if (view.expedition.value && view.personal.value) {
            const float seconds = static_cast<float>(view.presentTick.value * birch::kWorldFixedStep);
            knockwater::art::expedition(scene,air,eye,*view.expedition.value,*view.personal.value,seconds,fisher_,
                                        (rewards.unlocks & Rewards::strangeMatter) != 0);
            caveCues_.draw(scene,air,eye,*view.expedition.value,seconds);
        }
    }

    void draw_expedition_hud(const CavernView &view, birch::DrawList &ui, float width, float height) const {
        using namespace knockwater;
        if (!view.expedition.value || !view.personal.value || view.dead.value || !view.feet.value) return;
        const auto &state = *view.expedition.value;
        const auto &player = *view.personal.value;
        for (const auto &e : state.enemies) {
            const bool final = e.species == Species::hart && player.entered;
            if ((!final && e.species != Species::knock) || e.health<=0 || e.maximum<=0 ||
                lengthSquared(*view.feet.value-e.feet) > 50.F*50.F) continue;
            const auto size = std::min(425.F,width*.4F);
            const float x=(width-size)*.5F, y=height*.065F;
            const auto text = std::string(enemy_name(e.species))+"   "+std::to_string(static_cast<int>(std::ceil(e.health)))+
                " / "+std::to_string(static_cast<int>(e.maximum));
            birch::app::hud_card(ui,x-10.F,y-8.F,size+20.F,41.F);
            ui.text((width-ui.text_width(text,1.45F))*.5F,y,text,1.45F,{.96F,.89F,.73F,1});
            birch::ui::hud_meter(ui, x, y + 20.F, size, 6.F, birch::ui::bounded_fraction(e.health, e.maximum),
                                 {.14F, .13F, .18F, 1}, final ? art::violet : art::warm, true);
            if (final) for (float f : {.3F,.65F}) ui.rect(x+size*f,y+19.F,2.F,8.F,art::silver);
            break;
        }
        std::string_view cue;
        const auto near = [&](birch::Vec3 place, float range) {
            return lengthSquared(*view.feet.value-place) < range*range;
        };
        if (player.ready)
            cue = "Waiting for the party at the hunt bell";
        else if (state.fishery == 2 && near(oldKnock,17.F)) {
            if (gill_exposed(state,0)) cue = "West bank   /   Pull the line now";
            if (gill_exposed(state,1)) cue = "East bank   /   Pull the line now";
        } else if (state.fishery >= 3 && !player.supperTaken && near(oldKnock,16.F))
            cue = "Return to Ned for supper";
        else if (!state.phase && !state.complete && near(huntStart,5.F))
            cue = "Wait here for allies. Starting locks in nearby hunters.";
        if (!cue.empty())
            draw_label(ui,cue,(width-ui.text_width(cue,1.4F))*.5F-10.F,height*.14F,1.4F);
    }

    void draw_death_overlay(const CavernView &view, birch::DrawList &ui, float width, float height,
                            bool paused, std::string_view key = "R") const {
        // Paused: show the optional hint (co-op's "copy invite") at the bottom
        // instead; solo has none, so it draws nothing here.
        if (paused) {
            if (view.pauseHint.value)
                draw_label(ui, *view.pauseHint.value, (width - label_width(ui, *view.pauseHint.value)) * .5F,
                           height - 54.F, 1.45F);
            return;
        }
        // Not paused: the only message is the respawn prompt, positioned as solo
        // always drew it.
        if (view.dead.value) {
            const auto label = std::string(key) + (view.personal.value && view.personal.value->entered
                ? " to rejoin at the next phase" : dungeon_ ? " to return to the last ledge" : " to return to spawn");
            draw_label(ui, label, (width-ui.text_width(label,1.65F))*.5F-10.F, height * .36F, 1.65F);
        }
    }

  private:
    static float label_width(const birch::DrawList &ui, std::string_view text) {
        return ui.text_width(text, 1.45F) + 22.F;
    }
    static void draw_label(birch::DrawList &ui, std::string_view text, float x, float y, float scale) {
        const float w = ui.text_width(text, scale) + 20.F;
        birch::app::hud_card(ui, x, y, w, 28.F);
        ui.text(x + 10.F, y + 6.F, std::string{text}, scale, birch::ui::ui_neutral(.94F, 1.F));
    }

    bool dungeon_;
    knockwater::art::CaveCues caveCues_;
    knockwater::art::FisherPose fisher_;
    bool showDrop_{};
    bool bullseye_{};
    aim::Feedback feedback_;
    Soundtrack *soundtrack_;
    WandImpacts wandImpacts_{};
    MonsterInspection inspection_{};
    birch::AnimationPlayback powerStrikeBlade_{24.0};
    birch::AnimationPlayback shieldLift_{18.0};
    birch::AnimationPlayback rangerAim_{24.0};
};

} // namespace dangerous_cavern
