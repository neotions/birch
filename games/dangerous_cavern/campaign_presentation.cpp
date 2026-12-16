#include "campaign_presentation.hpp"
#include "upfall.hpp"
#include "strange_dimension.hpp"
#include "activity.hpp"
#include "arrival.hpp"
#include "trail_visual.hpp"
#include "brook_visual.hpp"
#include "brook_grass.hpp"
#include "controls.hpp"
#include "class_equipment_input.hpp"
#include "class_equipment_visual.hpp"
#include "cavern_camera.hpp"

#include "campaign_client.hpp"
#include "campaign_enemy_visual.hpp"
#include "campaign_held_item.hpp"
#include "campaign_interpolation.hpp"
#include "campaign_nametag.hpp"
#include "campaign_prediction.hpp"
#include "campaign_wand_audio.hpp"
#include "cavern_presentation.hpp"
#include "knockwater_enemy_data.hpp"
#include "knockwater_detail.hpp"
#include "knockwater_navigation.hpp"
#include "knockwater_props.hpp"
#include "knockwater_scene.hpp"
#include "dungeon_items.hpp"
#include "encounter_audio.hpp"
#include "launch.hpp"
#include "shield_visual.hpp"
#include "starter_house.hpp"
#include "../../app/dangerous_item_visual.hpp"
#include "../../app/projectile_visual.hpp"
#include "../../app/world_figures.hpp"

#include <algorithm>
#include <bit>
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

void draw_prism(DrawList &draw, Vec3 start, Vec3 spacing, float size) {
    const auto first = draw.vertices.size();
    for (auto tint : birch_demo::prismColors) {
        const Vec3 width{size,size,size};
        draw.box(start-width*.5F,width,tint);
        start = start + spacing;
        size *= .91F;
    }
    for (auto i = first; i < draw.vertices.size(); ++i)
        draw.vertices[i].normal = kEmissiveWorldNormal;
}

[[nodiscard]] app::WorldMount mount_for(Area area, const app::WorldPaths &paths, std::uint32_t seed) {
    if (area == Area::dimension) return {dimension::world(seed),dimension::extent};
    if (area == Area::cave)
        return {knockwater::load_pack(paths.packs / knockwater::packName), knockwater::bounds};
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
    for (const auto &variant : campaignWeaponVariants)
        if (variant.id == id) return ItemArt{variant.base, variant.slot, variant.name, variant.accent};
    for (std::size_t i = 0; i < birch_demo::dangerousItemSpecs.size(); ++i) {
        const auto &spec = birch_demo::dangerousItemSpecs[i];
        if (spec.id == id) {
            const auto kind = static_cast<DangerousItem>(i);
            return ItemArt{kind, birch_demo::firstDangerousItemSlot + i,
                           birch_demo::dangerous_item_name(kind, true), spec.color};
        }
    }
    return {};
}

[[nodiscard]] const PlayerView *owner_player(const PublicView &shared, const OwnerView &owned) {
    const auto player = std::ranges::find(shared.players, owned.actor, &PlayerView::actor);
    return player == shared.players.end() ? nullptr : &*player;
}

// The co-op client's side of Dangerous Cavern. It does two jobs only:
//   1. The replica protocol: poll the host's snapshots, send input and commands,
//      predict the local player's movement, interpolate what others do.
//   2. Translate the newest state into a CavernView (cavern_view() below).
// Everything the player sees or hears that solo also shows is drawn by the shared
// CavernPresentation from that view. If you are about to draw or play something
// here, it belongs in CavernPresentation so solo gets it too.
class CampaignPresentation final : public app::StandaloneGameAdapter, public app::StandaloneReplica {
  public:
    ActivitySink *activity{};
    CampaignPresentation(Client &client, Area area, Soundtrack *soundtrack)
        : client_(client), area_(area), presentation_(area != Area::brook, soundtrack) {}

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

    void on_focus(Vec3 eye, std::string_view name) override {
        presentation_.on_focus(true, eye, name);
    }
    CavernCamera camera_;
    float walking_camera_offset(const WorldPlay &) const override {
        return equipmentInput_.aiming() ? 0.F : presentation_.walk_offset(prediction_.walking_stride());
    }
    bool introSent_{};
    std::optional<birch::CameraPose> camera_pose(WorldPlay &,float dt) override {
        if (owned_.credits) return upfall::credits_pose();
        if (area_==Area::dimension) return {};
        const bool cave=area_==Area::cave;
        const bool intro=!cave && !introSent_ && !(owned_.bag.saved.skills.bits&SkillProgress::arrived);
        const auto pose=camera_.sample(dt,cave,owned_.eye,!ready_ || owned_.dead || owned_.bag.work.lockout ||
            client_.phase()!=ClientPhase::playing || owned_.travelPending,
            shared_.expedition,owned_.personal.entered,intro,&owned_.bag);
        if(intro && pose) introSent_=client_.send_ui({Action::arrived}).has_value();
        return pose;
    }
    void draw_camera_overlay(birch::DrawList &ui, float width, float height) const override {
        if (owned_.credits) upfall::credits(ui,width,height);
        else camera_.draw_title(ui, width, height);
    }
    void skip_camera() override {if(owned_.credits || camera_.skip())(void)client_.send_ui({Action::skip_scene});}
    std::optional<Controls> controlsPage_;
    std::string_view ability_key_name() const {
        return controlsPage_ ? SDL_GetScancodeName(controlsPage_->key(SDL_SCANCODE_R)) : "R";
    }
    birch::app::GameControls *bindings(std::string_view data) override {
        return &controlsPage_.emplace(data);
    }
    bool temporary_tool() const override { return brook::running(owned_.bag.work); }
    void on_interaction_input() override { presentation_.on_interaction_input(); }
    void cancel_gameplay_input() override {
        equipmentInput_.cancel();
        slashInput_.cancel();
    }

