#pragma once

#include "dungeon_encounters.hpp"
#include "dungeon_rewards.hpp"
#include "dungeon_world.hpp"
#include "birch/world_play.hpp"
#include "birch/animation.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <stdexcept>

namespace dangerous_cavern {

// All puzzle, encounter, chest and seal rules are authored by Cavern.
class DungeonInteractions {
  public:
    explicit DungeonInteractions(birch::WorldPlay &play, const DungeonEncounters &encounters,
                                 std::uint64_t seed, std::function<void()> leave)
        : play_(play), encounters_(encounters), rewards_(seed), leave_(std::move(leave)) {
        using namespace birch;
        const auto position = board_position();
        const auto carrier = play_.spawn_passive_entity(position);
        if (!carrier)
            throw std::logic_error("Missing dungeon trolley");
        trolley_ = *carrier;
        feet_ = position;
        liftFeet_=dungeon::liftStart+Vec3{0,.14F,0};
        const auto hoist=play_.spawn_passive_entity(liftFeet_);
        if (!hoist) throw std::logic_error("Missing portal lift transport");
        lift_=*hoist;
        add("Return to Birch Brook", dungeon::exit + Vec3{0.F,1.25F,0.F}, {.27F,.22F,.38F},
            {.28F,.37F,.33F,1.F}, [] { return std::string{}; }, [this] { if (leave_) leave_(); });
        add("Sluice wheel", dungeon::spillwayControl + Vec3{0.F,1.09F,0.F}, {.48F,.48F,.26F},
            {.63F,.37F,.16F,1.F}, [this] {
                if (spillway_.open) return std::string{"Crossing open"};
                if (draining_) return std::string{"Draining"};
                if (!encounters_.cleared(play_,1)) return std::string{"Clear the basin"};
                return std::string{"F to drain"};
            }, [this] {
                if (encounters_.cleared(play_,1)&&!spillway_.open&&!draining_)
                    draining_=true;
            });
        add("Zipline grip", position + Vec3{0.F,1.45F,0.F}, {.19F,.16F,.19F},
            {.52F,.36F,.22F,1.F}, [this, position] {
                if (riding_) return "In use";
                if (!in_boarding_reach(position)) return "Step closer";
                return boardBlocked_ ? "Boarding path blocked" : "F to ride";
            },
            [this, position] {
                if (riding_ || !in_boarding_reach(position))
                    return;
                // The engine still validates the full sweep and destination;
                // this interaction range does not let a rider cross geometry.
                boardBlocked_ = !play_.try_mount(trolley_, position);
                if (!boardBlocked_) {
                    feet_ = position;
                    riding_ = true;
                }
            });
        add("Exit lift", dungeon::liftStart+Vec3{0,1.13F,.34F}, {.39F,.27F,.25F},
            {.71F,.46F,.23F,1}, [this]{return liftRiding_?"In use":"F to ride";},
            [this] {
                if (liftRiding_||!in_boarding_reach(liftFeet_)) return;
                liftRiding_=play_.try_mount(lift_,liftFeet_);
            });
        for (std::size_t i=0; i<dungeon::rooms.size(); ++i) {
            add("Key chest", dungeon::rooms[i].chest + Vec3{0.F,.37F,0.F}, {.40F,.37F,.29F},
                {.31F,.22F,.14F,1.F}, [this,i] {
                    const auto &chest = *rewards_.chest(i);
                    if (!encounters_.cleared(play_,i)) return std::string{"Sealed"};
                    if (chest_ready(i)) return std::string{"Unlocked"};
                    return rewards_.key_count() != 0 && !chest.claimed && chest.weapon
                        ? std::string{"Weapon inside"} : std::string{"Empty"};
                }, [this,i] { open_chest(i); });
        }
        const auto door = dungeon::portalDoor;
        const auto center = (door.min+door.max)*.5F - Vec3{.23F,0.F,0.F};
        add("Portal seal",center,{.10F,.23F,.27F},{.47F,.39F,.243F,1.F},
            [this] { return std::to_string(rewards_.key_count()) + " / 4 keys"; },
            [this] { open_portal(); });
    }

    void step() {
        using namespace birch;
        for (auto &lid:lids_) lid.advance(birch::kWorldFixedStep);
        // Below both bridges there is no walkable exit. Recover the player
        // without destroying the instance or reopening cleared encounters.
        if (play_.ready()&&!play_.player_dead()&&play_.position().y<27.F*kWorldVoxelSize) {
            play_.return_to_spawn();
            return;
        }
        if (draining_&&!spillway_.open&&!spillway_.pending) {
            drainPhase_=std::min(1.F,drainPhase_+birch::kWorldFixedStep/1.6F);
            if (drainPhase_>=1.F) {
                if (drainSubmitted_) {
                    // A rejected terrain edit cannot leave a false open visual.
                    draining_=false;
                    drainSubmitted_=false;
                    drainPhase_=0.F;
                } else {
                    drainSubmitted_=true;
                    open_gate(dungeon::terrain::spillwayGate,spillway_);
                }
            }
        }
        step_lift();
        if (!riding_) return;
        const auto board = board_position();
        if (play_.mounted_on() != trolley_) {
            if (play_.try_reset_unoccupied_mount(trolley_, board)) {
                feet_ = board;
                riding_ = false;
            }
            return;
        }
        const auto landing = dungeon::ziplineEnd + Vec3{0.F,.15F,0.F};
        const auto edge=dungeon::ziplineDrop+Vec3{0.F,.58F,0.F};
        const bool leadIn=feet_.x<edge.x-.001F;
        const auto target=leadIn?edge:landing;
        const auto delta = target-feet_;
        const auto distance = length(delta);
        constexpr auto step = 6.9F*kWorldFixedStep;
        const auto next = distance<=step ? target : feet_+delta*(step/distance);
        if (!play_.try_step_mount(trolley_, next)) return;
        feet_ = next;
        if (!leadIn && distance<=step)
            (void)play_.try_dismount(trolley_, dungeon::ziplineEnd + Vec3{0.F,.06F,0.F});
    }

