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
#include "disciplines.hpp"
#include "flux_ward_visual.hpp"
#include "shield_visual.hpp"
#include "soundtrack.hpp"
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
};

class CavernPresentation {
  public:
    CavernPresentation(bool dungeon, Soundtrack *soundtrack) noexcept
        : dungeon_(dungeon), soundtrack_(soundtrack) {}

    // The single sink for wand bolt contacts, whoever saw them.
    void observe_wand_contact(const birch::PointHit &hit, birch::Vec3 incoming, birch::Color tint,
                              birch::GrowthTick tick) noexcept {
        wandImpacts_.observe(hit, incoming, tint, tick);
    }

    [[nodiscard]] bool show_clouds() const noexcept { return !dungeon_; }

    void on_audio_update(const CavernView &view, const birch::AudioLevels &levels, double elapsed) {
        if (soundtrack_ && view.feet.value)
            soundtrack_->update(*view.feet.value, dungeon_, levels, elapsed);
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

    [[nodiscard]] float update_aim_fov(const CavernView &view, bool playing, bool paused, bool barPointer,
                                       bool consoleOpen, birch::app::PlayerPanel panel, bool relativeMouse,
                                       bool rightMouseDown, double animationSeconds, float baseFov) {
        const auto &ability = view.ability.value;
        const bool aimBow = playing && !paused && !barPointer && !consoleOpen && !view.dead.value &&
            panel == birch::app::PlayerPanel::closed && ability && ability->discipline == Discipline::ranged &&
            view.selectedKind.value == birch_demo::DangerousItem::bow && view.selectedOwned.value &&
            relativeMouse && rightMouseDown;
        // Pausing snaps the zoom back so the paused screen isn't drawn mid-draw,
        // and resuming doesn't ease in from a stale value.
        if (paused)
            rangerAim_.reset();
        rangerAim_.retarget(aimBow);
        rangerAim_.advance(animationSeconds);
        return std::lerp(baseFov, baseFov * .68F, rangerAim_.phase());
    }

    [[nodiscard]] float update_sword_glow(const CavernView &view, double animationSeconds) {
        // The blade glows while Keen Strike is primed. That is "the Melee ability has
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

    // Wand contact bursts, then the Flux Ward pulse; either may claim the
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
        // Flux Ward pulses around the viewer's own feet. It takes the light slot only
        // if no projectile or burst has, because the renderer has one dynamic light.
        if (ability && view.feet.value) {
            const auto wardLight = draw_flux_ward(
                behindTransparent, *view.feet.value,
                ability_ward_pulse(*ability, static_cast<float>(view.abilityElapsedTicks.value)));
            if (!projectileLight)
                projectileLight = wardLight;
        }
    }

    void draw_ability_badge(const CavernView &view, birch::DrawList &ui, const birch::ui::Viewport &viewport,
                            const birch::ui::ActionBar &bar, float bottom, bool diagnostics,
                            const std::optional<birch::Vec3> &pointer) const {
        const auto &ability = view.ability.value;
        if (!ability || diagnostics || view.dead.value)
            return;
        dangerous_cavern::draw_ability_badge(ui, viewport, bar, bottom, *ability, view.abilityElapsedTicks.value,
                                             view.resource.value, pointer);
    }

    void populate_player_vitals(const CavernView &view,
                                std::array<birch::ui::TimedStatusView, 3> &statuses,
                                std::optional<birch::app::ResourceMeter> &meter) const {
        if (const auto &ability = view.ability.value)
            populate_ability_vitals(*ability, view.abilityElapsedTicks.value, view.resource.value, statuses, meter);
    }

    void draw_death_overlay(const CavernView &view, birch::DrawList &ui, float width, float height,
                            bool paused) const {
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
            constexpr std::string_view label = "R to return to spawn";
            draw_label(ui, label, width * .5F - 74.F, height * .36F, 1.65F);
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
    Soundtrack *soundtrack_;
    WandImpacts wandImpacts_{};
    birch::AnimationPlayback powerStrikeBlade_{24.0};
    birch::AnimationPlayback shieldLift_{18.0};
    birch::AnimationPlayback rangerAim_{24.0};
};

} // namespace dangerous_cavern
