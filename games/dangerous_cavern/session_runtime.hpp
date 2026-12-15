#pragma once

#include "combat_policy.hpp"
#include "activity.hpp"
#include "knockwater_runtime.hpp"
#include "quest_rules.hpp"
#include "discard.hpp"
#include "knockwater_detail.hpp"
#include "knockwater_save.hpp"
#include "orb_travel.hpp"
#include "rewards_save.hpp"
#include "trail_visual.hpp"
#include "brook_visual.hpp"
#include "controls.hpp"
#include "class_equipment_input.hpp"
#include "class_equipment_visual.hpp"
#include "cavern_camera.hpp"
#include "ability_presentation.hpp"
#include "cavern_presentation.hpp"
#include "disciplines.hpp"
#include "dungeon_test.hpp"
#include "upfall.hpp"
#include "strange_dimension.hpp"
#include "ember_bursts.hpp"
#include "encounter_audio.hpp"
#include "entity_hud.hpp"
#include "flux_ward_visual.hpp"
#include "held_item_stats.hpp"
#include "launch.hpp"
#include "secondary_action.hpp"
#include "shield.hpp"
#include "shield_visual.hpp"
#include "soundtrack.hpp"
#include "starter_house.hpp"
#include "training_ground.hpp"
#include "wand_impact_visual.hpp"
#include "wood_troll.hpp"
#include "../../app/world_host.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace dangerous_cavern {

struct CavernInstanceConfig {
    birch_demo::DangerousItems::Placements starterItems{};
    float spawnYaw{};
    float spawnPitch{};
    bool awardCombatExperience{true};
    std::optional<Discipline> discipline{};
    std::shared_ptr<ShieldRollStream> shieldRolls{std::make_shared<ShieldRollStream>()};
    using DamageBoost = birch_demo::DangerousItems::DamageBoost;
    std::shared_ptr<DamageBoost> damageBoost{std::make_shared<DamageBoost>()};
    bool dungeon{};
    bool dungeonTest{};
    bool realm{};
    dungeon_test::Options testOptions;
    std::function<bool()> soloAccess;
    std::shared_ptr<upfall::Crossing> crossing{std::make_shared<upfall::Crossing>()};
    std::shared_ptr<knockwater::ExpeditionState> expedition{std::make_shared<knockwater::ExpeditionState>()};
    std::shared_ptr<knockwater::ExpeditionSave> save;
    std::shared_ptr<RewardsSave> purse;
    std::shared_ptr<std::optional<orbs::Kind>> destination{std::make_shared<std::optional<orbs::Kind>>()};
    bool captureDamage{};
    bool captureLevel{};
    bool captureAim{};
    bool captureBullseye{};
    enum class FluxPreview { none, tap, hold, release, awaitingImpact };
    FluxPreview fluxPreview{};
    unsigned nellReplies{};
    bool captureJournal{};
    bool captureLootBag{}, captureDelete{};
    SDL_Scancode lootPreviewKey{SDL_SCANCODE_UNKNOWN};
    bool captureEmber{};
    bool captureWandlight{};
    std::optional<DungeonWeapon> previewWeapon{};
    birch::Vec3 captureDirection{};
    std::optional<float> arrivalPreview;
    Soundtrack *soundtrack{};
    ActivitySink *activity{};
};

// Concrete Cavern per-instance session owner. Outlives WorldPlay registrations
// inside run_world_session() and clears its confirmed-hit targets on teardown.
class CavernSessionRuntime final : public birch::app::StandaloneGameAdapter {
  public:
    explicit CavernSessionRuntime(CavernInstanceConfig config) : config_(std::move(config)) {}

    void on_world_teardown() noexcept override {
        encounterTrace_.finish(encounterTraceTick_);
        combatHitPolicy_.clear_targets();
        overworldEncounters_ = nullptr;
        embers_ = {};
        emberTargets_ = {};
        expedition_.reset();
        woodTroll_.reset();
        daytimeTraining_.reset();
        disciplineActions_.reset();
        starterShield_.reset();
    }

