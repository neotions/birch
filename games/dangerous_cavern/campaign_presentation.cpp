#include "campaign_presentation.hpp"

#include "campaign_client.hpp"
#include "campaign_enemy_visual.hpp"
#include "campaign_held_item.hpp"
#include "campaign_interpolation.hpp"
#include "campaign_prediction.hpp"
#include "cavern_presentation.hpp"
#include "descent_visual.hpp"
#include "descent_runtime.hpp"
#include "dungeon_encounter_visual.hpp"
#include "dungeon_items.hpp"
#include "encounter_audio.hpp"
#include "launch.hpp"
#include "opening_study.hpp"
#include "shield_visual.hpp"
#include "starter_house.hpp"
#include "../../app/dangerous_item_visual.hpp"
#include "../../app/projectile_visual.hpp"
#include "../../app/world_figures.hpp"

#include <algorithm>
#include <chrono>
#include <map>
#include <numbers>
#include <sstream>
#include <thread>

namespace dangerous_cavern::campaign {
namespace {

using namespace birch;
using birch_demo::DangerousItem;
using birch_demo::DangerousPart;
using Clock = std::chrono::steady_clock;

[[nodiscard]] app::WorldMount mount_for(Area area, const app::WorldPaths &paths) {
    if (area == Area::descent)
        return {WorldDefinition{opening::scene(true)}, opening::bounds};
    return {load(paths.packs / packName), playable_bounds()};
}

[[nodiscard]] Aim input_aim(float yaw, float pitch) noexcept {
    return {std::remainder(yaw, 2.F * std::numbers::pi_v<float>), std::clamp(pitch, -1.45F, 1.45F)};
}

struct ItemArt {
    DangerousItem kind;
    std::size_t slot;
    std::string_view name;
    Color accent;
};

[[nodiscard]] std::optional<ItemArt> item_art(std::string_view id) noexcept {
    for (const auto &variant : dungeonWeaponVariants)
        if (variant.id == id) return ItemArt{variant.base, variant.slot, variant.name, variant.accent};
    for (std::size_t i = 0; i < birch_demo::dangerousItemSpecs.size(); ++i) {
        const auto &spec = birch_demo::dangerousItemSpecs[i];
        if (spec.id == id)
            return ItemArt{static_cast<DangerousItem>(i), birch_demo::firstDangerousItemSlot + i,
                           spec.name, spec.color};
    }
    return {};
}

[[nodiscard]] const PlayerView *owner_player(const PublicView &shared, const OwnerView &owned) {
    const auto player = std::ranges::find(shared.players, owned.actor, &PlayerView::actor);
    return player == shared.players.end() ? nullptr : &*player;
}

struct DescentArt {
    const PublicView &view;
    [[nodiscard]] bool chest_ready(std::size_t i) const {
        return view.rooms[i].guardsRemaining == 0 && !view.rooms[i].opened;
    }
    [[nodiscard]] float chest_phase(std::size_t i) const { return view.rooms[i].chestPhase; }
    [[nodiscard]] Vec3 trolley_position() const { return view.trolleyPosition; }
    [[nodiscard]] float wheel_phase() const { return view.wheelPhase; }
    [[nodiscard]] unsigned keys() const { return view.keys; }
};

// The co-op client's side of Dangerous Cavern. It does two jobs only:
//   1. The replica protocol: poll the host's snapshots, send input and commands,
//      predict the local player's movement, interpolate what others do.
//   2. Translate the newest state into a CavernView (cavern_view() below).
// Everything the player sees or hears that solo also shows is drawn by the shared
// CavernPresentation from that view. If you are about to draw or play something
// here, it belongs in CavernPresentation so solo gets it too.
class CampaignPresentation final : public app::StandaloneGameAdapter, public app::StandaloneReplica {
  public:
    CampaignPresentation(Client &client, Area area, std::string_view localInvite, Soundtrack *soundtrack)
        : client_(client), area_(area), localInvite_(localInvite),
          presentation_(area == Area::descent, soundtrack) {}

    app::StandaloneReplica *replica() noexcept override { return this; }

