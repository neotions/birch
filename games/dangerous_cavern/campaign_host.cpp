#include "campaign_host.hpp"
#include "quest_rules.hpp"
#include "discard.hpp"

#include "campaign_name.hpp"
#include "campaign_protocol.hpp"
#include "combat_policy.hpp"
#include "diagnostics.hpp"
#include "class_equipment.hpp"
#include "knockwater_runtime.hpp"
#include "orb_travel.hpp"
#include "strange_dimension.hpp"
#include "upfall.hpp"
#include "knockwater_enemy_data.hpp"
#include "disciplines.hpp"
#include "dungeon_items.hpp"
#include "wand_contact.hpp"
#include "level_combat.hpp"
#include "knockwater_scene.hpp"
#include "secondary_action.hpp"
#include "shield.hpp"
#include "rogues_den.hpp"
#include "starter_house.hpp"
#include "birch/net_loopback.hpp"
#include "birch/script.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <numbers>
#include <set>
#include <utility>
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
constexpr Aim caveAim{knockwater::spawnYaw, 0.F};
static_assert(birch_demo::dangerousItemSpecs.size() == wire::heldKindCount);

[[nodiscard]] std::uint32_t wire_ticks(GrowthTick ticks, std::uint32_t limit) noexcept {
    return static_cast<std::uint32_t>(std::min<GrowthTick>(ticks, limit));
}

ColumnRuntimeConfig terrain_config(AdmissionMode mode) {
    ColumnRuntimeConfig cfg;
    cfg.column_bytes = 48U * 1024U * 1024U;
    // Keep the same hard CPU budget. Account servers retain no extra
    // history outside their two-column headless terrain query window.
    cfg.resident_bytes = 640U * 1024U * 1024U;
    if (mode == AdmissionMode::accountPipe) cfg.radii.retain = cfg.radii.prefetch;
    return cfg;
}

SchedulerConfig scheduler_config(AdmissionMode mode) {
    SchedulerConfig cfg;
    cfg.maxSessions = mode == AdmissionMode::accountPipe ? maxAccountParty : maxParty;
    // Preserve identity through the client's snapshot timeout and retry window.
    cfg.defaultGraceTicks = 15 * kWorldTicksPerSecond;
    cfg.independentVisits = true;
    return cfg;
}

// Each player may simultaneously need collision at their current position
// and at a pending travel, passage or checkpoint destination. Do not let
// duplicate columns consume slots that could cover a more distant player.
static_assert(2 * maxAccountParty <= ChunkStreamer::maxAdditionalObservers);
void observe_column(std::vector<Vec3> &points, Vec3 feet) {
    const auto column = [](Vec3 p) {
        return columnOf({static_cast<std::int64_t>(std::floor(p.x / kWorldVoxelSize)), 0,
                         static_cast<std::int64_t>(std::floor(p.z / kWorldVoxelSize))});
    };
    if (std::ranges::find(points, column(feet), column) == points.end())
        points.push_back(feet);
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
    bool shell{};
};

struct WandReleaseRecord {
    GrowthTick tick{};
    std::uint64_t serial{};
    EntityHandle caster{};
    Vec3 origin{};
    SoundCue cue{};
};

struct Zone {
    WorldPlay world;
    birch_demo::DangerousEncounters shades;
    DisciplineActions::ActorRules disciplineRules;
    CombatHitPolicy hits;
    ClassEquipment classEquipment;
    std::optional<knockwater::ExpeditionRuntime> expedition;
    std::optional<TrainingGround> training;
    std::optional<WoodTroll> troll;
    std::function<bool(EntityHandle)> feasting;
    std::optional<StarterShield> shield;
    std::optional<DangerousItems> items;
    std::map<EntityHandle, DisciplineActions> disciplines;
    std::vector<HitBox> boxes;
    std::vector<ImpactRecord> impacts;
    std::deque<WandReleaseRecord> wandReleases;
    const std::size_t releaseLimit;
    std::uint64_t wandSerial{};
    std::vector<EntityHandle> active;
    WorldClock clock;
    Session::NightActors night;

    Zone(WorldDefinition definition, const PlayerContent &content, WorldBounds bounds, bool underground,
         std::shared_ptr<ShieldRollStream> shieldRolls, AdmissionMode mode)
        : world(std::move(definition), nullptr, terrain_config(mode), content, bounds, groundSlide,
                underground ? 0U : (mode == AdmissionMode::accountPipe ? maxAccountParty : maxParty)),
          shades(world, std::span<const Vec3>{}), disciplineRules(world),
          releaseLimit(mode == AdmissionMode::accountPipe ? wire::maxAccountWandReleases : wire::maxWandReleases) {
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
                auto result=scale_weapon_attack(world, actor, weapon, disciplines.at(actor).next_attack(weapon));
                if (feasting && feasting(actor)) result.damageScale *= Rewards::supperDamage;
                return result;
            },
            .onBlocked = [this](const PointHit &hit, Vec3 incoming) {
                if (!expedition || !expedition->combat().shell_contact(hit))
                    return false;
                impacts.push_back({world.time(), hit.point, incoming, knockwater::Combat::shellSpark, true});
                return true;
            }};
        if (!underground) {
            actorCombat.attackTargets = [this](EntityHandle actor) -> DangerousItems::Targets {
                if (!den_combat::participant(world, actor)) return {};
                return [this, actor]() -> std::span<const HitBox> {
                    (void)hit_boxes();
                    den_combat::append_opponents(world, actor, active, boxes);
                    return boxes;
                };
            };
        }
        actorCombat.onVariantContact = [this](EntityHandle actor, std::string_view id,
                                               const PointHit &hit, Vec3 incoming) {
            if (id == magicWand.id && disciplines.contains(actor))
                (void)blink_to_contact(world, actor, hit, incoming);
        };
        const auto positions = starter_item_positions();
        items.emplace(world, positions, [this] { return hit_boxes(); },
                      DangerousItems::ModifyAttack{}, true, campaignWeaponVariants, false,
                      [this](const PointHit &hit, Vec3 incoming, Color tint, GrowthTick tick) {
                          // The same contact rule the solo game's WandImpacts applies.
                          if ((hit.status != HitStatus::target && hit.status != HitStatus::blocked) || !finite(hit.point))
                              return;
                          impacts.push_back({tick, hit.point, incoming, tint});
                      },
                      DisciplineActions::wand_cast_policy_for_actors(
                          [this](EntityHandle caster, Vec3 origin, SoundCue cue) {
                              if (wandReleases.size() == releaseLimit)
                                  wandReleases.pop_front();
                              wandReleases.push_back({world.time(), ++wandSerial, caster, origin, cue});
                          }),
                      std::move(actorCombat));
        if (!underground) place_starter_supplies(world, positions);
    }

    std::span<const HitBox> hit_boxes() {
        if (expedition) return expedition->combat().hit_boxes();
        if (!training) return {};
        return overworld_hit_boxes(world, shades, training, troll, boxes);
    }

    void bind_targets() {
        hits.bind_targets({&shades, training ? &*training : nullptr, troll ? &*troll : nullptr,
                           expedition ? &expedition->combat() : nullptr});
    }

    void forget_actor(EntityHandle actor) {
        classEquipment.cancel(world, actor);
        items->retire_actor(actor);
        shield->retire_actor(actor);
        disciplines.erase(actor);
    }

    void avoided(EntityHandle actor) {
        if (const auto found = disciplines.find(actor); found != disciplines.end())
            found->second.on_attack_avoided();
    }

    void step() {
        if (expedition) {
            expedition->pre_tick();
        } else if (training) {
            const auto time = clock.calendar(world.time());
            world.set_scene_clock(time.solarHour);
            night.sync(world, shades, time, true);
            training->synchronize(world, time, true);
            troll->synchronize(world, time, true);
        }
        world.tick({});
        classEquipment.step(world, [this] { return hit_boxes(); },
            [this](EntityHandle caster, EntityHandle target, bool stun) {
                return hits.equipment_target(caster, target, stun);
            });
        while (!wandReleases.empty() && world.time() - wandReleases.front().tick > wire::maxWandAgeTicks)
            wandReleases.pop_front();
        std::erase_if(impacts, [&](const ImpactRecord &impact) {
            return world.time() - impact.tick > wire::maxImpactAgeTicks;
        });
        if (expedition) {
            expedition->post_tick();
        } else if (training) {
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
    std::uint64_t discordId{}; // Host-only, survives world transfers and rotating resume grants.
    bool wandOwner{};
    std::size_t spawnSlot{};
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
    std::uint32_t life{1};
    std::optional<Vec3> returnPosition;
    // A cold login streams the destination while its motor waits on the
    // always-resident spawn. Never expose a staging actor to encounters.
    std::optional<Vec3> pendingLogin;
    GrowthTick loginDeadline{}, joinedAt{};
    GrowthTick equipmentReentry{}; // A cold reconnect may finish just before a 16 s cooldown expires.
    Aim returnAim{brookAim};
    std::optional<GrowthTick> travelRequested;
    std::optional<orbs::Kind> orb;
    upfall::Jump jumpArc;
    upfall::Crossing crossing{};
    bool skipCredits{};
    GrowthTick lastHitTick{}, lastHurtTick{};
    Vec3 lastHitPoint{};
    float lastHitDamage{}, lastHurtDamage{};
    std::optional<Vec3> lastHurtOrigin;
    DiagnosticEncounter encounter;
    bool hitCritical{};
};

using TicketClock = std::chrono::steady_clock;
struct AccountTicket {
    std::uint64_t discordId{};
    std::string name;
    std::optional<AccountProgress> saved;
    GrowthTick expiresAtTick{};
    TicketClock::time_point deadline;
    bool wandOwner{};
};

bool valid_progress(AccountProgress progress) {
    return (progress.place == LastPlace{} || valid_place(progress.place)) &&
           progress.rewards.valid() && progress.discipline >= 1 && progress.discipline <= disciplineSpecs.size() &&
           std::isfinite(progress.experience) && progress.experience >= experienceRange.minimum &&
           progress.experience <= experienceRange.maximum;
}

} // namespace