    void on_world_created(birch::WorldPlay &play, const birch::PlayerContent &content,
                          birch_demo::DangerousEncounters &encounters,
                          std::optional<birch_demo::DangerousItems> &dangerousItems,
                          const std::function<std::span<const birch::HitBox>()> &itemTargets,
                          birch::app::TravelSession *travel) override {
        using namespace birch;
        using namespace birch_demo;
        overworldEncounters_ = &encounters;
        (void)sync_level_health(play, content.health);
        combatHitPolicy_.attach(play, config_.awardCombatExperience);
        play.on_hit_confirmed([this,&play](const birch::EntityRegistry &,const birch::EntityHitConfirmed &hit,
                                          birch::GameplayRules::Commands &){
            if(hit.appliedDelta<0 && (hit.actor==play.player_handle() || hit.target==play.player_handle())) {
                config_.expedition->supplies.at(1).enter_combat();
                if (hit.attribute == birch::Attribute::health) {
                    const auto name = [&](birch::EntityHandle id) {
                        return expedition_ ? expedition_->combat().name(id) : encounter_name(id, *overworldEncounters_);
                    };
                    if (hit.target == play.player_handle() && hit.actor != hit.target)
                        encounterTrace_.hurt(-hit.appliedDelta, name(hit.actor));
                    else if (hit.actor == play.player_handle())
                        encounterTrace_.hit(-hit.appliedDelta, name(hit.target));
                }
            }
        });
        if (!config_.dungeon) {
            daytimeTraining_.emplace();
            woodTroll_.emplace();
        }
        starterShield_.emplace(
            play, !config_.dungeon && !config_.dungeonTest,
            config_.discipline == Discipline::melee
                ? std::optional{discipline_spec(Discipline::melee).resource}
                : std::nullopt,
            config_.shieldRolls);
        DangerousItems::ModifyAttack modifyAttack;
        if (config_.discipline) {
            disciplineActions_.emplace(play, *config_.discipline);
            if (!ClassEquipment::grant(play, play.player_handle(), *config_.discipline))
                throw std::logic_error("Could not grant class equipment action");
            equipmentTargets_ = itemTargets;
            modifyAttack = [this, &play](DangerousItem kind) {
                auto result=scale_weapon_attack(play, kind, disciplineActions_->next_attack(kind));
                if (config_.expedition->supplies.at(1).saved.feasting(reward_time())) result.damageScale *= Rewards::supperDamage;
                return result;
            };
        }
        DangerousItems::ActorCombat feedback;
        feedback.localBoost = config_.damageBoost;
        if (config_.dungeonTest) {
            emberTargets_ = itemTargets;
            feedback.onVariantContact = [this, &play](EntityHandle caster, std::string_view id,
                                                       const PointHit &hit, Vec3 incoming) {
                if (id == dungeonWeaponIds[0]) embers_.land(caster,hit,incoming,play.time());
            };
        }
        feedback.onBlocked = [this, &play](const PointHit &hit, Vec3 incoming) {
            if (!expedition_ || !expedition_->combat().shell_contact(hit))
                return false;
            play_encounter_sound(play, hit.point, EncounterSound::shell);
            presentation_.observe_wand_contact(hit, incoming, knockwater::Combat::shellSpark, play.time());
            return true;
        };
        dangerousItems.emplace(
            play, config_.starterItems, itemTargets, std::move(modifyAttack), true,
            dungeonWeaponVariants, false,
            [this](const PointHit &hit, Vec3 dir, Color color, GrowthTick tick) {
                presentation_.observe_wand_contact(hit, dir, color, tick);
            },
            disciplineActions_ ? disciplineActions_->wand_cast_policy()
                               : DangerousItems::WandCastPolicy{}, std::move(feedback));
        if (!config_.dungeon && !config_.dungeonTest)
            place_starter_supplies(play, config_.starterItems);
        const auto avoided = [this] {
            if (disciplineActions_)
                disciplineActions_->on_attack_avoided();
        };
        encounters.set_attack_avoided(avoided);
        encounters.set_attack_tell([](WorldPlay &world, Vec3 position, bool caster) {
            play_encounter_sound(world, position,
                                 caster ? EncounterSound::shade : EncounterSound::heavy);
        });
        if (daytimeTraining_)
            daytimeTraining_->set_attack_avoided(avoided);
        if (woodTroll_)
            woodTroll_->set_attack_avoided(avoided);
        encounters.set_action_inhibited(actions_inhibited);
        if (config_.dungeonTest && disciplineActions_)
            install_dev_ability_items(play, *disciplineActions_);
        solo_[0] = play.player_handle();
        auto &state = *config_.expedition;
        state.players.try_emplace(1);
        state.showScenes=true;
        auto identify = [&play](EntityHandle actor) -> knockwater::PlayerId {
            return actor == play.player_handle() ? 1 : 0;
        };
        state.supplies.try_emplace(1);
        if (config_.realm) brook::register_supplies(play);
        else trail::install(play,config_.dungeon,state,identify);
        travel_ = travel;
        items_ = &*dangerousItems;
        auto leave = [this, travel](EntityHandle) {
            gathering_.reset();
            if (travel) travel->travelRequested = true;
        };
        if (config_.dungeon && !config_.realm) {
            expedition_.emplace(play, state, leave,
                [this,&play] {
                    return std::span<const EntityHandle>{solo_.data(),play.player_dead() ? 0U : 1U};
                }, identify, [avoided](EntityHandle) { avoided(); }, true);
        } else if (travel && !config_.realm) {
            knockwater::install_knockwater_entrance(play, leave, state, identify);
        }
        combatHitPolicy_.bind_targets({&encounters,
                                       daytimeTraining_ ? &*daytimeTraining_ : nullptr,
                                       woodTroll_ ? &*woodTroll_ : nullptr,
                                       expedition_ ? &expedition_->combat() : nullptr});
    }

    std::span<const birch::HitBox> hit_boxes(const birch::WorldPlay &play,
                                             const birch_demo::DangerousEncounters &encounters) override {
        if (expedition_) return expedition_->combat().hit_boxes();
        const auto training = daytimeTraining_ ? daytimeTraining_->hit_box(play) : std::nullopt;
        const auto troll = woodTroll_ ? woodTroll_->hit_box(play) : std::nullopt;
        if (training || troll) {
            const auto others = encounters.hit_boxes(play);
            overworldTargets_.assign(others.begin(), others.end());
            if (training)
                overworldTargets_.push_back(*training);
            if (troll)
                overworldTargets_.push_back(*troll);
            return std::span<const birch::HitBox>{overworldTargets_};
        }
        return encounters.hit_boxes(play);
    }

    std::string_view encounter_name(birch::EntityHandle handle,
                                    const birch_demo::DangerousEncounters &encounters) const override {
        if (expedition_) {
            const auto name = expedition_->combat().name(handle);
            if (name == knockwater::enemy_name(knockwater::Species::hart) ||
                name == knockwater::enemy_name(knockwater::Species::knock))
                return {};
            return name;
        }
        if (daytimeTraining_ && daytimeTraining_->owns(handle))
            return daytimeTraining_->name;
        if (woodTroll_ && woodTroll_->owns(handle))
            return WoodTroll::name;
        return encounters.name(handle);
    }

    std::optional<birch::PointLight> encounter_light(const birch::WorldPlay &play,
                                                     const birch_demo::DangerousEncounters &encounters,
                                                     birch::Vec3 eye, float alpha) const override {
        if (expedition_) return {};
        return encounters.cast_light(play, eye, alpha);
    }

    void sync_encounters(birch::WorldPlay &play, const birch::WorldCalendar &calendar, bool dayNight) override {
        if (!play.ready())
            return;
        play.set_scene_clock(dayNight?calendar.solarHour:12.F);
        if (daytimeTraining_)
            daytimeTraining_->synchronize(play, calendar, dayNight);
        if (woodTroll_)
            woodTroll_->synchronize(play, calendar, dayNight);
    }

    // --- Presentation ---------------------------------------------------------
    // Everything from here to draw_bag_overlays is a one-line hand-off to
    // CavernPresentation, which the co-op client also calls. Solo and co-op are one
    // game, so what the player sees and hears is decided in that one class and
    // never here. Add a presentation feature there, not in this file.
    Uint8 primary_mouse_button(const birch::app::WorldSettings &settings,
                               const birch_demo::DangerousItems *items,
                               std::size_t selectedSlot) const override {
        return presentation_.primary_mouse_button(settings, cavern_view(nullptr, items, selectedSlot));
    }

