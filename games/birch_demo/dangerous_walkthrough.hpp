#pragma once

#include "../shared/dangerous/dangerous_dungeon.hpp"

namespace birch_demo {

// Opt-in native terrain review. The player still uses normal simulation;
// camera cuts only occur on the explicitly requested recording run.
class DangerousWalkthrough {
  public:
    static constexpr unsigned framesPerSecond = 24;
    static constexpr unsigned ticksPerFrame = birch::kWorldTicksPerSecond / framesPerSecond;
    explicit DangerousWalkthrough(bool inspectPages = false) : inspectPages_{inspectPages} {}

    void step(birch::WorldPlay &play, DangerousEncounters &encounters) {
        using namespace birch;
        namespace dd = dangerous_dungeon;
        if (!play.ready() || done()) return;
        constexpr auto duration = 3U * kWorldTicksPerSecond;
        const auto shot = static_cast<std::size_t>(ticks_ / duration);
        const auto phase = ticks_ % duration;
        if (phase == 0 && nextShot_ == shot) {
            const auto &view = views_[shot];
            aim_ = normalized(view.direction);
            if (shot != 0) {
                if (inspectPages_) {
                    const auto room = shot - 1U;
                    // Internal prop QA only: verify a revealed physical page
                    // without asserting this camera pass played the fight.
                    const auto &chest = dd::reliquaries[room];
                    for (auto i=chest.firstGuard;i<chest.firstGuard+chest.guardCount;++i) {
                        for (const auto box:encounters.hit_boxes(play)) {
                            const auto *entity=play.entities().get(box.entity);
                            if (entity && entity->position==dd::enemies[i].feet) {
                                (void)play.change_entity_health(box.entity,-dd::profile(dd::enemies[i].kind).health);
                                break;
                            }
                        }
                    }
                    play.teleport(chest.approach);
                } else {
                    play.teleport(view.feet * kWorldVoxelSize);
                }
            }
            ++nextShot_;
            return;
        }

        std::optional<Vec3> interact;
        if (inspectPages_ && shot>0) {
            const auto room=shot-1U;
            aim_=normalized((phase < 2U*kWorldTicksPerSecond ? dd::chest_center(room)
                                                           : dd::page_in_chest(room))-play.eye());
            if(phase==kWorldTicksPerSecond || phase==2U*kWorldTicksPerSecond)
                interact=aim_;
        }
        play.tick({},interact);
        ++ticks_;
    }

    [[nodiscard]] bool done() const noexcept {return ticks_>=views_.size()*3U*birch::kWorldTicksPerSecond;}
    [[nodiscard]] birch::Vec3 aim() const noexcept {return aim_;}
    [[nodiscard]] unsigned observed_hits() const noexcept {return 0U;}
    [[nodiscard]] bool visible_wand() const noexcept {return false;}

  private:
    struct View {birch::Vec3 feet,direction;};
    static constexpr std::array views_{
        View{{128.5F,44.F,128.5F},{.12F,.07F,-1.F}},
        View{{128.5F,44.05F,105.5F},{0.F,.17F,-1.F}},
        View{{166.5F,39.05F,121.5F},{1.F,-.22F,0.F}},
        View{{170.5F,36.05F,171.5F},{.15F,.22F,1.F}},
        View{dangerous_dungeon::reliquaries[3].approach / birch::kWorldVoxelSize,{.57F,.20F,.81F}},
        View{dangerous_dungeon::reliquaries[4].approach / birch::kWorldVoxelSize,{.85F,.11F,.53F}}
    };
    birch::Vec3 aim_{0.F,0.F,-1.F};
    birch::GrowthTick ticks_{};
    std::size_t nextShot_{};
    bool inspectPages_{};
};
} // namespace birch_demo