    void on_world_created(WorldPlay &, const PlayerContent &, birch_demo::DangerousEncounters &,
                          std::optional<birch_demo::DangerousItems> &,
                          const std::function<std::span<const HitBox>()> &, app::TravelSession *) override {}
    void sync_encounters(WorldPlay &, const WorldCalendar &, bool) override {}
    std::span<const HitBox> hit_boxes(const WorldPlay &, const birch_demo::DangerousEncounters &) override { return {}; }
    std::string_view encounter_name(EntityHandle, const birch_demo::DangerousEncounters &) const override { return {}; }
    std::optional<PointLight> encounter_light(const WorldPlay &, const birch_demo::DangerousEncounters &,
                                              Vec3, float) const override { return {}; }
    // The hooks below that call presentation_ are the shared, mode-independent
    // presentation. The remaining hooks (hit boxes, encounter names and lights,
    // encounter sync) are game rules, which the host runs, so the client has none.
    bool show_clouds() const noexcept override { return presentation_.show_clouds(); }

    app::ReplicaFrame poll(WorldPlay &play) override {
        client_.poll();
        if (client_.phase() == ClientPhase::failed || client_.phase() == ClientPhase::idle)
            return {.phase=app::ReplicaPhase::unavailable};
        if (client_.phase() == ClientPhase::reconnecting)
            arriving_ = true;
        const auto *publicView = client_.public_view();
        const auto *ownerView = client_.owner_view();
        unsigned liquidSteps = 0;
        bool rebase = arriving_;
        if (client_.phase() == ClientPhase::playing && publicView && ownerView) {
            if (publicView->area != area_)
                return {.phase=app::ReplicaPhase::worldChanged};
            if (arriving_ || client_.visit() != visit_ || publicView->tick != shared_.tick) {
                const auto elapsedLiquid = publicView->tick >= shared_.tick
                    ? publicView->tick / 12U - shared_.tick / 12U : 0U;
                liquidSteps = static_cast<unsigned>(std::min<std::uint64_t>(elapsedLiquid, 4U));
                rebase = rebase || client_.visit() != visit_;
                visit_ = client_.visit();
                shared_ = *publicView;
                owned_ = *ownerView;
                const auto generation = client_.control_generation();
                rebase = rebase || generation != generation_;
                generation_ = generation;
                if (rebase)
                    history_.reset();
                history_.push(shared_);
                observe_impacts(rebase);
                prediction_.reconcile(play, owned_, rebase);
            }
        }
        const auto *self = owner_player(shared_, owned_);
        const bool reconnecting = client_.phase() == ClientPhase::reconnecting;
        if (!self) return {.phase=reconnecting ? app::ReplicaPhase::reconnecting : app::ReplicaPhase::loading};
        if (area_ == Area::descent) {
            if (spillwayOpen_ != shared_.spillwayOpen) {
                const auto cells = shared_.spillwayOpen ? std::span<const CellCoord>{}
                    : std::span<const CellCoord>{descent::waterGate};
                if (play.set_liquid_gates(cells))
                    spillwayOpen_ = shared_.spillwayOpen;
            }
            if (shared_.spillwayReceiverWet && !play.terrain().stats().liquid_reached_receiver)
                liquidSteps = 4;
            if (shared_.sealOpen && !sealApplied_ && !sealPending_ && play.ready()) {
                const auto edits = descent::open_seal_edits(play.definition());
                const auto status = play.submit_terrain_edit(edits, [this](TerrainEditStatus result) {
                    sealPending_ = false;
                    sealApplied_ = result == TerrainEditStatus::committed;
                });
                sealPending_ = status == TerrainEditStatus::preparing || status == TerrainEditStatus::ready;
                sealApplied_ = status == TerrainEditStatus::committed;
            }
        }
        ready_ = play.ready();
        feet_ = prediction_.feet().value_or(self->feet);
        play.pump_view(*feet_, liquidSteps);
        if (predictedRequest_) {
            if (const auto *receipt = client_.receipt(*predictedRequest_)) {
                if (receipt->status != net::CommandStatus::committed)
                    heldAction_.cancel_predicted_cast();
                predictedRequest_.reset();
            }
        }
        const auto now = Clock::now();
        const float dt = std::clamp(std::chrono::duration<float>(now - lastFrame_).count(), 0.F, .10F);
        lastFrame_ = now;
        presentTick_ = presentationClock_.advance(shared_.tick,
            std::chrono::duration<double>(now - client_.last_snapshot_poll()).count(), rebase);
        heldAction_.observe(owned_, shared_.tick, presentTick_, rebase);
        advance_held_lights(dt);
        const auto blend = std::min(1.F, dt * 25.F);
        const bool resetPose = !eye_ || arriving_ || lengthSquared(owned_.eye - *eye_) > 4.F;
        eye_ = resetPose ? owned_.eye : lerp(*eye_, owned_.eye, blend);
        remote_ = history_.sample(presentTick_ - SnapshotHistory::delayTicks);
        const bool active = play.ready() && !reconnecting;
        const bool resetLook = active && (std::exchange(arriving_, false) || (resetPose && !reconnecting));
        std::optional<WorldAim> focus;
        if (active && !owned_.focusName.empty()) {
            const auto detail = owned_.focusDetail.empty() ? std::string{"F  Interact"} : "F  " + owned_.focusDetail;
            focus = WorldAim{.name=owned_.focusName, .detail=detail,
                .pickup=owned_.focusPickup ? PickupAvailability::ready : PickupAvailability::none};
        }
        return {
            .phase=reconnecting ? app::ReplicaPhase::reconnecting :
                active ? app::ReplicaPhase::active : app::ReplicaPhase::loading,
            .feet=self->feet, .eye=*eye_, .yaw=self->aim.yaw, .pitch=self->aim.pitch,
            .resetLook=resetLook, .dead=owned_.dead,
            .vitals={owned_.health, owned_.maximumHealth, owned_.dead}, .experience=owned_.experience,
            .tick=shared_.tick, .solarHour=shared_.solarHour,
            .selectedSlot=owned_.selectedSlot, .focus=std::move(focus),
            .latestHit=owned_.lastHitTick ? std::optional<GrowthTick>{owned_.lastHitTick} : std::nullopt,
            .criticalHit=owned_.hitCritical,
            .latestHurt=owned_.lastHurtTick ? std::optional<GrowthTick>{owned_.lastHurtTick} : std::nullopt,
            .hurtCue=encounter_cue_id(EncounterSound::hurt),
            .heldSpot=owned_.heldSpot,
        };
    }

