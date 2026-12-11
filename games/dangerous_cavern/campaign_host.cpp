#include "campaign_host.hpp"

#include "campaign_protocol.hpp"
#include "combat_policy.hpp"
#include "descent_runtime.hpp"
#include "disciplines.hpp"
#include "dungeon_items.hpp"
#include "level_combat.hpp"
#include "opening_study.hpp"
#include "secondary_action.hpp"
#include "shield.hpp"
#include "starter_house.hpp"
#include "birch/net_loopback.hpp"
#include "birch/script.hpp"

#include <algorithm>
#include <array>
#include <deque>
#include <limits>
#include <map>
#include <random>
#include <stdexcept>

namespace dangerous_cavern::campaign {
namespace {

using namespace birch;
using namespace birch::net;
using birch_demo::DangerousItem;
using birch_demo::DangerousItems;

constexpr VisitId initialVisit{static_cast<std::uint64_t>(Area::brook), 1};
constexpr GrowthTick motionTimeout = kWorldTicksPerSecond / 4;
// Movement is input-driven: each client InputFrame is one motor step, applied
// in order exactly as the client predicted it. The budget refills one step per
// tick, so a client can catch up after jitter but never outrun real time.
constexpr std::uint32_t inputBurst = 6;
// About 200 ms. Anything older is dropped; the client then corrects.
constexpr std::size_t maxQueuedInputs = 24;
constexpr GrowthTick travelTimeout = 15 * kWorldTicksPerSecond;
// Clients render remote actors between buffered poses. At 60 Hz the buffer
// can stay short (tens of ms) instead of the ~100 ms 20 Hz would need.
constexpr GrowthTick poseInterval = kWorldTicksPerSecond / 60;
constexpr Aim brookAim{starterYaw, starterPitch};
constexpr Aim descentAim{1.51F, 0.F};
static_assert(birch_demo::dangerousItemSpecs.size() == wire::heldKindCount);

[[nodiscard]] std::uint32_t wire_ticks(GrowthTick ticks, std::uint32_t limit) noexcept {
    return static_cast<std::uint32_t>(std::min<GrowthTick>(ticks, limit));
}

ColumnRuntimeConfig terrain_config() {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    // Use the solo low CPU ceiling for authored terrain. Collision-only
    // windows can overlap or separate across the two participants.
    cfg.resident_bytes = 640U * 1024U * 1024U;
    return cfg;
}

SchedulerConfig scheduler_config() {
    SchedulerConfig cfg;
    cfg.maxSessions = maxParty;
    cfg.independentVisits = true;
    return cfg;
}

PlayerContent load_content(const std::filesystem::path &assets) {
    auto content = load_player_content(assets / "engine/assets/world_items.lua");
    content.experience = experienceRange;
    return content;
}

std::uint64_t entity_id(EntityHandle entity) {
    return (static_cast<std::uint64_t>(entity.generation) << 32U) | entity.index;
}

// A wand bolt contact, kept briefly so every player's client can show it.
struct ImpactRecord {
    GrowthTick tick{};
    Vec3 point{}, incoming{};
    Color tint{};
};

struct Zone {
    WorldPlay world;
    birch_demo::DangerousEncounters shades;
    DisciplineActions::ActorRules disciplineRules;
    CombatHitPolicy hits;
    std::optional<descent::DescentRuntime> descent;
    std::optional<TrainingGround> training;
    std::optional<WoodTroll> troll;
    std::optional<StarterShield> shield;
    std::optional<DangerousItems> items;
    std::map<EntityHandle, DisciplineActions> disciplines;
    std::vector<HitBox> boxes;
    std::vector<ImpactRecord> impacts;
    std::vector<EntityHandle> active;
    WorldClock clock;
    Session::NightActors night;