    birch::app::GameModal *modal() override { return presentation_.modal(); }

    birch::app::GameBag *inventory(birch::WorldPlay &play) override {
        auto &state=*config_.expedition;
        auto &p=state.supplies.at(1);
        FieldStats stats;
        stats.xp=play.entities().attribute(play.player_handle(),birch::Attribute::experience,play.time()).value_or(0.F);
        stats.health=play.health();
        stats.maximum=play.maximum_health();
        stats.abilityKey=ability_key_name();
        if (disciplineActions_) {
            stats.resource=disciplineActions_->resource();
            stats.ability=disciplineActions_->view();
            stats.equipmentCooldown=ClassEquipment::remaining(play,play.player_handle(),stats.ability.discipline);
        }
        if (const auto hand=play.equipped_world_item())
            stats.heldSlot=FieldStats::slot(play.world_item_id(*hand));
        if (items_) stats.boostSeconds=items_->damage_boost_seconds(play);
        const bool supper = state.players.contains(1) && state.players.at(1).supperTaken;
        presentation_.bag.sync(p,state.view,config_.dungeon,supper,play.owned_world_items(),
            [this,&play,&p](BagIntent cmd,unsigned value) {
                if (play.player_dead()) return;
                switch(cmd) {
                case BagIntent::travel: {
                    const auto kind = static_cast<orbs::Kind>(value);
                    if (value <= 1 && travel_ && !travel_->travelRequested && !gathering_ &&
                        orbs::check(kind, *config_.expedition, 1, play, play.player_handle(), *items_, config_.dungeon)) {
                        gathering_ = kind;
                        started_ = play.time();
                    }
                    break;
                }
                case BagIntent::eat: (void)brook::eat(play,play.player_handle(),p,value);break;
                case BagIntent::discard: (void)discard_one(play,play.player_handle(),p,value);break;
                case BagIntent::ingredient: (void)brook::choose_ingredient(play,play.player_handle(),p,value);break;
                case BagIntent::accept:
                case BagIntent::share: p.tell("Share supplies with friends in Multiplayer.");break;
                case BagIntent::assign: p.saved.assign(value/10,value%10);break;
                case BagIntent::drink: (void)trail::drink(play,play.player_handle(),value!=0);break;
                case BagIntent::buy: if (!config_.dungeon) (void)trail::buy(play,play.player_handle(),p,value!=0);break;
                case BagIntent::shield: if (starterShield_) (void)starterShield_->toggle(play);break;
                }
            }, config_.discipline ? std::optional{equipment_bag_view(play)} : std::nullopt, {}, stats);
        const bool interrupted = play.player_dead() || play.mounted_on() || p.work.lockout || gathering_;
        if (interrupted) {
            p.end_talk();
            p.end_loot();
        }
        presentation_.loot.sync(p, interrupted, controlsPage_ ? &*controlsPage_ : nullptr);
        presentation_.conversation.sync(presentation_.bag,p,state.view,supper,interrupted,camera_.active(),
                                       controlsPage_ ? &*controlsPage_ : nullptr);
        if (config_.captureJournal && !panelOpened_ && p.highWater == 1 &&
            !presentation_.conversation.active())
            panelOpened_ = presentation_.bag.show_quest(FieldBag::Quest::highWater);
        if (config_.captureLootBag && !panelOpened_ && (p.emptyCaches & 1U) && !presentation_.loot.active()) {
            panelOpened_ = presentation_.bag.show_item(birch_demo::DangerousItem::healingPotion);
            if (panelOpened_ && config_.captureDelete)
                presentation_.bag.input({}, SDL_SCANCODE_DELETE, {});
        }
        return &presentation_.bag;
    }

    bool on_secondary_mouse_down(birch::WorldPlay &play, const birch_demo::DangerousItems &items,
                                 std::size_t selectedSlot, birch::Vec3 aim,
                                 std::optional<birch::ItemUseRequest> &useHeld) override {
        const auto discipline = disciplineActions_ ? std::optional{disciplineActions_->discipline()} : std::nullopt;
        const auto action = secondary_action(play, play.player_handle(), items,
            starterShield_ ? &*starterShield_ : nullptr, selectedSlot, discipline, aim);
        if (action.item)
            useHeld = action.item;
        return action.handled;
    }

    bool on_gameplay_key_down(birch::WorldPlay &play, const SDL_Event &event) override {
        if (config_.dungeonTest && !event.key.repeat &&
            (event.key.mod & SDL_KMOD_SHIFT) &&
            event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_3) {
            const auto index = static_cast<std::size_t>(event.key.scancode - SDL_SCANCODE_1);
            devItem_ = play.world_item_request(devAbilityIds[index]);
            return true;
        }
        return false;
    }

    bool on_r_key(birch::WorldPlay &play, bool paused, bool barPointer, bool focused,
                  float &yaw, float &pitch, std::optional<birch::AbilityRequest> &useAbility) override {
        if (temporary_tool() && !play.player_dead()) return true;
        if (!paused && play.player_dead()) {
            const auto point = expedition_ ? expedition_->respawn(1) : std::optional{play.definition().spawn()};
            if (point && play.request_player_respawn(*point)) {
                yaw = config_.spawnYaw;
                pitch = config_.spawnPitch;
            }
            return true;
        }
        if (disciplineActions_) {
            if (!paused && play.ready() && !play.player_dead() && !barPointer && focused)
                useAbility = disciplineActions_->request();
            return true;
        }
        return false;
    }

