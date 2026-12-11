#pragma once

#include "combat_policy.hpp"
#include "descent_interactions.hpp"
#include "descent_visual.hpp"
#include "disciplines.hpp"
#include "dungeon_air.hpp"
#include "dungeon_encounters.hpp"
#include "dungeon_interactions.hpp"
#include "dungeon_items.hpp"
#include "dungeon_visual.hpp"
#include "encounter_audio.hpp"
#include "entity_hud.hpp"
#include "flux_ward_visual.hpp"
#include "held_item_stats.hpp"
#include "launch.hpp"
#include "opening_study_visual.hpp"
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
    bool dungeon{};
    bool dungeonTest{};
    bool openingStudy{};
    bool cavernDescent{};
    bool captureDamage{};
    Soundtrack *soundtrack{};
};

// Concrete Cavern per-instance session owner. Outlives WorldPlay registrations
// inside run_world_session() and clears its confirmed-hit targets on teardown.
class CavernSessionRuntime final : public birch::app::StandaloneGameAdapter {
  public:
    explicit CavernSessionRuntime(CavernInstanceConfig config) : config_(std::move(config)) {}

    void on_world_teardown() noexcept override {
        combatHitPolicy_.clear_targets();
        descentRuntime_.reset();
        dungeonRuntime_.reset();
        dungeonEncounters_.reset();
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
        (void)sync_level_health(play, content.health);
        combatHitPolicy_.attach(play, config_.awardCombatExperience);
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
            modifyAttack = [this, &play](DangerousItem kind) {
                return scale_weapon_attack(play, kind, disciplineActions_->next_attack(kind));
            };
        }
        dangerousItems.emplace(
            play, config_.starterItems, itemTargets, std::move(modifyAttack), true,
            dungeonWeaponVariants, false,
            [this](const PointHit &hit, Vec3 dir, Color color, GrowthTick tick) {
                wandImpacts_.observe(hit, dir, color, tick);
            },
            disciplineActions_ ? disciplineActions_->wand_cast_policy()
                               : DangerousItems::WandCastPolicy{});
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
        encounters.set_action_inhibited(frozen);
        if (config_.dungeonTest && disciplineActions_)
            install_dev_ability_items(play, *disciplineActions_);
        if (config_.dungeon && !config_.openingStudy) {
            // Legacy pack is retained for historical capture routes.
            const auto seed = (std::uint64_t{std::random_device{}()} << 32U) ^ std::random_device{}();
            if (config_.cavernDescent) {
                dungeonEncounters_.emplace(play, encounters, descent::encounterLayout, avoided);
                encounters.set_action_inhibited([this](const WorldPlay &world, EntityHandle id) {
                    return frozen(world, id) ||
                           (dungeonEncounters_ && dungeonEncounters_->outside_guard_room(world, id));
                });
                descentRuntime_.emplace(play, *dungeonEncounters_, seed,
                                        [travel] { travel->travelRequested = true; });
            } else {
                dungeonEncounters_.emplace(play, encounters, avoided);
                dungeonRuntime_.emplace(play, *dungeonEncounters_, seed,
                                        [travel] { travel->travelRequested = true; });
            }
        } else if (travel && !config_.openingStudy) {
            const auto door = cave_waypoints().back() + Vec3{0.F, 1.23F, 0.F};
            const Vec3 half{.32F, .31F, .32F};
            if (!play.add_interaction_prop(
                    {"Enter the cavern", {door - half, door + half}, {.35F, .29F, .20F, 1.F}, {}},
                    [&play, travel](EntityHandle actor) {
                        if (actor == play.player_handle())
                            travel->travelRequested = true;
                    }))
                throw std::logic_error("Missing Dangerous Cavern entrance");
        }
        combatHitPolicy_.bind_targets({&encounters,
                                       dungeonEncounters_ ? &*dungeonEncounters_ : nullptr,
                                       daytimeTraining_ ? &*daytimeTraining_ : nullptr,
                                       woodTroll_ ? &*woodTroll_ : nullptr});
    }

    std::span<const birch::HitBox> hit_boxes(const birch::WorldPlay &play,
                                             const birch_demo::DangerousEncounters &encounters) override {
        if (dungeonEncounters_)
            return dungeonEncounters_->hit_boxes(play);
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
        if (dungeonEncounters_)
            return dungeonEncounters_->name(handle);
        if (daytimeTraining_ && daytimeTraining_->owns(handle))
            return daytimeTraining_->name;
        if (woodTroll_ && woodTroll_->owns(handle))
            return WoodTroll::name;
        return encounters.name(handle);
    }

    std::optional<birch::PointLight> encounter_light(const birch::WorldPlay &play,
                                                     const birch_demo::DangerousEncounters &encounters,
                                                     birch::Vec3 eye, float alpha) const override {
        if (dungeonEncounters_)
            return dungeonEncounters_->cast_light(play, eye, alpha);
        return encounters.cast_light(play, eye, alpha);
    }

    void sync_encounters(birch::WorldPlay &play, const birch::WorldCalendar &calendar, bool dayNight) override {
        if (!play.ready())
            return;
        if (daytimeTraining_)
            daytimeTraining_->synchronize(play, calendar, dayNight);
        if (woodTroll_)
            woodTroll_->synchronize(play, calendar, dayNight);
    }

    Uint8 primary_mouse_button(const birch::app::WorldSettings &settings,
                               const birch_demo::DangerousItems *items,
                               std::size_t selectedSlot) const override {
        if (settings.cavernWarriorLeftHanded && disciplineActions_ && items &&
            disciplineActions_->discipline() == Discipline::melee &&
            items->slot_kind(selectedSlot) == birch_demo::DangerousItem::sword)
            return SDL_BUTTON_RIGHT;
        return SDL_BUTTON_LEFT;
    }

    bool on_panel_key(birch::WorldPlay &play, birch::app::PlayerPanel panel, SDL_Scancode key) override {
        if (panel == birch::app::PlayerPanel::bag && key == SDL_SCANCODE_G &&
            starterShield_ && starterShield_->owned(play)) {
            (void)starterShield_->toggle(play);
            return true;
        }
        return false;
    }

    bool on_secondary_mouse_down(birch::WorldPlay &play, const birch_demo::DangerousItems &items,
                                 std::size_t selectedSlot, birch::Vec3 aim,
                                 std::optional<birch::ItemUseRequest> &useHeld) override {
        using namespace birch;
        using namespace birch_demo;
        const auto kind = items.slot_kind(selectedSlot);
        if (auto request = items.request_for_slot(play, selectedSlot); request && kind) {
            const bool warrior = disciplineActions_ &&
                                 disciplineActions_->discipline() == Discipline::melee;
            if (*kind == DangerousItem::sword && starterShield_ && starterShield_->equipped(play)) {
                useHeld = starterShield_->request(play);
                return true;
            }
            if (*kind == DangerousItem::sword && warrior)
                return true; // Warrior has only the shield on this button.
            if (*kind == DangerousItem::wand || *kind == DangerousItem::sword) {
                request->action = WorldItemAction::secondary;
                request->aim = aim;
                useHeld = request;
                return true;
            }
            if (*kind == DangerousItem::bow)
                return true; // Aim is view-only; never starts or releases a cast.
        }
        return false;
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
        if (!paused && play.player_dead()) {
            if (play.request_player_respawn(play.definition().spawn())) {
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
            const auto grant = [&play](std::string_view id) {
                const auto handle = play.grant_world_item(id);
                if (!handle)
                    throw std::logic_error("Dungeon Test inventory could not be initialized");
                return *handle;
            };
            for (const auto &spec : birch_demo::dangerousItemSpecs) (void)grant(spec.id);
            for (const auto id : dungeonWeaponIds) (void)grant(id);
            for (const auto id : devAbilityIds) (void)grant(id);
            (void)play.set_equipped_world_item(EquipmentSlot::off_hand, grant(StarterShield::id));
            travel.arrivalSlot = birch_demo::firstDangerousItemSlot +
                static_cast<std::size_t>(starter_weapon(config_.discipline.value_or(Discipline::magic)));
        } else if (config_.openingStudy) {
            const auto torch = birch_demo::DangerousItem::torch;
            if (!play.grant_world_item(birch_demo::dangerous_item_spec(torch).id))
                throw std::logic_error("Opening preview torch could not be granted");
            travel.arrivalSlot = birch_demo::firstDangerousItemSlot + static_cast<std::size_t>(torch);
        } else if (travel.seedPlayKit) {
            travel.arrivalSlot = grant_starter_weapon(
                play, config_.discipline.value_or(Discipline::magic));
        }
    }

    void on_frame_before_sim(birch::WorldPlay &) override {
        if (disciplineActions_)
            disciplineActions_->reset_on_death();
    }

    bool run_dev_item_tick(birch::WorldPlay &play) override {
        if (devItem_ && play.owns_world_item(devItem_->item)) {
            const auto held = play.equipped_world_item();
            (void)play.set_equipped_world_item(devItem_->item);
            play.tick({}, {}, std::exchange(devItem_, std::nullopt));
            (void)play.set_equipped_world_item(held);
            return true;
        }
        if (dungeonRuntime_)
            dungeonRuntime_->step();
        if (descentRuntime_)
            descentRuntime_->step();
        return false;
    }

    void on_pre_world_tick(birch::WorldPlay &play, std::optional<birch::ItemUseRequest> &itemRequest) override {
        using namespace birch;
        using namespace birch_demo;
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
        if (dungeonEncounters_)
            dungeonEncounters_->step(play, frozen);
        if (daytimeTraining_)
            daytimeTraining_->step(play);
        if (woodTroll_)
            woodTroll_->step(play);
        (void)sync_level_health(play, content.health);
    }

    void on_post_tick_recover() override {
        if (disciplineActions_)
            disciplineActions_->recover_points();
    }

    bool step_overworld_encounters() const noexcept override { return !dungeonEncounters_.has_value(); }

    void on_audio_update(const birch::WorldPlay &play, const birch::AudioLevels &sound,
                         double elapsed) override {
        if (config_.soundtrack && play.ready())
            config_.soundtrack->update(play.position(), config_.dungeon, sound, elapsed);
    }

    float update_aim_fov(const birch::WorldPlay &play, const birch_demo::DangerousItems *items,
                         std::size_t selectedSlot, bool playing, bool paused,
                         bool barPointer, bool consoleOpen, birch::app::PlayerPanel panel,
                         bool relativeMouse, bool rightMouseDown,
                         double animationSeconds, float baseFov) override {
        const bool aimBow = playing && !paused && !barPointer && !consoleOpen && !play.player_dead() &&
            panel == birch::app::PlayerPanel::closed && disciplineActions_ && items &&
            disciplineActions_->discipline() == Discipline::ranged &&
            items->slot_kind(selectedSlot) == birch_demo::DangerousItem::bow &&
            items->request_for_slot(play, selectedSlot).has_value() &&
            relativeMouse && rightMouseDown;
        if (paused)
            rangerAim_.reset();
        rangerAim_.retarget(aimBow);
        rangerAim_.advance(animationSeconds);
        return std::lerp(baseFov, baseFov * .68F, rangerAim_.phase());
    }

    float update_sword_glow(double animationSeconds) override {
        if (disciplineActions_) {
            powerStrikeBlade_.retarget(disciplineActions_->sword_damage_scale() > 1.F);
            powerStrikeBlade_.advance(animationSeconds);
            return powerStrikeBlade_.phase();
        }
        return 0.F;
    }

    void draw_offhand_held(birch::DrawList &foreground, const birch::WorldPlay &play,
                           const std::optional<birch_demo::DangerousHeldPose> &dangerHeld,
                           float width, float height, bool playing, bool barPointer,
                           double animationSeconds) override {
        if (starterShield_) {
            shieldLift_.retarget(starterShield_->raised(play));
            shieldLift_.advance(animationSeconds);
            if (dangerHeld && dangerHeld->kind == birch_demo::DangerousItem::sword &&
                starterShield_->equipped(play) && playing && !barPointer)
                draw_held_shield(foreground, width, height, shieldLift_.phase());
        }
    }

    bool draw_figure_override(birch::DrawList &target, const birch::WorldFigure &figure) override {
        if (birch::app::draw_cavern_threshold(target, figure))
            return true;
        if (dungeonRuntime_ && (figure.name == "Sluice wheel" ||
                                figure.name == "Zipline grip" || figure.name == "Exit lift"))
            return true; // These props are drawn as physical mechanisms.
        if (descentRuntime_ && birch::app::draw_descent_prop(target, figure, *descentRuntime_))
            return true;
        if (dungeonRuntime_ && birch::app::draw_dungeon_chest(target, figure, *dungeonRuntime_))
            return true;
        if (draw_starter_mentor(target, figure) || draw_shield_pickup(target, figure))
            return true;
        return false;
    }

    void draw_world_fixtures(birch::DrawList &scene, birch::Vec3 eye) override {
        if (dungeonRuntime_)
            birch::app::draw_dungeon_fixtures(scene, *dungeonRuntime_, eye);
    }

    std::vector<birch_demo::DangerousPart> sample_encounters(
        const birch::WorldPlay &play, const birch_demo::DangerousEncounters &encounters,
        float alpha) const override {
        auto opaque = dungeonEncounters_ ? dungeonEncounters_->sample(play, alpha)
                                         : encounters.sample(play, alpha);
        if (daytimeTraining_)
            daytimeTraining_->sample(play, alpha, opaque);
        if (woodTroll_)
            woodTroll_->sample(play, alpha, opaque);
        return opaque;
    }

    void draw_encounter_fx(birch::DrawList &behindTransparent, const birch::WorldPlay &play,
                           float alpha) const override {
        if (dungeonEncounters_)
            dungeonEncounters_->draw_attack_fx(behindTransparent, play, alpha);
    }

    void draw_post_projectiles(birch::DrawList &scene, birch::DrawList &behindTransparent,
                               const birch::WorldPlay &play, birch::Vec3 eye, float alpha, bool playing,
                               std::optional<birch::PointLight> &projectileLight) override {
        using namespace birch;
        if (!playing)
            return;
        const float timeSec = (static_cast<float>(play.time()) + alpha) * kWorldFixedStep;
        if (dungeonRuntime_)
            draw_dungeon_air(behindTransparent, eye, timeSec, dungeonRuntime_->drain_phase());
        if (descentRuntime_)
            app::draw_descent_landmarks(scene, behindTransparent, eye, timeSec, *descentRuntime_);
        if (config_.openingStudy || config_.cavernDescent)
            opening::draw_landmarks(scene, behindTransparent, eye, timeSec, play.terrain(),
                                    play.definition().liquid_source()->material);
        const auto impactLight = wandImpacts_.draw(scene, behindTransparent, eye, play.time(), alpha);
        if (impactLight && !projectileLight)
            projectileLight = impactLight;
        if (disciplineActions_) {
            const auto wardLight = draw_flux_ward(behindTransparent, play.position(),
                                                  disciplineActions_->ward_pulse(alpha));
            if (!projectileLight)
                projectileLight = wardLight;
        }
    }

    void draw_hud_pre_panels(birch::DrawList &ui, const birch::WorldPlay &play, float width, float height,
                             birch::Vec3 eye, birch::Vec3 aim, bool playing, bool paused) override {
        if (play.ready() && playing && !paused) {
            combatHitPolicy_.incoming_hit().draw(ui, width, height, eye, aim, play.time());
            damageCaptured_ = config_.captureDamage &&
                              combatHitPolicy_.incoming_hit().opacity(play.time()) > .65F;
        }
    }

    void draw_bag_overlays(birch::DrawList &ui, const birch::WorldPlay &play,
                           float width, float height) const override {
        using namespace birch;
        if (config_.dungeonTest) {
            const auto oldStyle = ui.text_style;
            ui.text_style = DrawList::TextStyle::modern;
            constexpr std::array slots{"Shift+1  Flaming Arrow Kit", "Shift+2  Flux Ward Kit",
                                       "Shift+3  Keen Strike Kit"};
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
        if (play.ready() && play.player_dead() && !paused) {
            const std::string label = "R to return to spawn";
            const float w = ui.text_width(label, 1.65F) + 20.F;
            birch::app::hud_card(ui, width * .5F - 74.F, height * .36F, w, 28.F);
            ui.text(width * .5F - 74.F + 10.F, height * .36F + 6.F, label, 1.65F,
                    birch::ui::ui_neutral(.94F, 1.F));
        }
    }

    void draw_ability_badge(birch::DrawList &ui, const birch::ui::Viewport &viewport,
                            const birch::ui::ActionBar &actionBar, float actionBarBottom,
                            const birch::WorldPlay &play, bool diagnostics, bool,
                            const std::optional<birch::Vec3> &pointer) const override {
        if (!disciplineActions_ || diagnostics || play.player_dead())
            return;
        const auto discipline = disciplineActions_->discipline();
        const auto icon = discipline == Discipline::magic ? birch::ui::UiIcon::shield
                        : discipline == Discipline::ranged ? birch::ui::UiIcon::flame
                                                           : birch::ui::UiIcon::sword;
        const auto resource = disciplineActions_->resource();
        birch::ui::AbilityBadge{}.draw(
            ui, viewport, birch::ui::AbilityBadge::beside_action_bar(viewport, actionBar, actionBarBottom),
            {icon, "(R)", disciplineActions_->ability_name(), disciplineActions_->ability_detail(),
             disciplineActions_->armed(), disciplineActions_->cooldown_fraction(),
             !resource || resource->current < disciplineActions_->spec().cost},
            pointer);
    }

    void populate_player_vitals(std::array<birch::ui::TimedStatusView, 3> &activeStatuses,
                                std::optional<birch::app::ResourceMeter> &resourceMeter) const override {
        if (!disciplineActions_)
            return;
        activeStatuses = disciplineActions_->timers();
        if (const auto resource = disciplineActions_->resource())
            resourceMeter = birch::app::ResourceMeter{disciplineActions_->spec().resourceName, *resource,
                                                      disciplineActions_->spec().resourceInk};
    }

    void draw_held_item_panel(birch::DrawList &ui, const birch::WorldPlay &play,
                              const birch_demo::DangerousItems &items,
                              std::size_t selectedSlot, float width, float height,
                              std::optional<float> minimapBottom) const override {
        const auto swordDamageScale = disciplineActions_ ? disciplineActions_->sword_damage_scale() : 1.F;
        if (const auto stats = held_item_stats(play, items, selectedSlot, swordDamageScale))
            birch::ui::HeldItemPanel{}.draw(
                ui, {width, height},
                {14.F, minimapBottom ? *minimapBottom + 8.F : 80.F, 166.F, height - 98.F},
                stats->name, stats->view());
    }

    bool show_clouds() const noexcept override { return !config_.dungeon; }

    bool should_stop_for_capture(const birch::WorldPlay &play) override {
        if (!damageCaptured_)
            return false;
        std::cout << "Cavern incoming damage captured: " << combatHitPolicy_.incoming_hit().damage()
                  << " HP, player now " << play.health() << std::endl;
        return true;
    }

    void validate_capture_on_exit() const override {
        if (config_.captureDamage && !damageCaptured_)
            throw std::runtime_error("Damage-feedback preview did not observe a confirmed enemy hit");
    }

  private:
    CavernInstanceConfig config_;
    CombatHitPolicy combatHitPolicy_{};
    std::optional<DungeonEncounters> dungeonEncounters_;
    std::optional<TrainingGround> daytimeTraining_;
    std::optional<WoodTroll> woodTroll_;
    std::vector<birch::HitBox> overworldTargets_;
    std::optional<DisciplineActions> disciplineActions_;
    birch::AnimationPlayback powerStrikeBlade_{24.0};
    birch::AnimationPlayback shieldLift_{18.0};
    birch::AnimationPlayback rangerAim_{24.0};
    WandImpacts wandImpacts_{};
    std::optional<StarterShield> starterShield_;
    std::optional<DungeonInteractions> dungeonRuntime_;
    std::optional<descent::DescentInteractions> descentRuntime_;
    std::optional<birch::ItemUseRequest> devItem_;
    bool damageCaptured_{};
};

} // namespace dangerous_cavern