    app::ReplicaTrace trace_sample() const override {
        app::ReplicaTrace trace{client_.snapshots_received(), shared_.tick, client_.last_snapshot_poll(),
                                owned_.inputAck};
        trace.corrections = prediction_.corrections();
        trace.unacked = static_cast<std::uint32_t>(prediction_.pending());
        // First-person doesn't draw a self body. Record the same other actor
        // and interpolated feet used by draw_world_fixtures, if present.
        for (const auto &player : remote_.players) {
            if (player.actor == owned_.actor || !player.connected) continue;
            trace.peer = app::ReplicaTrace::Body{player.actor, player.feet, player.aim.yaw};
            break;
        }
        return trace;
    }

    // Music follows the viewer through the same shared Soundtrack solo uses.
    void on_audio_update(const WorldPlay &, const AudioLevels &sound, double elapsed) override {
        presentation_.on_audio_update(cavern_view(), sound, elapsed);
    }

    float update_sword_glow(const WorldPlay &, double elapsed) override {
        return presentation_.update_sword_glow(cavern_view(), elapsed);
    }

    void controls(bool enabled) override { client_.set_controls(enabled); }

    void move(float yaw, float pitch, float forward, float right, float vertical,
              bool sprint, bool primaryHeld) override {
        const auto aim = input_aim(yaw, pitch);
        client_.set_motion({aim, forward, right, vertical, sprint});
        const auto item = item_art(owned_.heldItem);
        if (primaryHeld && item && item->kind == DangerousItem::wand && owned_.castLabel.empty() &&
            !heldAction_.predicting_cast() && Clock::now() >= nextWandPress_) {
            attack(aim);
            nextWandPress_ = Clock::now() + std::chrono::milliseconds(100);
        }
    }

    std::optional<Vec3> predict(WorldPlay &play, double seconds) override {
        // Input from this frame's events, then the same frames the host will apply.
        client_.pump_inputs();
        const auto frames = client_.take_inputs();
        prediction_.apply(play, frames);
        prediction_.advance_presentation(seconds, client_.input_phase());
        return prediction_.eye(play);
    }

    void act(app::ReplicaAction action, float yaw, float pitch, std::size_t slot) override {
        const auto aim = input_aim(yaw, pitch);
        using app::ReplicaAction;
        switch (action) {
        case ReplicaAction::primary:
            nextWandPress_ = Clock::now() + std::chrono::milliseconds(100);
            attack(aim);
            break;
        case ReplicaAction::release: {
            const auto item = item_art(owned_.heldItem);
            if (item && item->kind == DangerousItem::bow) {
                heldAction_.release_predicted_cast(presentTick_);
                (void)client_.send({Action::release, aim});
            }
            break;
        }
        case ReplicaAction::secondary: (void)client_.send({Action::secondary, aim}); break;
        case ReplicaAction::interact: (void)client_.send({Action::interact, aim}); break;
        // Edges ride in the next input frame, so prediction and host agree on the tick.
        case ReplicaAction::jump: client_.request_jump(); break;
        case ReplicaAction::slide: client_.request_slide(); break;
        case ReplicaAction::ability: (void)client_.send({Action::ability, aim}); break;
        case ReplicaAction::selectSlot:
            if (slot < 10U) (void)client_.send_ui({Action::select_slot, aim, static_cast<std::uint8_t>(slot)});
            break;
        }
    }