    Zone(WorldDefinition definition, const PlayerContent &content, WorldBounds bounds, bool underground,
         std::shared_ptr<ShieldRollStream> shieldRolls)
        : world(std::move(definition), nullptr, terrain_config(), content, bounds, groundSlide),
          shades(world, std::span<const Vec3>{}), disciplineRules(world) {
        if (!underground) {
            training.emplace();
            troll.emplace();
        }
        hits.attach(world, true, [this](EntityHandle actor) { return disciplines.contains(actor); });
        shield.emplace(world, !underground, discipline_spec(Discipline::melee).resource, std::move(shieldRolls),
                       [this](EntityHandle actor) { return disciplines.contains(actor); });
        DangerousItems::ActorCombat actorCombat{
            .active = [this](EntityHandle actor) { return disciplines.contains(actor); },
            .modifyAttack = [this](EntityHandle actor, DangerousItem weapon) {
                return scale_weapon_attack(world, actor, weapon, disciplines.at(actor).next_attack(weapon));
            }};
        const auto positions = starter_item_positions();
        items.emplace(world, positions, [this] { return hit_boxes(); },
                      DangerousItems::ModifyAttack{}, true, dungeonWeaponVariants, false,
                      [this](const PointHit &hit, Vec3 incoming, Color tint, GrowthTick tick) {
                          // The same contact rule the solo game's WandImpacts applies.
                          if ((hit.status != HitStatus::target && hit.status != HitStatus::blocked) || !finite(hit.point))
                              return;
                          impacts.push_back({tick, hit.point, incoming, tint});
                      },
                      DisciplineActions::wand_cast_policy_for_actors(),
                      std::move(actorCombat));
        if (!underground) place_starter_supplies(world, positions);
    }

    std::span<const HitBox> hit_boxes() {
        if (descent) return descent->encounters().hit_boxes(world);
        const auto shadeBoxes = shades.hit_boxes(world);
        boxes.assign(shadeBoxes.begin(), shadeBoxes.end());
        if (const auto box = training->hit_box(world)) boxes.push_back(*box);
        if (const auto box = troll->hit_box(world)) boxes.push_back(*box);
        return boxes;
    }

    void bind_targets() {
        hits.bind_targets({&shades, descent ? &descent->encounters() : nullptr,
                           training ? &*training : nullptr, troll ? &*troll : nullptr});
    }

    void forget_actor(EntityHandle actor) {
        items->retire_actor(actor);
        shield->retire_actor(actor);
        disciplines.erase(actor);
    }

    void avoided(EntityHandle actor) {
        if (const auto found = disciplines.find(actor); found != disciplines.end())
            found->second.on_attack_avoided();
    }

    void step() {
        if (descent) {
            descent->pre_tick();
        } else {
            const auto time = clock.calendar(world.time());
            night.sync(world, shades, time, true);
            training->synchronize(world, time, true);
            troll->synchronize(world, time, true);
        }
        world.tick({});
        std::erase_if(impacts, [&](const ImpactRecord &impact) {
            return world.time() - impact.tick > wire::maxImpactAgeTicks;
        });
        if (descent) {
            descent->post_tick();
        } else {
            shades.step(world);
            training->step(world);
            troll->step(world);
        }
        for (auto &[actor, actions] : disciplines) {
            actions.reset_on_death();
            actions.recover_points();
        }
    }
};

struct Guest {
    std::uint64_t id{};
    std::string name;
    Area area{Area::brook};
    std::optional<EntityHandle> body;
    Discipline discipline{Discipline::magic};
    std::size_t selectedSlot{};
    Motion motion{brookAim};
    std::deque<InputFrame> inputs;
    std::uint32_t queuedInput{}, appliedInput{};
    std::uint32_t inputBudget{inputBurst};
    GrowthTick moveTick{};
    std::uint64_t generation{1};
    bool connected{true};
    bool motionLive{};
    bool jump{};
    bool slide{};
    bool respawnRequested{};
    std::optional<Vec3> returnPosition;
    Aim returnAim{brookAim};
    std::optional<GrowthTick> travelRequested;
    GrowthTick lastHitTick{}, lastHurtTick{};
    Vec3 lastHitPoint{};
    float lastHitDamage{}, lastHurtDamage{};
    bool hitCritical{};
};

} // namespace

struct LocalHost::Impl {
    PlayerContent content;
    std::shared_ptr<ShieldRollStream> shieldRolls{std::make_shared<ShieldRollStream>()};
    Zone brook;
    Zone cavern;
    SessionScheduler scheduler{initialVisit, scheduler_config()};
    std::map<SessionId, Guest> guests;
    std::uint64_t nextActor{1};
    std::uint64_t nextVisit{initialVisit.incarnation + 1};
    SessionLoopbackServer server;

