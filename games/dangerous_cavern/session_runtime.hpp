#pragma once

#include "combat_policy.hpp"
#include "descent_runtime.hpp"
#include "descent_visual.hpp"
#include "ability_presentation.hpp"
#include "cavern_presentation.hpp"
#include "disciplines.hpp"
#include "dungeon_air.hpp"
#include "dungeon_encounter_visual.hpp"
#include "dungeon_interactions.hpp"
#include "dungeon_items.hpp"
#include "dungeon_visual.hpp"
#include "encounter_audio.hpp"
#include "entity_hud.hpp"
#include "flux_ward_visual.hpp"
#include "held_item_stats.hpp"
#include "launch.hpp"
#include "opening_study_visual.hpp"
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
                presentation_.observe_wand_contact(hit, dir, color, tick);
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
                descentRuntime_.emplace(play, encounters, seed,
                    [travel](EntityHandle) { travel->travelRequested = true; },
                    birch_demo::EncounterPlayers{}, [avoided](EntityHandle) { avoided(); });
            } else {
                dungeonEncounters_.emplace(play, encounters, avoided);
                dungeonRuntime_.emplace(play, *dungeonEncounters_, seed,
                                        [travel] { travel->travelRequested = true; });
            }
        } else if (travel && !config_.openingStudy) {
            descent::install_cavern_entrance(play, [&play,travel](EntityHandle actor) {
                if (actor == play.player_handle())
                    travel->travelRequested = true;
            });
        }
        combatHitPolicy_.bind_targets({&encounters,
                                       descentRuntime_ ? &descentRuntime_->encounters() :
                                           dungeonEncounters_ ? &*dungeonEncounters_ : nullptr,
                                       daytimeTraining_ ? &*daytimeTraining_ : nullptr,
                                       woodTroll_ ? &*woodTroll_ : nullptr});
    }

    std::span<const birch::HitBox> hit_boxes(const birch::WorldPlay &play,
                                             const birch_demo::DangerousEncounters &encounters) override {
        if (const auto *dungeon = dungeon_encounters())
            return dungeon->hit_boxes(play);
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
        if (const auto *dungeon = dungeon_encounters())
            return dungeon->name(handle);
        if (daytimeTraining_ && daytimeTraining_->owns(handle))
            return daytimeTraining_->name;
        if (woodTroll_ && woodTroll_->owns(handle))
            return WoodTroll::name;
        return encounters.name(handle);
    }

    std::optional<birch::PointLight> encounter_light(const birch::WorldPlay &play,
                                                     const birch_demo::DangerousEncounters &encounters,
                                                     birch::Vec3 eye, float alpha) const override {
        if (const auto *dungeon = dungeon_encounters())
            return dungeon->cast_light(play, eye, alpha);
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
            descentRuntime_->pre_tick();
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
        if (descentRuntime_)
            descentRuntime_->post_tick();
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

    bool step_overworld_encounters() const noexcept override { return !dungeon_encounters(); }

    void on_audio_update(const birch::WorldPlay &play, const birch::AudioLevels &sound,
                         double elapsed) override {
        presentation_.on_audio_update(cavern_view(&play), sound, elapsed);
    }

    float update_aim_fov(const birch::WorldPlay &play, const birch_demo::DangerousItems *items,
                         std::size_t selectedSlot, bool playing, bool paused,
                         bool barPointer, bool consoleOpen, birch::app::PlayerPanel panel,
                         bool relativeMouse, bool rightMouseDown,
                         double animationSeconds, float baseFov) override {
        return presentation_.update_aim_fov(cavern_view(&play, items, selectedSlot), playing, paused, barPointer,
                                            consoleOpen, panel, relativeMouse, rightMouseDown, animationSeconds,
                                            baseFov);
    }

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
        if (birch::app::draw_cavern_threshold(target, figure))
            return true;
        if (dungeonRuntime_ && (figure.name == "Sluice wheel" ||
                                figure.name == "Zipline grip" || figure.name == "Exit lift"))
            return true; // These props are drawn as physical mechanisms.
        if (descentRuntime_ && birch::app::draw_descent_prop(target, figure, descentRuntime_->interactions()))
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
        const auto *dungeon = dungeon_encounters();
        auto opaque = dungeon ? dungeon->sample(play, alpha)
                                         : encounters.sample(play, alpha);
        if (daytimeTraining_)
            daytimeTraining_->sample(play, alpha, opaque);
        if (woodTroll_)
            woodTroll_->sample(play, alpha, opaque);
        return opaque;
    }

    void draw_encounter_fx(birch::DrawList &behindTransparent, const birch::WorldPlay &play,
                           float alpha) const override {
        if (const auto *dungeon = dungeon_encounters())
            dungeon->draw_attack_fx(behindTransparent, play, alpha);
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
            app::draw_descent_landmarks(scene, behindTransparent, eye, timeSec, descentRuntime_->interactions());
        if (config_.openingStudy || config_.cavernDescent)
            opening::draw_landmarks(scene, behindTransparent, eye, timeSec, play.terrain(),
                                    play.definition().liquid_source()->material);
        // alpha is the fraction of the next fixed tick that has elapsed; it rides
        // in the view's tick clock so effects advance between simulation ticks.
        presentation_.draw_effects(cavern_view(&play, nullptr, 0, alpha), scene, behindTransparent, eye,
                                   projectileLight);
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
        presentation_.draw_death_overlay(cavern_view(&play), ui, width, height, paused);
    }

    void draw_ability_badge(birch::DrawList &ui, const birch::ui::Viewport &viewport,
                            const birch::ui::ActionBar &actionBar, float actionBarBottom,
                            const birch::WorldPlay &play, bool diagnostics, bool,
                            const std::optional<birch::Vec3> &pointer) const override {
        presentation_.draw_ability_badge(cavern_view(&play), ui, viewport, actionBar, actionBarBottom,
                                         diagnostics, pointer);
    }

    void populate_player_vitals(std::array<birch::ui::TimedStatusView, 3> &activeStatuses,
                                std::optional<birch::app::ResourceMeter> &resourceMeter) const override {
        presentation_.populate_player_vitals(cavern_view(nullptr), activeStatuses, resourceMeter);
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

    bool show_clouds() const noexcept override { return presentation_.show_clouds(); }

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
    [[nodiscard]] const DungeonEncounters *dungeon_encounters() const noexcept {
        if (descentRuntime_)
            return &descentRuntime_->encounters();
        return dungeonEncounters_ ? &*dungeonEncounters_ : nullptr;
    }

    // What the live game tells the shared presentation. Co-op builds the same
    // CavernView from the host's snapshot. 'play' is null where a hook has no
    // world; those hooks read only fields that need none.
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
        };
    }

    CavernInstanceConfig config_;
    CavernPresentation presentation_{config_.dungeon, config_.soundtrack};
    CombatHitPolicy combatHitPolicy_{};
    std::optional<DungeonEncounters> dungeonEncounters_;
    std::optional<TrainingGround> daytimeTraining_;
    std::optional<WoodTroll> woodTroll_;
    std::vector<birch::HitBox> overworldTargets_;
    std::optional<DisciplineActions> disciplineActions_;
    std::optional<StarterShield> starterShield_;
    std::optional<DungeonInteractions> dungeonRuntime_;
    std::optional<descent::DescentRuntime> descentRuntime_;
    std::optional<birch::ItemUseRequest> devItem_;
    bool damageCaptured_{};
};

} // namespace dangerous_cavern