    void describe_slots(std::span<ui::ActionSlotView> slots) const override {
        for (const auto &id : owned_.items)
            if (const auto item = item_art(id); item && item->slot < slots.size())
                slots[item->slot].name = item->name;
    }

    void draw_bag(DrawList &draw, float width, float height, std::optional<Vec3> pointer) const override {
        const auto amount = std::to_string(static_cast<int>(std::ceil(owned_.health))) + "/" +
                            std::to_string(static_cast<int>(std::ceil(owned_.maximumHealth)));
        std::string items;
        for (const auto &id : owned_.items) {
            const auto item = item_art(id);
            if (!item && id != StarterShield::id) continue;
            if (!items.empty()) items += ", ";
            items += item ? item->name : StarterShield::name;
        }
        ui::BagView view{{ui::MeterView{owned_.dead ? "Dead" : "Health", amount, owned_.health,
                                       owned_.maximumHealth, {.81F,.38F,.32F,1.F}}},
                          {}, items, "", "[Esc] Close"};
        const auto heldItem = item_art(owned_.heldItem);
        if (heldItem)
            view.item = ui::BagItemView{heldItem->name, items, {}};
        ui::BagPanel{}.draw(draw, {width,height}, view, pointer);
    }

    std::optional<birch_demo::DangerousHeldPose> held() const override {
        if (owned_.dead || owned_.mounted || owned_.travelPending)
            return {};
        auto clock = heldAction_.clock(owned_, shared_.tick, presentTick_);
        if (!clock)
            return {};
        clock->torchGain = torchGain_.phase();
        clock->flamePhase = flame_.phase();
        clock->lampGain = wandLight_.phase();
        const auto variant = std::ranges::find(dungeonWeaponVariants, std::size_t{owned_.selectedSlot},
                                               &birch_demo::DangerousWeaponVariant::slot);
        if (variant != dungeonWeaponVariants.end())
            clock->accent = variant->accent;
        return birch_demo::held_item_pose(*clock);
    }

    Uint8 primary_mouse_button(const app::WorldSettings &settings, const birch_demo::DangerousItems *,
                              std::size_t) const override {
        return presentation_.primary_mouse_button(settings, cavern_view());
    }

    bool on_panel_key(WorldPlay &, app::PlayerPanel panel, SDL_Scancode key) override {
        if (panel != app::PlayerPanel::bag || key != SDL_SCANCODE_G ||
            std::ranges::find(owned_.items, StarterShield::id) == owned_.items.end())
            return false;
        (void)client_.send_ui({Action::toggle_shield});
        return true;
    }

    bool draw_figure_override(DrawList &draw, const WorldFigure &figure) override {
        return app::draw_cavern_threshold(draw, figure) || draw_starter_mentor(draw, figure);
    }

    void draw_world_fixtures(DrawList &draw, Vec3 eye) override {
        const bool underground = area_ == Area::descent;
        const auto threshold = underground ? descent::exitThreshold : descent::entrance_threshold();
        if (lengthSquared(eye - threshold) < 36.F * 36.F) {
            const WorldFigure doorway{.bounds={threshold, threshold},
                .name=underground ? "Return to Birch Brook" : "Enter the cavern"};
            (void)app::draw_cavern_threshold(draw, doorway);
        }
        for (const auto &player : remote_.players) {
            if (player.actor == owned_.actor || !player.connected) continue;
            const auto feet = player.feet;
            const auto f = player.aim.forward();
            const Color cloth = player.actor % 2U ? Color{.29F,.52F,.70F,1.F} : Color{.49F,.30F,.52F,1.F};
            WorldFigure walker{.bounds={feet-Vec3{.24F,0,.24F},feet+Vec3{.24F,1.64F,.24F}},
                .color=cloth, .name=player.name, .facing=normalized(Vec3{f.x,0.F,f.z})};
            app::draw_figures(draw, std::span{&walker, 1U});
        }
        for (const auto &pickup : shared_.pickups) {
            if (lengthSquared(eye - pickup.position) > 30.F * 30.F) continue;
            const auto item = item_art(pickup.item);
            if (!item && pickup.item != StarterShield::id) continue;
            const auto half = Vec3{.2F,.2F,.2F};
            const WorldFigure prop{.bounds={pickup.position-half,pickup.position+half},
                .color=item ? item->accent : Color{}, .name=item ? item->name : StarterShield::name,
                .solidBox=true};
            if (!draw_shield_pickup(draw, prop) && !app::draw_dangerous_item_pickup(draw, prop))
                app::draw_figures(draw, std::span{&prop, 1U});
        }
        if (!underground) return;
        const DescentArt art{shared_};
        for (const auto &room : descent::rooms) {
            if (lengthSquared(eye - room.chest) > 30.F * 30.F) continue;
            const auto center = room.chest + Vec3{0,.42F,0};
            const WorldFigure chest{.bounds={center, center}, .name="Key chest"};
            (void)app::draw_descent_prop(draw, chest, art);
        }
        const WorldFigure returnStone{.name="Return stone"};
        (void)app::draw_descent_prop(draw, returnStone, art);
    }