    Impl(const std::filesystem::path &packs, const std::filesystem::path &assets)
        : content(load_content(assets)),
          brook(load(packs / packName), content, playable_bounds(), false, shieldRolls),
          cavern(WorldDefinition{opening::scene(true)}, content, opening::bounds, true, shieldRolls),
          server(scheduler,
                 [this](auto proof, const auto &name) { return admit(proof, name); },
                 [this](auto session) { return snapshot(session); },
                 [this](auto session, auto seq, auto data) { receive_motion(session, seq, data); }) {
        using Roster = EncounterParticipants::Roster;
        Roster brookRoster = [this] { return std::span<const EntityHandle>{brook.active}; };
        auto brookAvoided = [this](EntityHandle actor) { brook.avoided(actor); };
        brook.shades.set_player_targets(brookRoster, brookAvoided);
        brook.shades.set_action_inhibited(frozen);
        brook.training->set_player_targets(brookRoster, brookAvoided);
        brook.troll->set_player_targets(std::move(brookRoster), std::move(brookAvoided));
        const auto enter = [this](EntityHandle actor) { request_travel(Area::brook, actor); };
        descent::install_cavern_entrance(brook.world, enter);
        const auto seed = (std::uint64_t{std::random_device{}()} << 32U) ^ std::random_device{}();
        cavern.descent.emplace(
            cavern.world, cavern.shades, seed,
            [this](EntityHandle actor) { request_travel(Area::descent, actor); },
            [this] { return std::span<const EntityHandle>{cavern.active}; },
            [this](EntityHandle actor) { cavern.avoided(actor); });
        brook.bind_targets();
        cavern.bind_targets();
        bind_hit_feedback(brook, Area::brook);
        bind_hit_feedback(cavern, Area::descent);
        if (!scheduler.register_command<Intent>(actionCommand, ProjectionAudience::owner_private, decode_intent,
                [this](const auto &ctx, const auto &intent) { return command(ctx, intent); }))
            throw std::logic_error("Could not install campaign commands");
    }

    Zone &zone(Area area) { return area == Area::brook ? brook : cavern; }
    bool ready() const noexcept { return brook.world.ready() && cavern.world.ready(); }

    void bind_hit_feedback(Zone &local, Area area) {
        local.world.on_hit_confirmed([this, area, &local](const EntityRegistry &entities,
                const EntityHitConfirmed &event, GameplayRules::Commands &) {
            if (event.attribute != Attribute::health || event.appliedDelta >= 0.F)
                return;
            const auto tick = std::max<GrowthTick>(1, scheduler.simulation_tick());
            const auto *target = entities.get(event.target);
            for (auto &[_, guest] : guests) {
                if (guest.area != area || !guest.body) continue;
                if (*guest.body == event.actor && target && local.hits.is_eligible_target(event.target)) {
                    guest.lastHitTick = tick;
                    guest.lastHitPoint = target->position + Vec3{0.F, 1.F, 0.F};
                    guest.lastHitDamage = -event.appliedDelta;
                    guest.hitCritical = event.proc == HitProc::critical;
                }
                if (*guest.body == event.target && event.actor != event.target) {
                    guest.lastHurtTick = tick;
                    guest.lastHurtDamage = -event.appliedDelta;
                }
            }
        });
    }

    AdmitOutcome admit(std::uint64_t proof, const std::string &name) {
        if (!ready()) return {AdmitStatus::rejected_session_full};
        auto result = scheduler.admit_guest(proof, name, nextActor, initialVisit);
        if (result.grant)
            guests.try_emplace(result.grant->session, Guest{nextActor++, result.grant->displayName});
        return result;
    }

    Vec3 brook_spawn(const Guest &guest) const {
        // The second guest starts in the same hearth aisle with clear space
        // between motors. These are the authored exit waypoints.
        return guest.id % 2 ? brook.world.definition().spawn() : starter_exit_waypoints().front();
    }

    std::optional<EntityHandle> prepare_actor(Zone &destination, Vec3 feet, Discipline discipline) {
        const auto cell = [](float position) {
            return static_cast<std::int64_t>(std::floor(position / kWorldVoxelSize));
        };
        if (!destination.world.ready() ||
            !destination.world.terrain().ready_around({cell(feet.x), cell(feet.y), cell(feet.z)}))
            return {};
        const auto actor = destination.world.spawn_mortal_entity(feet, discipline_health(content.health, discipline));
        if (!actor) return {};
        if (!destination.world.attach_actor_experience(*actor, experienceRange) ||
            !destination.world.step_actor_motor(*actor, {})) {
            (void)destination.world.despawn_game_actor(*actor);
            return {};
        }
        destination.disciplines.try_emplace(*actor, destination.world, *actor, discipline, destination.disciplineRules);
        return actor;
    }

