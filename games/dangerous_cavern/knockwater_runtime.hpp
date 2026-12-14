#pragma once

#include "knockwater_combat.hpp"
#include "knockwater_props.hpp"
#include "trail_rewards.hpp"

#include <stdexcept>

namespace dangerous_cavern::knockwater {

inline void claim_wand(birch::WorldPlay &world, EntityHandle actor, Personal &owner) {
    if (!owner.eligible || owner.wand)
        return;
    if (world.world_item_request(actor, dungeonWeaponIds[3]) ||
        world.grant_world_item(actor, dungeonWeaponIds[3]))
        owner.wand = true;
}

inline void install_knockwater_entrance(birch::WorldPlay &world,
                                        std::function<void(EntityHandle)> enter,
                                        ExpeditionState &state, Identify identify) {
    const auto door = threshold();
    constexpr Vec3 half{.35F, .35F, .35F};
    if (!world.add_interaction_prop(
            {"Enter Knockwater Cave", {door - half, door + half}, {.35F, .29F, .2F, 1}, {}},
            [enter, identify](EntityHandle actor) {
                if (identify(actor))
                    enter(actor);
            }))
        throw std::logic_error("Failed to install Knockwater entrance");
    auto wand = hearth_wand();
    if (!world.add_interaction_prop(
            {"Reclaim Ice Wand",
             {wand - half, wand + half},
             {.32F, .8F, 1, 1},
             [&state] { return state.view.cleared ? "Take the Ice Wand" : "A hollow in the ice"; }},
            [&state, &world, identify](EntityHandle actor) {
                const auto i = state.players.find(identify(actor));
                if (i != state.players.end()) {
                    claim_wand(world, actor, i->second);
                    if (i->second.wand) state.supplies[i->first].unlock_ice();
                }
            }))
        throw std::logic_error("Failed to install Ice Wand shelf");
}

class ExpeditionRuntime {
    using World = birch::WorldPlay;
    using Tick = birch::GrowthTick;
    using Status = birch::TerrainEditStatus;
    struct Passage {
        EntityHandle actor;
        Vec3 from, to;
        Tick until;
        bool hunt;
    };
    World &world_;
    ExpeditionState &state_;
    ExpeditionView &view_;
    std::function<void(EntityHandle)> leave_;
    Roster roster_;
    Identify identify_;
    Combat combat_;
    std::vector<Passage> passages_;
    std::map<PlayerId, std::uint8_t> down_;
    std::map<PlayerId, Vec3> landings_;
    std::uint8_t desired_{};
    unsigned nextEdit_{};
    Tick retry_{};
    bool pending_{}, bypass_{}, stair_{}, travelling_{}, descending_{}, solo_{};
    EntityHandle carrier_{};
    std::optional<EntityHandle> rider_;
    Tick stalled_{};

    bool near(EntityHandle actor, Vec3 pos, float radius) const {
        const auto *body = world_.entities().get(actor);
        return body && lengthSquared(body->position - pos) <= radius * radius;
    }
    bool active(EntityHandle actor) const {
        const auto players = roster_();
        return std::ranges::find(players, actor) != players.end() && !world_.entity_dead(actor);
    }
    void passage(EntityHandle actor, Vec3 feet, bool hunt = false) {
        if (!active(actor) || world_.mounted_on(actor))
            return;
        if (std::ranges::any_of(passages_, [actor](auto &p) { return p.actor == actor; }))
            return;
        passages_.push_back(
            {actor, world_.entities().get(actor)->position, feet, world_.time() + 1800, hunt});
    }
    void transit() {
        if (solo_) {
            observers_.clear();
            append_destinations(observers_);
            if (!observers_.empty() || streaming_)
                world_.stream_actor_positions(observers_);
            streaming_ = !observers_.empty();
        }
        for (auto i = passages_.begin(); i != passages_.end();) {
            const auto actor = i->actor;
            if (!active(actor) || !near(actor, i->from, 5) || world_.time() > i->until ||
                (i->hunt && (view_.phase != 0 || view_.complete))) {
                i = passages_.erase(i);
                continue;
            }
            if (!world_.relocate_actor(actor, i->to)) {
                ++i;
                continue;
            }
            if (i->to == overlook)
                withdraw(identify_(actor));
            if (i->hunt) {
                // Lock only successfully relocated entrants, including each
                // player's own safe landing for a later phase revival.
                landings_.clear();
                const auto enter = [&](EntityHandle guest, Vec3 feet) {
                    const auto id = identify_(guest);
                    state_.players[id].entered = true;
                    landings_[id] = feet;
                };
                enter(actor, huntLanding);
                constexpr std::array offsets{1.4F, -1.4F, 2.8F, -2.8F};
                std::size_t slot = 0;
                for (const auto guest : roster_()) {
                    if (guest == actor || !near(guest, huntStart, 5) || !active(guest) ||
                        world_.mounted_on(guest))
                        continue;
                    while (slot < offsets.size()) {
                        const auto feet = huntLanding + Vec3{0, 0, offsets[slot++]};
                        if (world_.relocate_actor(guest, feet)) {
                            enter(guest, feet);
                            break;
                        }
                    }
                }
                ++view_.attempt;
                play_encounter_sound(world_, huntLanding,
                                     state_.trueTrack ? EncounterSound::bite : EncounterSound::shade);
                state_.skipped.clear();
                view_.reveal=state_.showScenes ? 960 : 0;
                view_.phase = 1;
                bypass_ = true;
                down_.clear();
            }
            i = passages_.erase(i);
        }
    }
    std::vector<Vec3> observers_;
    bool streaming_{};