struct LocalHost::Impl {
    const AdmissionMode mode;
    PlayerContent content;
    std::shared_ptr<ShieldRollStream> shieldRolls{std::make_shared<ShieldRollStream>()};
    knockwater::ExpeditionState state;
    Zone brook;
    Zone cavern;
    // The host keeps the same trip across hunt resets. Its revision
    // travels in the public snapshot marker, its seed only in that area.
    const std::uint32_t dimensionSeed{static_cast<std::uint32_t>(TicketClock::now().time_since_epoch().count())};
    std::unique_ptr<Zone> realm;
    SessionScheduler scheduler{initialVisit, scheduler_config(mode)};
    std::map<SessionId, Guest> guests;
    std::map<std::uint64_t, AccountTicket> tickets;
    // Durable progress is also stored by the account service. Session-local
    // inventory and claim records stay here until a reconnect or restart.
    std::map<std::uint64_t, AccountProgress> latestProgress;
    std::set<std::uint64_t> dirtyAccounts;
    struct RunBag {
        bool inDimension{};
        Provisions bag;
        knockwater::Personal hunt;
        std::uint32_t generation{};
        std::optional<trail::Rolls> rolls;
        std::vector<std::string> consumables;
        dangerous_cavern::brook::Stock stock{};
        GrowthTick equipmentDeadline{};
    };
    std::map<std::uint64_t,RunBag> detachedBags;
    std::uint64_t nextActor{1};
    std::uint64_t nextVisit{initialVisit.incarnation + 1};
    SessionLoopbackServer server;

    Impl(const std::filesystem::path &packs, const std::filesystem::path &assets, AdmissionMode admission)
        : mode(admission), content(load_content(assets)),
          brook(load(packs / packName), content, playable_bounds(), false, shieldRolls, admission),
          cavern(knockwater::load_pack(packs / knockwater::packName), content, knockwater::bounds, true, shieldRolls,
                 admission),
          server(scheduler,
                 [this](auto proof, const auto &name) { return admit(proof, name); },
                 [this](auto session) { return snapshot(session); },
                 [this](auto session, auto seq, auto data) { receive_motion(session, seq, data); },
                 diagnostic_trace::transport) {
        state.showScenes=true;
        using Roster = EncounterParticipants::Roster;
        Roster brookRoster = [this] { return std::span<const EntityHandle>{brook.active}; };
        auto brookAvoided = [this](EntityHandle actor) { brook.avoided(actor); };
        brook.shades.set_player_targets(brookRoster, brookAvoided);
        brook.shades.set_action_inhibited(actions_inhibited);
        brook.training->set_player_targets(brookRoster, brookAvoided);
        brook.troll->set_player_targets(std::move(brookRoster), std::move(brookAvoided));
        const auto enter = [this](EntityHandle actor) { request_travel(Area::brook, actor); };
        knockwater::install_knockwater_entrance(brook.world, enter, state,
            [this](EntityHandle actor) { return identify(Area::brook, actor); });
        cavern.expedition.emplace(
            cavern.world, state,
            [this](EntityHandle actor) { request_travel(Area::cave, actor); },
            [this] { return std::span<const EntityHandle>{cavern.active}; },
            [this](EntityHandle actor) { return identify(Area::cave, actor); },
            [this](EntityHandle actor) { cavern.avoided(actor); });
        for (const auto area : {Area::brook,Area::cave}) {
            auto &local=zone(area);
            const auto key=[this,area](EntityHandle actor) { return identify(area,actor); };
            trail::install(local.world,area==Area::cave,state,key);
            local.feasting=[this,key](EntityHandle actor) {
                const auto it=state.supplies.find(key(actor));
                return it!=state.supplies.end() && it->second.saved.feasting(reward_time());
            };
        }
        brook.bind_targets();
        cavern.bind_targets();
        bind_hit_feedback(brook, Area::brook);
        bind_hit_feedback(cavern, Area::cave);
        if (!scheduler.register_command<Intent>(actionCommand, ProjectionAudience::owner_private, decode_intent,
                [this](const auto &ctx, const auto &intent) { return command(ctx, intent); }))
            throw std::logic_error("Could not install campaign commands");
    }

    knockwater::PlayerId identify(Area area, EntityHandle actor) const {
        // Handles are only unique within a single world. Guest identity
        // survives the body being replaced by an inter-world transfer.
        for (const auto &[_, guest] : guests)
            if (guest.area == area && guest.body == actor) return guest.id;
        return 0;
    }

    Zone &zone(Area area) {
        if (area == Area::dimension) return *realm;
        return area == Area::brook ? brook : cavern;
    }
    bool ready() const noexcept { return brook.world.ready() && cavern.world.ready(); }

    void bind_hit_feedback(Zone &local, Area area) {
        local.world.on_hit_confirmed([this, area, &local](const EntityRegistry &entities,
                const EntityHitConfirmed &event, GameplayRules::Commands &) {
            if (event.attribute != Attribute::health || event.appliedDelta >= 0.F)
                return;
            const auto tick = std::max<GrowthTick>(1, scheduler.simulation_tick());
            const auto *target = entities.get(event.target);
            const auto *source = entities.get(event.actor);
            for (auto &[_, guest] : guests) {
                if (guest.area != area || !guest.body) continue;
                if (*guest.body == event.actor && target && local.hits.is_eligible_target(event.target)) {
                    if (area == Area::cave && diagnostic_trace::enabled())
                        guest.encounter.hit(-event.appliedDelta, local.expedition->combat().name(event.target));
                    guest.lastHitTick = tick;
                    state.supplies.at(guest.id).enter_combat();
                    guest.lastHitPoint = target->position + Vec3{0.F, 1.F, 0.F};
                    guest.lastHitDamage = -event.appliedDelta;
                    guest.hitCritical = event.proc == HitProc::critical;
                }
                if (*guest.body == event.target && event.actor != event.target) {
                    if (diagnostic_trace::enabled())
                        guest.encounter.hurt(-event.appliedDelta, area == Area::cave
                            ? local.expedition->combat().name(event.actor) : std::string_view{});
                    const bool sameBurst = guest.lastHurtOrigin && source && guest.lastHurtTick &&
                        tick >= guest.lastHurtTick && tick - guest.lastHurtTick < kWorldTicksPerSecond / 4;
                    guest.lastHurtTick = tick;
                    state.supplies.at(guest.id).enter_combat();
                    guest.lastHurtDamage = (sameBurst ? guest.lastHurtDamage : 0.F) - event.appliedDelta;
                    guest.lastHurtOrigin = source ? std::optional{source->position} : std::nullopt;
                }
            }
        });
    }

    bool account_in_use(std::uint64_t id) const {
        // Guests keep their slot during disconnect grace. Only final
        // detachment releases the account for a new login.
        return id && std::ranges::any_of(guests, [id](const auto &entry) {
            return entry.second.discordId == id;
        });
    }

    void prune_tickets() {
        const auto now = TicketClock::now();
        std::erase_if(tickets, [this, now](const auto &entry) {
            const bool expired = entry.second.deadline <= now ||
                                 entry.second.expiresAtTick < scheduler.host_tick();
            if (expired) (void)scheduler.revoke_invite(entry.first);
            return expired;
        });
    }

    std::optional<GuestInvite> issue_account_ticket(std::uint64_t id, std::string_view name,
                                                     std::optional<AccountProgress> saved, bool wandOwner) {
        if (wandOwner && !id) return {};
        constexpr std::size_t maxOutstanding = 32;
        if (mode != AdmissionMode::accountPipe || !server.port() || !valid_player_name(name) ||
            account_in_use(id) || (saved && (!id || !valid_progress(*saved))))
            return {};
        // A reconnect after grace can race the launcher's previous disk
        // write. Keep the selected class and never rewind earned XP.
        if (const auto prior = latestProgress.find(id); prior != latestProgress.end()) {
            if (saved && saved->discipline != prior->second.discipline) return {};
            if (!saved || saved->experience <= prior->second.experience) saved = prior->second;
        }
        prune_tickets();
        if (tickets.size() >= maxOutstanding) return {};
        const auto invite = scheduler.issue_invite(1, 30 * kWorldTicksPerSecond);
        tickets.emplace(invite.token, AccountTicket{id, std::string{name}, saved, invite.expiresAtTick,
                                                    TicketClock::now() + std::chrono::seconds(30), wandOwner});
        return invite;
    }