    void on_first_travel_ready(birch::WorldPlay &play, birch::app::TravelSession &travel) override {
        using namespace birch;
        if (travel.seedTestKit) {
            config_.expedition->supplies.at(1).saved.unlocks |= Rewards::strangeMatter;
            const auto grant = [&play](std::string_view id) {
                const auto handle = play.grant_world_item(id);
                if (!handle)
                    throw std::logic_error("Dungeon Test could not grant " + std::string(id));
                return *handle;
            };
            travel.arrivalSlot = config_.testOptions.grant_kit(
                config_.discipline.value_or(Discipline::magic), grant);
            for (const auto id : devAbilityIds) (void)grant(id);
            (void)play.set_equipped_world_item(EquipmentSlot::off_hand, grant(StarterShield::id));
            if (config_.previewWeapon)
                travel.arrivalSlot = dungeonWeaponVariants[static_cast<std::size_t>(*config_.previewWeapon)].slot;
            if (config_.captureEmber)
                travel.arrivalSlot = dungeonWeaponVariants.front().slot;
        } else if (travel.seedPlayKit) {
            if (!trail::restore(play,play.player_handle(),config_.expedition->supplies.at(1).saved))
                throw std::logic_error("Could not restore your equipment");
            travel.arrivalSlot = grant_starter_weapon(
                play, config_.discipline.value_or(Discipline::magic));
        }
    }

    void on_focus(birch::Vec3 eye, std::string_view name) override {
        presentation_.on_focus(false, eye, name);
    }
    CavernCamera camera_;
    upfall::Jump jump_;
    unsigned creditsLeft_{};
    void check_crossing(birch::WorldPlay &play) {
        using enum upfall::Crossing;
        if (!travel_ || !config_.dungeon || travel_->travelRequested || play.player_dead()) {
            creditsLeft_=0;
            jump_={};
            return;
        }
        auto &state=*config_.expedition;
        auto &bag=state.supplies.at(1);
        if (config_.realm) {
            if (!dimension::returning(play.position())) return;
            *config_.crossing=returnBank;
        } else if (creditsLeft_) {
            if (--creditsLeft_) return;
            *config_.crossing=credits;
        } else {
            const bool open=state.view.cleared || (bag.saved.unlocks & Rewards::strangeMatter);
            if (!jump_.step(play.position(), play.grounded(), open)) return;
            gathering_.reset();
            bag.end_loot();
            bag.end_talk();
            const auto route=upfall::route(config_.dungeonTest,
                !config_.dungeonTest && config_.soloAccess && config_.soloAccess());
            if (route==credits) {
                creditsLeft_=6*birch::kWorldTicksPerSecond;
                return;
            }
            *config_.crossing=route;
        }
        gathering_.reset();
        travel_->travelRequested=true;
    }
    float walking_camera_offset(const birch::WorldPlay &play) const override {
        return equipmentInput_.aiming() ? 0.F : presentation_.walk_offset(play.walking_stride());
    }
    std::optional<birch::CameraPose> camera_pose(birch::WorldPlay &play,float dt) override {
        auto &state=*config_.expedition;
        if(!play.ready() || !state.supplies.contains(1) || config_.realm)return {};
        if (creditsLeft_) return upfall::credits_pose();
        auto &bag=state.supplies.at(1);
        const bool intro=!config_.dungeon && (config_.purse || config_.arrivalPreview) &&
                         !(bag.saved.skills.bits&SkillProgress::arrived);
        // Freeze a preview at a specific time on the real track, without a character save.
        if (config_.arrivalPreview) dt = intro ? *config_.arrivalPreview : 0.F;
        const auto pose=camera_.sample(dt,config_.dungeon,play.eye(),play.player_dead() || bag.work.lockout>0,
            state.view,state.players.at(1).entered,intro,&bag);
        if(intro && pose) bag.saved.skills.bits|=SkillProgress::arrived;
        return pose;
    }
    void draw_camera_overlay(birch::DrawList &ui, float width, float height) const override {
        if (creditsLeft_) upfall::credits(ui,width,height);
        else camera_.draw_title(ui, width, height);
    }
    void skip_camera() override {
        if (creditsLeft_) creditsLeft_=1;
        else if(camera_.skip()) config_.expedition->skipped[1]=true;
    }
    void stow_tool() override {
        if (temporary_tool()) brook::stow_work(config_.expedition->supplies.at(1).work);
    }
    std::optional<Controls> controlsPage_;
    std::string_view ability_key_name() const {
        return controlsPage_ ? SDL_GetScancodeName(controlsPage_->key(SDL_SCANCODE_R)) : "R";
    }
    birch::app::GameControls *bindings(std::string_view data) override {
        return &controlsPage_.emplace(data);
    }
    bool temporary_tool() const override {
        const auto &bags=config_.expedition->supplies;
        return bags.contains(1) && brook::running(bags.at(1).work);
    }
    bool tool_input(birch::WorldPlay &play,birch::Vec3 aim,bool down,bool cancel) override {
        if (!temporary_tool()) return false;
        return brook::input(play,play.player_handle(),config_.expedition->supplies.at(1),
            cancel?brook::Input::alternate:down?brook::Input::press:brook::Input::release,aim);
    }
    void on_interaction_input() override {
        presentation_.on_interaction_input();
        awaitingInteraction_ = true;
    }
    void on_frame_before_sim(birch::WorldPlay &play) override {
        // The world may have just received a character from the other zone.
        // Snapshot its current XP before ticking any combat or awards.
        if (play.ready()) levelBeforeTick_ = combat_level(play);
        if (expedition_ && play.ready())
            figureEye_ = play.eye();
        if (disciplineActions_)
            disciplineActions_->reset_on_death();
        if (play.player_dead() || play.mounted_on() || temporary_tool())
            cancel_gameplay_input();

        // Script only the key edges. The real interaction and confirmation
        // handlers must produce the quest state checked at preview exit.
        if (config_.nellReplies && presentation_.conversation.active()) {
            presentation_.conversation.input(SDL_SCANCODE_F,{});
            --config_.nellReplies;
        }
        if (config_.lootPreviewKey != SDL_SCANCODE_UNKNOWN && presentation_.loot.active())
            presentation_.loot.input(std::exchange(config_.lootPreviewKey, SDL_SCANCODE_UNKNOWN), {});

        // Feed the recorded gestures before the host reconciles mouse state.
        // The held preview must survive a frame with no mouse button down.
        using Preview = CavernInstanceConfig::FluxPreview;
        auto &gesture = config_.fluxPreview;
        if (gesture == Preview::none || gesture == Preview::awaitingImpact || !play.ready() || play.time() < 4)
            return;
        const auto aim = config_.captureDirection;
        const auto send = [&](SDL_EventType type) {
            SDL_Event event{};
            event.type = type;
            event.key.scancode = SDL_SCANCODE_E;
            event.key.down = type == SDL_EVENT_KEY_DOWN;
            on_gameplay_event(play, event, std::atan2(aim.x, aim.z), -std::asin(aim.y));
        };
        if (gesture != Preview::release)
            send(SDL_EVENT_KEY_DOWN);
        if (gesture == Preview::hold) {
            gesture = Preview::release;
        } else {
            send(SDL_EVENT_KEY_UP);
            gesture = Preview::awaitingImpact;
        }
    }