    bool choose_discipline(Guest &guest, Discipline discipline) {
        const auto actor = prepare_actor(brook, brook_spawn(guest), discipline);
        if (!actor) return false;
        try {
            const auto slot = grant_starter_weapon(brook.world, *actor, discipline);
            const auto weapon = brook.items->request_for_slot(brook.world, *actor, slot);
            if (!weapon || !brook.world.set_equipped_world_item(*actor, EquipmentSlot::main_hand, weapon->item))
                throw std::logic_error("Could not equip the campaign starter weapon");
            guest.selectedSlot = slot;
        } catch (...) {
            brook.forget_actor(*actor);
            (void)brook.world.despawn_game_actor(*actor);
            throw;
        }
        guest.body = actor;
        guest.discipline = discipline;
        return true;
    }

    void stop_input(Guest &guest) {
        guest.motion = Motion{guest.motion.aim};
        guest.inputs.clear();
        guest.motionLive = false;
        guest.jump = guest.slide = false;
        if (guest.body) zone(guest.area).world.cancel_item_release(*guest.body);
    }

    void update_controller(Guest &guest, bool connected, std::uint64_t generation) {
        if (guest.connected != connected || guest.generation != generation) {
            stop_input(guest);
            if (guest.body) zone(guest.area).world.cancel_item_cast(*guest.body);
            // A new controller numbers its input from one again.
            guest.queuedInput = guest.appliedInput = 0;
            guest.inputBudget = inputBurst;
            guest.travelRequested.reset();
            guest.respawnRequested = false;
        }
        guest.connected = connected;
        guest.generation = generation;
    }

    void receive_motion(SessionId session, std::uint32_t sequence, std::span<const std::byte> payload) {
        const auto frames = decode_inputs(payload);
        const auto found = guests.find(session);
        const auto generation = scheduler.session_control_generation(session);
        if (!frames || frames->back().sequence != sequence || found == guests.end() || !generation) return;
        auto &guest = found->second;
        update_controller(guest, true, *generation);
        // A batch can overlap one already received (the client resends nothing, but
        // the transport can reorder); each frame is applied at most once, in order.
        for (const auto &frame : *frames) {
            if (frame.sequence <= guest.queuedInput) continue;
            guest.queuedInput = frame.sequence;
            if (!guest.body || guest.travelRequested) {
                // Not applied. Acknowledge it so the client corrects to the
                // unmoved authoritative pose instead of replaying it forever.
                guest.appliedInput = frame.sequence;
                continue;
            }
            guest.inputs.push_back(frame);
        }
        while (guest.inputs.size() > maxQueuedInputs) guest.inputs.pop_front();
        guest.moveTick = scheduler.simulation_tick();
        guest.motionLive = true;
    }

    GameCommandOutcome command(const GameCommandContext &ctx, const Intent &intent) {
        auto &guest = guests.at(ctx.session);
        update_controller(guest, true, ctx.controlGeneration);
        using enum CommandStatus;
        if (intent.action == Action::choose_discipline) {
            if (guest.body) return {rejected_actor_ineligible};
            const auto accepted = choose_discipline(guest, static_cast<Discipline>(intent.slot));
            return {accepted ? committed : rejected_world_not_ready};
        }
        if (!guest.body || guest.travelRequested) return {rejected_actor_ineligible};
        auto &local = zone(guest.area);
        auto &world = local.world;
        const auto actor = *guest.body;
        if (world.entity_dead(actor)) {
            if (intent.action != Action::ability) return {rejected_actor_ineligible};
            stop_input(guest);
            guest.respawnRequested = true;
            return {committed};
        }
        guest.motion.aim = intent.aim;
        const auto direction = intent.aim.forward();
        switch (intent.action) {
        case Action::interact:
            return {world.interact(actor, direction) ? committed : rejected_target_missing};
        case Action::attack:
        case Action::release: {
            const auto item = world.equipped_world_item(actor, EquipmentSlot::main_hand);
            if (!item) return {rejected_target_missing};
            const auto phase = intent.action == Action::release ? ItemInputPhase::release : ItemInputPhase::press;
            const ItemUseRequest request{*item, direction, WorldItemAction::primary, phase};
            local.items->set_sword_aim(actor, direction);
            return {world.use_world_item(actor, request) ? committed : rejected_actor_ineligible};
        }
        case Action::secondary: {
            const auto next = secondary_action(world, actor, *local.items, &*local.shield, guest.selectedSlot,
                                               guest.discipline, direction);
            if (!next.item) return {rejected_actor_ineligible};
            local.items->set_sword_aim(actor, direction);
            return {world.use_world_item(actor, *next.item) ? committed : rejected_actor_ineligible};
        }
        case Action::toggle_shield:
            return {local.shield->toggle(world, actor) ? committed : rejected_target_missing};
        case Action::select_slot: {
            const auto request = local.items->request_for_slot(world, actor, intent.slot);
            if (!request) return {rejected_target_missing};
            if (!world.set_equipped_world_item(actor, EquipmentSlot::main_hand, request->item))
                return {rejected_actor_ineligible};
            guest.selectedSlot = intent.slot;
            return {committed};
        }
        case Action::ability:
            return {world.use_ability(local.disciplines.at(actor).request()) ? committed : rejected_actor_ineligible};
        case Action::jump: guest.jump = true; return {committed};
        case Action::slide: guest.slide = true; return {committed};
        case Action::cancel:
            // Focus loss cancels a held draw; the input stream itself continues
            // with neutral frames, so the queue is kept.
            world.cancel_item_release(actor);
            return {committed};
        case Action::choose_discipline: break;
        }
        return {rejected_invalid_payload};
    }

