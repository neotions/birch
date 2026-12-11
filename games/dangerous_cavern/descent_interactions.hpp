#pragma once

#include "descent_layout.hpp"
#include "dungeon_encounters.hpp"
#include "dungeon_rewards.hpp"
#include "birch/animation.hpp"

#include <functional>
#include <stdexcept>

namespace dangerous_cavern::descent {

class DescentInteractions {
  public:
    DescentInteractions(birch::WorldPlay &play, const DungeonEncounters &guards,
                        std::uint64_t seed, std::function<void()> leave)
        : play_(play), guards_(guards), rewards_(seed), leave_(std::move(leave)) {
        using namespace birch;
        const auto trolley=play_.spawn_passive_entity(zipBoard);
        if (!trolley) throw std::logic_error("Could not create Rain Gallery zipline");
        trolley_=*trolley;
        for (std::size_t i=0;i<rooms.size();++i) {
            add("Key chest",rooms[i].chest+Vec3{0,.42F,0},{.45F,.42F,.35F},
                {.41F,.29F,.14F,1.F},[this,i] {
                if (!guards_.cleared(play_,i)) return std::string{"Defeat this room's guardians"};
                if (!rewards_.chest(i)->opened) return std::string{"Take the key"};
                const auto &chest=*rewards_.chest(i);
                return chest.weapon&&!chest.claimed?std::string{"Take the weapon"}:std::string{"Empty"};
            },[this,i]{take_key(i);});
        }
        add("Sluice wheel",wheel+Vec3{0,1.08F,0},{.55F,.55F,.28F},
            {.55F,.33F,.14F,1.F},[this]{
            if (turn_.phase()!=0.F && turn_.phase()!=1.F) return std::string{"Turning"};
            return desiredOpen_?std::string{"Close the lower spillway"}:std::string{"Open the lower spillway"};
        },[this]{
            if (turn_.phase()!=0.F&&turn_.phase()!=1.F) return;
            if (desiredOpen_ ? turn_.phase()!=1.F : turn_.phase()!=0.F) return;
            desiredOpen_=!desiredOpen_;
            turn_.retarget(desiredOpen_);
        });
        add("Zipline grip",zipStart+Vec3{0,1.62F,0},{.34F,.27F,.32F},
            {.48F,.30F,.19F,1.F},[this]{
            return riding_?std::string{"In use"}:std::string{"Ride to the basin switchback"};
        },[this]{
            if (!riding_ && lengthSquared(play_.position()-zipBoard)<3.5F &&
                play_.try_mount(trolley_,zipBoard)) {
                ridePosition_=zipBoard;riding_=true;
            }
        });
        add("Boss seal",seal+Vec3{.19F,1.20F,0},{.24F,.49F,.55F},
            {.43F,.29F,.20F,1.F},[this]{
            if (gateOpen_) return std::string{"Open"};
            if (gatePending_) return std::string{"Unsealing"};
            return std::to_string(keys())+" / "+std::to_string(rooms.size())+" keys";
        },[this]{open_gate();});
        add("Return to Birch Brook",exit+Vec3{0,1.25F,0},{.30F,.56F,.56F},
            {.28F,.36F,.34F,1.F},[]{return std::string{"Leave the cavern"};},
            [this]{if(leave_)leave_();});
        add("Return stone",bossReturn+Vec3{0,.55F,0},{.46F,.55F,.46F},
            {.32F,.29F,.33F,1.F},[]{return std::string{"Return to Birch Brook"};},
            [this]{if(leave_)leave_();});
    }