    bool on_gameplay_event(birch::WorldPlay &play, const SDL_Event &event, float yaw, float pitch) override {
        const bool available = config_.discipline && !play.player_dead() && !play.mounted_on() &&
            !temporary_tool() && !camera_.active() && combat_level(play) >= classEquipmentLevel &&
            !ClassEquipment::remaining(play, play.player_handle(), *config_.discipline);
        return equipmentInput_.event(event, available, [&] {
            const float horizontal = std::cos(pitch);
            pendingEquipment_ = birch::Vec3{std::sin(yaw) * horizontal, -std::sin(pitch),
                                            std::cos(yaw) * horizontal};
        });
    }

    void cancel_gameplay_input() override {
        equipmentInput_.cancel();
        pendingEquipment_.reset();
    }

    void on_world_departure(birch::WorldPlay &play) override {
        encounterTrace_.finish(play.time());
        presentation_.clear_inspection();
        config_.expedition->supplies.at(1).work.stop();
        config_.expedition->supplies.at(1).end_talk();
        config_.expedition->supplies.at(1).end_loot();
        presentation_.loot.dismiss();
        (void)presentation_.loot.take_request();
        presentation_.conversation.dismiss();
        (void)presentation_.conversation.take_answer();
        classEquipment_.cancel(play, play.player_handle());
    }

    bool run_dev_item_tick(birch::WorldPlay &play) override {
        if (devItem_ && play.owns_world_item(devItem_->item)) {
            const auto held = play.equipped_world_item();
            (void)play.set_equipped_world_item(devItem_->item);
            play.tick({}, {}, std::exchange(devItem_, std::nullopt));
            (void)play.set_equipped_world_item(held);
            return true;
        }
        if (expedition_) expedition_->pre_tick();
        return false;
    }

    void on_pre_world_tick(birch::WorldPlay &play, std::optional<birch::ItemUseRequest> &itemRequest) override {
        using namespace birch;
        using namespace birch_demo;
        if (const auto answer = presentation_.conversation.take_answer()) {
            if (!reply(play,play.player_handle(),*config_.expedition,1,answer->choice,answer->serial))
                presentation_.conversation.rejected(answer->serial);
        }
        if (const auto take = presentation_.loot.take_request()) {
            auto &state = *config_.expedition;
            if (!trail::take_loot(play,play.player_handle(),state,1,take->row,take->serial))
                presentation_.loot.rejected(take->serial, state.supplies.at(1).message);
        }
        if (temporary_tool() || camera_.active() || equipmentInput_.aiming() || presentation_.modal()->active())
            itemRequest.reset();
        // Offscreen previews use the same grants, launch and collision as play.
        if (play.ready() && play.time() >= 4 && config_.dungeonTest) {
            if (config_.captureEmber || config_.captureWandlight) {
                if (const auto wand = play.world_item_request(dungeonWeaponIds[0]);
                    wand && wand->item == play.equipped_world_item()) {
                    itemRequest = ItemUseRequest{wand->item,config_.captureDirection,
                        config_.captureWandlight ? WorldItemAction::secondary : WorldItemAction::primary};
                    config_.captureEmber = config_.captureWandlight = false;
                }
            }
        }
        if (const auto aim = std::exchange(pendingEquipment_, std::nullopt);
            aim && config_.discipline && !temporary_tool() && !camera_.active())
            (void)classEquipment_.cast(play, play.player_handle(), *config_.discipline, *aim,
                                       equipmentTargets_, equipment_targets());
        if (config_.captureBullseye && play.ready() && disciplineActions_) {
            if (const auto bow = play.equipped_world_item(); bow && play.use_ability(disciplineActions_->request())) {
                itemRequest = ItemUseRequest{*bow,Vec3{0.F,0.F,1.F},WorldItemAction::primary,ItemInputPhase::press};
                config_.captureBullseye = false;
            }
        }
        if (itemRequest && itemRequest->action == WorldItemAction::primary && disciplineActions_ &&
            !disciplineActions_->allows_primary(DangerousItem::wand)) {
            const auto id = play.world_item_id(itemRequest->item);
            const bool wand = id == dangerous_item_spec(DangerousItem::wand).id ||
                std::ranges::any_of(dungeonWeaponVariants, [&](const auto &variant) {
                    return variant.base == DangerousItem::wand && variant.id == id;
                });
            if (wand)
                itemRequest.reset();
        }
    }