    void request_travel(Area from, EntityHandle actor) {
        const auto match = std::ranges::find_if(guests, [&](const auto &item) {
            const auto &guest = item.second;
            return guest.connected && guest.area == from && guest.body == actor;
        });
        if (match == guests.end()) return;
        auto &guest = match->second;
        if (guest.travelRequested) return;
        auto &world = zone(from).world;
        if (world.entity_dead(actor) || world.mounted_on(actor)) return;
        stop_input(guest);
        world.cancel_item_cast(actor);
        guest.travelRequested = scheduler.simulation_tick();
    }

    Vec3 arrival(const Guest &guest) const {
        if (guest.area == Area::descent) return guest.returnPosition.value_or(brook_spawn(guest));
        // Advance the second guest along the flat entrance aisle by one cell.
        return opening::spawn + Vec3{guest.id % 2 ? 0.F : kWorldVoxelSize, 0.F, 0.F};
    }

    void travel(SessionId session, Guest &guest, GrowthTick tick) {
        if (!guest.travelRequested || !guest.body) return;
        auto &source = zone(guest.area);
        if (source.world.entity_dead(*guest.body) || tick - *guest.travelRequested > travelTimeout) {
            guest.travelRequested.reset();
            return;
        }
        const auto next = guest.area == Area::brook ? Area::descent : Area::brook;
        auto &destination = zone(next);
        const auto target = prepare_actor(destination, arrival(guest), guest.discipline);
        if (!target) return; // Streaming is advanced by the regular owner loop.

        const auto previous = *guest.body;
        const auto fromFeet = source.world.entities().get(previous)->position;
        const auto moved = source.world.transfer_actor_to(previous, destination.world, *target);
        if (moved != PlayerTransferResult::success) {
            destination.forget_actor(*target);
            (void)destination.world.despawn_game_actor(*target);
            guest.travelRequested.reset();
            return;
        }
        source.disciplines.at(previous).transfer_armed_to(destination.disciplines.at(*target));
        source.forget_actor(previous);
        if (guest.area == Area::brook) {
            guest.returnPosition = fromFeet;
            guest.returnAim = guest.motion.aim;
        }
        guest.area = next;
        guest.body = target;
        guest.motion = Motion{next == Area::descent ? descentAim : guest.returnAim};
        guest.travelRequested.reset();
        guest.lastHitTick = guest.lastHurtTick = 0;
        guest.lastHitDamage = guest.lastHurtDamage = 0.F;
        (void)scheduler.set_session_visit(session, {static_cast<std::uint64_t>(next), nextVisit++});
    }