    void draw_post_projectiles(DrawList &scene, DrawList &air, const WorldPlay &play, Vec3 eye,
                               float, bool, std::optional<PointLight> &projectileLight) override {
        const float seconds = static_cast<float>(shared_.tick) * kWorldFixedStep;
        if (area_ == Area::descent) {
            app::draw_descent_landmarks(scene, air, eye, seconds, DescentArt{shared_});
            if (const auto source = play.definition().liquid_source())
                opening::draw_landmarks(scene, air, eye, seconds, play.terrain(), source->material);
        }
        app::ProjectileVisualFrame shots{eye};
        for (const auto &shot : history_.projectiles(presentTick_, presentTick_ - SnapshotHistory::delayTicks,
                                                     owned_.actor)) {
            const GameProjectileView view{{}, shot.position, shot.color, shot.velocity, shot.visualTag, shot.light};
            shots.draw(scene, air, view, shot.visualTag == birch_demo::dangerous_item_detail::arrowVisual);
        }
        projectileLight = shots.light;
        presentation_.draw_effects(cavern_view(), scene, air, eye, projectileLight);
    }

    void draw_offhand_held(DrawList &draw, const WorldPlay &, const std::optional<birch_demo::DangerousHeldPose> &item,
                           float width, float height, bool playing, bool barPointer, double elapsed) override {
        presentation_.draw_offhand_held(cavern_view(), draw, item, width, height, playing, barPointer, elapsed);
    }

    float update_aim_fov(const WorldPlay &, const birch_demo::DangerousItems *, std::size_t, bool playing,
                         bool paused, bool barPointer, bool consoleOpen, app::PlayerPanel panel, bool captured,
                         bool secondary, double elapsed, float base) override {
        fov_ = presentation_.update_aim_fov(cavern_view(), playing, paused, barPointer, consoleOpen, panel,
                                            captured, secondary, elapsed, base);
        return fov_;
    }

    void populate_player_vitals(std::array<ui::TimedStatusView,3> &statuses,
                                std::optional<app::ResourceMeter> &resource) const override {
        presentation_.populate_player_vitals(cavern_view(), statuses, resource);
    }

    void draw_ability_badge(DrawList &ui, const birch::ui::Viewport &viewport, const birch::ui::ActionBar &bar,
                            float bottom, const WorldPlay &, bool diagnostics, bool,
                            const std::optional<Vec3> &pointer) const override {
        presentation_.draw_ability_badge(cavern_view(), ui, viewport, bar, bottom, diagnostics, pointer);
    }

