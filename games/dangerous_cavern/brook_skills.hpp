#pragma once

#include "brook_supplies.hpp"
#include "encounter_audio.hpp"
#include "knockwater_state.hpp"

#include <cmath>

namespace dangerous_cavern::brook {
using namespace birch;
using W = Workshop;
constexpr Vec3 at(int x, int y, int z) {
    return {(x + .5F) / 3, y / 3.F, (z + .5F) / 3};
}
struct Station {
    Vec3 feet;
    std::string_view name, action;
};
inline constexpr std::array stations{
    Station{at(1288, 113, 886), "Willow rod", "Fish the landing"},
    Station{at(1285, 113, 887), "Bait basket", "Bait or lift"},
    Station{at(1263, 113, 901), "Practice timber", "Choose a cut"},
    Station{at(1268, 113, 906), "Splitting block", "Split timber"},
    Station{at(1264, 113, 911), "Float bench", "Trade straight stock"},
    Station{at(1313, 123, 934), "Mara's hearth", "Cook fish"},
    Station{at(1318, 123, 934), "Smoking rack", "Smoke or collect"},
    Station{at(1058, 145, 780), "Windfall", "Choose a cut"},
    Station{at(1273, 113, 913), "River rod", "Fish the current"},
    Station{at(1311, 123, 903), "Serving counter", "Share supplies"}};
static_assert(fishCount == noFish);
inline constexpr std::array fishNames{supply(Supply::trout).name, supply(Supply::silverfin).name,
                                      supply(Supply::charFish).name};
inline constexpr unsigned second = kWorldTicksPerSecond;
inline constexpr float panGold = .67F, panWindow = .115F;
inline constexpr unsigned basketTime = second * 90 + 1, smokeTime = second * 75 + 1;
inline bool running(const Workshop &w) {
    return w.mode != Work::idle;
}
inline bool running_rod(Work mode) {
    return mode >= Work::rod && mode <= Work::fight;
}
inline bool is_line(Work mode) {
    return mode >= Work::drift && mode <= Work::fight;
}
inline Vec3 float_at(const Workshop &w) {
    return {w.x, w.y, w.z};
}
inline void move_float(Workshop &w, Vec3 p) {
    w.x = p.x;
    w.y = p.y;
    w.z = p.z;
}
inline bool ready_for_work(WorldPlay &world, EntityHandle actor, const Workshop &w, Vec3 eye) {
    return w.site < stations.size() && world.ready() && !world.entity_dead(actor) &&
           !world.mounted_on(actor) &&
           lengthSquared(eye - stations[w.site].feet) <= (running_rod(w.mode) ? 196.F : 18.F);
}
inline void stow_work(Workshop &work) {
    // Opening the Bag releases gameplay controls. A ready meal waits at the
    // hearth while the player makes room, without spending the ingredient.
    if (work.mode != Work::pan || !work.held)
        work.stop();
}
inline void award(Provisions &p, Skill skill, unsigned amount, std::string result) {
    auto &skills = p.saved.skills;
    const auto level = skills.level(skill), before = skills.xp(skill);
    skills.grant(skill, amount);
    const auto gained = skills.xp(skill) - before;
    if (gained)
        result += "   +" + std::to_string(gained) + " XP";
    if (skills.level(skill) > level)
        result += "   Level " + std::to_string(skills.level(skill));
    p.tell(std::move(result));
}
inline bool space(const WorldPlay &world, EntityHandle actor, Provisions &p, Supply item, unsigned amount = 1) {
    if (quantity(world, actor, item) + amount <= cap)
        return true;
    p.tell("Stack full. Make room for " + std::string(supply(item).name));
    return false;
}
inline unsigned recipe_fish(const WorldPlay &world, EntityHandle actor, const Provisions &p) {
    if (p.selectedFish < fishCount && quantity(world, actor, static_cast<Supply>(p.selectedFish)))
        return p.selectedFish;
    for (unsigned i = 0; i < fishCount; ++i)
        if (quantity(world, actor, static_cast<Supply>(i)))
            return i;
    return noFish;
}
inline bool choose_ingredient(WorldPlay &world, EntityHandle actor, Provisions &p, unsigned item) {
    if (item >= fishCount || !quantity(world, actor, static_cast<Supply>(item)))
        return false;
    p.selectedFish = static_cast<std::uint8_t>(item);
    p.tell("Cooking choice: " + std::string(supplies[item].name));
    return true;
}
inline void station(WorldPlay &world, EntityHandle actor, Provisions &p, unsigned index) {
    if (index >= stations.size() || !world.actor_eye(actor) || world.entity_dead(actor) || world.mounted_on(actor))
        return;
    auto &w = p.work;
    if (running(w)) {
        w.stop();
        return;
    }
    w.site = static_cast<std::uint8_t>(index);
    ++w.serial;
    switch (index) {
    case 0:
    case 8:
        w.mode = Work::rod;
        break;
    case 1:
        if (!w.basket) {
            w.basket = basketTime;
            return p.tell("Basket baited. Return in 90 seconds.");
        }
        if (w.basket > 1)
            return p.tell("The basket is still fishing.");
        if (space(world, actor, p, Supply::trout) && adjust(world, actor, Supply::trout, 1)) {
            w.basket = 0;
            award(p, Skill::fishing, 3, "Basket trout");
        }
        break;
    case 2:
    case 7:
        w.mode = Work::cutting;
        break;
    case 3:
        if (!quantity(world, actor, Supply::timber))
            return p.tell("Cut a length of timber first.");
        w.mode = Work::split;
        break;
    case 4:
        if (p.saved.skills.bits & SkillProgress::floatKit)
            return p.tell("Your cork float is fitted.");
        if (!adjust(world, actor, Supply::stock, -1))
            return p.tell("Alden needs one straight stock for a cork float.");
        p.saved.skills.bits |= SkillProgress::floatKit;
        p.tell("Cork float fitted. Bites last longer.");
        break;
    case 5:
        w.mode = Work::pan;
        // Latch the selected species now. It is spent when the portions are
        // ready to enter the bag. Otherwise use Mara's practice fish.
        w.panFish = static_cast<std::uint8_t>(recipe_fish(world, actor, p));
        if (w.panFish == noFish)
            p.tell("Mara lends a practice fish. Follow the heat meter.");
        else
            p.tell("Cooking " + std::string(fishNames[w.panFish]) + " for Pan fish.");
        break;
    case 6: {
        if (w.smoker > 1)
            return p.tell("Smoke still curls from the rack.");
        if (w.smoker == 1) {
            if (space(world, actor, p, Supply::smoked) && adjust(world, actor, Supply::smoked, 1)) {
                w.smoker = 0;
                award(p, Skill::cooking, 3, "Smoked fish");
            }
            return;
        }
        if (p.saved.skills.level(Skill::cooking) < 5)
            return p.tell("Smoking opens at Cooking 5.");
        const auto fish = recipe_fish(world, actor, p);
        const auto fuel = quantity(world, actor, Supply::kindling) ? Supply::kindling : Supply::stock;
        if (fish == noFish || !quantity(world, actor, fuel))
            return p.tell("Bring fish and kindling or straight stock.");
        const std::array changes{change(static_cast<Supply>(fish), -1), change(fuel, -1)};
        if (!world.change_world_item_stacks(actor, changes))
            break;
        w.smoker = smokeTime;
        p.tell("Smoking " + std::string(fishNames[fish]) + " for 75 seconds.");
        break;
    }
    case 9:
        p.tell("Open your Bag to share supplies.");
        break;
    }
}

inline float grain(const Workshop &w) {
    return .5F + .5F * std::sin(w.age * .018F + (w.serial % 7) * .68F);
}
inline float grain_window(const Workshop &w, unsigned level) {
    return (w.site == 7 ? .097F : .143F) + .009F * level;
}
inline bool rush(const Workshop &w) {
    constexpr std::array periods{440U, 310U, 630U}, lengths{82U, 101U, 176U};
    return w.age % periods[w.species] >= periods[w.species] - lengths[w.species];
}
inline float cast_power(const Workshop &w, unsigned level) {
    return std::clamp(static_cast<float>(w.age) / (level >= 3 ? 115.F : 145.F), 0.F, 1.F);
}
inline Vec3 cast(const Workshop &w, Vec3 eye, Vec3 aim, unsigned level) {
    const float reach = level >= 3 ? 13.F : 10.F;
    return eye + normalized(Vec3{aim.x, 0, aim.z}) * (1.35F + reach * cast_power(w, level));
}
inline bool clear_line(const ColumnRuntime &terrain, Vec3 from, Vec3 to) {
    const auto delta = to - from;
    const auto distance = length(delta);
    if (distance < .01F)
        return true;
    const auto ray = terrain.solid_ray(from, delta, distance);
    return ray.status == QueryStatus::complete && !ray.hit;
}
inline std::optional<LiquidSurface> water_below(const ColumnRuntime &terrain, Vec3 p) {
    // Sample only the local surface beneath this position. Terminate at the
    // first solid so stacked pools behind a floor never become a fishing spot.
    for (int step = 0; step < 15; ++step) {
        const auto probe = p - Vec3{0, step * kWorldVoxelSize, 0};
        const auto water = terrain.liquid_surface(probe);
        if (!water.available)
            return {};
        if (water.supported())
            return water;
        const auto land = terrain.solid_ray(probe, {0, -1, 0}, kWorldVoxelSize);
        if (land.status != QueryStatus::complete || land.hit || water.kind == LiquidKind::falling)
            return {};
    }
    return {};
}
struct CastLanding {
    Vec3 point;
    LiquidSurface water;
};
inline std::optional<CastLanding> cast_target(const ColumnRuntime &terrain, const Workshop &w,
                                              Vec3 eye, Vec3 aim, unsigned level) {
    if (!finite(eye) || !finite(aim) || lengthSquared({aim.x, 0, aim.z}) < .001F)
        return {};
    auto point = cast(w, eye, aim, level);
    const auto water = water_below(terrain, point + Vec3{0, .3F, 0});
    if (!water)
        return {};
    point.y = water->height;
    const auto apex = (point + eye) * .5F + Vec3{0, .58F, 0};
    if (!clear_line(terrain, eye, apex) || !clear_line(terrain, apex, point + Vec3{0, .065F, 0}))
        return {};
    return CastLanding{point, *water};
}
inline unsigned species_for(const CastLanding &landing, unsigned level, bool runningShoal) {
    if ((level >= 5 || runningShoal) && landing.water.turbulence > .24F)
        return 1;
    if (level >= 7 && landing.point.x > 429.F && landing.point.z > 301.5F &&
        landing.water.turbulence <= .24F)
        return 2;
    return 0;
}
inline void reset_rod(Workshop &w) {
    w.stop();
    w.mode = Work::rod;
}
// Cue edges follow committed transitions. A fresh replica snapshot is used
// as its baseline on reconnect, so a completed action does not replay.
inline void observe_work_cues(const Workshop &old, const Workshop &now, WorldSoundFacts *sound,
                              std::uint64_t tick, Vec3 listener, bool cut = false) {
    if (!sound)
        return;
    if (now.mode == Work::bite && old.mode != Work::bite)
        sound->game_cue(tick, float_at(now), encounter_cue_id(EncounterSound::bite));
    else if (now.mode == Work::drift && old.mode == Work::casting)
        sound->game_cue(tick, float_at(now), encounter_cue_id(EncounterSound::bite), .45F);
    if (now.mode == Work::fight && (old.mode != Work::fight || (rush(now) && !rush(old))))
        sound->game_cue(tick, float_at(now), encounter_cue_id(EncounterSound::reel));
    if (cut && now.mode == Work::idle && old.site < stations.size())
        sound->game_cue(tick, stations[old.site].feet, encounter_cue_id(EncounterSound::chop));
    if (old.mode == Work::pan && now.turned != old.turned && old.site < stations.size())
        sound->game_cue(tick, stations[old.site].feet, encounter_cue_id(EncounterSound::sizzle),
                        now.turned ? 1.F : .5F);
    if (now.mode == Work::rod && now.turned && old.mode == Work::fight)
        sound->game_cue(tick, listener, encounter_cue_id(EncounterSound::bite), .8F);
}
[[nodiscard]] inline bool cutting(Work mode) noexcept { return mode == Work::cutting || mode == Work::split; }

inline void observe_audio(const Provisions &before, const Provisions &after, const Stock &oldStock,
                          const Stock &newStock, WorldSoundFacts *sound, std::uint64_t tick, Vec3 listener) {
    const bool cut = cutting(before.work.mode) && (
        newStock[slot(Supply::timber)] > oldStock[slot(Supply::timber)] ||
        newStock[slot(Supply::kindling)] > oldStock[slot(Supply::kindling)] ||
        newStock[slot(Supply::stock)] > oldStock[slot(Supply::stock)]);
    observe_work_cues(before.work, after.work, sound, tick, listener, cut);
}

enum class Input { press, release, cancel, alternate };
inline bool apply_input(WorldPlay &world, EntityHandle actor, Provisions &p, Input input,
                        Vec3 aim) {
    auto &w = p.work;
    if (!running(w))
        return false;
    const auto eye = world.actor_eye(actor);
    if (!eye || !ready_for_work(world, actor, w, *eye)) {
        w.stop();
        return true;
    }
    if (input == Input::cancel) {
        stow_work(w);
        return true;
    }
    if (input == Input::alternate) {
        if (w.mode == Work::fight) {
            w.cool = !w.cool;
            p.tell(w.cool ? "Assisted reeling enabled. Right click to switch back."
                          : "Hold primary to reel.");
        } else if (w.mode == Work::pan)
            w.cool = !w.cool;
        else
            w.stop();
        return true;
    }
    const bool down = input == Input::press;
    const auto &skills = p.saved.skills;
    switch (w.mode) {
    case Work::rod:
        if (down) {
            w.mode = Work::casting;
            w.age = 0;
            w.turned = false;
        }
        break;
    case Work::casting:
        if (!down) {
            const auto level = skills.level(Skill::fishing);
            const auto landing = cast_target(world.terrain(), w, *eye, aim, level);
            reset_rod(w);
            if (!landing) {
                p.tell("Cast into open water.");
                break;
            }
            move_float(w, landing->point);
            w.species = static_cast<std::uint8_t>(species_for(*landing, level, false));
            w.mode = Work::drift;
            ++w.serial;
        }
        break;
    case Work::drift:
        if (down)
            reset_rod(w);
        break;
    case Work::bite:
        if (down) {
            w.mode = Work::fight;
            w.age = 0;
            w.held = true;
            w.progress = .08F;
            w.tension = .2F;
        }
        break;
    case Work::fight:
        w.held = down;
        break;
    case Work::cutting:
    case Work::split:
        if (down && w.age > 35) {
            const auto level = skills.level(Skill::cutting);
            const bool clean = std::abs(grain(w) - .5F) < grain_window(w, level);
            const auto result = w.mode == Work::cutting ? Supply::timber
                : clean && level >= 3 ? Supply::stock : Supply::kindling;
            const bool masterwork = result == Supply::stock && level >= 10;
            const int count = masterwork ? 3 : clean && level >= 7 ? 2 : 1;
            if (!space(world, actor, p, result, static_cast<unsigned>(count)))
                break;
            const std::array changes{change(result, count), change(Supply::timber, -1)};
            if (w.mode == Work::split) {
                if (!quantity(world, actor, Supply::timber)) {
                    w.stop();
                    return true;
                }
            }
            const auto size = w.mode == Work::split ? 2U : 1U;
            if (!world.change_world_item_stacks(actor, std::span{changes}.first(size)))
                break;
            award(p, Skill::cutting, clean ? (w.site == 7 ? 20U : 15U) : 10U,
                  masterwork ? "Masterwork straight stock" : std::string(supply(result).name));
            w.stop();
        }
        break;
    case Work::pan: {
        if (!down || w.heat < .32F)
            break;
        const bool practice = w.panFish == noFish;
        const auto fish = static_cast<Supply>(w.panFish);
        if (!practice && !quantity(world, actor, fish)) {
            w.stop();
            p.tell("That fish is no longer in your bag.");
            break;
        }
        if (!w.turned) {
            w.turned = true;
            w.progress = w.heat;
            w.heat = 0;
        } else {
            const bool clean = std::abs(w.progress - panGold) < panWindow &&
                               std::abs(w.heat - panGold) < panWindow;
            const auto level = skills.level(Skill::cooking);
            const bool signature = !practice && clean && level >= 10;
            const int count = signature ? 3 : !practice && clean && level >= 3 ? 2 : 1;
            // Keep the portions ready at their current doneness when the bag
            // is full. The ingredient and output commit together on pickup.
            const std::array changes{change(Supply::pan, count), change(fish, -1)};
            if (!space(world, actor, p, Supply::pan, static_cast<unsigned>(count)) ||
                !world.change_world_item_stacks(actor, std::span{changes}.first(practice ? 1U : 2U))) {
                w.held = true;
                p.tell("Pan fish ready. Make room in the Bag, then collect.");
                break;
            }
            award(p, Skill::cooking,
                  practice ? 3U
                  : clean   ? 15U
                            : 10U,
                  std::to_string(count) + " Pan fish added to the Bag");
            w.stop();
        }
        break;
    }
    default:
        break;
    }
    return true;
}
inline bool input(WorldPlay &world, EntityHandle actor, Provisions &p, Input key, Vec3 aim) {
    const auto before = p.work;
    // Count the active recipe's outputs without the timber spent by splitting.
    const auto output = [&] {
        return before.mode == Work::split
            ? quantity(world, actor, Supply::kindling) + quantity(world, actor, Supply::stock)
            : quantity(world, actor, Supply::timber);
    };
    const auto previousOutput = cutting(before.mode) ? output() : 0U;
    const bool handled = apply_input(world, actor, p, key, aim);
    if (handled && key != Input::cancel)
        observe_work_cues(before, p.work, world.sound_facts(), world.time(),
                          world.actor_eye(actor).value_or(Vec3{}),
                          cutting(before.mode) && output() > previousOutput);
    return handled;
}
inline void work_timers(Workshop &w) {
    if (w.basket > 1)
        --w.basket;
    if (w.smoker > 1)
        --w.smoker;
    if (w.lockout)
        --w.lockout;
}
inline void fish_motion(const ColumnRuntime &terrain, Workshop &w, Vec3 delta, Vec3 eye) {
    // Keep contact across stepped water without mistaking a bank or a
    // submerged obstruction for the next reachable surface.
    auto candidate = float_at(w) + delta;
    const auto next = water_below(terrain, candidate + Vec3{0, .23F, 0});
    if (next && std::abs(next->height - w.y) < .43F) {
        candidate.y = next->height;
        const auto witness = candidate + Vec3{0, .045F, 0};
        // Near the bank a few centimetres can put the line behind its lip.
        // Hold the fish at the last clear point while the angler lands it.
        if (clear_line(terrain, float_at(w) + Vec3{0, .045F, 0}, witness) &&
            clear_line(terrain, eye, witness + Vec3{0, .026F, 0}))
            move_float(w, candidate);
    }
}
inline void finish_fish(WorldPlay &world, EntityHandle actor, Provisions &p, std::uint32_t &shoal) {
    auto &w = p.work;
    const auto item = static_cast<Supply>(w.species);
    const bool landed = w.species < fishCount && space(world, actor, p, item) && adjust(world, actor, item, 1);
    if (landed) {
        const auto level = p.saved.skills.level(Skill::fishing);
        const auto cm = 14U + w.species * 17U + ((w.age * 17U + w.serial * 13U) % 23U) + level * 2U;
        p.saved.skills.land(w.species, cm);
        if (w.species == 1)
            shoal = second * 35;
        const auto trophy = level >= 10 && cm >= 52 ? "Trophy " : "";
        award(p, Skill::fishing, w.species ? 20U : 10U,
              trophy + std::string(fishNames[w.species]) + "   " + std::to_string(cm) + " cm");
    }
    reset_rod(w);
    // The held catch is a brief pose. Beginning another cast always clears it.
    w.turned = landed;
}
inline void tick_work(WorldPlay &world, EntityHandle actor, Provisions &p, bool inBrook,
                      std::uint32_t &shoal) {
    auto &w = p.work;
    work_timers(w);
    if (!running(w))
        return;
    const auto eye = world.actor_eye(actor);
    if (!inBrook || !eye || !ready_for_work(world, actor, w, *eye)) {
        w.stop();
        return;
    }
    ++w.age;
    if (w.mode == Work::pan) {
        if (w.held)
            return;
        w.heat += w.cool ? .0013F : .0032F;
        if (w.heat > 1.F) {
            w.stop();
            p.tell("It burned. Move to the cooler edge with secondary.");
        }
        return;
    }
    if (!is_line(w.mode))
        return;
    const auto &terrain = world.terrain();
    const auto water = terrain.liquid_surface(float_at(w) - Vec3{0, .065F, 0});
    if (!water.supported()) {
        reset_rod(w);
        return p.tell("The float lost contact with the water.");
    }
    if (w.age % 10 == 0 && (lengthSquared(*eye - float_at(w)) > 17.F * 17.F ||
                            !clear_line(terrain, *eye, float_at(w) + Vec3{0, .07F, 0}))) {
        reset_rod(w);
        return p.tell("The line went slack. Cast again.");
    }
    if (w.mode == Work::drift) {
        fish_motion(terrain, w, water.current * .006F, *eye);
        if (shoal && water.turbulence > .20F)
            w.species = 1;
        if (w.age > 125 + ((w.serial * 139U) % 238U)) {
            w.mode = Work::bite;
            w.age = 0;
        }
        return;
    }
    if (w.mode == Work::bite) {
        if (w.age > 185U + ((p.saved.skills.bits & SkillProgress::floatKit) ? 65U : 0U)) {
            reset_rod(w);
            p.tell("The fish dropped the bait. Cast again.");
        }
        return;
    }
    const bool run = rush(w);
    const bool reeling = w.cool ? !run : w.held;
    const auto towards = normalized(Vec3{eye->x - w.x, 0.F, eye->z - w.z});
    const auto across = cross(towards, {0.F, 1.F, 0.F});
    const auto motion = towards * (reeling && !run ? .031F
                                   : run           ? -.018F
                                                   : 0.F) +
                        across * ((run ? .028F : .009F) * std::sin(w.age * .013F + w.species));
    fish_motion(terrain, w, motion + water.current * .003F, *eye);
    const auto level = p.saved.skills.level(Skill::fishing);
    const auto saferAngle = std::abs(dot(normalized(water.current), across));
    const float relax = run ? .0055F : .008F;
    const float pull = run ? (w.species ? .010F : .006F) : .00049F + water.turbulence * .00031F;
    w.tension = std::max(0.F, w.tension + (reeling ? pull : -relax));
    const float gain = (w.species ? .00075F : .00142F) * (1.F + .14F * saferAngle + .023F * level);
    w.progress = std::max(0.F, w.progress + (reeling && !run ? gain : -.00013F));
    if (w.tension >= 1.F || w.age >= second * 44U) {
        reset_rod(w);
        return p.tell("The line snapped. Ease off when the fish surges.");
    }
    if (w.progress >= 1.F)
        finish_fish(world, actor, p, shoal);
}
inline void tick(WorldPlay &world, EntityHandle actor, Provisions &p, bool inBrook,
                 std::uint32_t &shoal) {
    const auto before = p.work;
    tick_work(world, actor, p, inBrook, shoal);
    if (is_line(before.mode))
        observe_work_cues(before, p.work, world.sound_facts(), world.time(),
                          world.actor_eye(actor).value_or(Vec3{}));
}
inline bool eat(WorldPlay &world, EntityHandle actor, Provisions &p, unsigned meal) {
    auto &w = p.work;
    if (meal > 1 || running(w) || world.entity_dead(actor))
        return false;
    if (w.lockout) {
        p.tell("Wait until you are out of combat to eat.");
        return false;
    }
    const auto item = meal ? Supply::smoked : Supply::pan;
    if (!quantity(world, actor, item)) {
        p.tell("Your bag has no portions left.");
        return false;
    }
    const auto hp = world.entity_health(actor);
    const auto range = world.entities().attributeRange(actor, Attribute::health);
    if (!hp || !range || *hp >= range->maximum) {
        p.tell("Health is full.");
        return false;
    }
    const float healing = meal ? (p.saved.skills.level(Skill::cooking) >= 7 ? 42.F : 34.F) : 19.F;
    if (!world.change_entity_health(actor, healing))
        return false;
    (void)adjust(world, actor, item, -1);
    p.tell(meal ? "A smoked portion." : "A warm pan fish.");
    return true;
}
inline bool discard(WorldPlay &world, EntityHandle actor, Provisions &p, unsigned item) {
    if (item >= supplyCount || !adjust(world, actor, static_cast<Supply>(item), -1))
        return false;
    p.tell("Discarded one " + std::string(supplies[item].name) + ".");
    return true;
}
} // namespace dangerous_cavern::brook