    void step() {
        using namespace birch;
        if (!play_.ready()) return;
        if (!sluiceInitialized_) {
            // The gate is topology only. The receiving pool is a separate
            // authored body; opening the gate never fakes a changing level.
            (void)play_.set_liquid_gates(waterGate);
            sluiceInitialized_=true;
        }
        for (auto &lid:lids_) lid.advance(kWorldFixedStep);
        turn_.advance(kWorldFixedStep);
        if (desiredOpen_!=waterOpen_ && turn_.phase()==(desiredOpen_?1.F:0.F)) {
            const auto closed=desiredOpen_?std::span<const CellCoord>{}:std::span<const CellCoord>{waterGate};
            if (play_.set_liquid_gates(closed)) waterOpen_=desiredOpen_;
        }
        if (!riding_) return;
        if (play_.mounted_on()!=trolley_) {
            if (play_.try_reset_unoccupied_mount(trolley_,zipBoard)) {
                ridePosition_=zipBoard;riding_=false;
            }
            return;
        }
        const auto delta=zipDock-ridePosition_;
        const auto dist=length(delta);
        constexpr float step=6.8F*kWorldFixedStep;
        const auto next=dist<=step?zipDock:ridePosition_+delta*(step/dist);
        if (!play_.try_step_mount(trolley_,next)) {
            // Mount sweeps use the same collision as walking. Falling back
            // to the departure platform is safer than trapping the rider.
            (void)play_.try_dismount(trolley_,zipStart+Vec3{0,.06F,0});
            return;
        }
        ridePosition_=next;
        if(dist<=step) (void)play_.try_dismount(trolley_,zipLand);
    }

    [[nodiscard]] float wheel_phase() const noexcept { return turn_.phase(); }
    [[nodiscard]] Vec3 trolley_position() const noexcept { return ridePosition_; }
    [[nodiscard]] unsigned keys() const noexcept { return static_cast<unsigned>(rewards_.key_count()); }
    [[nodiscard]] bool gate_open() const noexcept { return gateOpen_; }
    [[nodiscard]] bool water_open() const noexcept { return waterOpen_; }
    [[nodiscard]] bool chest_ready(std::size_t i) const {return guards_.cleared(play_,i)&&!rewards_.chest(i)->opened;}
    [[nodiscard]] float chest_phase(std::size_t i) const noexcept {return lids_[i].phase();}

  private:
    void add(std::string_view label, Vec3 p, Vec3 half, birch::Color tint,
             std::function<std::string()> hint, std::function<void()> action) {
        if(!play_.add_interaction_prop({label,{p-half,p+half},tint,std::move(hint)},
            [this,action=std::move(action)](birch::EntityHandle actor) {
                if(actor==play_.player_handle()) action();
            })) throw std::logic_error("Could not create descent prop");
    }
    void take_key(std::size_t i) {
        if (!guards_.cleared(play_,i)) return;
        (void)rewards_.clear(i);
        if(rewards_.open(i)) lids_[i].retarget(true);
        (void)rewards_.claim(i,[this](DungeonWeapon item){
            return play_.grant_world_item(dungeonWeaponIds[static_cast<std::size_t>(item)]).has_value();
        });
    }
    void open_gate() {
        if(keys()!=rooms.size()||gateOpen_||gatePending_) return;
        std::vector<birch::VoxelEdit> edits;
        for (int y=gate.y0;y<gate.y1;++y)
            for (int z=gate.z0;z<gate.z1;++z)
                for (int x=gate.x0;x<gate.x1;++x) {
                    const CellCoord c{x,y,z};
                    edits.push_back({c,0,play_.definition().material(c)});
                }
        const auto status=play_.submit_terrain_edit(edits,[this](birch::TerrainEditStatus result){
            gatePending_=false;
            gateOpen_=result==birch::TerrainEditStatus::committed;
        });
        gatePending_=status==birch::TerrainEditStatus::preparing||status==birch::TerrainEditStatus::ready;
        gateOpen_=status==birch::TerrainEditStatus::committed;
    }
    birch::WorldPlay &play_;
    const DungeonEncounters &guards_;
    DungeonRewards rewards_;
    std::function<void()> leave_;
    std::array<birch::AnimationPlayback,3> lids_{
        birch::AnimationPlayback{24},birch::AnimationPlayback{24},birch::AnimationPlayback{24}};
    birch::AnimationPlayback turn_{78};
    birch::EntityHandle trolley_{};
    Vec3 ridePosition_{zipBoard};
    bool riding_{},sluiceInitialized_{},desiredOpen_{},waterOpen_{},gateOpen_{},gatePending_{};
};
}