    // Only one edit can be outstanding in a WorldPlay. Commit the bit only
    // after the cell, mesh and collision transaction is acknowledged.
    void edit() {
        if (pending_ || desired_ == view_.openings || world_.time() < retry_)
            return;
        for (unsigned n = 0; n < 5; ++n) {
            const auto index = nextEdit_++ % 5;
            const auto bit = static_cast<std::uint8_t>(1U << index);
            if (!((desired_ ^ view_.openings) & bit))
                continue;
            const bool opening = (desired_ & bit) != 0;
            const auto done = [this, bit, opening](Status result) {
                pending_ = false;
                if (result == Status::committed) {
                    if (opening)
                        view_.openings |= bit;
                    else
                        view_.openings &= static_cast<std::uint8_t>(~bit);
                    ++view_.revision;
                    if (opening && bit == 4U)
                        play_encounter_sound(world_, plate, EncounterSound::shell);
                    if (opening && bit == 2U)
                        play_encounter_sound(world_, logJam, EncounterSound::chop);
                } else
                    retry_ = world_.time() + 30;
            };
            const auto changes = edits(world_.definition(), index, opening);
            const auto status = world_.submit_terrain_edit(changes, done);
            if (status == Status::ready || status == Status::preparing)
                pending_ = true;
            else
                done(status);
            return;
        }
    }
    void send_cage(bool down, std::optional<EntityHandle> actor = {}) {
        if (travelling_ || !(view_.rig & 1U))
            return;
        if (actor && !world_.try_mount(*actor, carrier_, view_.cage))
            return;
        rider_ = actor;
        view_.riding = actor.has_value();
        descending_ = down;
        travelling_ = true;
        stalled_ = 0;
    }
    void ride() {
        if (!travelling_)
            return;
        if (rider_ && world_.mounted_on(*rider_) != carrier_) {
            rider_.reset();
            view_.riding = false;
        }
        const auto destination = descending_ ? cageBottom : cageTop;
        const auto delta = destination - view_.cage;
        const auto distance = length(delta);
        constexpr float step = 7.F * birch::kWorldFixedStep;
        const auto next = distance <= step ? destination : view_.cage + delta * (step / distance);
        if (rider_ && !world_.try_step_mount(*rider_, carrier_, next)) {
            if (++stalled_ == 120) {
                descending_ = !descending_;
                stalled_ = 0;
            }
            return;
        }
        if (!rider_ && !world_.try_reset_unoccupied_mount(carrier_, next))
            return;
        view_.cage = next;
        if (distance > step) {
            stalled_ = 0;
            return;
        }
        if (rider_ &&
            !world_.try_dismount(*rider_, carrier_,
                                 (descending_ ? skipBottom : skipTop) + Vec3{0, .04F, 0})) {
            if (++stalled_ == 120) {
                descending_ = !descending_;
                stalled_ = 0;
            }
            return;
        }
        travelling_ = view_.riding = false;
        rider_.reset();
        if (descending_)
            view_.rig |= 2;
        else
            view_.rig &= 1;
    }
    void fresh() {
        if (!view_.complete || pending_ || travelling_ || !passages_.empty())
            return;
        const auto party = roster_();
        if (party.size() != state_.players.size() || party.empty())
            return;
        for (auto guest : party)
            if (!near(guest, spawn, 7) || !state_.players.at(identify_(guest)).ready)
                return;
        combat_.reset();
        const auto old = view_.openings;
        const auto gen = view_.generation + 1;
        view_ = {};
        view_.cage = cageTop;
        view_.generation = gen;
        view_.cleared = true;
        view_.openings = old;
        desired_ = 0;
        (void)world_.try_reset_unoccupied_mount(carrier_, cageTop);
        bypass_ = stair_ = state_.breakRoots = state_.trueTrack = false;
        down_.clear();
        for (auto &[id, p] : state_.players) {
            const auto saved = p;
            p = {};
            p.eligible = saved.eligible;
            p.wand = saved.wand;
            auto &bag = state_.supplies[id];
            bag.end_loot();
            bag.fisheryAccepted = false;
            if (bag.talk == Talk::ned) bag.end_talk();
        }
    }
    std::string hint(Use use) const {
        // Shared prop hints have no viewer argument. Only use personal facts
        // here when there is a single viewer. Otherwise respond on use.
        const auto party = roster_();
        const auto viewer = party.size() == 1 ? state_.players.find(identify_(party.front())) : state_.players.end();
        const auto *personal = viewer != state_.players.end() ? &viewer->second : nullptr;
        switch (use) {
        case Use::log:
            return view_.openings & 1 ? "Passage clear" : desired_ & 1 ? "Timber shifting" : "Roll the log aside";
        case Use::hammer:
            return !view_.fishery ? "Strike the feed hammer" : view_.fishery == 1 ? "Divert the chute next"
                                                                                 : "Hammer running";
        case Use::feed:
            return view_.fishery == 1 ? "Divert the feed"
                   : view_.fishery == 2 ? "Follow the shoal"
                   : view_.fishery    ? "The pond is still"
                                      : "Use the hammer first";
        case Use::west:
        case Use::east: {
            const unsigned bank = use == Use::east ? 1U : 0U;
            if (view_.fishery < 2)
                return "Divert the feed at the Fishery";
            if (view_.fishery >= 3)
                return "Return to Ned for supper";
            if (view_.snags & (1U << bank))
                return bank ? "Try the west bank" : "Try the east bank";
            return gill_exposed(view_, bank) ? "Free the caught gill" : "Call Old Knock, then dodge";
        }
        case Use::supper:
            return view_.fishery >= 3 && !(personal && personal->supperTaken) ? "Ask Ned for supper" : "Talk to Ned";
        case Use::torch:
            return "Take a hand-held torch";
        case Use::load:
            return stair_          ? "Take the return stair"
                   : travelling_   ? "Cage in motion"
                   : view_.rig & 2 ? "Call the cage up"
                   : view_.rig & 1 ? "Send empty cage down"
                                   : "Load the counterweight";
        case Use::releaseTrunk:
            return view_.openings & 2 ? "The trunk spans the gap downstream"
                   : desired_ & 2     ? "The current carries the trunk"
                                      : "Free the timber";
        case Use::board:
        case Use::recall:
            if (travelling_)
                return descending_ ? "Cage descending" : "Cage ascending";
            if (!(view_.rig & 1))
                return "Load the ore chute above";
            if (use == Use::board)
                return view_.rig & 2 ? "Call the cage up" : "Ride down to the gallery";
            return view_.rig & 2 ? "Ride up to the lip" : "Call the cage down";
        case Use::track:
        case Use::echo: {
            if (view_.complete)
                return "Cross to the Tarn";
            if (view_.phase || !passages_.empty())
                return "Hunt in progress";
            const auto nearby = std::ranges::count_if(party, [&](EntityHandle member) {
                return near(member, huntStart, 5) && active(member) && !world_.mounted_on(member);
            });
            return std::string(use == Use::track ? "Ambush the resting Hart" : "Face the alert Hart") +
                   "  /  " + std::to_string(nearby) + " nearby";
        }
        case Use::pass:
            return bypass_ ? "Take the path to the tracks" : "Tracks lead down to the lake";
        case Use::replay:
            return !view_.complete ? "Hunt underway" : personal && personal->ready ? "Cancel readiness"
                                                   : "Restart hunt and reset passages";
        case Use::descend:
            return view_.cleared ? "Return to the Upfall" : "Roots block the way";
        case Use::stair:
            return stair_ ? "Climb to the Flutes" : "Unbar the stair";
        case Use::supply:
            return personal && personal->potion ? "Shelf empty" : "Take a healing potion";
        case Use::berry:
            return "Eat knockberries";
        case Use::ice:
            if (personal && personal->wand)
                return "Ice Wand claimed";
            return personal ? (personal->eligible ? "Search the Hart chest" : "Join and defeat the Hart")
                            : "Check your Ice Wand reward";
        case Use::plate:
            return view_.openings & 4U ? "Jaw open" : desired_ & 4U ? "Jaw lifting" : "Lift the jaw";
        case Use::ascend:
            return "Climb back to the hunt bell";
        case Use::returnHunt:
            return view_.phase && !view_.complete ? "Leave this hunt and its reward"
                                                  : "Climb to the overlook";
        case Use::leave:
            return "Return to Birch Brook";
        }
        return {};
    }
    void use(Station s, EntityHandle actor, unsigned index) {
        if (!active(actor) || !identify_(actor) || world_.mounted_on(actor))
            return;
        const auto id = identify_(actor);
        auto &p = state_.players[id];
        auto &bag = state_.supplies[id];
        switch (s.use) {
        case Use::leave:
            leave_(actor);
            break;
        case Use::replay:
            if (view_.complete) {
                p.ready = !p.ready;
                fresh();
            }
            break;
        case Use::descend:
            if (view_.cleared)
                passage(actor, portalShortcut);
            break;
        case Use::ascend:
            if (view_.cleared || (state_.supplies.at(identify_(actor)).saved.unlocks & Rewards::strangeMatter))
                passage(actor, entranceShortcut);
            break;
        case Use::log:
            if (!(desired_ & 1U)) {
                play_encounter_sound(world_, timber, EncounterSound::chop);
                bag.tell("Two knocks answer downstream. Stop at the Fishery or follow the falls.");
            }
            desired_ |= 1;
            break;
        case Use::supply:
            if (!p.potion &&
                world_.grant_world_item(
                    actor,
                    birch_demo::dangerous_item_spec(birch_demo::DangerousItem::healingPotion).id))
                p.potion = true;
            break;
        case Use::hammer:
            if (!view_.fishery) {
                view_.fishery = 1;
                play_encounter_sound(world_, s.feet, EncounterSound::chop);
                bag.tell("The shoal turns. Divert the chute beside the hammer.");
            }
            break;
        case Use::feed:
            if (view_.fishery == 1) {
                view_.fishery = 2;
                bag.tell("Follow the silverfin past the back door. Sound either bank stone.");
            }
            break;
        case Use::west:
        case Use::east:
            if (view_.fishery == 2) {
                const unsigned bank = s.use == Use::east ? 1U : 0U;
                if (combat_.unsnag(actor)) {
                    bag.tell(view_.fishery == 3 ? "Both gills are free. Ned's got supper on."
                             : bank ? "One line loose. Try the west bank." : "One line loose. Try the east bank.");
                } else if (!(view_.snags & (1U << bank))) {
                    combat_.call_knock(bank);
                    play_encounter_sound(world_, s.feet, EncounterSound::shell);
                    bag.tell("Dodge the rush. Use this stone again while his gill is caught.");
                }
            }
            break;
        case Use::supper:
            bag.begin_talk(actor, Talk::ned, bag.ned_offer(view_.fishery, p.supperTaken));
            break;
        case Use::torch: {
            const auto torch = birch_demo::dangerous_item_spec(birch_demo::DangerousItem::torch).id;
            if (world_.world_item_request(actor, torch) || world_.grant_world_item(actor, torch))
                bag.tell("Torch in your Bag. Hold it to light the way through the Flutes.");
            break;
        }
        case Use::load:
            if (stair_)
                passage(actor, checkpoints[3]);
            else if (!(view_.rig & 1))
                view_.rig |= 1;
            else
                send_cage(!(view_.rig & 2));
            break;
        case Use::board:
        case Use::recall: {
            const bool upper = s.use == Use::board;
            const bool present = upper == !(view_.rig & 2);
            send_cage(present ? upper : !upper, present ? std::optional{actor} : std::nullopt);
            break;
        }
        case Use::releaseTrunk:
            desired_ |= 2;
            break;
        case Use::stair:
            if (stair_)
                passage(actor, skipTop);
            else
                stair_ = true;
            break;
        case Use::plate:
            desired_ |= 4;
            break;
        case Use::pass:
            if (bypass_)
                passage(actor, huntStart);
            break;
        case Use::track:
        case Use::echo:
            if (view_.complete)
                passage(actor, huntLanding);
            else if (!view_.phase && passages_.empty()) {
                state_.trueTrack = s.use == Use::track;
                passage(actor, huntLanding, true);
            }
            break;
        case Use::returnHunt:
            passage(actor, overlook);
            break;
        case Use::ice:
            if (bag.saved.unlocks & Rewards::ice) p.wand = true;
            if (p.eligible && !p.wand) {
                world_.cancel_item_release(actor);
                bag.begin_loot(actor, LootView::hart, 0, loot_bit(LootItem::ice));
            } else {
                bag.end_loot();
                bag.tell(p.wand ? "You already claimed the Ice Wand." : "Defeat the Hart as a hunt entrant.");
            }
            break;
        case Use::berry:
            if (!(view_.berries & (1U << index)) && world_.change_entity_health(actor, 12.F))
                view_.berries |= static_cast<std::uint16_t>(1U << index);
            break;
        }
    }
    void add(Station s, unsigned index = 0) {
        if (!world_.add_interaction_prop(
                {s.name,
                 station_bounds(s),
                 {.4F, .3F, .2F, 1},
                 [this, s] { return hint(s.use); }},
                [this, s, index](EntityHandle actor) { use(s, actor, index); }))
            throw std::logic_error("Could not create Knockwater station");
    }