    void on_post_world_tick(birch::WorldPlay &play, const birch::PlayerContent &content) override {
        if (config_.discipline)
            classEquipment_.step(play, equipmentTargets_, equipment_targets());
        using Preview = CavernInstanceConfig::FluxPreview;
        if (config_.fluxPreview == Preview::awaitingImpact && !classEquipment_.view(play.time()).empty() &&
            ClassEquipment::remaining(play, play.player_handle(), Discipline::magic)) {
            std::cout << "Flux Bomb landed with cooldown active\n";
            config_.fluxPreview = Preview::none;
        }
        if (emberTargets_)
            embers_.advance(play,emberTargets_,[this](auto caster, auto target) {
                return combatHitPolicy_.equipment_target(caster,target,false);
            });
        if (expedition_) expedition_->post_tick();
        check_crossing(play);
        auto &state=*config_.expedition;
        brookClock_=static_cast<float>(play.time())/120.F;
        if(state.shoal) --state.shoal;
        brook::tick(play,play.player_handle(),state.supplies.at(1),!config_.dungeon,state.shoal);
        state.supplies.at(1).shoalActive=state.shoal!=0;
        if (gathering_) {
            if (travel_->travelRequested ||
                !orbs::check(*gathering_, state, 1, play, play.player_handle(), *items_, config_.dungeon)) {
                gathering_.reset();
            } else if (play.time() - started_ >= orbs::gatherTicks) {
                *config_.destination = std::exchange(gathering_, std::nullopt);
                travel_->travelRequested = true;
            }
        }
        if (std::exchange(awaitingInteraction_, false))
            birch::app::diagnostics::event("tick-complete");
        if (config_.captureLevel && play.time() >= 4) {
            (void)play.grant_player_experience(levelTwoXp);
            config_.captureLevel = false;
        }
        const auto nextLevel = combat_level(play);
        if (config_.activity && config_.discipline) {
            const bool hunt = state.view.phase >= 1 && state.view.phase <= 3 && state.players.at(1).entered;
            config_.activity->observe({*config_.discipline, nextLevel, 0, state.supplies.at(1).work.mode,
                                       config_.dungeon, hunt, config_.realm});
        }
        presentation_.advancement.observe(levelBeforeTick_, nextLevel, play.time(), false,
                                           play.sound_facts(), play.eye());
        levelBeforeTick_ = nextLevel;
        if (config_.purse)
            config_.expedition->purseError=!config_.purse->poll(config_.expedition->supplies.at(1).saved);
        if (config_.save)
            config_.expedition->savePending = !config_.save->poll(config_.expedition->view.cleared);
        if (daytimeTraining_)
            daytimeTraining_->step(play);
        if (woodTroll_)
            woodTroll_->step(play);
        (void)sync_level_health(play, content.health);
        encounterTraceTick_ = play.time();
        if (const auto xp = play.entities().attribute(play.player_handle(), birch::Attribute::experience, play.time()))
            encounterTrace_.sample(play.time(), config_.dungeon, play.position(), *xp, 1U, state.view);
    }

    void on_post_tick_recover() override {
        if (disciplineActions_)
            disciplineActions_->recover_points();
    }

    bool step_overworld_encounters() const noexcept override { return !expedition_; }

    void on_audio_update(const birch::WorldPlay &play, const birch::AudioLevels &sound,
                         double elapsed, float solarHour) override {
        presentation_.on_audio_update(cavern_view(&play), sound, elapsed, solarHour);
    }

    float update_aim_fov(const birch::WorldPlay &play, const birch_demo::DangerousItems *items,
                         std::size_t selectedSlot, bool playing, bool paused,
                         bool barPointer, bool consoleOpen, birch::app::PlayerPanel panel,
                         bool relativeMouse, bool rightMouseDown,
                         double animationSeconds, float baseFov, birch::app::WalkingBob bob) override {
        presentation_.walking.mode = bob;
        return presentation_.update_aim_fov(cavern_view(&play, items, selectedSlot), playing, paused, barPointer,
                                            consoleOpen, panel, relativeMouse || config_.captureAim,
                                            rightMouseDown || config_.captureAim, animationSeconds,
                                            baseFov);
    }

    std::optional<birch::Color> draw_aim_feedback(birch::DrawList &scene, birch::DrawList &air, const birch::WorldPlay &play,
        birch::Vec3 eye, birch::Vec3 direction, std::span<const birch::HitBox> boxes,
        const std::optional<birch_demo::DangerousHeldPose> &held) override {
        const auto equipment = equipmentInput_.aiming() ? config_.discipline : std::nullopt;
        return presentation_.draw_aim_feedback(scene, air, play, eye, direction, boxes, held,
            std::span<const birch::Entity>{}, {play.player_dead(),
            temporary_tool() ? &config_.expedition->supplies.at(1) : nullptr, static_cast<double>(play.time()),
            equipment, equipment ? play.actor_eye(play.player_handle()).value_or(eye) : eye, play.player_handle()});
    }

    std::optional<birch::Color> arrow_glow() const noexcept override { return presentation_.arrow_glow(); }

    float update_sword_glow(const birch::WorldPlay &play, double animationSeconds) override {
        return presentation_.update_sword_glow(cavern_view(&play), animationSeconds);
    }

    void draw_offhand_held(birch::DrawList &foreground, const birch::WorldPlay &play,
                           const std::optional<birch_demo::DangerousHeldPose> &dangerHeld,
                           float width, float height, bool playing, bool barPointer,
                           double animationSeconds) override {
        presentation_.draw_offhand_held(cavern_view(&play), foreground, dangerHeld, width, height, playing,
                                        barPointer, animationSeconds);
    }

    bool draw_figure_override(birch::DrawList &target, const birch::WorldFigure &figure) override {
        if (expedition_ && knockwater::distant_resident(target, figure, figureEye_))
            return true;
        if(std::ranges::any_of(brook::stations,[&](auto s){return s.name==figure.name;})) return true;
        if (trail::prop(figure.name) || knockwater::is_station(figure.name)) return true;
        if (draw_starter_mentor(target, figure) || draw_shield_pickup(target, figure))
            return true;
        return false;
    }

    float brookClock_{};
    void draw_world_fixtures(birch::DrawList &scene, birch::Vec3 eye) override {
        if(config_.realm) return dimension::fixtures(scene,brookClock_);
        if(!config_.dungeon) brook::fixtures(scene,eye,brookClock_,config_.expedition->supplies.at(1));
        trail::draw(scene,eye,config_.dungeon,config_.expedition->supplies.at(1),brookClock_);
        if (!expedition_) {
            const auto &p = config_.expedition->players.at(1);
            presentation_.draw_brook_props(scene,eye,p.eligible && !p.wand);
        }
    }

    std::vector<birch_demo::DangerousPart> sample_encounters(
        const birch::WorldPlay &play, const birch_demo::DangerousEncounters &encounters,
        float alpha) const override {
        if (expedition_) return {};
        auto opaque = encounters.sample(play, alpha);
        if (daytimeTraining_)
            daytimeTraining_->sample(play, alpha, opaque);
        if (woodTroll_)
            woodTroll_->sample(play, alpha, opaque);
        return opaque;
    }

    bool draw_game_projectile(birch::DrawList &scene, const birch::GameProjectileView &shot,
                              double tick) const override {
        return draw_equipment_projectile(scene, shot, tick);
    }