    AdmitOutcome admit(std::uint64_t proof, const std::string &name) {
        if (!ready()) return {AdmitStatus::rejected_session_full};
        std::uint64_t discordId{};
        std::string approvedName;
        bool wandOwner{};
        std::optional<AccountProgress> saved;
        if (mode == AdmissionMode::accountPipe) {
            // No ordinary invite fallback. The private ticket is required
            // even for guests, and the peer cannot change its label.
            const auto ticket = tickets.find(proof);
            if (ticket == tickets.end()) return {AdmitStatus::rejected_invalid_invite};
            if (ticket->second.deadline <= TicketClock::now() ||
                ticket->second.expiresAtTick < scheduler.host_tick()) {
                (void)scheduler.revoke_invite(proof);
                tickets.erase(ticket);
                return {AdmitStatus::rejected_expired_invite};
            }
            discordId = ticket->second.discordId;
            if (account_in_use(discordId)) return {AdmitStatus::rejected_session_full};
            approvedName = ticket->second.name;
            wandOwner = ticket->second.wandOwner;
            saved = ticket->second.saved;
        } else {
            approvedName = valid_player_name(name) ? name : "Adventurer";
        }
        const auto place = saved ? reachable_place(saved->place, state.view.openings, state.view.cleared,
                                                  state.view.complete,
                                                  saved->rewards.unlocks & Rewards::strangeMatter) : LastPlace{};
        const bool underground = place.area == static_cast<std::uint8_t>(Area::cave);
        const auto prior = detachedBags.find(discordId);
        const bool rejoin = underground && realm && prior != detachedBags.end() &&
                            prior->second.inDimension && (saved->rewards.unlocks & Rewards::strangeMatter);
        const auto restoredArea = rejoin ? Area::dimension : underground ? Area::cave : Area::brook;
        const auto visit = underground ? VisitId{static_cast<std::uint64_t>(restoredArea), nextVisit++} : initialVisit;
        auto result = scheduler.admit_guest(proof, std::move(approvedName), nextActor, visit);
        if (result.grant) {
            if (mode == AdmissionMode::accountPipe) {
                // The first successful redemption invalidates sibling
                // tickets issued during overlapping account requests.
                std::erase_if(tickets, [this, proof, discordId](const auto &entry) {
                    const bool retire = entry.first == proof ||
                                        (discordId && entry.second.discordId == discordId);
                    if (retire) (void)scheduler.revoke_invite(entry.first);
                    return retire;
                });
            }
            Guest guest{nextActor++, result.grant->displayName, discordId};
            guest.wandOwner = wandOwner;
            guest.joinedAt = scheduler.simulation_tick();
            while (std::ranges::any_of(guests, [&](const auto &entry) {
                return entry.second.spawnSlot == guest.spawnSlot;
            })) ++guest.spawnSlot;
            auto &bag=state.supplies[guest.id];
            if (const auto prev=detachedBags.find(discordId); prev!=detachedBags.end()) {
                bag=prev->second.bag;
                bag.end_talk();
                bag.end_loot();
                if (prev->second.generation != state.view.generation) bag.fisheryAccepted = false;
                guest.equipmentReentry = prev->second.equipmentDeadline;
                if(prev->second.rolls) state.rolls.emplace(guest.id,*prev->second.rolls);
            }
            if (saved) {
                bag.saved=saved->rewards;
                if (place.area) {
                    guest.area = restoredArea;
                    const auto facing = [](float yaw, float pitch) {
                        constexpr float pi = std::numbers::pi_v<float>;
                        return Aim{std::remainder(yaw, 2.F * pi), std::clamp(pitch, -.5F * pi, .5F * pi)};
                    };
                    guest.motion = Motion{facing(place.yaw, place.pitch)};
                    guest.pendingLogin = rejoin ? dimension::landing : place.feet;
                    if (rejoin) guest.motion = Motion{Aim{0.F, dimension::pitch}};
                    guest.loginDeadline = scheduler.simulation_tick() + travelTimeout;
                    if (underground) {
                        guest.returnPosition = place.returnFeet;
                        guest.returnAim = facing(place.returnYaw, place.returnPitch);
                    }
                }
                // A restored character must be complete before the first
                // baseline. Never offer a second class choice on failure.
                if (!choose_discipline(guest, static_cast<Discipline>(saved->discipline), saved->experience)) {
                    state.supplies.erase(guest.id);
                    state.rolls.erase(guest.id);
                    (void)scheduler.detach_permanent(result.grant->session);
                    return {AdmitStatus::rejected_session_full};
                }
                latestProgress.insert_or_assign(discordId, *saved);
                if (const auto prev = detachedBags.find(discordId); prev != detachedBags.end()) {
                    auto hunt = prev->second.hunt;
                    if (prev->second.generation != state.view.generation)
                        hunt = {.wand = hunt.wand, .eligible = hunt.eligible};
                    state.players.emplace(guest.id, hunt);
                    detachedBags.erase(prev);
                }
            }
            auto &player = state.players.try_emplace(guest.id).first->second;
            if (underground) player.checkpoint = place.checkpoint;
            guests.try_emplace(result.grant->session, std::move(guest));
        }
        return result;
    }

    Vec3 brook_spawn(const Guest &guest) const {
        if (mode == AdmissionMode::accountPipe) {
            // All five starts fit down the unobstructed Hearth aisle.
            constexpr std::array<float, maxAccountParty> offset{0, 2, -3, -6, -9};
            return brook.world.definition().spawn() + Vec3{offset.at(guest.spawnSlot) * kWorldVoxelSize, 0, 0};
        }
        // The second guest starts in the same hearth aisle with clear space
        // between motors. These are the authored exit waypoints.
        return guest.id % 2 ? brook.world.definition().spawn() : starter_exit_waypoints().front();
    }

    std::optional<EntityHandle> prepare_actor(Zone &destination, Vec3 feet, Discipline discipline,
                                              float initialXp = experienceRange.initial) {
        const auto cell = [](float position) {
            return static_cast<std::int64_t>(std::floor(position / kWorldVoxelSize));
        };
        if (!destination.world.ready() ||
            !destination.world.terrain().ready_around({cell(feet.x), cell(feet.y), cell(feet.z)}))
            return {};
        const auto actor = destination.world.spawn_mortal_entity(feet, discipline_health(content.health, discipline));
        if (!actor) return {};
        auto xp = experienceRange;
        xp.initial = initialXp;
        if (!destination.world.attach_actor_experience(*actor, xp) ||
            !sync_level_health(destination.world, *actor, discipline_health(content.health, discipline)) ||
            !destination.world.step_actor_motor(*actor, {}) ||
            !destination.world.enable_actor_breath(*actor) ||
            !ClassEquipment::grant(destination.world, *actor, discipline)) {
            (void)destination.world.despawn_game_actor(*actor);
            return {};
        }
        destination.disciplines.try_emplace(*actor, destination.world, *actor, discipline, destination.disciplineRules);
        return actor;
    }

    bool choose_discipline(Guest &guest, Discipline discipline, float initialXp = experienceRange.initial) {
        auto &local = zone(guest.area);
        const auto start = guest.area == Area::dimension ? dimension::landing :
                           guest.area == Area::cave ? knockwater::spawn : brook_spawn(guest);
        const auto actor = prepare_actor(local, start, discipline, initialXp);
        if (!actor) return false;
        try {
            const auto slot = grant_starter_weapon(local.world, *actor, discipline);
            const auto weapon = local.items->request_for_slot(local.world, *actor, slot);
            if (!weapon || !local.world.set_equipped_world_item(*actor, EquipmentSlot::main_hand, weapon->item))
                throw std::logic_error("Could not equip the campaign starter weapon");
            if (!trail::restore(local.world,*actor,state.supplies[guest.id].saved))
                throw std::logic_error("Could not restore character gear");
            if (guest.wandOwner && !local.world.grant_world_item(*actor, magicWand.id))
                throw std::logic_error("Could not grant private developer equipment");
            if (const auto found=detachedBags.find(guest.discordId);found!=detachedBags.end()) {
                if (!dangerous_cavern::brook::restore_stock(local.world, *actor, found->second.stock))
                    throw std::logic_error("Could not restore skill products");
                for (const auto &id:found->second.consumables)
                    if (!local.world.grant_world_item(*actor,id))
                        throw std::logic_error("Could not restore provisions");
            }
            guest.selectedSlot = slot;
        } catch (...) {
            local.forget_actor(*actor);
            (void)local.world.despawn_game_actor(*actor);
            throw;
        }
        guest.body = actor;
        guest.discipline = discipline;
        return true;
    }