    void draw_hud_pre_panels(DrawList &draw, const WorldPlay &play, float width, float height,
                             Vec3 eye, Vec3 aim, bool playing, bool paused) override {
        if (!playing || paused || !play.ready() || owned_.dead) return;
        const ui::Viewport viewport{width,height};
        const CameraView camera{eye, eye + aim, fov_, 22.F};
        for (const auto &enemy : remote_.enemies) {
            if (enemy.health <= 0.F) continue;
            const auto offset = enemy.aimPoint - eye;
            const auto distance = length(offset);
            if (distance <= .01F || distance > 22.F) continue;
            const auto direction = offset / distance;
            const bool targeted = dot(direction, aim) > .992F;
            if (!targeted && enemy.health >= enemy.maximumHealth) continue;
            const auto sight = play.terrain().solid_ray(eye, direction, distance);
            if (sight.status != QueryStatus::complete || sight.hit || sight.outsideWorld) continue;
            if (const auto pixel = ui::project_world_anchor(camera, viewport, enemy.aimPoint + Vec3{0,.58F,0})) {
                ui::EntityBar bar;
                bar.thin = true;
                bar.fill = {.76F,.32F,.32F,1.F};
                bar.draw(draw, viewport, {*pixel, targeted ? std::string_view{enemy.name} : std::string_view{},
                         enemy.health, 0.F, enemy.maximumHealth, false, {}});
            }
        }
        if (const auto fraction = heldAction_.cast_fraction(owned_, shared_.tick, presentTick_)) {
            const bool local = owned_.castLabel.empty();
            const auto awaiting = local ? predictedAwaiting_ : owned_.castAwaitingRelease;
            const auto label = awaiting && *fraction >= 1.F ? std::string_view{"Release"}
                : std::string_view{local ? predictedLabel_ : owned_.castLabel};
            ui::CastBar{}.draw(draw, viewport, *fraction, label);
        }
        if (owned_.lastHitTick && shared_.tick >= owned_.lastHitTick) {
            const float age = static_cast<float>(shared_.tick - owned_.lastHitTick) * kWorldFixedStep;
            if (age < ui::FloatingNumber::duration)
                if (auto point = ui::project_world_anchor(camera, viewport, owned_.lastHitPoint)) {
                    ui::FloatingNumber style;
                    if (owned_.hitCritical) {
                        style.textScale *= 1.32F;
                        style.ink = {1.F,.72F,.54F,1.F};
                    }
                    style.draw(draw, viewport, *point, owned_.lastHitDamage, age);
                }
        }
        if (area_ == Area::descent) {
            const auto text = "Descent keys  " + std::to_string(shared_.keys) + " / " +
                              std::to_string(descent::rooms.size());
            ui::hud_card(draw, 14.F, height - 55.F, 150.F, 30.F);
            draw.text(24.F, height - 47.F, text, 1.32F, ui::ui_neutral(.94F, 1.F));
        }
    }

    void draw_death_overlay(DrawList &draw, const WorldPlay &, float width, float height, bool paused) const override {
        presentation_.draw_death_overlay(cavern_view(), draw, width, height, paused);
    }

    bool on_replica_pause_key(SDL_Scancode key, SDL_Keymod modifiers) override {
        if (localInvite_.empty() || key != SDL_SCANCODE_I || !(modifiers & SDL_KMOD_CTRL)) return false;
        copiedInvite_ = SDL_SetClipboardText(localInvite_.c_str());
        return true;
    }

    std::vector<DangerousPart> sample_encounters(const WorldPlay &, const birch_demo::DangerousEncounters &,
                                                 float) const override {
        std::vector<DangerousPart> parts;
        for (const auto &enemy : remote_.enemies)
            if (enemy.health > 0.F)
                append_enemy_model(parts, enemy.pose);
        return parts;
    }

    void draw_encounter_fx(DrawList &draw, const WorldPlay &play, float) const override {
        if (area_ != Area::descent) return;
        for (const auto &enemy : remote_.enemies)
            if (enemy.health > 0.F)
                DungeonEncounters::draw_attack_fx(draw, play, enemy.pose);
    }

    [[nodiscard]] const OwnerView &owner() const noexcept { return owned_; }

  private:
    // Everything the shared presentation shows, taken from the host's snapshot.
    // CavernView has no defaults, so a field added there fails to compile here
    // until co-op supplies it; solo does the same from the live game.
    [[nodiscard]] CavernView cavern_view() const {
        const bool chosen = owned_.discipline != 0;
        const bool known = owned_.held.kind < wire::heldKindCount;
        return CavernView{
            .dead = owned_.dead,
            .feet = ready_ ? feet_ : std::nullopt,
            .ability = chosen ? std::optional{owned_.ability} : std::nullopt,
            .resource = owned_resource(),
            .abilityElapsedTicks = ability_elapsed(),
            .presentTick = presentTick_,
            .selectedKind = known ? std::optional{static_cast<DangerousItem>(owned_.held.kind)} : std::nullopt,
            .selectedOwned = owned_.held.owned,
            .shieldEquipped = owned_.shieldEquipped,
            .shieldRaised = owned_.shieldRaised,
            .pauseHint = localInvite_.empty() ? std::nullopt
                : std::optional<std::string_view>{copiedInvite_ ? "Invite copied" : "Ctrl+I   Copy invite"},
        };
    }