    void draw_post_projectiles(birch::DrawList &scene, birch::DrawList &behindTransparent,
                               const birch::WorldPlay &play, birch::Vec3 eye, float alpha, bool playing,
                               std::optional<birch::PointLight> &projectileLight) override {
        using namespace birch;
        // The Fishery keeper and other expedition props stay in the world
        // while a conversation or the journal has focus.
        if (expedition_ && play.ready())
            presentation_.draw_expedition(cavern_view(&play,nullptr,0,alpha),scene,behindTransparent,eye,
                                           config_.expedition->supplies.at(1).saved);
        if (!playing)
            return;
        const auto effects = classEquipment_.view(play.time());
        draw_equipment_effects(scene, behindTransparent, eye, effects, alpha, projectileLight, play);
        // alpha is the fraction of the next fixed tick that has elapsed; it rides
        // in the view's tick clock so effects advance between simulation ticks.
        presentation_.draw_effects(cavern_view(&play, nullptr, 0, alpha), scene, behindTransparent, eye,
                                   projectileLight);
        embers_.draw(scene,eye,play.time(),alpha,projectileLight);
    }

    void draw_hud_pre_panels(birch::DrawList &ui, const birch::WorldPlay &play, float width, float height,
                             birch::Vec3 eye, birch::Vec3 aim, bool playing, bool paused) override {
        if (play.ready() && playing && !paused) {
            const auto &bag = config_.expedition->supplies.at(1);
            const auto now = reward_time();
            brook::hud(ui,width,height,bag);
            trail::hud(ui,width,height,eye,bag,now);
            if (gathering_)
                travel_art::gather(ui, width, height, orbs::effect(*gathering_, play.time() - started_));
            presentation_.advancement.draw(ui, width, height, static_cast<double>(play.time()),
                config_.discipline ? class_equipment(*config_.discipline).name : std::string_view{});
            if (config_.expedition->purseError) ui.text(18,height*.57F,"Purse save failed. Retrying on exit.",1.4F,{1,.7F,.4F,1});
            if (expedition_) presentation_.draw_expedition_hud(cavern_view(&play),ui,width,height);
            if (config_.expedition->savePending)
                ui.text(18.F, height*.64F, "Saving Knockwater progress... retry on exit", 1.35F, {1.F,.8F,.4F,1.F});
            presentation_.draw_incoming_hit(combatHitPolicy_.incoming_hit(), ui, width, height, eye, aim, play.time());
            damageCaptured_ = config_.captureDamage &&
                              combatHitPolicy_.incoming_hit().opacity(play.time()) > .65F;
        }
    }

    void draw_bag_overlays(birch::DrawList &ui, const birch::WorldPlay &play,
                           float width, float height) const override {
        using namespace birch;
        trail::bag_panel(ui,width,height,config_.expedition->supplies.at(1).saved);
        if (config_.dungeonTest) {
            const auto oldStyle = ui.text_style;
            ui.text_style = DrawList::TextStyle::modern;
            constexpr std::array slots{"Shift+1  Bullseye Kit", "Shift+2  Flux Stun Kit",
                                       "Shift+3  Special Attack Kit"};
            const auto x = std::max(14.F, width * .5F - 150.F);
            const auto y = std::max(100.F, height * .5F + 164.F);
            app::hud_card(ui, x, y, std::min(300.F, width - 28.F), 78.F);
            for (std::size_t i = 0; i < slots.size(); ++i)
                ui.text(x + 13.F, y + 9.F + 21.F * static_cast<float>(i), slots[i], 1.4F,
                        {.91F, .92F, .94F, 1.F});
            ui.text_style = oldStyle;
        }
        if (starterShield_ && starterShield_->owned(play)) {
            const float bx = std::max(14.F, width * .5F - 205.F);
            const float by = height * .5F + 126.F;
            const auto oldStyle = ui.text_style;
            ui.text_style = DrawList::TextStyle::modern;
            app::hud_card(ui, bx, by, std::min(410.F, width - 28.F), 31.F);
            ui.text(bx + 12.F, by + 7.F,
                    starterShield_->equipped(play) ? "Off hand: Wooden Shield   (G) Unequip"
                                                   : "Off hand: Empty   (G) Equip Wooden Shield",
                    1.42F, {.91F, .92F, .94F, 1.F});
            ui.text_style = oldStyle;
        }
    }

    std::span<const birch::ui::TimedStatusView> enemy_statuses(
        const birch::WorldPlay &play, birch::EntityHandle entity,
        std::span<birch::ui::TimedStatusView> output) const override {
        return dangerous_cavern::enemy_statuses(play, entity, output);
    }

    void draw_death_overlay(birch::DrawList &ui, const birch::WorldPlay &play,
                            float width, float height, bool paused) const override {
        presentation_.draw_death_overlay(cavern_view(&play), ui, width, height, paused, ability_key_name());
    }

    void draw_ability_badge(birch::DrawList &ui, const birch::ui::Viewport &viewport,
                            const birch::ui::ActionBar &actionBar, float actionBarBottom,
                            const birch::WorldPlay &play, bool diagnostics, bool,
                            const std::optional<birch::Vec3> &pointer) const override {
        presentation_.draw_ability_badge(cavern_view(&play), ui, viewport, actionBar, actionBarBottom,
            diagnostics, pointer, ability_key_name(), {config_.damageBoost->remaining(play.time()),
                config_.expedition->supplies.at(1).saved.feast_remaining(reward_time()), birch::app::show_breath_card(play)});
        if (!diagnostics && !play.player_dead() && config_.discipline)
            draw_equipment_badge(ui, viewport, actionBar, actionBarBottom, equipment_bag_view(play),
                static_cast<float>(ClassEquipment::remaining(play, play.player_handle(), *config_.discipline)),
                equipmentInput_.aiming(), pointer);
    }

    void populate_player_vitals(std::array<birch::ui::TimedStatusView, 3> &,
                                std::optional<birch::app::ResourceMeter> &resourceMeter) const override {
        presentation_.populate_player_vitals(cavern_view(nullptr), resourceMeter);
    }