    // A saved position is a request, never a bypass around physics. Resolve
    // against the loaded terrain before enabling movement or interactions.
    void finish_login(Guest &guest, GrowthTick tick) {
        auto &world = zone(guest.area).world;
        const auto target = *guest.pendingLogin;
        const auto cell = [](float n) { return static_cast<std::int64_t>(std::floor(n / kWorldVoxelSize)); };
        if (!world.terrain().ready_around({cell(target.x), cell(target.y), cell(target.z)})) {
            if (tick < guest.loginDeadline) return;
        } else if (world.relocate_actor(*guest.body, target)) {
            guest.pendingLogin.reset();
            return;
        }
        if (guest.area == Area::cave) {
            auto &checkpoint = state.players.at(guest.id).checkpoint;
            const auto fallback = knockwater::checkpoints.at(checkpoint);
            if (target != fallback && tick < guest.loginDeadline) {
                guest.pendingLogin = fallback;
                return;
            }
            checkpoint = 0;
        }
        // The packed world changed or streaming timed out. Keep the known
        // clear spawn rather than moving through a wall or dropping the user.
        guest.pendingLogin.reset();
        guest.motion = Motion{guest.area == Area::dimension ? Aim{0.F,dimension::pitch} :
                                  guest.area == Area::brook ? brookAim : caveAim};
    }

    void capture_progress(const Guest &guest, bool force = false) {
        if (!guest.discordId || !guest.body || guest.pendingLogin) return;
        const auto &world = zone(guest.area).world;
        const auto xp = world.entities().attribute(*guest.body, Attribute::experience, world.time());
        const auto *entity = world.entities().get(*guest.body);
        if (!xp || !entity) return;
        AccountProgress current{static_cast<std::uint8_t>(guest.discipline), *xp, state.supplies.at(guest.id).saved};
        auto &p = current.place;
        const bool unsafe = world.entity_dead(*guest.body) || world.mounted_on(*guest.body).has_value();
        p = {static_cast<std::uint8_t>(guest.area), 0, entity->position, guest.motion.aim.yaw, guest.motion.aim.pitch};
        // Keep a durable bank checkpoint if the host ends the expedition.
        if (guest.area == Area::dimension) {
            const auto feet=orbs::ledge(guest.spawnSlot);
            p={static_cast<std::uint8_t>(Area::cave),0,feet,orbs::portal_yaw(feet),orbs::portalPitch};
        }
        if (guest.area != Area::brook) {
            p.checkpoint = state.players.at(guest.id).checkpoint;
            p.returnFeet = guest.returnPosition.value_or(brook_spawn(guest));
            p.returnYaw = guest.returnAim.yaw;
            p.returnPitch = guest.returnAim.pitch;
            if (unsafe && guest.area==Area::cave) p.feet = knockwater::checkpoints.at(p.checkpoint);
        } else if (unsafe) {
            p.feet = brook_spawn(guest);
        }
        const auto found = latestProgress.find(guest.discordId);
        // Gravity can keep stepping the parked body during reconnect grace.
        // Preserve the last connected pose while allowing earned XP to settle.
        if (!valid_place(p) || (!guest.connected && found != latestProgress.end()))
            p = found == latestProgress.end() ? LastPlace{} : found->second.place;
        if (!valid_progress(current)) return;
        if (found != latestProgress.end()) {
            const auto &prior = found->second;
            if (current.experience < prior.experience) return;
            if (current.experience == prior.experience && current.rewards == prior.rewards) {
                if (p == prior.place) return;
                // Flush a world change and disconnect immediately. Sample
                // movement periodically between logins for crash recovery.
                const bool travelled = prior.place.area && prior.place.area != p.area;
                const auto interval = 5 * kWorldTicksPerSecond;
                if (!force && !travelled && (!guest.connected ||
                    (scheduler.simulation_tick() - guest.joinedAt) < interval ||
                    (scheduler.simulation_tick() - guest.joinedAt) % interval != 0)) return;
            }
        }
        latestProgress.insert_or_assign(guest.discordId, current);
        dirtyAccounts.insert(guest.discordId);
    }