    [[nodiscard]] birch::Vec3 lift_position() const noexcept { return liftFeet_; }
    [[nodiscard]] bool tensioned() const noexcept { return true; }
    [[nodiscard]] float drain_phase() const noexcept { return spillway_.open?1.F:std::min(drainPhase_,.91F); }
    [[nodiscard]] bool portal_open() const noexcept { return portal_.open; }
    [[nodiscard]] bool spillway_open() const noexcept { return spillway_.open; }
    [[nodiscard]] static constexpr birch::Vec3 board_position() noexcept { return dungeon::ziplineStart+birch::Vec3{0.F,.58F,0.F}; }
    [[nodiscard]] birch::Vec3 trolley_position() const noexcept { return feet_; }
    [[nodiscard]] float chest_phase(std::size_t room) const noexcept { return lids_[room].phase(); }
    [[nodiscard]] bool chest_ready(std::size_t room) const noexcept {
        const auto *chest = rewards_.chest(room);
        return chest && !chest->opened && encounters_.cleared(play_, room);
    }
    [[nodiscard]] unsigned keys() const { return static_cast<unsigned>(rewards_.key_count()); }

  private:
    void step_lift() {
        using namespace birch;
        if (!liftRiding_) return;
        if (play_.mounted_on()!=lift_) {
            const auto start=dungeon::liftStart+Vec3{0,.14F,0};
            if (play_.try_reset_unoccupied_mount(lift_,start)) {
                liftRiding_=false;
                liftFeet_=start;
            }
            return;
        }
        constexpr auto end=dungeon::liftEnd+Vec3{0,.14F,0};
        constexpr auto landing=dungeon::liftLanding+Vec3{0,.06F,0};
        const float dy=end.y-liftFeet_.y;
        if (dy>1e-4F) {
            const auto next=liftFeet_+Vec3{0,std::min(dy,2.75F*kWorldFixedStep),0};
            if (play_.try_step_mount(lift_,next)) liftFeet_=next;
        } else if (play_.try_dismount(lift_,landing) && leave_) leave_();
    }
    [[nodiscard]] bool in_boarding_reach(birch::Vec3 board) const noexcept {
        constexpr float deckReachMetres = 3.F;
        return lengthSquared(play_.position()-board) <= deckReachMetres*deckReachMetres;
    }

    void add(std::string_view label, birch::Vec3 center, birch::Vec3 half, birch::Color color,
             std::function<std::string()> hint, std::function<void()> action) {
        if (!play_.add_interaction_prop({label,{center-half,center+half},color,std::move(hint)},
                [this, action=std::move(action)](birch::EntityHandle actor) {
                    if (actor==play_.player_handle()) action();
                }))
            throw std::logic_error("Failed to install a dungeon interaction");
    }
    void open_chest(std::size_t room) {
        if (!encounters_.cleared(play_,room)) return;
        (void)rewards_.clear(room);
        if (rewards_.open(room)) lids_[room].retarget(true);
        (void)rewards_.claim(room,[this](DungeonWeapon item) {
            return play_.grant_world_item(dungeonWeaponIds[static_cast<std::size_t>(item)]).has_value();
        });
    }
    struct Gate { bool pending{},open{}; };
    void open_gate(dungeon::terrain::Box bounds, Gate &gate) {
        if (gate.open || gate.pending) return;
        const auto edits=dungeon::gate_edits(bounds);
        const auto status=play_.submit_terrain_edit(edits,[state=&gate](birch::TerrainEditStatus result) {
            state->pending=false;
            state->open=result==birch::TerrainEditStatus::committed;
        });
        gate.pending=status==birch::TerrainEditStatus::preparing || status==birch::TerrainEditStatus::ready;
        gate.open=status==birch::TerrainEditStatus::committed;
    }
    void open_portal() {
        if (keys()==4) open_gate(dungeon::terrain::portalGate,portal_);
    }

    birch::WorldPlay &play_;
    const DungeonEncounters &encounters_;
    DungeonRewards rewards_;
    std::array<birch::AnimationPlayback,4> lids_{birch::AnimationPlayback{24},birch::AnimationPlayback{24},
        birch::AnimationPlayback{24},birch::AnimationPlayback{24}};
    birch::EntityHandle trolley_{}, lift_{};
    birch::Vec3 feet_{}, liftFeet_{};
    std::function<void()> leave_;
    float drainPhase_{};
    bool draining_{},drainSubmitted_{};
    Gate spillway_{}, portal_{};
    bool riding_{}, boardBlocked_{}, liftRiding_{};
};

} // namespace dangerous_cavern