    [[nodiscard]] double ability_elapsed() const noexcept { return std::max(0.0, presentTick_ - static_cast<double>(shared_.tick)); }
    [[nodiscard]] std::optional<AbilityResource> owned_resource() const noexcept {
        return owned_.resourceMaximum > 0 ? std::optional<AbilityResource>{{owned_.resourceCurrent, owned_.resourceMaximum}}
                                          : std::nullopt;
    }

    // Feeds each host-reported contact to the solo game's WandImpacts once. A
    // fresh arrival or resume marks them seen without replaying old bursts.
    void observe_impacts(bool rebase) {
        std::erase_if(seenImpacts_, [&](const SeenImpact &seen) { return seen.tick + 240U < shared_.tick; });
        for (const auto &impact : shared_.impacts) {
            const auto tick = shared_.tick >= impact.age ? shared_.tick - impact.age : 0U;
            const auto known = std::ranges::any_of(seenImpacts_, [&](const SeenImpact &seen) {
                return seen.tick == tick && lengthSquared(seen.point - impact.point) < 1e-6F;
            });
            if (known)
                continue;
            seenImpacts_.push_back({tick, impact.point});
            if (!rebase) {
                PointHit hit;
                hit.status = HitStatus::target;
                hit.point = impact.point;
                presentation_.observe_wand_contact(hit, impact.incoming, impact.tint, tick);
            }
        }
    }

    void attack(Aim aim) {
        if (const auto request = client_.send({Action::attack, aim}))
            predict_windup(*request);
    }

    // Starts the held weapon's windup locally unless the host would plainly
    // refuse it (already casting or still recovering). A refusal cancels it.
    void predict_windup(net::CommandRequestId request) {
        using namespace birch_demo::dangerous_item_detail;
        const auto &held = owned_.held;
        if (!held.inHand || owned_.dead || owned_.castDuration != 0 || heldAction_.predicting_cast() ||
            held.kind >= wire::heldKindCount)
            return;
        const auto kind = static_cast<DangerousItem>(held.kind);
        GrowthTick duration{}, recovery{};
        bool awaiting{};
        if (kind == DangerousItem::wand) {
            duration = wandCastTicks;
            recovery = wandRecoveryTicks;
        } else if (kind == DangerousItem::sword) {
            duration = swordWindupTicks;
            recovery = held.lastUse && held.lastUse->heavy ? heavySwordCycle - heavySwordWindup
                                                           : swordCycleTicks - swordWindupTicks;
        } else if (kind == DangerousItem::bow) {
            duration = bowDrawTicks;
            recovery = bowRecoveryTicks;
            awaiting = true;
        } else {
            return;
        }
        if (const auto age = heldAction_.use_age(held.kind, presentTick_);
            age && *age < static_cast<double>(recovery))
            return;
        heldAction_.predict_cast(held.kind, static_cast<std::uint32_t>(duration), awaiting, presentTick_);
        predictedRequest_ = request;
        predictedAwaiting_ = awaiting;
        const auto variant = std::ranges::find(dungeonWeaponVariants, std::size_t{owned_.selectedSlot},
                                               &birch_demo::DangerousWeaponVariant::slot);
        predictedLabel_ = variant != dungeonWeaponVariants.end() ? std::string{variant->castLabel}
                                                                 : definition(kind, true).castLabel;
    }

    // Same lit-state easing as the solo item kit; the host only says lit or not.
    void advance_held_lights(float dt) {
        const bool inHand = owned_.held.inHand && !owned_.dead;
        const auto kind = owned_.held.kind;
        if (inHand && kind == static_cast<std::uint8_t>(DangerousItem::wand)) {
            wandLight_.retarget(owned_.held.lit);
            wandLight_.advance(dt);
        } else {
            wandLight_.reset();
        }
        if (inHand && kind == static_cast<std::uint8_t>(DangerousItem::torch)) {
            torchGain_.retarget(owned_.held.lit);
            torchGain_.advance(dt);
            flame_.advance(dt);
        } else {
            torchGain_.reset();
        }
    }