    void simulate(GrowthTick tick) {
        brook.active.clear();
        cavern.active.clear();
        std::array<std::vector<Vec3>, 2> observers;
        for (auto it = guests.begin(); it != guests.end();) {
            const auto session = it->first;
            auto &guest = it->second;
            const auto state = scheduler.session_lifecycle(session);
            auto &local = zone(guest.area);
            if (!state || *state == SessionLifecycle::detached) {
                if (guest.body) {
                    local.forget_actor(*guest.body);
                    (void)local.world.despawn_game_actor(*guest.body);
                }
                it = guests.erase(it);
                continue;
            }
            ++it;
            update_controller(guest, *state == SessionLifecycle::connected,
                              scheduler.session_control_generation(session).value_or(0));
            if (!guest.body) continue;
            const auto *entity = local.world.entities().get(*guest.body);
            if (!entity) continue;
            const auto index = guest.area == Area::brook ? 0U : 1U;
            observers[index].push_back(entity->position);
            if (guest.connected && !local.world.entity_dead(*guest.body))
                local.active.push_back(*guest.body);
            if (guest.travelRequested)
                observers[1U - index].push_back(arrival(guest));
            if (guest.respawnRequested)
                observers[index].push_back(local.world.definition().spawn());
        }
        brook.world.stream_actor_positions(observers[0]);
        cavern.world.stream_actor_positions(observers[1]);
        brook.world.pump();
        cavern.world.pump();
        for (auto &[_, guest] : guests) {
            if (!guest.body) continue;
            auto &local = zone(guest.area);
            if (guest.respawnRequested &&
                local.world.respawn_actor(*guest.body, local.world.definition().spawn())) {
                guest.respawnRequested = false;
                guest.motion = Motion{guest.area == Area::brook ? brookAim : descentAim};
                local.active.push_back(*guest.body);
            }
            if (guest.motionLive && tick > guest.moveTick + motionTimeout) stop_input(guest);
            // One step of budget per host tick. It caps catch-up after a late packet so
            // a client can never move faster than real time by batching input.
            guest.inputBudget = std::min(guest.inputBudget + 1U, inputBurst);
            bool stepped = false;
            while (!guest.inputs.empty() && guest.inputBudget > 0) {
                const auto frame = guest.inputs.front();
                guest.inputs.pop_front();
                --guest.inputBudget;
                guest.motion = frame.motion();
                auto input = motor_input(frame);
                // Older jump/slide commands still land on the next step.
                input.jump_pressed = input.jump_pressed || std::exchange(guest.jump, false);
                input.slide_pressed = input.slide_pressed || std::exchange(guest.slide, false);
                local.items->set_sword_aim(*guest.body, frame.aim.forward());
                (void)local.world.step_actor_motor(*guest.body, input);
                guest.appliedInput = frame.sequence;
                stepped = true;
            }
            // With no input stream (menu open, disconnected) the actor still has to
            // obey gravity and water, so it steps once on neutral input.
            if (!stepped && !guest.motionLive) {
                // No input stream: keep gravity and water running on neutral input.
                const MotorInput idle{{}, std::exchange(guest.jump, false), false, 0.F, 0.F,
                                      std::exchange(guest.slide, false)};
                local.items->set_sword_aim(*guest.body, guest.motion.aim.forward());
                (void)local.world.step_actor_motor(*guest.body, idle);
            }
        }
        brook.step();
        cavern.step();
        for (auto &[session, guest] : guests) {
            if (guest.body && !zone(guest.area).world.entity_dead(*guest.body))
                (void)sync_level_health(zone(guest.area).world, *guest.body,
                                        discipline_health(content.health, guest.discipline));
            travel(session, guest, tick);
        }
    }