    bool on_gameplay_event(WorldPlay &, const SDL_Event &event, float yaw, float pitch) override {
        const bool available = owned_.discipline && !owned_.dead && !owned_.mounted &&
            !owned_.travelPending && !camera_.active() && !temporary_tool() &&
            progression(owned_.experience).level >= classEquipmentLevel && !owned_.equipmentCooldown;
        return equipmentInput_.event(event, available, [&] {
            (void)client_.send({Action::equipment, input_aim(yaw, pitch)});
        });
    }
    app::ReplicaFrame poll(WorldPlay &play) override {
        client_.pump_network();
        if (interaction_) {
            if (const auto *ack = client_.receipt(*interaction_)) {
                app::diagnostics::event(ack->status == net::CommandStatus::committed ?
                                        "accepted" : "rejected");
                interaction_.reset();
            }
        }
        if (client_.phase() == ClientPhase::failed || client_.phase() == ClientPhase::idle)
            return {.phase=app::ReplicaPhase::unavailable};
        if (client_.phase() == ClientPhase::reconnecting)
            arriving_ = true;
        const auto *publicView = client_.public_view();
        const auto *ownerView = client_.owner_view();
        unsigned liquidSteps = 0;
        bool rebase = arriving_;
        bool received = false;
        if (client_.phase() == ClientPhase::playing && publicView && ownerView) {
            if (publicView->area != area_)
                return {.phase=app::ReplicaPhase::worldChanged};
            if (arriving_ || client_.visit() != visit_ || publicView->tick != shared_.tick) {
                const auto elapsedLiquid = publicView->tick >= shared_.tick
                    ? publicView->tick / 12U - shared_.tick / 12U : 0U;
                liquidSteps = static_cast<unsigned>(std::min<std::uint64_t>(elapsedLiquid, 4U));
                received = true;
                // A passage may relocate a player inside the same visit, and
                // boarding a cage hands movement to the host until dismount.
                // A return can land within a step of the starting point.
                // Keep the new facing pending until the view is ready.
                if (owned_.life != ownerView->life) arriving_ = true;
                rebase = rebase || arriving_ || client_.visit() != visit_ ||
                         owned_.mounted != ownerView->mounted || owned_.dead != ownerView->dead ||
                         lengthSquared(owned_.eye - ownerView->eye) > interpolation_detail::snapDistanceSquared ||
                         shared_.expedition.generation != publicView->expedition.generation ||
                         shared_.expedition.attempt != publicView->expedition.attempt;
                const auto generation = client_.control_generation();
                const bool arrival = arriving_ || client_.visit() != visit_ || generation != generation_;
                presentation_.advancement.observe(progression(owned_.experience).level,
                    progression(ownerView->experience).level, publicView->tick, arrival,
                    play.sound_facts(), ownerView->eye);
                if (arrival)
                    wandReleases_.baseline(*publicView);
                visit_ = client_.visit();
                shared_ = *publicView;
                if (!rebase && !arrival)
                    brook::observe_audio(owned_.bag, ownerView->bag, owned_.stock, ownerView->stock,
                                         play.sound_facts(), publicView->tick, ownerView->eye);
                owned_ = *ownerView;
                std::array<Vec3,5> viewers{};
                std::size_t count=0;
                for (const auto &player:shared_.players)
                    if (player.connected && count<viewers.size()) viewers[count++]=player.feet;
                play.set_scene_clock(shared_.solarHour,std::span{viewers}.first(count), shared_.tick);
                if (activity && owned_.discipline && count) {
                    const auto phase = shared_.expedition.phase;
                    activity->observe({static_cast<Discipline>(owned_.discipline), progression(owned_.experience).level,
                                       static_cast<unsigned>(count), owned_.bag.work.mode, area_ == Area::cave,
                                       owned_.personal.entered && phase >= 1 && phase <= 3, area_ == Area::dimension});
                }
                rebase = rebase || generation != generation_;
                generation_ = generation;
                if (rebase) {
                    presentation_.clear_inspection();
                    history_.reset();
                    prediction_.discard(play);
                    predictedRequest_.reset();
                }
                history_.push(shared_);
                observe_impacts(rebase, play.sound_facts());
            }
        }
        const auto *self = owner_player(shared_, owned_);
        const bool reconnecting = client_.phase() == ClientPhase::reconnecting;
        if (rebase || reconnecting || !self || owned_.dead || owned_.mounted || owned_.travelPending)
            cancel_gameplay_input();
        if (!self) return {.phase=reconnecting ? app::ReplicaPhase::reconnecting : app::ReplicaPhase::loading};
        const bool layoutChanged = area_ == Area::cave &&
            (pendingEdit_ || openings_ != shared_.expedition.openings);
        if (layoutChanged) prediction_.discard(play);
        feet_ = prediction_.feet().value_or(self->feet);
        play.pump_view(*feet_, liquidSteps);
        ready_ = play.ready();
        // pump_view submits completed collision before a predictor is restored.
        // Fall back to the host's feet while a changed layout is being installed.
        if (ready_ && layoutChanged) install_layout(play);
        if (received && !pendingEdit_ && openings_ == shared_.expedition.openings)
            prediction_.reconcile(play, owned_, rebase || layoutChanged);
        footsteps_.observe(play, shared_.tick, owned_.motion, rebase || layoutChanged,
            ready_ && !reconnecting && !owned_.dead && !owned_.mounted && !owned_.travelPending);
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
        const bool active = play.ready() && !reconnecting && (!owned_.travelPending || owned_.credits || self->gather);
        const bool resetLook = active && (std::exchange(arriving_, false) || (resetPose && !reconnecting));
        std::optional<WorldAim> focus;
        if (active && !owned_.focusName.empty()) {
            focus = WorldAim{.name=owned_.focusName, .detail=owned_.focusDetail,
                .pickup=owned_.focusPickup, .interactable=owned_.focusInteractable};
        }
        return {
            .phase=reconnecting ? app::ReplicaPhase::reconnecting :
                active ? app::ReplicaPhase::active : app::ReplicaPhase::loading,
            .feet=self->feet, .eye=*eye_, .yaw=self->aim.yaw, .pitch=self->aim.pitch,
            .resetLook=resetLook, .dead=owned_.dead,
            .vitals={owned_.health, owned_.maximumHealth, owned_.dead, owned_.breathTicks, owned_.breathSubmerged},
            .experience=owned_.experience,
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
    void on_audio_update(const WorldPlay &, const AudioLevels &sound, double elapsed, float solarHour) override {
        presentation_.on_audio_update(cavern_view(), sound, elapsed, solarHour);
    }

    std::optional<Color> arrow_glow() const noexcept override { return presentation_.arrow_glow(); }

    float update_sword_glow(const WorldPlay &, double elapsed) override {
        return presentation_.update_sword_glow(cavern_view(), elapsed);
    }

    void controls(bool enabled) override {
        if (!enabled) slashInput_.cancel();
        client_.set_controls(enabled);
    }

    void movement_edge(int forward, int right, bool pressed, Clock::time_point when) override {
        client_.movement_edge(forward, right, pressed, when);
    }

    void move(float yaw, float pitch, Axis forward, Axis right, float vertical,
              bool sprint, bool primaryHeld) override {
        const auto aim = input_aim(yaw, pitch);
        const bool down = primaryHeld && !temporary_tool() && !equipmentInput_.aiming();
        client_.sample_motion({aim, forward.stick, right.stick, vertical, sprint,
                               slashInput_.sample(down, holding_scimitar())},
                              {forward.positive, forward.negative, right.positive, right.negative});
        const auto item = item_art(owned_.heldItem);
        if (down && item && owned_.heldItem != magicWand.id &&
            item->kind == DangerousItem::wand && owned_.castLabel.empty() &&
            !heldAction_.predicting_cast() && Clock::now() >= nextWandPress_) {
            attack(aim);
            nextWandPress_ = Clock::now() + std::chrono::milliseconds(100);
        }
    }

    std::optional<Vec3> predict(WorldPlay &play, double seconds) override {
        // Input from this frame's events, then the same frames the host will apply.
        client_.pump_inputs();
        const auto frames = client_.take_inputs();
        std::optional<Vec3> predicted;
        if (!pendingEdit_ && openings_ == shared_.expedition.openings && !owned_.dead && !owned_.mounted) {
            prediction_.apply(play, frames);
            prediction_.advance_presentation(seconds, client_.input_phase());
            predicted = prediction_.eye(play);
        }
        // Use the same listener the audio snapshot publishes this frame.
        // Only decoded authority facts can generate a sound, never local input.
        if (eye_)
            wandReleases_.observe(shared_, area_, owned_.actor, predicted.value_or(*eye_), play.sound_facts());
        return predicted;
    }

    void act(app::ReplicaAction action, float yaw, float pitch, std::size_t slot) override {
        const auto aim = input_aim(yaw, pitch);
        using app::ReplicaAction;
        if(temporary_tool() && (action==ReplicaAction::primary || action==ReplicaAction::release)) {
            (void)client_.send({action==ReplicaAction::primary?Action::attack:Action::release,aim});
            return;
        }
        switch (action) {
        case ReplicaAction::primary:
            slashInput_.press();
            nextWandPress_ = Clock::now() + std::chrono::milliseconds(100);
            attack(aim);
            break;
        case ReplicaAction::release: {
            slashInput_.cancel();
            const auto item = item_art(owned_.heldItem);
            if (item && item->kind == DangerousItem::bow) {
                heldAction_.release_predicted_cast(presentTick_);
                (void)client_.send({Action::release, aim});
            }
            break;
        }
        case ReplicaAction::secondary: (void)client_.send({Action::secondary, aim}); break;
        case ReplicaAction::interact:
            interaction_ = client_.send({Action::interact, aim});
            app::diagnostics::event(interaction_ ? "sent" : "not-sent");
            break;
        // Edges ride in the next input frame, so prediction and host agree on the tick.
        case ReplicaAction::jump: client_.request_jump(); break;
        case ReplicaAction::slide: client_.request_slide(); break;
        case ReplicaAction::ability:
            (void)client_.send({owned_.dead ? Action::respawn : Action::ability, aim});
            break;
        case ReplicaAction::selectSlot:
            slashInput_.cancel();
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
        trail::bag_panel(draw,width,height,owned_.bag.saved);
    }

    std::optional<birch_demo::DangerousHeldPose> held() const override {
        if (owned_.dead || owned_.mounted || owned_.travelPending)
            return {};
        auto clock = heldAction_.clock(owned_, shared_.tick, presentTick_);
        if (!clock)
            return {};
        clock->torchGain = torchGain_.phase();
        clock->flamePhase = flame_.phase();
        if (owned_.heldItem == magicWand.id)
            clock->flamePhase = static_cast<float>(std::fmod(presentTick_,144.0)/144.0);
        clock->lampGain = wandLight_.phase();
        const auto variant = std::ranges::find(campaignWeaponVariants, std::size_t{owned_.selectedSlot},
                                               &birch_demo::DangerousWeaponVariant::slot);
        if (variant != campaignWeaponVariants.end()) {
            clock->accent = variant->accent;
            clock->silhouette = variant->silhouette;
        }
        return birch_demo::held_item_pose(*clock);
    }

    Uint8 primary_mouse_button(const app::WorldSettings &settings, const birch_demo::DangerousItems *,
                              std::size_t) const override {
        return presentation_.primary_mouse_button(settings, cavern_view());
    }

    app::GameModal *modal() override { return presentation_.modal(); }

    app::GameBag *inventory(WorldPlay &) override {
        FieldStats stats;
        stats.xp=owned_.experience;
        stats.health=owned_.health;
        stats.maximum=owned_.maximumHealth;
        stats.resource=owned_resource();
        stats.ability=owned_.ability;
        const auto elapsed=ability_elapsed();
        stats.ability.cooldownRemaining=static_cast<std::uint32_t>(ability_remaining(owned_.ability.cooldownRemaining,elapsed));
        for (auto &ticks:stats.ability.active) ticks=static_cast<std::uint32_t>(ability_remaining(ticks,elapsed));
        stats.equipmentCooldown=ability_remaining(owned_.equipmentCooldown,elapsed);
        stats.abilityKey=ability_key_name();
        stats.heldSlot=FieldStats::slot(owned_.heldItem);
        stats.serverSeconds=owned_.serverSeconds;
        presentation_.bag.sync(owned_.bag,shared_.expedition,area_==Area::cave,owned_.personal.supperTaken,
            owned_.items,[this](BagIntent cmd,unsigned value) {
                if(cmd==BagIntent::accept) {
                    Intent offer{Action::accept,{},static_cast<std::uint8_t>(value)};
                    offer.offerSerial=owned_.bag.offerSerial;
                    (void)client_.send_ui(offer);
                    return;
                }
                const auto action=cmd==BagIntent::discard?Action::discard:cmd==BagIntent::eat?Action::eat:cmd==BagIntent::share?Action::share:cmd==BagIntent::buy?Action::buy:cmd==BagIntent::assign?Action::assign:
                    cmd==BagIntent::travel?Action::travel_orb:cmd==BagIntent::drink?Action::drink:cmd==BagIntent::ingredient?Action::choose_ingredient:
                    Action::toggle_shield;
                (void)client_.send_ui({action,{},static_cast<std::uint8_t>(value)});
            }, owned_.discipline ? std::optional{equipment_bag_view()} : std::nullopt, owned_.stock, stats);
        auto &dialogue = presentation_.conversation;
        const bool interrupted = !ready_ || owned_.dead || owned_.mounted || owned_.bag.work.lockout ||
            owned_.travelPending || client_.phase() != ClientPhase::playing;
        dialogue.sync(presentation_.bag,owned_.bag,shared_.expedition,owned_.personal.supperTaken,
                      interrupted,camera_.active(),controlsPage_ ? &*controlsPage_ : nullptr);
        auto &loot = presentation_.loot;
        loot.sync(owned_.bag, interrupted, controlsPage_ ? &*controlsPage_ : nullptr);
        if (interrupted) lootRequest_.reset();
        if (lootRequest_) {
            if (const auto *ack = client_.receipt(*lootRequest_)) {
                // Even a positive receipt must wait for the next authoritative
                // remainder. Never remove a row speculatively.
                if (ack->status != net::CommandStatus::committed) loot.rejected(lootSerial_);
                lootRequest_.reset();
            }
        }
        if (const auto take = loot.take_request()) {
            Intent intent{Action::loot,{},static_cast<std::uint8_t>(take->row)};
            intent.offerSerial = lootSerial_ = take->serial;
            lootRequest_ = client_.send_ui(intent);
            if (!lootRequest_) loot.rejected(lootSerial_);
        }
        if (interrupted) answerRequest_.reset();
        if (answerRequest_) {
            if (const auto *ack = client_.receipt(*answerRequest_)) {
                if (ack->status != net::CommandStatus::committed) dialogue.rejected(answerSerial_);
                answerRequest_.reset();
            }
        }
        if (const auto answer = dialogue.take_answer()) {
            Intent intent{Action::reply,{},static_cast<std::uint8_t>(answer->choice)};
            intent.offerSerial = answerSerial_ = answer->serial;
            answerRequest_ = client_.send_ui(intent);
            if (!answerRequest_) dialogue.rejected(answerSerial_);
        }
        return &presentation_.bag;
    }

    bool draw_figure_override(DrawList &draw, const WorldFigure &figure) override {
        if (area_ == Area::cave && knockwater::distant_resident(draw, figure, owned_.eye))
            return true;
        if(std::ranges::any_of(brook::stations,[&](auto s){return s.name==figure.name;})) return true;
        return trail::prop(figure.name) || knockwater::is_station(figure.name) || draw_starter_mentor(draw, figure);
    }

    void draw_world_fixtures(DrawList &draw, Vec3 eye) override {
        if(area_==Area::brook) brook::fixtures(draw,eye,static_cast<float>(presentTick_)/120.F,owned_.bag);
        if (area_==Area::dimension) dimension::fixtures(draw,eye,static_cast<float>(presentTick_)/120.F);
        else trail::draw(draw,eye,area_==Area::cave,owned_.bag,static_cast<float>(presentTick_)/120.F);
        if (area_ == Area::brook)
            presentation_.draw_brook_props(draw, eye, owned_.personal.eligible && !owned_.personal.wand);
        for (const auto &player : remote_.players) {
            if (player.actor == owned_.actor || !player.connected) continue;
            const auto feet = player.feet;
            const auto f = player.aim.forward();
            const Color cloth = player.actor % 2U ? Color{.29F,.52F,.70F,1.F} : Color{.49F,.30F,.52F,1.F};
            WorldFigure walker{.bounds={feet-Vec3{.24F,0,.24F},feet+Vec3{.24F,1.64F,.24F}},
                .color=cloth, .name=player.name, .facing=normalized(Vec3{f.x,0.F,f.z})};
            app::draw_figures(draw, std::span{&walker, 1U});
            if (player.gather) travel_art::motes(draw, feet, player.gather);
            if(player.activity!=Work::idle)
                brook::tackle(draw,feet+Vec3{0,1.5F,0},f,player.activity,player.bobber,static_cast<float>(presentTick_)/120.F);
            if (const auto torch = peer_torch(player)) {
                torch->draw(draw);
            } else if (player.activity==Work::idle && player.heldItem==magicWand.id && !player.dead && !player.mounted) {
                const auto hand = feet+Vec3{.29F,1.01F,0}+f*.47F;
                draw.box(hand, {.055F,.34F,.055F}, {.27F,.17F,.13F,1.F});
                draw_prism(draw, hand + Vec3{.028F,.36F,.028F}, {0,.044F,0}, .082F);
            } else if (player.activity==Work::idle && player.lit && !player.dead && !player.mounted) {
                const auto at=feet+Vec3{0,1.35F,0}+f*.6F;
                knockwater::art::lamp(draw,at,knockwater::art::ice);
            }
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
    }

    [[nodiscard]] std::optional<LightingVolume> lighting(Vec3 eye, std::optional<PointLight> cast) const {
        if (area_==Area::dimension) return dimension::lighting(eye,cast);
        const bool underground = area_ == Area::cave;
        auto lamps = underground ? knockwater::lighting(eye, cast) : cave_lighting(eye, cast);
        std::size_t peers = 0;
        for (const auto &peer : remote_.players) {
            if (peers >= 4 || !peer.connected || peer.dead || peer.mounted || peer.activity != Work::idle)
                continue;
            std::optional<PointLight> light;
            if (const auto torch = peer_torch(peer); torch && peer.actor != owned_.actor) {
                light = torch->light;
            } else if (const auto item = item_art(peer.heldItem); item && item->kind == DangerousItem::wand &&
                       (peer.heldItem == magicWand.id || (peer.actor != owned_.actor && peer.lit))) {
                const auto wand = birch_demo::dangerous_item_detail::wandlight(item->accent);
                light = PointLight{peer.feet + Vec3{0, 1.34F, 0} + peer.aim.forward() * .64F,
                                   wand.radius, wand.color};
            }
            if (!light) continue;
            const float fade = std::clamp((24.F - length(eye - light->position)) * .25F, 0.F, 1.F);
            if (fade <= 0.F) continue;
            if (!lamps) {
                // Outside authored interiors, keep normal outdoor shading and
                // supply a volume large enough for the nearby portable emitters.
                constexpr Vec3 extent{40.F, 40.F, 40.F};
                lamps = LightingVolume{{eye - extent, eye + extent}, 1.F};
                lamps->skyFalloff = 1.F;
                lamps->roof.fill({0.F, lamps->bounds.min.y - 1.F});
                if (cast) lamps->lights[0] = *cast;
            }
            light->color = light->color * fade;
            const auto slot = underground ? 4 + peers : lamps->lights.size() - 1 - peers;
            lamps->lights[slot] = *light;
            ++peers;
        }
        return lamps;
    }

    void draw_post_projectiles(DrawList &scene, DrawList &air, const WorldPlay &play, Vec3 eye,
                               float, bool, std::optional<PointLight> &projectileLight) override {
        if (area_ == Area::cave)
            presentation_.draw_expedition(cavern_view(), scene, air, eye, owned_.bag.saved);
        app::ProjectileVisualFrame shots{eye};
        for (const auto &shot : history_.projectiles(presentTick_, presentTick_ - SnapshotHistory::delayTicks,
                                                     owned_.actor)) {
            const GameProjectileView view{{}, shot.position, shot.color, shot.velocity, shot.visualTag, shot.light};
            if (draw_equipment_projectile(scene, view, presentTick_))
                continue;
            shots.draw(scene, air, view, shot.visualTag == birch_demo::dangerous_item_detail::arrowVisual);
            if (shot.visualTag == magicWand.visualTag && lengthSquared(shot.velocity) > 0.F)
                draw_prism(scene,shot.position,normalized(shot.velocity)*-.13F,.125F);
        }
        projectileLight = shots.light;
        draw_equipment_effects(scene, air, eye, shared_.equipmentEffects,
                               presentTick_ - static_cast<double>(shared_.tick), projectileLight, play);
        presentation_.draw_effects(cavern_view(), scene, air, eye, projectileLight);
    }

    void draw_offhand_held(DrawList &draw, const WorldPlay &, const std::optional<birch_demo::DangerousHeldPose> &item,
                           float width, float height, bool playing, bool barPointer, double elapsed) override {
        presentation_.draw_offhand_held(cavern_view(), draw, item, width, height, playing, barPointer, elapsed);
    }

    std::optional<Color> draw_aim_feedback(DrawList &scene, DrawList &air, const WorldPlay &play, Vec3 eye, Vec3 direction,
        std::span<const HitBox>, const std::optional<birch_demo::DangerousHeldPose> &held) override {
        const auto equipment = equipmentInput_.aiming() && owned_.discipline
            ? std::optional{static_cast<Discipline>(owned_.discipline)} : std::nullopt;
        return presentation_.draw_aim_feedback(scene, air, play, eye, direction, remote_hit_boxes(), held,
            shared_.pickups, {owned_.dead || !ready_, temporary_tool() ? &owned_.bag : nullptr,
                              presentTick_, equipment, owned_.eye, {}});
    }

    float update_aim_fov(const WorldPlay &, const birch_demo::DangerousItems *, std::size_t, bool playing,
                         bool paused, bool barPointer, bool consoleOpen, app::PlayerPanel panel, bool captured,
                         bool secondary, double elapsed, float base, app::WalkingBob bob) override {
        presentation_.walking.mode = bob;
        fov_ = presentation_.update_aim_fov(cavern_view(), playing, paused, barPointer, consoleOpen, panel,
                                            captured, secondary, elapsed, base);
        return fov_;
    }

    void populate_player_vitals(std::array<ui::TimedStatusView,3> &,
                                std::optional<app::ResourceMeter> &resource) const override {
        presentation_.populate_player_vitals(cavern_view(), resource);
    }

    void draw_held_item_panel(DrawList &draw, const WorldPlay &play, const birch_demo::DangerousItems *,
                              std::size_t slot, float width, float height, std::optional<float> minimapBottom,
                              Vec3 eye, Vec3 aim, std::span<const HitBox>, bool pressed, bool visible) override {
        visible = visible && !owned_.dead && !owned_.travelPending && ready_;
        const auto targets = visible ? remote_hit_boxes() : std::span<const HitBox>{};
        presentation_.draw_held_item_panel(draw, play, {width, height}, minimapBottom, eye, aim, targets,
            pressed, visible, visible && !temporary_tool() ? equipped_stats(slot) : std::nullopt,
            [&](EntityHandle id) -> std::optional<MonsterStats> { return aimMonsters_.at(id.index - 1U); });
    }

    void draw_ability_badge(DrawList &ui, const birch::ui::Viewport &viewport, const birch::ui::ActionBar &bar,
                            float bottom, const WorldPlay &, bool diagnostics, bool,
                            const std::optional<Vec3> &pointer) const override {
        presentation_.draw_ability_badge(cavern_view(), ui, viewport, bar, bottom, diagnostics, pointer,
            ability_key_name(), {owned_.damageBoostTicks, owned_.bag.saved.feast_remaining(owned_.serverSeconds),
                                 owned_.breathSubmerged});
        if (!diagnostics && !owned_.dead && owned_.discipline) {
            const auto cooldown = static_cast<float>(std::max(0.0, owned_.equipmentCooldown - ability_elapsed()));
            draw_equipment_badge(ui, viewport, bar, bottom, equipment_bag_view(), cooldown,
                                 equipmentInput_.aiming(), pointer);
        }
    }

    void draw_hud_pre_panels(DrawList &draw, const WorldPlay &play, float width, float height,
                             Vec3 eye, Vec3 aim, bool playing, bool paused) override {
        if (!playing || paused || !play.ready() || client_.phase() != ClientPhase::playing) return;
        presentation_.draw_incoming_hit(IncomingHit::from_snapshot(owned_.lastHurtOrigin, owned_.lastHurtTick,
            owned_.lastHurtDamage), draw, width, height, eye, aim, static_cast<GrowthTick>(presentTick_));
        if (owned_.dead) return;
        brook::hud(draw,width,height,owned_.bag);
        trail::hud(draw,width,height,eye,owned_.bag,owned_.serverSeconds);
        for (const auto &player : shared_.players)
            if (player.actor == owned_.actor && player.gather)
                travel_art::gather(draw, width, height, player.gather);
        presentation_.advancement.draw(draw, width, height, presentTick_, owned_.discipline ?
            class_equipment(static_cast<Discipline>(owned_.discipline)).name : std::string_view{});
        const ui::Viewport viewport{width,height};
        const CameraView camera{eye, eye + aim, fov_, 22.F};
        for (const auto &player : remote_.players) {
            const auto anchor = player_nametag_anchor(play.terrain(), player, owned_.actor, eye);
            if (!anchor) continue;
            const auto pixel = ui::project_world_anchor(camera, viewport, *anchor);
            if (!pixel) continue;
            const auto face = draw.text_style;
            draw.text_style = DrawList::TextStyle::modern;
            const float scale = std::clamp(height / 850.F, .85F, 1.6F);
            const float font = 1.75F * scale;
            const float w = draw.text_width(player.name, font) + (player.discordVerified ? 29.F : 14.F) * scale;
            const float x = std::round(pixel->x - w * .5F);
            const float y = std::round(pixel->y - 27.F * scale);
            if (x >= 2.F && x + w <= width - 2.F && y >= 2.F) {
                const auto alpha = std::clamp((22.F - length(*anchor - eye)) / 4.F, 0.F, 1.F);
                draw.rect(x, y, w, 22.F * scale, {.04F,.06F,.08F,.72F * alpha});
                draw.text(x + 7.F * scale, y + 3.F * scale, player.name, font, {.79F,.96F,.91F,alpha});
                if (player.discordVerified) {
                    // Draw the check independently of the display name and
                    // font. No glyph a guest can type grants this marker.
                    const Color tick{.67F,.72F,1.F,alpha};
                    for (int i = 0; i < 7; ++i) {
                        const auto dx = static_cast<float>(i) * 1.5F;
                        const auto dy = static_cast<float>(std::abs(i - 2)) * 1.5F;
                        draw.rect(x + w - 17.F * scale + dx * scale, y + (13.F - dy) * scale,
                                  2.35F * scale, 2.35F * scale, tick);
                    }
                }
            }
            draw.text_style = face;
        }
        const auto displayBar = [&](Vec3 point, float health, float maximum, std::string_view name) {
            if (health <= 0.F) return;
            const auto offset = point - eye;
            const auto distance = length(offset);
            if (distance <= .01F || distance > 22.F) return;
            const auto direction = offset / distance;
            const bool targeted = dot(direction, aim) > .992F;
            if (!targeted && health >= maximum) return;
            const auto sight = play.terrain().solid_ray(eye, direction, distance);
            if (sight.status != QueryStatus::complete || sight.hit || sight.outsideWorld) return;
            if (const auto pixel = ui::project_world_anchor(camera, viewport, point + Vec3{0,.58F,0})) {
                ui::EntityBar bar;
                bar.thin = true;
                bar.fill = {.76F,.32F,.32F,1.F};
                bar.draw(draw, viewport, {*pixel, targeted ? name : std::string_view{}, health, 0.F, maximum, false, {}});
            }
        };
        for (const auto &enemy : remote_.enemies)
            displayBar(enemy.aimPoint, enemy.health, enemy.maximumHealth, enemy.name);
        for (const auto &enemy : remote_.expedition.enemies) {
            // The shared HUD has dedicated bars for Old Knock and the Hart.
            using enum knockwater::Species;
            if (enemy.species == hart || enemy.species == knock || enemy.species == echo) continue;
            const auto anchor = enemy.feet + Vec3{0, knockwater::profile(enemy.species).eye, 0};
            displayBar(anchor, enemy.health, enemy.maximum, knockwater::enemy_name(enemy.species));
        }
        if (const auto fraction = heldAction_.cast_fraction(owned_, shared_.tick, presentTick_)) {
            const bool local = owned_.castLabel.empty();
            const auto awaiting = local ? predictedAwaiting_ : owned_.castAwaitingRelease;
            const auto label = awaiting && *fraction >= 1.F ? std::string_view{"Release"}
                : std::string_view{local ? predictedLabel_ : owned_.castLabel};
            ui::CastBar{.rounded = true}.draw(draw, viewport, *fraction, label);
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
        if (area_ == Area::cave)
            presentation_.draw_expedition_hud(cavern_view(), draw, width, height);
    }

    void draw_death_overlay(DrawList &draw, const WorldPlay &, float width, float height, bool paused) const override {
        presentation_.draw_death_overlay(cavern_view(), draw, width, height, paused, ability_key_name());
    }

    std::vector<DangerousPart> sample_encounters(const WorldPlay &, const birch_demo::DangerousEncounters &,
                                                 float) const override {
        std::vector<DangerousPart> parts;
        for (const auto &enemy : remote_.enemies)
            if (enemy.health > 0.F)
                append_enemy_model(parts, enemy.pose);
        return parts;
    }

    // The shared expedition renderer consumes complete phase/attack records.
    void draw_encounter_fx(DrawList &, const WorldPlay &, float) const override {}

    [[nodiscard]] const OwnerView &owner() const noexcept { return owned_; }

  private:
    // One batch can be in flight. Its callback records the bit that actually
    // committed even if a newer snapshot reversed that mechanism meanwhile.
    void install_layout(WorldPlay &play) {
        const auto mismatch = static_cast<unsigned>(openings_ ^ shared_.expedition.openings);
        if (pendingEdit_ || !mismatch) return;
        const auto index = static_cast<unsigned>(std::countr_zero(mismatch));
        const auto bit = static_cast<std::uint8_t>(1U << index);
        const auto edits = knockwater::edits(play.definition(), index, (shared_.expedition.openings & bit) != 0);
        const auto finish = [this, bit](TerrainEditStatus result) {
            pendingEdit_ = false;
            if (result == TerrainEditStatus::committed) openings_ ^= bit;
        };
        const auto result = play.submit_terrain_edit(edits, finish);
        pendingEdit_ = result == TerrainEditStatus::preparing || result == TerrainEditStatus::ready;
        if (result == TerrainEditStatus::committed) finish(result);
    }

    // Everything the shared presentation shows, taken from the host's snapshot.
    // CavernView has no defaults, so a field added there fails to compile here
    // until co-op supplies it; solo does the same from the live game.
    std::vector<HitBox> aimBoxes_;
    std::vector<MonsterStats> aimMonsters_;
    std::span<const HitBox> remote_hit_boxes() {
        aimBoxes_.clear();
        aimMonsters_.clear();
        for (const auto &enemy : remote_.expedition.enemies) {
            const auto live = std::ranges::find(shared_.expedition.enemies, enemy.id, &knockwater::Enemy::id);
            if (live == shared_.expedition.enemies.end() || live->health <= 0.F ||
                (enemy.species == knockwater::Species::hart && !enemy.phase)) continue;
            aimMonsters_.push_back({enemy.id, knockwater::enemy_name(enemy.species), live->health, live->maximum,
                                   enemy.species});
            const EntityHandle actor{static_cast<std::uint32_t>(aimMonsters_.size()), 1};
            knockwater::append_hit_regions(aimBoxes_, actor, enemy.species, enemy.feet,
                {std::cos(enemy.yaw),0.F,std::sin(enemy.yaw)}, enemy.action, enemy.progress,
                enemy.frozen ? 0.F : static_cast<float>(presentTick_ * kWorldFixedStep));
        }
        for (const auto &enemy : remote_.enemies) {
            const auto live = std::ranges::find(shared_.enemies, enemy.id, &EnemyView::id);
            if (live == shared_.enemies.end() || live->health <= 0.F) continue;
            const auto species = enemy.pose.model == birch_demo::EnemyModel::nightShade ?
                std::optional{knockwater::Species::shade} : inspect_species(live->name);
            aimMonsters_.push_back({live->id, live->name, live->health, live->maximumHealth, species});
            const EntityHandle actor{static_cast<std::uint32_t>(aimMonsters_.size()), 1};
            const auto p = enemy.feet;
            if (enemy.pose.model == birch_demo::EnemyModel::woodTroll)
                aimBoxes_.push_back(WoodTroll::hit_region(actor,p));
            else if (enemy.pose.model == birch_demo::EnemyModel::brambleback)
                aimBoxes_.push_back(TrainingGround::hit_region(actor,p));
            else
                aimBoxes_.push_back(combat_target(birch_demo::shade_hit_box(actor,p)));
        }
        return aimBoxes_;
    }

    std::optional<HeldItemStats> equipped_stats(std::size_t slot) const {
        const auto item = item_art(owned_.heldItem);
        if (!owned_.held.inHand || !owned_.held.owned || !item || item->slot != slot ||
            slot != owned_.selectedSlot || owned_.held.kind != static_cast<std::uint8_t>(item->kind))
            return {};
        const auto variant = std::ranges::find(campaignWeaponVariants, owned_.heldItem,
            &birch_demo::DangerousWeaponVariant::id);
        const auto elapsed = ability_elapsed();
        const bool bowPrimed = ability_remaining(owned_.ability.active[0], elapsed) != 0;
        const bool swordPrimed = ability_remaining(owned_.ability.active[2], elapsed) != 0;
        std::optional<ui::HeldItemRange> servings;
        if (owned_.heldServings)
            servings = ui::HeldItemRange{static_cast<float>(*owned_.heldServings), 0.F, 1.F};
        return held_item_stats(item->name, item->kind,
            variant != campaignWeaponVariants.end() ? &*variant : nullptr,
            level_scale(progression(owned_.experience).level), ability_remaining(owned_.damageBoostTicks, elapsed) != 0,
            owned_.bag.saved.feasting(owned_.serverSeconds), swordPrimed ? owned_.swordDamageScale : 1.F,
            bowPrimed ? HitProcs::criticalMultiplier : 1.F, owned_.held.lit, servings);
    }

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
            .pauseHint = std::nullopt,
            .expedition = area_ == Area::cave ? &remote_.expedition : nullptr,
            .personal = &owned_.personal,
        };
    }

    [[nodiscard]] double ability_elapsed() const noexcept { return std::max(0.0, presentTick_ - static_cast<double>(shared_.tick)); }
    [[nodiscard]] std::optional<AbilityResource> owned_resource() const noexcept {
        return owned_.resourceMaximum > 0 ? std::optional<AbilityResource>{{owned_.resourceCurrent, owned_.resourceMaximum}}
                                          : std::nullopt;
    }

    // Feeds each host-reported contact to the solo game's WandImpacts once. A
    // fresh arrival or resume marks them seen without replaying old bursts.
    void observe_impacts(bool rebase, WorldSoundFacts *facts) {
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
                hit.status = impact.shell ? HitStatus::blocked : HitStatus::target;
                hit.point = impact.point;
                if (impact.shell && facts)
                    facts->game_cue(tick, impact.point, encounter_cue_id(EncounterSound::shell));
                presentation_.observe_wand_contact(hit, impact.incoming, impact.tint, tick);
            }
        }
    }

    [[nodiscard]] bool holding_scimitar() const noexcept {
        const auto &blade = campaignWeaponVariants[static_cast<std::size_t>(DungeonWeapon::scimitar)];
        return owned_.held.inHand && owned_.heldItem == blade.id;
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
        const auto variant = std::ranges::find(campaignWeaponVariants, std::size_t{owned_.selectedSlot},
                                               &birch_demo::DangerousWeaponVariant::slot);
        GrowthTick duration{}, recovery{};
        bool awaiting{};
        if (kind == DangerousItem::wand) {
            duration = wandCastTicks;
            recovery = wandRecoveryTicks;
        } else if (kind == DangerousItem::sword) {
            const bool sweep = variant != campaignWeaponVariants.end() && variant->sweepingSlash;
            duration = sweep ? scimitarWindupTicks : swordWindupTicks;
            recovery = sword_recovery(sweep, held.lastUse && held.lastUse->heavy);
        } else if (kind == DangerousItem::bow) {
            duration = variant != campaignWeaponVariants.end() ? variant->bowDrawTicks : bowDrawTicks;
            recovery = bowRecoveryTicks;
            awaiting = true;
        } else {
            return;
        }
        if (const auto age = heldAction_.use_age(held.kind, presentTick_);
            held.lastUse && held.lastUse->matchesHeld && age && *age < static_cast<double>(recovery))
            return;
        heldAction_.predict_cast(held.kind, static_cast<std::uint32_t>(duration), awaiting, presentTick_);
        predictedRequest_ = request;
        predictedAwaiting_ = awaiting;
        predictedLabel_ = variant != campaignWeaponVariants.end() ? std::string{variant->castLabel}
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
    PublicView shared_;
    OwnerView owned_;
    net::VisitId visit_{};
    bool arriving_{true};
    std::uint8_t openings_{};
    bool pendingEdit_{};
    std::optional<Vec3> eye_;
    struct SeenImpact {
        std::uint64_t tick;
        Vec3 point;
    };
    CavernPresentation presentation_;
    WandReleasePlayback wandReleases_;
    std::optional<Vec3> feet_;
    bool ready_{};
    std::vector<SeenImpact> seenImpacts_;
    SnapshotHistory history_;
    [[nodiscard]] ClassEquipmentBagView equipment_bag_view() const {
        const auto *binding = controlsPage_ ? SDL_GetScancodeName(controlsPage_->key(SDL_SCANCODE_E)) : "E";
        return {static_cast<Discipline>(owned_.discipline), progression(owned_.experience).level >= classEquipmentLevel,
                equipmentInput_.prompt_gamepad() ? "LB" : binding};
    }

    LocalMotionPrediction prediction_;
    CampaignFootsteps footsteps_;
    ClassEquipmentInput equipmentInput_;
    std::uint64_t generation_{};
    std::optional<net::CommandRequestId> predictedRequest_;
    std::optional<net::CommandRequestId> interaction_;
    std::optional<net::CommandRequestId> answerRequest_;
    std::uint32_t answerSerial_{};
    std::optional<net::CommandRequestId> lootRequest_;
    std::uint32_t lootSerial_{};
    std::string predictedLabel_;
    bool predictedAwaiting_{};
    HeldSlashInput slashInput_;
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
                                                                       Soundtrack *soundtrack = nullptr) {
    return std::make_unique<CampaignPresentation>(client, area, soundtrack);
}

} // namespace

ClientWindowResult run_campaign_client(const app::HostOptions &options, Renderer &renderer,
    const app::WorldPaths &paths, app::PreferencesStore &preferences, app::WorldGamepad &gamepad,
    Client &client, const PlayerContent &content, AudioMixer *audio, std::uint64_t &audioSession,
    Soundtrack *soundtrack, ActivitySink *activity) {
    for (;;) {
        const auto *shared = client.public_view();
        if (!shared) return {false, "The host has not supplied the campaign world."};
        const auto area = shared->area;
        const bool underground = area == Area::cave;
        const bool realm = area == Area::dimension;
        const auto labels = realm ? realmLabels : underground ? caveLabels : brookLabels;
        const CampaignPresentation *presentation{};
        app::StandaloneSession session{
            labels.caption,
            BIRCH_CAVERN_VERSION, starter_item_positions(), realm ? 0.F : underground ? knockwater::spawnYaw : starterYaw,
            realm ? dimension::pitch : underground ? 0.F : starterPitch,
            [&presentation, underground, realm](Vec3 eye, std::optional<PointLight> cast) {
                if (realm) return dimension::lighting(eye,cast);
                if (presentation) return presentation->lighting(eye, cast);
                return underground ? knockwater::lighting(eye, cast) : cave_lighting(eye, cast);
            }, {},
            (underground || realm) ? std::function<AtmosphereLighting(float)>{} : atmosphere_lighting,
            {}, progression, {}};
        session.groundSlide = groundSlide;
        session.vitalsAboveActionBar = true;
        session.roundedBars = true;
        if (underground) {
            session.navigation = knockwater::navigation();
            session.prefetchReserveBytes = knockwater::prefetchReserveBytes;
        }
        session.loading = campaign_arrival(labels.destination);
        session.minimapSpanScale = minimapSpanScale;
        if (area == Area::brook) {
            session.distantLod = DistantLod::relief;
            session.distantStructures = distant_structures();
            session.drawWeather = brook::WindGrass{};
        }
        session.createAdapter = [&client, &presentation, area, soundtrack, activity] {
            auto result = make_presentation(client, area, soundtrack);
            result->activity = activity;
            // The host calls lighting only within the adapter's session.
            presentation = result.get();
            return result;
        };
        // The suspended session borrows the shader path through the F6 trace.
        const auto shaders = paths.assets / "engine/shaders";
        auto run = app::run_world_session(options, renderer, shaders, paths.assets,
            birch_demo::WorldMode::peaceful, preferences, gamepad, content, audio, ++audioSession,
            mount_for(area, paths, shared->dimensionSeed), false, false, &session);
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
    auto mount = mount_for(area, paths, shared->dimensionSeed);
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
            result << "presentation area=" << (area == Area::dimension ? "dimension" : area == Area::cave ? "knockwater" : "brook")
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