    Client &client_;
    Area area_;
    std::string localInvite_;
    PublicView shared_;
    OwnerView owned_;
    net::VisitId visit_{};
    bool arriving_{true};
    bool sealApplied_{}, sealPending_{}, copiedInvite_{};
    std::optional<bool> spillwayOpen_;
    std::optional<Vec3> eye_;
    struct SeenImpact {
        std::uint64_t tick;
        Vec3 point;
    };
    CavernPresentation presentation_;
    std::optional<Vec3> feet_;
    bool ready_{};
    std::vector<SeenImpact> seenImpacts_;
    SnapshotHistory history_;
    LocalMotionPrediction prediction_;
    std::uint64_t generation_{};
    std::optional<net::CommandRequestId> predictedRequest_;
    std::string predictedLabel_;
    bool predictedAwaiting_{};
    PublicView remote_; // Players and enemies at the interpolated remote time.
    Clock::time_point lastFrame_{Clock::now()}, nextWandPress_{};
    // Rates match birch_demo::DangerousItems so lit items ease identically.
    AnimationPlayback torchGain_{24.0}, wandLight_{20.0};
    AnimationLoop flame_{.67};
    PresentationClock presentationClock_;
    HeldActionPresentation heldAction_;
    double presentTick_{};
    float fov_{74.F};
};

[[nodiscard]] std::unique_ptr<CampaignPresentation> make_presentation(Client &client, Area area,
                                                                       std::string_view localInvite = {},
                                                                       Soundtrack *soundtrack = nullptr) {
    return std::make_unique<CampaignPresentation>(client, area, localInvite, soundtrack);
}

} // namespace

ClientWindowResult run_campaign_client(const app::HostOptions &options, Renderer &renderer,
    const app::WorldPaths &paths, app::PreferencesStore &preferences, app::WorldGamepad &gamepad,
    Client &client, const PlayerContent &content, AudioMixer *audio, std::uint64_t &audioSession,
    std::string_view localInvite, Soundtrack *soundtrack) {
    for (;;) {
        const auto *shared = client.public_view();
        if (!shared) return {false, "The host has not supplied the campaign world."};
        const auto area = shared->area;
        const bool underground = area == Area::descent;
        app::StandaloneSession session{
            underground ? "Dangerous Cavern • Descent" : "Dangerous Cavern • Birch Brook",
            BIRCH_CAVERN_VERSION, starter_item_positions(), starterYaw, starterPitch,
            underground ? opening::descent_lighting : cave_lighting, {},
            underground ? std::function<AtmosphereLighting(float)>{} : atmosphere_lighting,
            {}, progression, {}};
        session.groundSlide = groundSlide;
        session.createAdapter = [&client, area, localInvite, soundtrack] {
            return make_presentation(client, area, localInvite, soundtrack);
        };
        auto run = app::run_world_session(options, renderer, paths.assets / "engine/shaders", paths.assets,
            birch_demo::WorldMode::peaceful, preferences, gamepad, content, audio, ++audioSession,
            mount_for(area, paths), false, false, false, &session);
        while (!run.done()) run.resume();
        const auto result = run.result();
        if (result == app::SessionResult::remoteWorldChanged) continue;
        return {result == app::SessionResult::closed,
            client.phase() == ClientPhase::failed ? std::string{client.error()} : std::string{}};
    }
}

std::optional<std::string> verify_campaign_presentation(Client &client, const app::WorldPaths &paths,
                                                        const PlayerContent &content) {
    const auto *shared = client.public_view();
    if (!shared) return {};
    const auto area = shared->area;
    auto mount = mount_for(area, paths);
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    cfg.resident_bytes = 640U * 1024U * 1024U;
    auto adapter = make_presentation(client, area);
    WorldPlay view(std::move(mount.definition), nullptr, cfg, content, mount.playableWindow);
    const auto until = Clock::now() + std::chrono::seconds(20);
    do {
        const auto frame = adapter->poll(view);
        if (frame.phase == app::ReplicaPhase::active && view.ready()) {
            const auto &owner = adapter->owner();
            const auto *player = owner_player(*client.public_view(), *client.owner_view());
            if (!player || view.position() != frame.feet || frame.feet != player->feet ||
                frame.vitals.health != owner.health || frame.experience != owner.experience ||
                owner.items.empty() || !adapter->held() || view.time() != 0)
                return {};
            std::ostringstream result;
            result << "presentation area=" << (area == Area::descent ? "descent" : "brook")
                   << " eye=" << frame.eye.x << ',' << frame.eye.y << ',' << frame.eye.z
                   << " health=" << frame.vitals.health << '/' << frame.vitals.maximumHealth
                   << " xp=" << frame.experience << " items=" << owner.items.size()
                   << " held=" << owner.heldItem << " local_ticks=" << view.time();
            return result.str();
        }
        if (frame.phase != app::ReplicaPhase::loading) return {};
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (Clock::now() < until);
    return {};
}

} // namespace dangerous_cavern::campaign
