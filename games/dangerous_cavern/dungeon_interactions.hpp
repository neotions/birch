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
        : play_(play), encounters_(encounters), rewards_(seed) {
        using namespace birch;
        const auto position = dungeon::ziplineStart + Vec3{0.F,.27F,0.F};
        const auto carrier = play_.spawn_passive_entity(position);
        if (!carrier)
            throw std::logic_error("Missing dungeon trolley");
        trolley_ = *carrier;
        feet_ = position;
        add("Return to Birch Brook", dungeon::exit + Vec3{0.F,1.25F,0.F}, {.27F,.22F,.38F},
            {.28F,.37F,.33F,1.F}, [] { return std::string{}; }, std::move(leave));
        add("Jammed pulley", dungeon::pulleyHandle, {.36F,.37F,.39F},
            {.32F,.26F,.19F,1.F}, [this] { return jammed_ ? "F to pull the wedge" : "Pulley freed"; },
            [this] { jammed_ = false; });
        add("Winch", dungeon::winchHandle, {.36F,.38F,.39F},
            {.38F,.28F,.19F,1.F}, [this] {
                if (jammed_) return "Free the jammed pulley first";
                return tensioned_ ? "Cable tensioned" : "F to tension";
            },
            [this] { if (!jammed_) tensioned_ = true; });
        add("Zipline grip", position + Vec3{0.F,1.45F,0.F}, {.19F,.16F,.19F},
            {.52F,.36F,.22F,1.F}, [this, position] {
                if (jammed_) return "Free the jammed pulley";
                if (!tensioned_) return "Tension the winch";
                if (riding_) return "In use";
                if (!in_boarding_reach(position)) return "Step closer";
                return boardBlocked_ ? "Boarding path blocked" : "F to ride";
            },
            [this, position] {
                if (!tensioned_ || riding_ || !in_boarding_reach(position))
                    return;
                // The engine still validates the full sweep and destination;
                // this interaction range does not let a rider cross geometry.
                boardBlocked_ = !play_.try_mount(trolley_, position);
                if (!boardBlocked_) {
                    feet_ = position;
                    riding_ = true;
                }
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
        if (!riding_) return;
        const auto board = dungeon::ziplineStart + Vec3{0.F,.27F,0.F};
        if (play_.mounted_on() != trolley_) {
            if (play_.try_reset_unoccupied_mount(trolley_, board)) {
                feet_ = board;
                riding_ = false;
            }
            return;
        }
        const auto landing = dungeon::ziplineEnd + Vec3{0.F,.15F,0.F};
        const auto delta = landing-feet_;
        const auto distance = length(delta);
        constexpr auto step = 6.9F*kWorldFixedStep;
        const auto next = distance<=step ? landing : feet_+delta*(step/distance);
        if (!play_.try_step_mount(trolley_, next)) return;
        feet_ = next;
        if (distance<=step)
            (void)play_.try_dismount(trolley_, dungeon::ziplineEnd + Vec3{0.F,.06F,0.F});
    }

    [[nodiscard]] bool jammed() const noexcept { return jammed_; }
    [[nodiscard]] bool tensioned() const noexcept { return tensioned_; }
    [[nodiscard]] birch::Vec3 trolley_position() const noexcept { return feet_; }
    [[nodiscard]] float chest_phase(std::size_t room) const noexcept { return lids_[room].phase(); }
    [[nodiscard]] bool chest_ready(std::size_t room) const noexcept {
        const auto *chest = rewards_.chest(room);
        return chest && !chest->opened && encounters_.cleared(play_, room);
    }
    [[nodiscard]] unsigned keys() const { return static_cast<unsigned>(rewards_.key_count()); }

  private:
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
    void open_portal() {
        if (keys()!=4 || portalPending_ || portalOpen_) return;
        const auto edits = dungeon::portal_edits();
        const auto status = play_.submit_terrain_edit(edits,[this](birch::TerrainEditStatus result) {
            portalPending_ = false;
            portalOpen_ = result == birch::TerrainEditStatus::committed;
        });
        portalPending_ = status == birch::TerrainEditStatus::preparing || status == birch::TerrainEditStatus::ready;
        portalOpen_ = status == birch::TerrainEditStatus::committed;
    }

    birch::WorldPlay &play_;
    const DungeonEncounters &encounters_;
    DungeonRewards rewards_;
    std::array<birch::AnimationPlayback,4> lids_{birch::AnimationPlayback{24},birch::AnimationPlayback{24},
        birch::AnimationPlayback{24},birch::AnimationPlayback{24}};
    birch::EntityHandle trolley_{};
    birch::Vec3 feet_{};
    bool jammed_{true}, tensioned_{}, riding_{}, boardBlocked_{}, portalPending_{}, portalOpen_{};
};

} // namespace dangerous_cavern