    static void stop_sweep(Guest &guest) {
        guest.motion.sweepHeld = false;
        for (auto &frame : guest.inputs) frame.sweepHeld = false;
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
            state.supplies.at(guest.id).end_talk();
            state.supplies.at(guest.id).end_loot();
            if (guest.body) zone(guest.area).world.cancel_item_cast(*guest.body);
            // A new controller numbers its input from one again.
            guest.queuedInput = guest.appliedInput = 0;
            guest.inputBudget = inputBurst;
            guest.travelRequested.reset();
            guest.orb.reset();
            guest.crossing = {};
            guest.jumpArc = {};
            guest.respawnRequested = false;
        }
        if (!connected && guest.connected) capture_progress(guest, true);
        guest.connected = connected;
        guest.generation = generation;
    }

    void receive_motion(SessionId session, std::uint32_t sequence, std::span<const std::byte> payload) {
        const auto frames = decode_inputs(payload);
        const auto found = guests.find(session);
        const auto generation = scheduler.session_control_generation(session);
        if (!frames || frames->back().sequence != sequence || found == guests.end() || !generation ||
            frames->front().life != found->second.life) return;
        auto &guest = found->second;
        update_controller(guest, true, *generation);
        // A batch can overlap one already received (the client resends nothing, but
        // the transport can reorder); each frame is applied at most once, in order.
        for (const auto &frame : *frames) {
            if (frame.sequence <= guest.queuedInput) continue;
            guest.queuedInput = frame.sequence;
            if (!guest.body || guest.pendingLogin || guest.travelRequested || zone(guest.area).world.entity_dead(*guest.body)) {
                // Acknowledge discarded input without restarting the input
                // stream. Neutral steps still apply gravity during travel.
                guest.appliedInput = frame.sequence;
                continue;
            }
            guest.inputs.push_back(frame);
            guest.moveTick = scheduler.simulation_tick();
            guest.motionLive = true;
        }
        while (guest.inputs.size() > maxQueuedInputs) guest.inputs.pop_front();
    }

    // One outgoing and one incoming offer per person. No item moves until
    // both actors and the exact offer are revalidated at the counter.
    struct Offer { std::uint64_t from{}, until{}; unsigned item{}; std::uint32_t serial{}; std::string name; };
    std::map<std::uint64_t,Offer> offers;
    std::uint32_t offerSerial{};
    std::optional<Vec3> at_counter(const Guest &g) const {
        if(!g.connected || g.travelRequested || g.area!=Area::brook || !g.body ||
           brook.world.entity_dead(*g.body) || state.supplies.at(g.id).work.mode!=Work::idle) return {};
        const auto eye=brook.world.actor_eye(*g.body);
        if(!eye || lengthSquared(*eye-dangerous_cavern::brook::stations[9].feet)>12.F) return {};
        return eye;
    }
    bool share(const Guest &sender,unsigned item) {
        auto &p=state.supplies.at(sender.id);
        const auto eye=at_counter(sender);
        if(!eye) {p.tell("Meet a friend at the serving counter.");return false;}
        using namespace dangerous_cavern::brook;
        if (item >= supplyCount || !quantity(brook.world, *sender.body, static_cast<Supply>(item)))
            return false;
        const Guest *nearest=nullptr;
        float distance=100;
        for(const auto &[session,g]:guests) if(g.id!=sender.id) {
            if(auto other=at_counter(g);other && lengthSquared(*eye-*other)<distance) {
                nearest=&g;distance=lengthSquared(*eye-*other);
            }
        }
        if(!nearest){p.tell("Bring a friend to the counter.");return false;}
        if(offers.contains(nearest->id)){p.tell("Your friend already has an offer.");return false;}
        std::erase_if(offers,[&](const auto &o){return o.second.from==sender.id;});
        if(!++offerSerial)++offerSerial;
        offers[nearest->id]={sender.id,scheduler.simulation_tick()+3600,item,offerSerial,sender.name};
        state.supplies.at(nearest->id).tell("Offer from "+sender.name+" in your Bag");
        p.tell("Offered to "+nearest->name);return true;
    }
    bool accept(const Guest &receiver,const Intent &intent) {
        auto found=offers.find(receiver.id);
        if(found==offers.end() || !at_counter(receiver))return false;
        const auto &offer=found->second;
        if(offer.serial!=intent.offerSerial || offer.item!=intent.slot ||
           offer.until<=scheduler.simulation_tick())return false;
        for(const auto &[session,g]:guests)if(g.id==offer.from && at_counter(g)) {
            auto &dest=state.supplies.at(receiver.id), &src=state.supplies.at(g.id);
            using namespace dangerous_cavern::brook;
            const auto item = static_cast<Supply>(offer.item);
            if (!space(brook.world, *receiver.body, dest, item) ||
                !brook.world.transfer_world_item_stack(*g.body, *receiver.body, supply(item).id, 1))
                return false;
            offers.erase(found);
            src.tell("Offer accepted.");
            dest.tell("Received "+std::string(supply(item).name));
            return true;
        }
        return false;
    }

    GameCommandOutcome command(const GameCommandContext &ctx, const Intent &intent) {
        auto &guest = guests.at(ctx.session);
        update_controller(guest, true, ctx.controlGeneration);
        using enum CommandStatus;
        if (intent.life != guest.life ||
            (guest.area == Area::cave && (intent.generation != state.view.generation ||
                                          intent.attempt != state.view.attempt)))
            return {rejected_actor_ineligible};
        if (intent.action == Action::choose_discipline) {
            if (guest.body) return {rejected_actor_ineligible};
            const auto accepted = choose_discipline(guest, static_cast<Discipline>(intent.slot));
            return {accepted ? committed : rejected_world_not_ready};
        }
        if (guest.crossing==upfall::Crossing::credits && intent.action==Action::skip_scene) {
            guest.skipCredits=true;
            return {committed};
        }
        if (!guest.body || guest.pendingLogin || guest.travelRequested) return {rejected_actor_ineligible};
        auto &local = zone(guest.area);
        auto &world = local.world;
        const auto actor = *guest.body;
        if (world.entity_dead(actor)) {
            if (intent.action != Action::respawn || guest.respawnRequested) return {rejected_actor_ineligible};
            stop_input(guest);
            guest.respawnRequested = true;
            return {committed};
        }
        if (intent.action == Action::respawn) return {rejected_actor_ineligible};
        if (intent.action != Action::reply && intent.action != Action::loot && intent.action != Action::discard)
            guest.motion.aim = intent.aim;
        const auto direction = intent.aim.forward();
        auto &p=state.supplies.at(guest.id);
        if (intent.action == Action::cancel || intent.action == Action::select_slot)
            stop_sweep(guest);
        if(guest.area==Area::cave && state.view.reveal && state.players.at(guest.id).entered) {
            if(intent.action==Action::skip_scene) {state.skipped[guest.id]=true;return {committed};}
            return {rejected_actor_ineligible};
        }
        if(p.work.mode!=Work::idle) {
            using Input=dangerous_cavern::brook::Input;
            if(intent.action==Action::attack || intent.action==Action::release ||
               intent.action==Action::secondary || intent.action==Action::cancel) {
                const auto key=intent.action==Action::attack?Input::press:intent.action==Action::release?Input::release:intent.action==Action::secondary?Input::alternate:Input::cancel;
                dangerous_cavern::brook::input(world,actor,p,key,direction);
                return {committed};
            }
            if(intent.action==Action::ability || intent.action==Action::equipment) return {rejected_actor_ineligible};
            if(intent.action==Action::select_slot || intent.action==Action::interact) p.work.stop();
        }
        switch (intent.action) {
        case Action::travel_orb: {
            const auto orb = static_cast<orbs::Kind>(intent.slot);
            if (!orbs::check(orb, state, guest.id, world, actor, *local.items, guest.area == Area::cave))
                return {rejected_actor_ineligible};
            stop_input(guest);
            guest.orb = orb;
            guest.travelRequested = scheduler.simulation_tick();
            return {committed};
        }
        case Action::equipment:
            if (guest.equipmentReentry > scheduler.simulation_tick())
                return {rejected_actor_ineligible};
            return {local.classEquipment.cast(world, actor, guest.discipline, direction,
                [zone = &local] { return zone->hit_boxes(); },
                [zone = &local](EntityHandle caster, EntityHandle target, bool stun) {
                    return zone->hits.equipment_target(caster, target, stun);
                }) ? committed : rejected_actor_ineligible};
        case Action::skip_scene: return {rejected_actor_ineligible};
        case Action::arrived:
            if(guest.area!=Area::brook)return {rejected_actor_ineligible};
            p.saved.skills.bits|=SkillProgress::arrived;return {committed};
        case Action::eat:
            return {dangerous_cavern::brook::eat(world,actor,p,intent.slot)?committed:rejected_actor_ineligible};
        case Action::discard:
            return {discard_one(world, actor, p, intent.slot) ? committed : rejected_actor_ineligible};
        case Action::loot:
            return {trail::take_loot(world,actor,state,guest.id,intent.slot,intent.offerSerial)
                ? committed : rejected_actor_ineligible};
        case Action::choose_ingredient:
            return {dangerous_cavern::brook::choose_ingredient(world,actor,p,intent.slot)
                ? committed : rejected_actor_ineligible};
        case Action::accept: return {accept(guest,intent)?committed:rejected_actor_ineligible};
        case Action::reply:
            return {dangerous_cavern::reply(world, actor, state, guest.id, static_cast<Reply>(intent.slot),
                                             intent.offerSerial) ? committed : rejected_actor_ineligible};
        case Action::share: return {share(guest,intent.slot)?committed:rejected_actor_ineligible};
        case Action::interact:
            p.end_talk();
            p.end_loot();
            return {world.interact(actor, direction) ? committed : rejected_target_missing};
        case Action::attack:
        case Action::release: {
            const auto item = world.equipped_world_item(actor, EquipmentSlot::main_hand);
            if (!item) return {rejected_target_missing};
            if (world.world_item_id(*item) == magicWand.id && !guest.wandOwner)
                return {rejected_actor_ineligible};
            const auto phase = intent.action == Action::release ? ItemInputPhase::release : ItemInputPhase::press;
            const ItemUseRequest request{*item, direction, WorldItemAction::primary, phase};
            local.items->set_sword_aim(actor, direction);
            return {world.use_world_item(actor, request) ? committed : rejected_actor_ineligible};
        }
        case Action::secondary: {
            if (guest.selectedSlot == magicWand.slot) return {rejected_actor_ineligible};
            const auto next = secondary_action(world, actor, *local.items, &*local.shield, guest.selectedSlot,
                                               guest.discipline, direction);
            if (!next.item) return {rejected_actor_ineligible};
            local.items->set_sword_aim(actor, direction);
            return {world.use_world_item(actor, *next.item) ? committed : rejected_actor_ineligible};
        }
        case Action::assign: {
            const unsigned item=intent.slot/10U;
            if (item>=10 || !local.items->request_for_slot(world,actor,item)) return {rejected_target_missing};
            return {state.supplies.at(guest.id).saved.assign(item,intent.slot%10) ? committed : rejected_invalid_payload};
        }
        case Action::drink:
            return {trail::drink(world,actor,intent.slot!=0) ? committed : rejected_actor_ineligible};
        case Action::buy:
            return {guest.area==Area::brook && trail::buy(world,actor,state.supplies.at(guest.id),intent.slot!=0)
                    ? committed : rejected_actor_ineligible};
        case Action::toggle_shield:
            return {local.shield->toggle(world, actor) ? committed : rejected_target_missing};
        case Action::select_slot: {
            if (intent.slot == magicWand.slot && !guest.wandOwner) return {rejected_target_missing};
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
        case Action::respawn:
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

    void check_crossing(Guest &guest, Zone &local) {
        if (guest.area==Area::brook || !guest.connected || guest.travelRequested || !guest.body) return;
        const auto motion=local.world.actor_motion(*guest.body);
        if (!motion) return;
        const auto &motor=motion->motor;
        if (guest.area==Area::dimension) {
            if (!dimension::returning(motor.feet)) return;
            guest.crossing=upfall::Crossing::returnBank;
        } else {
            const auto route=upfall::route(false,state.supplies.at(guest.id).saved.unlocks & Rewards::strangeMatter);
            if (!guest.jumpArc.step(motor.feet,motor.grounded,route==upfall::Crossing::dimension)) return;
            guest.crossing=route;
            if (guest.crossing==upfall::Crossing::dimension && !realm) {
                realm=std::make_unique<Zone>(dimension::world(dimensionSeed),content,dimension::extent,true,shieldRolls,mode);
                dangerous_cavern::brook::register_supplies(realm->world);
                realm->bind_targets();
                bind_hit_feedback(*realm,Area::dimension);
            }
        }
        guest.skipCredits=false;
        stop_input(guest);
        local.world.cancel_item_cast(*guest.body);
        guest.travelRequested=scheduler.simulation_tick();
    }

    static Area destination_area(const Guest &guest) {
        if (guest.crossing==upfall::Crossing::dimension) return Area::dimension;
        if (guest.crossing==upfall::Crossing::returnBank) return Area::cave;
        if (guest.orb) return *guest.orb == orbs::Kind::matter ? Area::cave : Area::brook;
        return guest.area == Area::brook ? Area::cave : Area::brook;
    }

    Vec3 arrival(const Guest &guest) const {
        if (guest.crossing==upfall::Crossing::dimension) return dimension::landing;
        if (guest.crossing==upfall::Crossing::returnBank) return orbs::ledge(guest.spawnSlot);
        if (guest.crossing==upfall::Crossing::credits) return brook_spawn(guest);
        if (guest.orb)
            return *guest.orb == orbs::Kind::matter ? orbs::ledge(guest.spawnSlot) : brook_spawn(guest);
        if (guest.area == Area::cave) return guest.returnPosition.value_or(brook_spawn(guest));
        if (mode == AdmissionMode::accountPipe) {
            constexpr std::array<float, maxAccountParty> offset{0, 2, -3, 5, -6};
            return knockwater::spawn + Vec3{offset.at(guest.spawnSlot) * kWorldVoxelSize, 0, 0};
        }
        // Advance the second guest along the flat entrance aisle by one cell.
        return knockwater::spawn + Vec3{guest.id % 2 ? 0.F : kWorldVoxelSize, 0.F, 0.F};
    }

    void travel(SessionId session, Guest &guest, GrowthTick tick) {
        if (!guest.travelRequested || !guest.body) return;
        auto &source = zone(guest.area);
        const auto age = tick - *guest.travelRequested;
        auto &bag = state.supplies.at(guest.id);
        const auto abortTravel = [&] {
            if (guest.orb) bag.tell("The way is blocked. Your item is still ready.");
            if (guest.crossing!=upfall::Crossing::none) bag.tell("The way is blocked.");
            guest.crossing={};
            guest.orb.reset();
            guest.travelRequested.reset();
        };
        if (source.world.entity_dead(*guest.body) || age > travelTimeout) {
            abortTravel();
            return;
        }
        if (guest.orb) {
            if (!orbs::check(*guest.orb, state, guest.id, source.world, *guest.body,
                             *source.items, guest.area == Area::cave)) {
                guest.orb.reset();
                guest.travelRequested.reset();
                return;
            }
            if (age < orbs::gatherTicks) return;
        }
        if (guest.crossing==upfall::Crossing::credits && !guest.skipCredits && age<6*kWorldTicksPerSecond)
            return;
        const auto next = destination_area(guest);
        const auto feet = arrival(guest);
        const auto finishOrb = [&] {
            orbs::arrived(*guest.orb, bag, reward_time());
            guest.motion = Motion{next == Area::brook ? brookAim : Aim{orbs::portal_yaw(feet), orbs::portalPitch}};
            guest.orb.reset();
            guest.travelRequested.reset();
        };
        if (next == guest.area) {
            if (!source.world.relocate_actor(*guest.body, feet)) return;
            bag.end_talk();
            bag.end_loot();
            ++guest.life; // Invalidate pre-jump prediction and delayed commands.
            guest.lastHurtTick = 0;
            guest.lastHurtDamage = 0.F;
            guest.lastHurtOrigin.reset();
            guest.appliedInput = guest.queuedInput;
            guest.inputBudget = 1;
            finishOrb();
            return;
        }
        auto &destination = zone(next);
        const auto target = prepare_actor(destination, feet, guest.discipline);
        // A cold cave save may predate the valley. A new terrain column can
        // occupy the old doorway, so validate the whole standing capsule
        // before transferring any inventory or retiring the cave actor.
        const bool returning = guest.area == Area::cave && next == Area::brook &&
                               guest.returnPosition && !guest.orb && guest.crossing == upfall::Crossing::none;
        if (returning && (target ? !destination.world.relocate_actor(*target, feet)
                                 : age > travelTimeout / 2)) {
            if (target) {
                destination.forget_actor(*target);
                (void)destination.world.despawn_game_actor(*target);
            }
            guest.returnPosition.reset();
            guest.returnAim = brookAim;
            return; // Stream the Hearth on the next owner tick.
        }
        if (!target) return; // Streaming is advanced by the regular owner loop.

        const auto previous = *guest.body;
        const auto fromFeet = source.world.entities().get(previous)->position;
        const auto boost = source.items->actor_damage_boost(previous);
        auto &arrivalBoost = destination.items->actor_damage_boost(*target);
        const auto moved = source.world.transfer_actor_to(previous, destination.world, *target);
        if (moved != PlayerTransferResult::success) {
            destination.forget_actor(*target);
            (void)destination.world.despawn_game_actor(*target);
            abortTravel();
            return;
        }
        arrivalBoost = boost;
        arrivalBoost.rebase(source.world.time(), destination.world.time());
        source.disciplines.at(previous).transfer_armed_to(destination.disciplines.at(*target));
        source.forget_actor(previous);
        if (guest.area == Area::brook) {
            guest.returnPosition = fromFeet;
            guest.returnAim = guest.motion.aim;
        }
        if (guest.area == Area::cave) cavern.expedition->withdraw(guest.id);
        bag.end_talk();
        bag.end_loot();
        guest.area = next;
        guest.body = target;
        guest.motion = Motion{next == Area::cave ? caveAim : guest.returnAim};
        if (guest.crossing==upfall::Crossing::dimension) {
            guest.motion=Motion{Aim{0.F,dimension::pitch}};
            bag.saved.unlocks |= Rewards::crossedUpfall;
            bag.tell("Strange Dimension  /  Step into the light behind you to return.");
        } else if (guest.crossing==upfall::Crossing::returnBank) {
            guest.motion=Motion{Aim{orbs::portal_yaw(feet),orbs::portalPitch}};
        } else if (guest.crossing==upfall::Crossing::credits) guest.motion=Motion{brookAim};
        guest.crossing={};
        guest.jumpArc={};
        if (guest.orb) finishOrb();
        guest.travelRequested.reset();
        guest.lastHitTick = guest.lastHurtTick = 0;
        guest.lastHitDamage = guest.lastHurtDamage = 0.F;
        guest.lastHurtOrigin.reset();
        (void)scheduler.set_session_visit(session, {static_cast<std::uint64_t>(next), nextVisit++});
    }

    std::optional<Vec3> respawn_point(const Guest &guest) {
        if (!guest.respawnRequested) return {};
        if (guest.area == Area::brook) return brook_spawn(guest);
        if (guest.area == Area::dimension) return dimension::landing;
        return cavern.expedition->respawn(guest.id);
    }

    void simulate(GrowthTick tick) {
        if (!tickets.empty() && tick % kWorldTicksPerSecond == 0) prune_tickets();
        brook.active.clear();
        cavern.active.clear();
        if (realm) realm->active.clear();
        const auto index_of=[](Area area){ return static_cast<std::size_t>(area)-1; };
        std::array<std::vector<Vec3>, 3> observers;
        std::array<std::vector<Vec3>, 3> destinations;
        for (auto it = guests.begin(); it != guests.end();) {
            const auto session = it->first;
            auto &guest = it->second;
            const auto lifecycle = scheduler.session_lifecycle(session);
            auto &local = zone(guest.area);
            if (!lifecycle || *lifecycle == SessionLifecycle::detached) {
                guest.encounter.finish(tick);
                capture_progress(guest, true);
                cavern.expedition->withdraw(guest.id);
                if (guest.discordId && guest.body) {
                    auto &bag=detachedBags[guest.discordId];
                    bag.inDimension = guest.area == Area::dimension;
                    bag.stock.fill(0);
                    bag.consumables.clear();
                    bag.bag=state.supplies.at(guest.id);
                    bag.bag.work.stop();
                    bag.hunt=state.players.at(guest.id);
                    bag.generation=state.view.generation;
                    bag.equipmentDeadline = std::max(guest.equipmentReentry,
                        tick + ClassEquipment::remaining(local.world, *guest.body, guest.discipline));
                    if (auto roll=state.rolls.find(guest.id);roll!=state.rolls.end()) bag.rolls=roll->second;
                    for (const auto &item:local.world.owned_world_items(*guest.body)) {
                        using namespace dangerous_cavern::brook;
                        if (const auto entry = supply_for_id(item.id))
                            bag.stock[slot(*entry)] = item.quantity;
                        else if (item.id==trail::potion(false) || item.id==trail::potion(true) || item.id=="danger_torch")
                            bag.consumables.emplace_back(item.id);
                    }
                }
                state.rolls.erase(guest.id);
                state.supplies.erase(guest.id);
                state.players.erase(guest.id);
                if (guest.body) {
                    local.forget_actor(*guest.body);
                    (void)local.world.despawn_game_actor(*guest.body);
                }
                it = guests.erase(it);
                continue;
            }
            ++it;
            update_controller(guest, *lifecycle == SessionLifecycle::connected,
                              scheduler.session_control_generation(session).value_or(0));
            if (!guest.body) continue;
            const auto *entity = local.world.entities().get(*guest.body);
            if (!entity) continue;
            const auto index = index_of(guest.area);
            observe_column(observers[index], entity->position);
            if (guest.pendingLogin)
                destinations[index].push_back(*guest.pendingLogin);
            else if (guest.connected && !local.world.entity_dead(*guest.body))
                local.active.push_back(*guest.body);
            if (guest.travelRequested)
                destinations[index_of(destination_area(guest))].push_back(arrival(guest));
            if (const auto point = respawn_point(guest))
                destinations[index].push_back(*point);
        }
        for (std::size_t i = 0; i < observers.size(); ++i)
            for (const auto point : destinations[i]) observe_column(observers[i], point);
        brook.world.stream_actor_positions(observers[0]);
        // Passage destinations and optional combat anchors append only
        // while there is room behind actual players and their checkpoints.
        cavern.expedition->append_destinations(observers[1]);
        cavern.world.stream_actor_positions(observers[1]);
        brook.world.pump();
        cavern.world.pump();
        if (realm) {
            realm->world.stream_actor_positions(observers[2]);
            realm->world.pump();
        }
        for (auto &[_, guest] : guests) {
            if (!guest.body) continue;
            auto &local = zone(guest.area);
            if (guest.pendingLogin) {
                finish_login(guest, tick);
                if (guest.pendingLogin) continue;
                if (guest.connected) local.active.push_back(*guest.body);
            }
            if (const auto point = respawn_point(guest); point && local.world.respawn_actor(*guest.body, *point)) {
                local.classEquipment.cancel(local.world, *guest.body);
                stop_input(guest);
                ++guest.life;
                guest.lastHurtTick = 0;
                guest.lastHurtDamage = 0.F;
                guest.lastHurtOrigin.reset();
                guest.appliedInput = guest.queuedInput;
                guest.inputBudget = 1;
                guest.respawnRequested = false;
                guest.motion = Motion{guest.area == Area::dimension ? Aim{0.F,dimension::pitch} :
                                  guest.area == Area::brook ? brookAim : caveAim};
                local.active.push_back(*guest.body);
            }
            if (local.world.entity_dead(*guest.body)) {
                state.supplies.at(guest.id).end_talk();
                state.supplies.at(guest.id).end_loot();
                local.classEquipment.cancel(local.world, *guest.body);
                if (!guest.inputs.empty() || guest.motionLive) stop_input(guest);
                continue;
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
                if(guest.area==Area::cave && state.view.reveal && state.players.at(guest.id).entered) input={};
                // Older jump/slide commands still land on the next step.
                input.jump_pressed = input.jump_pressed || std::exchange(guest.jump, false);
                input.slide_pressed = input.slide_pressed || std::exchange(guest.slide, false);
                local.items->set_sword_aim(*guest.body, frame.aim.forward());
                (void)local.world.step_actor_motor(*guest.body, input);
                check_crossing(guest,local);
                guest.appliedInput = frame.sequence;
                stepped = true;
            }
            // Repeat at most once per host tick, only on fresh held input. A newer
            // release in a catch-up batch wins even before its motor step runs.
            if (stepped && guest.motion.sweepHeld && (guest.inputs.empty() || guest.inputs.back().sweepHeld) &&
                guest.connected && !guest.travelRequested && !local.world.item_cast(*guest.body) &&
                state.supplies.at(guest.id).work.mode == Work::idle &&
                !(guest.area == Area::cave && state.view.reveal && state.players.at(guest.id).entered)) {
                const auto blade = local.items->slot_variant(guest.selectedSlot);
                const auto item = local.world.equipped_world_item(*guest.body, EquipmentSlot::main_hand);
                if (blade && blade->sweepingSlash && item && local.world.world_item_id(*item) == blade->id)
                    (void)local.world.use_world_item(*guest.body, ItemUseRequest{*item, guest.motion.aim.forward()});
            }
            // With no input stream (menu open, disconnected) the actor still has to
            // obey gravity and water, so it steps once on neutral input.
            if (!stepped && !guest.motionLive) {
                // No input stream: keep gravity and water running on neutral input.
                const MotorInput idle{{}, std::exchange(guest.jump, false), false, 0.F, 0.F,
                                      std::exchange(guest.slide, false)};
                local.items->set_sword_aim(*guest.body, guest.motion.aim.forward());
                (void)local.world.step_actor_motor(*guest.body, idle);
                check_crossing(guest,local);
            }
        }
        brook.step();
        cavern.step();
        if (realm && realm->world.ready()) realm->step();
        if(state.shoal) --state.shoal;
        std::erase_if(offers,[&](const auto &o){
            const auto present=[&](auto id){return std::ranges::any_of(guests,[&](const auto &entry){
                return entry.second.id==id && at_counter(entry.second).has_value();});};
            return o.second.until<=scheduler.simulation_tick() || !present(o.first) || !present(o.second.from);
        });
        for (auto &[session, guest] : guests) {
            if (guest.body && !zone(guest.area).world.entity_dead(*guest.body))
                (void)sync_level_health(zone(guest.area).world, *guest.body,
                                        discipline_health(content.health, guest.discipline));
            if(guest.body && state.supplies.contains(guest.id)) {
                auto &p=state.supplies.at(guest.id);
                if(!guest.connected || guest.travelRequested) p.work.stop();
                dangerous_cavern::brook::tick(zone(guest.area).world,*guest.body,p,guest.area==Area::brook,state.shoal);
            }
            if (diagnostic_trace::enabled() && guest.body && guest.connected && !guest.pendingLogin) {
                const auto &local = zone(guest.area);
                const auto *body = local.world.entities().get(*guest.body);
                const auto xp = local.world.entities().attribute(*guest.body, Attribute::experience, local.world.time());
                if (body && xp)
                    guest.encounter.sample(tick, guest.area == Area::cave, body->position, *xp,
                                           static_cast<unsigned>(local.active.size()), state.view);
            }
            travel(session, guest, tick);
            // Observe committed XP in the current world, even on death or
            // while a reconnectable player is in the disconnect grace period.
            capture_progress(guest);
        }
    }

    GameSnapshotWire snapshot(SessionId session) {
        const auto &self = guests.at(session);
        auto &local = zone(self.area);
        auto &world = local.world;
        PublicView shared{.area = self.area, .tick = scheduler.simulation_tick()};
        if (self.area == Area::dimension) shared.dimensionSeed = dimensionSeed;
        shared.equipmentEffects = local.classEquipment.view(world.time());
        shared.accountSession = mode == AdmissionMode::accountPipe;
        for (const auto &[_, guest] : guests) {
            if (guest.area != self.area || !guest.body) continue;
            if (const auto *entity = world.entities().get(*guest.body)) {
                const auto actor = *guest.body;
                const auto item = world.equipped_world_item(actor, EquipmentSlot::main_hand);
                const auto *attrs=item ? world.world_item_attributes(*item) : nullptr;
                const bool lit=attrs && attrs->effective<bool>(birch_demo::dangerous_item_detail::lit).value_or(false);
                shared.players.push_back({guest.id, entity->position, guest.motion.aim, guest.name, guest.connected,
                    static_cast<std::uint8_t>(guest.discipline), item ? std::string(world.world_item_id(*item)) : "",
                    world.entity_dead(actor), world.mounted_on(actor).has_value(), guest.discordId != 0, lit});
                const auto &work=state.supplies.at(guest.id).work;
                shared.players.back().activity=work.mode;
                shared.players.back().bobber={work.x,work.y,work.z};
                if (guest.orb && guest.travelRequested)
                    shared.players.back().gather = orbs::effect(*guest.orb, shared.tick - *guest.travelRequested);
            }
        }
        const auto boxes = local.hit_boxes();
        const auto addEnemy = [&](EntityHandle actor) {
            const auto *entity = world.entities().get(actor);
            if (!entity || shared.enemies.size() >= wire::maxEnemies) return;
            const auto box = std::ranges::find(boxes, actor, &HitBox::entity);
            const auto point = box == boxes.end() ? entity->position + Vec3{0.F, 1.F, 0.F}
                : (box->start.min + box->start.max) * .5F;
            auto name = local.shades.name(actor);
            std::optional<EnemyPose> visual;
            if (local.training && local.training->owns(actor)) {
                name = TrainingGround::name;
                visual = local.training->visual_pose(world, 1.F);
            } else if (local.troll && local.troll->owns(actor)) {
                name = WoodTroll::name;
                visual = local.troll->visual_pose(world, 1.F);
            } else {
                visual = local.shades.visual_pose(world, actor);
            }
            const auto health = world.entity_health(actor).value_or(0.F);
            const auto range = world.entities().attributeRange(actor, Attribute::health);
            shared.enemies.push_back({entity_id(actor), entity->position, point, health,
                std::string(name), range ? range->maximum : health,
                visual && visual->windingUp, visual.value_or(EnemyPose{})});
        };
        shared.solarHour = local.clock.calendar(world.time()).solarHour;
        if (local.expedition) {
            shared.expedition = state.view;
            const Vec3 eye = self.body ? world.actor_eye(*self.body).value_or(knockwater::spawn) : knockwater::spawn;
            auto &enemies = shared.expedition.enemies;
            std::ranges::stable_sort(enemies, {}, [&](const knockwater::Enemy &enemy) {
                const auto distance = lengthSquared(enemy.feet - eye);
                const bool active = enemy.action >= knockwater::loadRush && enemy.action != knockwater::recover;
                // Include all visible warnings before remote or idle actors.
                return std::pair{distance > 64.F * 64.F ? 2 : active ? 0 : 1, distance};
            });
            if (enemies.size() > wire::maxHunters) enemies.resize(wire::maxHunters);
        } else {
            for (const auto &box : boxes) {
                if (std::ranges::find(shared.enemies, entity_id(box.entity), &EnemyView::id) == shared.enemies.end())
                    addEnemy(box.entity);
            }
        }
        OwnerView owned{.actor = self.id, .inputAck = self.appliedInput};
        owned.life = self.life;
        if (const auto player = state.players.find(self.id); player != state.players.end())
            owned.personal = player->second;
        owned.bag=state.supplies.at(self.id);
        owned.bag.shoalActive=state.shoal!=0;
        if(auto it=offers.find(self.id);it!=offers.end()) {
            owned.bag.offerFrom=it->second.name;
            owned.bag.offerItem=static_cast<std::uint8_t>(it->second.item);
            owned.bag.offerSerial=it->second.serial;
        }
        const auto now=reward_time();
        if (owned.bag.messageUntil<=now) owned.bag.message.clear();
        owned.serverSeconds=now;
        if (self.body) {
            const auto actor = *self.body;
            owned.breathTicks = wire_ticks(world.breath_ticks(actor), kWorldBreathTicks);
            owned.breathSubmerged = world.breath_submerged(actor);
            owned.eye = world.actor_eye(actor).value_or(Vec3{});
            if (const auto motion = world.actor_motion(actor)) {
                const auto &motor = motion->motor;
                owned.motion = MotionView{motor.feet, motor.velocity, motor.slide_remaining,
                    motor.coyote_remaining, motor.buffer_remaining, motor.lowered, motor.slide_armed,
                    motor.grounded, static_cast<std::uint8_t>(motion->water)};
            }
            owned.health = world.entity_health(actor).value_or(0.F);
            owned.experience = world.entities().attribute(actor, Attribute::experience, world.time()).value_or(0.F);
            owned.damageBoostTicks = wire_ticks(local.items->actor_damage_boost(actor).remaining(world.time()),
                birch_demo::dangerous_item_detail::damageBoostSeconds * kWorldTicksPerSecond);
            owned.discipline = static_cast<std::uint8_t>(self.discipline);
            owned.selectedSlot = static_cast<std::uint8_t>(self.selectedSlot);
            if (const auto range = world.entities().attributeRange(actor, Attribute::health))
                owned.maximumHealth = range->maximum;
            owned.shieldEquipped = local.shield->equipped(world, actor);
            owned.shieldRaised = local.shield->raised(world, actor);
            owned.dead = world.entity_dead(actor);
            owned.mounted = world.mounted_on(actor).has_value();
            owned.travelPending = self.pendingLogin.has_value() || self.travelRequested.has_value();
            owned.credits = self.crossing==upfall::Crossing::credits;
            owned.lastHitTick = self.lastHitTick;
            owned.lastHurtTick = self.lastHurtTick;
            owned.lastHitPoint = self.lastHitPoint;
            owned.lastHurtOrigin = self.lastHurtOrigin;
            owned.lastHitDamage = self.lastHitDamage;
            owned.lastHurtDamage = self.lastHurtDamage;
            owned.hitCritical = self.hitCritical;
            const auto aim = self.motion.aim.forward();
            if (const auto item = world.equipped_world_item(actor, EquipmentSlot::main_hand)) {
                owned.heldItem = world.world_item_id(*item);
                // Only this hand owns the private beam. World-wide selection
                // can pick another player's emitter, even when ours is off.
                const auto lamp = world.light_emitters().get(*item);
                if (lamp && lamp->enabled && !owned.dead && !owned.mounted && !owned.travelPending)
                    owned.heldSpot = SpotLight{{owned.eye, lamp->radius, lamp->color}, aim,
                                               lamp->outerCos, lamp->innerCos};
            }
            if (!owned.dead && !owned.mounted && !owned.travelPending) {
                if (const auto focus = world.hover(owned.eye, aim); focus && focus->showPrompt) {
                    owned.focusName = focus->name;
                    owned.focusDetail = focus->detail;
                    owned.focusPickup = focus->pickup;
                    owned.focusInteractable = focus->interactable;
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
                if (attributes && selectedKind && birch_demo::dangerous_item_detail::single_serving(*selectedKind))
                    if (const auto serving = attributes->scalar_range(birch_demo::dangerous_item_detail::serving))
                        owned.heldServings = static_cast<std::uint8_t>(serving->current);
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
            owned.swordDamageScale = local.disciplines.at(actor).sword_damage_scale();
            owned.equipmentCooldown = ClassEquipment::remaining(world, actor, self.discipline);
            if (self.equipmentReentry > shared.tick)
                owned.equipmentCooldown = std::max(owned.equipmentCooldown, static_cast<std::uint16_t>(
                    std::min<GrowthTick>(self.equipmentReentry - shared.tick, maxEquipmentCooldown)));
            if (const auto resource = local.disciplines.at(actor).resource()) {
                owned.resourceCurrent = resource->current;
                owned.resourceMaximum = resource->maximum;
            }
            for (const auto &item : world.owned_world_items(actor)) {
                using namespace dangerous_cavern::brook;
                if (const auto entry = supply_for_id(item.id))
                    owned.stock[slot(*entry)] = item.quantity;
                else if (owned.items.size() < wire::maxItems)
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
        // Keep a rolling window for both clients. A snapshot for the caster
        // must not consume the release before nearby players receive it.
        for (const auto &release : local.wandReleases) {
            const auto caster = identify(self.area, release.caster);
            const auto age = world.time() - release.tick;
            if (caster && age <= wire::maxWandAgeTicks && age <= shared.tick)
                shared.wandReleases.push_back({release.serial, caster, release.origin, release.cue,
                                               static_cast<std::uint8_t>(age)});
        }
        for (auto it = local.impacts.rbegin(); it != local.impacts.rend() && shared.impacts.size() < wire::maxImpacts; ++it)
            shared.impacts.push_back({static_cast<std::uint32_t>(world.time() - it->tick), it->point,
                                      it->incoming, it->tint, it->shell});
        auto projectiles = world.game_projectiles();
        std::ranges::stable_sort(projectiles, {}, [&](const auto &projectile) {
            const auto distance = lengthSquared(projectile.position - owned.eye);
            return std::pair{distance > 64.F * 64.F ? 2 : identify(self.area, projectile.actor) ? 1 : 0, distance};
        });
        for (const auto &projectile : projectiles) {
            if (shared.projectiles.size() == wire::maxProjectiles) break;
            shared.projectiles.push_back({entity_id(projectile.entity), projectile.position, projectile.velocity,
                                          projectile.color, projectile.visualTag, projectile.light,
                                          projectile.acceleration,
                                          identify(self.area, projectile.actor)});
        }
        return {scheduler.snapshot_revision(), scheduler.session_visit(session).value_or(initialVisit),
                encode(shared), encode(owned)};
    }
};

LocalHost::LocalHost(const std::filesystem::path &packDirectory, const std::filesystem::path &assetRoot,
                     AdmissionMode mode)
    : impl_(std::make_unique<Impl>(packDirectory, assetRoot, mode)) {}

LocalHost::~LocalHost() {
    for (auto &[_, guest] : impl_->guests)
        guest.encounter.finish(impl_->scheduler.simulation_tick());
}
void LocalHost::pump_loading() { impl_->brook.world.pump(); impl_->cavern.world.pump(); }
bool LocalHost::ready() const noexcept { return impl_->ready(); }
bool LocalHost::listen(std::uint16_t port, std::string_view bindAddress,
                       std::optional<std::string_view> allowedPeer) {
    if (impl_->mode == AdmissionMode::accountPipe && (port || bindAddress != "127.0.0.1" || allowedPeer))
        return false;
    return ready() && impl_->server.listen(port, bindAddress, allowedPeer);
}
std::uint16_t LocalHost::port() const noexcept { return impl_->server.port(); }
GuestInvite LocalHost::issue_invite() {
    if (impl_->mode != AdmissionMode::invites)
        throw std::logic_error("Account hosts require a private ticket");
    // The active session count is separately bounded by maxParty. A local
    // invite remains usable when a guest leaves and their grace period ends.
    return impl_->scheduler.issue_invite(1024, 720000);
}
std::optional<GuestInvite> LocalHost::issue_account_ticket(std::uint64_t discordId, std::string_view approvedName,
                                                             std::optional<AccountProgress> saved, bool wandOwner) {
    return impl_->issue_account_ticket(discordId, approvedName, saved, wandOwner);
}
void LocalHost::flush_progress() {
    for (const auto &[_, guest] : impl_->guests)
        impl_->capture_progress(guest, true);
}
std::vector<AccountProgressEvent> LocalHost::take_progress_events() {
    std::vector<AccountProgressEvent> events;
    events.reserve(impl_->dirtyAccounts.size());
    for (const auto id : impl_->dirtyAccounts)
        events.push_back({id, impl_->latestProgress.at(id)});
    impl_->dirtyAccounts.clear();
    return events;
}
void LocalHost::step() {
    const bool pose = impl_->scheduler.host_tick() % poseInterval == 0;
    impl_->server.pump_and_step([this](auto tick) { impl_->simulate(tick); }, true, pose);
}
AuthorityMetricsSnapshot LocalHost::metrics() const { return impl_->scheduler.metrics(); }
RuntimeState LocalHost::runtime_state() const noexcept {
    const auto &view = impl_->state.view;
    RuntimeState result{.generation = view.generation, .attempt = view.attempt,
                        .openings = view.openings, .phase = view.phase, .complete = view.complete};
    for (const auto &[_, guest] : impl_->guests) {
        if (!guest.connected || !guest.body || guest.pendingLogin) continue;
        if (guest.area == Area::brook) ++result.brook;
        if (guest.area == Area::cave) ++result.cave;
    }
    return result;
}
std::size_t LocalHost::connected_peers() const noexcept { return impl_->server.connected_peer_count(); }

} // namespace dangerous_cavern::campaign