    void draw_held_item_panel(birch::DrawList &ui, const birch::WorldPlay &play,
                              const birch_demo::DangerousItems *items, std::size_t selectedSlot,
                              float width, float height, std::optional<float> minimapBottom, birch::Vec3 eye,
                              birch::Vec3 aim, std::span<const birch::HitBox> targets, bool pressed, bool visible) override {
        visible = visible && !play.player_dead();
        const auto stats = visible && items && !temporary_tool() ? equipped_stats(play, *items, selectedSlot)
                                                                  : std::nullopt;
        presentation_.draw_held_item_panel(ui, play, {width, height}, minimapBottom, eye, aim, targets,
            pressed, visible, stats, [&](birch::EntityHandle id) { return describe_monster(play, id); });
    }

    bool show_clouds() const noexcept override { return presentation_.show_clouds(); }

    bool should_stop_for_capture(const birch::WorldPlay &play) override {
        if (panelOpened_ && !presentation_.bag.requestOpen)
            return true;
        if (!damageCaptured_)
            return false;
        std::cout << "Cavern incoming damage captured: " << combatHitPolicy_.incoming_hit().damage()
                  << " HP, player now " << play.health() << std::endl;
        return true;
    }

    void validate_capture_on_exit() const override {
        if (config_.captureLootBag && !panelOpened_)
            throw std::runtime_error("The bag did not show the potion from the strongbox");
        if (config_.captureJournal && !panelOpened_)
            throw std::runtime_error("Accepted High Water did not open in Objectives");
        if (config_.captureDamage && !damageCaptured_)
            throw std::runtime_error("Damage-feedback preview did not observe a confirmed enemy hit");
    }

  private:
    [[nodiscard]] ClassEquipmentBagView equipment_bag_view(const birch::WorldPlay &play) const {
        const auto *binding = controlsPage_ ? SDL_GetScancodeName(controlsPage_->key(SDL_SCANCODE_E)) : "E";
        return {*config_.discipline, combat_level(play) >= classEquipmentLevel,
                equipmentInput_.prompt_gamepad() ? "LB" : binding};
    }
    [[nodiscard]] ClassEquipment::Eligible equipment_targets() const {
        return [this](birch::EntityHandle caster, birch::EntityHandle target, bool stun) {
            return combatHitPolicy_.equipment_target(caster, target, stun);
        };
    }

    // What the live game tells the shared presentation. Co-op builds the same
    // CavernView from the host's snapshot. 'play' is null where a hook has no
    // world; those hooks read only fields that need none.
    std::optional<HeldItemStats> equipped_stats(const birch::WorldPlay &play,
        const birch_demo::DangerousItems &items, std::size_t slot) const {
        const auto sword = disciplineActions_ ? disciplineActions_->sword_damage_scale() : 1.F;
        const auto bow = disciplineActions_ ? disciplineActions_->bow_damage_scale() : 1.F;
        return held_item_stats(play, items, slot, sword,
            config_.expedition->supplies.at(1).saved.feasting(reward_time()), bow);
    }

    std::optional<MonsterStats> describe_monster(const birch::WorldPlay &play, birch::EntityHandle id) const {
        const auto health = play.entity_health(id);
        const auto range = play.entities().attributeRange(id, birch::Attribute::health);
        if (!health || !range) return {};
        auto name = expedition_ ? expedition_->combat().name(id) : std::string_view{};
        if (name.empty() && overworldEncounters_)
            name = encounter_name(id, *overworldEncounters_);
        return MonsterStats{(std::uint64_t{id.generation} << 32U) | id.index,
            name, *health, range->maximum, inspect_species(name)};
    }

    [[nodiscard]] CavernView cavern_view(const birch::WorldPlay *play,
                                         const birch_demo::DangerousItems *items = nullptr,
                                         std::size_t selectedSlot = 0, float alpha = 0.F) const {
        const bool ready = play && play->ready();
        return CavernView{
            .dead = ready && play->player_dead(),
            .feet = ready ? std::optional{play->position()} : std::nullopt,
            .ability = disciplineActions_ ? std::optional{disciplineActions_->view()} : std::nullopt,
            .resource = disciplineActions_ ? disciplineActions_->resource() : std::nullopt,
            .abilityElapsedTicks = 0.0,
            .presentTick = play ? static_cast<double>(play->time()) + alpha : 0.0,
            .selectedKind = items ? items->slot_kind(selectedSlot) : std::nullopt,
            .selectedOwned = play && items && items->request_for_slot(*play, selectedSlot).has_value(),
            .shieldEquipped = play && starterShield_ && starterShield_->equipped(*play),
            .shieldRaised = play && starterShield_ && starterShield_->raised(*play),
            .pauseHint = std::nullopt,
            .expedition = expedition_ ? &config_.expedition->view : nullptr,
            .personal = config_.expedition->players.contains(1) ? &config_.expedition->players.at(1) : nullptr,
        };
    }

    CavernInstanceConfig config_;
    birch::Vec3 figureEye_{};
    unsigned levelBeforeTick_{};
    CavernPresentation presentation_{config_.dungeon, config_.soundtrack};
    CombatHitPolicy combatHitPolicy_{};
    DiagnosticEncounter encounterTrace_{};
    birch::GrowthTick encounterTraceTick_{};
    const birch_demo::DangerousEncounters *overworldEncounters_{};
    ClassEquipment classEquipment_;
    ClassEquipmentInput equipmentInput_;
    birch::ProjectileTargets equipmentTargets_;
    std::optional<birch::Vec3> pendingEquipment_;
    EmberBursts embers_;
    std::function<std::span<const birch::HitBox>()> emberTargets_;
    std::optional<knockwater::ExpeditionRuntime> expedition_;
    birch::app::TravelSession *travel_{};
    const birch_demo::DangerousItems *items_{};
    std::optional<orbs::Kind> gathering_;
    birch::GrowthTick started_{};
    bool awaitingInteraction_{};
    std::array<birch::EntityHandle,1> solo_{};
    std::optional<TrainingGround> daytimeTraining_;
    std::optional<WoodTroll> woodTroll_;
    std::vector<birch::HitBox> overworldTargets_;
    std::optional<DisciplineActions> disciplineActions_;
    std::optional<StarterShield> starterShield_;
    std::optional<birch::ItemUseRequest> devItem_;
    bool damageCaptured_{};
    bool panelOpened_{};
};

} // namespace dangerous_cavern