    GameSnapshotWire snapshot(SessionId session) {
        const auto &self = guests.at(session);
        auto &local = zone(self.area);
        auto &world = local.world;
        PublicView shared{.area = self.area, .tick = scheduler.simulation_tick()};
        for (const auto &[_, guest] : guests) {
            if (guest.area != self.area || !guest.body) continue;
            if (const auto *entity = world.entities().get(*guest.body)) {
                const auto actor = *guest.body;
                const auto item = world.equipped_world_item(actor, EquipmentSlot::main_hand);
                shared.players.push_back({guest.id, entity->position, guest.motion.aim, guest.name, guest.connected,
                    static_cast<std::uint8_t>(guest.discipline), item ? std::string(world.world_item_id(*item)) : "",
                    world.entity_dead(actor), world.mounted_on(actor).has_value()});
            }
        }
        const auto boxes = local.hit_boxes();
        const auto addEnemy = [&](EntityHandle actor, std::uint8_t room) {
            const auto *entity = world.entities().get(actor);
            if (!entity || shared.enemies.size() >= wire::maxEnemies) return;
            const auto box = std::ranges::find(boxes, actor, &HitBox::entity);
            const auto point = box == boxes.end() ? entity->position + Vec3{0.F, 1.F, 0.F}
                : (box->start.min + box->start.max) * .5F;
            auto name = local.shades.name(actor);
            std::optional<EnemyPose> visual;
            if (local.descent) {
                name = local.descent->encounters().name(actor);
                visual = local.descent->encounters().visual_pose(world, actor);
            } else if (local.training->owns(actor)) {
                name = TrainingGround::name;
                visual = local.training->visual_pose(world, 1.F);
            } else if (local.troll->owns(actor)) {
                name = WoodTroll::name;
                visual = local.troll->visual_pose(world, 1.F);
            } else {
                visual = local.shades.visual_pose(world, actor);
            }
            const auto health = world.entity_health(actor).value_or(0.F);
            const auto range = world.entities().attributeRange(actor, Attribute::health);
            shared.enemies.push_back({entity_id(actor), room, entity->position, point, health,
                std::string(name), range ? range->maximum : health,
                visual && visual->windingUp, visual.value_or(EnemyPose{})});
        };
        shared.solarHour = local.clock.calendar(world.time()).solarHour;
        if (local.descent) {
            const auto &instance = *local.descent;
            const auto &interactions = instance.interactions();
            static_assert(descent::rooms.size() == roomCount);
            for (std::size_t room = 0; room < roomCount; ++room) {
                const auto &chest = *interactions.chest(room);
                const auto &encounters = instance.encounters();
                shared.rooms[room] = {static_cast<std::uint8_t>(encounters.remaining(world, room)),
                                      chest.opened, chest.claimed, interactions.chest_phase(room)};
                for (const auto guard : encounters.guards(room))
                    addEnemy(guard, static_cast<std::uint8_t>(room));
            }
            shared.keys = static_cast<std::uint8_t>(interactions.keys());
            shared.spillwayOpen = interactions.water_open();
            shared.spillwayReceiverWet = world.terrain().stats().liquid_reached_receiver;
            shared.sealOpen = interactions.gate_open();
            shared.wheelPhase = interactions.wheel_phase();
            shared.trolleyPosition = interactions.trolley_position();
        } else {
            for (const auto &box : boxes) {
                if (std::ranges::find(shared.enemies, entity_id(box.entity), &EnemyView::id) == shared.enemies.end())
                    addEnemy(box.entity, outsideRoom);
            }
        }
        OwnerView owned{.actor = self.id, .inputAck = self.appliedInput};
        if (self.body) {
            const auto actor = *self.body;
            owned.eye = world.actor_eye(actor).value_or(Vec3{});
            if (const auto motion = world.actor_motion(actor)) {
                const auto &motor = motion->motor;
                owned.motion = MotionView{motor.feet, motor.velocity, motor.slide_remaining,
                    motor.coyote_remaining, motor.buffer_remaining, motor.lowered, motor.slide_armed,
                    motor.grounded, static_cast<std::uint8_t>(motion->water)};
            }
            owned.health = world.entity_health(actor).value_or(0.F);
            owned.experience = world.entities().attribute(actor, Attribute::experience, world.time()).value_or(0.F);
            owned.discipline = static_cast<std::uint8_t>(self.discipline);
            owned.selectedSlot = static_cast<std::uint8_t>(self.selectedSlot);
            if (const auto range = world.entities().attributeRange(actor, Attribute::health))
                owned.maximumHealth = range->maximum;
            owned.shieldEquipped = local.shield->equipped(world, actor);
            owned.shieldRaised = local.shield->raised(world, actor);
            owned.dead = world.entity_dead(actor);
            owned.mounted = world.mounted_on(actor).has_value();
            owned.travelPending = self.travelRequested.has_value();
            owned.lastHitTick = self.lastHitTick;
            owned.lastHurtTick = self.lastHurtTick;
            owned.lastHitPoint = self.lastHitPoint;
            owned.lastHitDamage = self.lastHitDamage;
            owned.lastHurtDamage = self.lastHurtDamage;
            owned.hitCritical = self.hitCritical;
            const auto aim = self.motion.aim.forward();
            if (const auto item = world.equipped_world_item(actor, EquipmentSlot::main_hand)) {
                owned.heldItem = world.world_item_id(*item);
                const std::array attachment{LightAttachmentPose{*item, owned.eye, aim}};
                owned.heldSpot = world.light_emitters().select(attachment);
            }
            if (!owned.dead && !owned.mounted && !owned.travelPending) {
                if (const auto focus = world.hover(owned.eye, aim); focus && focus->showPrompt) {
                    owned.focusName = focus->name;
                    owned.focusDetail = focus->detail;
                    owned.focusPickup = focus->pickup == PickupAvailability::ready;
                }
            }
            // The same selected-slot facts solo uses to pose the hand. The
            // client advances them between snapshots; it decides nothing.
            const auto selectedKind = local.items->slot_kind(self.selectedSlot);
            const auto selected = local.items->request_for_slot(world, actor, self.selectedSlot);
            owned.held.kind = selectedKind ? static_cast<std::uint8_t>(*selectedKind) : wire::noHeldKind;
            owned.held.owned = selected.has_value();
            owned.held.inHand = selected && world.equipped_world_item(actor, EquipmentSlot::main_hand) == selected->item;
            if (selected) {
                const auto *attributes = world.world_item_attributes(selected->item);
                owned.held.lit = attributes &&
                    attributes->effective<bool>(birch_demo::dangerous_item_detail::lit).value_or(false);
            }
            if (const auto cast = world.item_cast(actor)) {
                owned.castLabel = cast->label;
                owned.castAwaitingRelease = cast->awaiting_release;
                owned.castDuration = wire_ticks(std::max<GrowthTick>(1, cast->completes - cast->started),
                                                wire::maxCastTicks);
                owned.castElapsed = wire_ticks(world.time() - cast->started, cast->awaiting_release
                    ? std::numeric_limits<std::uint32_t>::max() : owned.castDuration);
                owned.held.castOnHeld = selected && cast->item == selected->item;
            }
            if (const auto use = local.items->last_use(actor);
                use && world.time() - use->tick <= wire::maxUseAgeTicks)
                owned.held.lastUse = HeldActionView::Use{static_cast<std::uint8_t>(use->kind),
                    static_cast<std::uint32_t>(world.time() - use->tick), use->heavy,
                    !selected || use->handle == selected->item};
            owned.ability = local.disciplines.at(actor).view();
            if (const auto resource = local.disciplines.at(actor).resource()) {
                owned.resourceCurrent = resource->current;
                owned.resourceMaximum = resource->maximum;
            }
            for (const auto &item : world.owned_world_items(actor)) {
                if (owned.items.size() == wire::maxItems) break;
                owned.items.emplace_back(item.id);
            }
        }
        auto pickups = world.world_item_pickups();
        std::ranges::stable_sort(pickups, {}, [&](const auto &pickup) {
            return lengthSquared(pickup.position - owned.eye);
        });
        for (const auto &pickup : pickups) {
            if (shared.pickups.size() == wire::maxPickups) break;
            shared.pickups.push_back({entity_id(pickup.handle), std::string(pickup.id), pickup.position});
        }
        for (auto it = local.impacts.rbegin(); it != local.impacts.rend() && shared.impacts.size() < wire::maxImpacts; ++it)
            shared.impacts.push_back({static_cast<std::uint32_t>(world.time() - it->tick), it->point,
                                      it->incoming, it->tint});
        auto projectiles = world.game_projectiles();
        std::ranges::stable_sort(projectiles, {}, [&](const auto &projectile) {
            return lengthSquared(projectile.position - owned.eye);
        });
        for (const auto &projectile : projectiles) {
            if (shared.projectiles.size() == wire::maxProjectiles) break;
            const auto owner = std::ranges::find_if(guests, [&](const auto &entry) {
                return entry.second.area == self.area && entry.second.body == projectile.actor;
            });
            shared.projectiles.push_back({entity_id(projectile.entity), projectile.position, projectile.velocity,
                                          projectile.color, projectile.visualTag, projectile.light,
                                          projectile.acceleration,
                                          owner == guests.end() ? 0U : owner->second.id});
        }
        return {scheduler.snapshot_revision(), scheduler.session_visit(session).value_or(initialVisit),
                encode(shared), encode(owned)};
    }
};

LocalHost::LocalHost(const std::filesystem::path &packDirectory, const std::filesystem::path &assetRoot)
    : impl_(std::make_unique<Impl>(packDirectory, assetRoot)) {}

LocalHost::~LocalHost() = default;
void LocalHost::pump_loading() { impl_->brook.world.pump(); impl_->cavern.world.pump(); }
bool LocalHost::ready() const noexcept { return impl_->ready(); }
bool LocalHost::listen(std::uint16_t port) { return ready() && impl_->server.listen(port); }
std::uint16_t LocalHost::port() const noexcept { return impl_->server.port(); }
GuestInvite LocalHost::issue_invite() {
    // The active session count is separately bounded by maxParty. A local
    // invite remains usable when a guest leaves and their grace period ends.
    return impl_->scheduler.issue_invite(1024, 720000);
}
void LocalHost::step() {
    const bool pose = impl_->scheduler.host_tick() % poseInterval == 0;
    impl_->server.pump_and_step([this](auto tick) { impl_->simulate(tick); }, true, pose);
}
AuthorityMetricsSnapshot LocalHost::metrics() const { return impl_->scheduler.metrics(); }
std::size_t LocalHost::connected_peers() const noexcept { return impl_->server.connected_peer_count(); }

} // namespace dangerous_cavern::campaign