  public:
    ExpeditionRuntime(World &world, ExpeditionState &state, std::function<void(EntityHandle)> leave,
                      Roster players, Identify identify, Avoided avoided, bool solo = false)
        : world_(world), state_(state), view_(state.view), leave_(std::move(leave)),
          roster_(std::move(players)), identify_(std::move(identify)),
          combat_(world, state, roster_, identify_, std::move(avoided)), solo_(solo) {
        const auto carrier = world_.spawn_mount(cageTop);
        if (!carrier)
            throw std::logic_error("Failed to mount ore cage");
        carrier_ = *carrier;
        view_.cage = cageTop;
        for (auto s : stations)
            add(s);
        for (unsigned i = 0; i < berrySites.size(); ++i)
            add({Use::berry, plant_at(i), "Knockberries"}, i);
    }
    Combat &combat() {
        return combat_;
    }
    const Combat &combat() const {
        return combat_;
    }
    void append_destinations(std::vector<Vec3> &points) const {
        for (const auto &p : passages_)
            if (points.size() < birch::ChunkStreamer::maxAdditionalObservers)
                points.push_back(p.to);
        combat_.append_observers(points);
    }
    void withdraw(PlayerId id) {
        if (auto i = state_.players.find(id); i != state_.players.end())
            i->second.entered = i->second.ready = false;
        down_.erase(id);
    }
    std::optional<Vec3> respawn(PlayerId id) {
        const auto &p = state_.players.at(id);
        const auto arrival = landings_.find(id);
        const auto feet = arrival == landings_.end() ? huntLanding : arrival->second;
        if (p.entered && view_.phase > 0 && view_.phase < 4) {
            const auto [i, inserted] = down_.try_emplace(id, view_.phase);
            if (i->second == view_.phase)
                return {};
            return feet;
        }
        if (view_.phase == 4 && p.eligible && p.checkpoint == 5)
            return feet;
        return checkpoints.at(p.checkpoint);
    }
    void pre_tick() {
        if (!world_.ready())
            return;
        state_.reveal_tick();
        transit();
        ride();
        if (state_.breakRoots)
            desired_ |= 8;
        if (view_.complete)
            desired_ |= 16;
        edit();
    }
    void post_tick() {
        if (!world_.ready())
            return;
        for (auto actor : roster_()) {
            auto &p = state_.players[identify_(actor)];
            if (world_.entity_dead(actor)) {
                if (p.entered && view_.phase > 0 && view_.phase < 4)
                    down_.try_emplace(identify_(actor), view_.phase);
                continue;
            }
            down_.erase(identify_(actor));
            if (!near(actor, spawn, 7))
                p.ready = false;
            for (std::size_t i = p.checkpoint + 1U; i < checkpoints.size(); ++i)
                if (near(actor, checkpoints[i], 7))
                    p.checkpoint = static_cast<std::uint8_t>(i);
        }
        const auto before = view_.phase;
        combat_.step();
        if (before > 0 && before < 4)
            for (auto actor : roster_())
                if (world_.entity_dead(actor))
                    down_.try_emplace(identify_(actor), before);
    }
};
} // namespace dangerous_cavern::knockwater
