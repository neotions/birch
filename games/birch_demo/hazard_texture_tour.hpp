#pragma once

#include "hazard_rules.hpp"
#include "flashlight_item.hpp"
#include "birch/world_play.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <iostream>
#include <string_view>
#include <vector>

namespace birch_demo {

// This is an opt-in recording route, not live game logic. It uses the same
// fixed-tick avatar, terrain collision, interaction ray and item use as play.
class HazardTextureTour {
public:
    void step(birch::WorldPlay &play, HazardRules &rules) {
        using namespace birch;
        if (!play.ready() || done())
            return;
        const auto tick = [&](MotorInput input={}, std::optional<Vec3> use={}, std::optional<ItemUseRequest> item={}) {
            play.tick(input, use, item);
            rules.update(play);
            ++ticks_;
        };
        const float t = static_cast<float>(ticks_) * kWorldFixedStep;
        if (t < 4.F) {
            Vec3 pickup = hazardous_flashlight_pickup(play.definition().spawn()) + Vec3{0.F,.18F,0.F};
            for (const auto &figure : play.figures())
                if (figure.name == "Flashlight") {
                    pickup = (figure.bounds.min + figure.bounds.max) * .5F;
                    break;
                }
            approach_view(pickup - play.eye());
            if (t > 2.F && !flashlight_use(play)) {
                const auto found = play.hover(play.eye(), aim_);
                if (found && found->name == "Flashlight") {
                    tick({}, aim_); // F takes this same interaction path.
                    return;
                }
            }
            if (t > 3.4F) {
                if (const auto use = flashlight_use(play); use && !flashlight_on(play)) {
                    (void)play.set_equipped_world_item(use->item);
                    tick({}, {}, use);
                    return;
                }
            }
            tick();
            return;
        }
        if (!flashlight_on(play))
            throw std::runtime_error("Texture recording could not pick up and turn on the Flashlight");
        if (t < 10.F) {
            const Vec3 p = play.position();
            approach_view(normalized(Vec3{.20F * std::sin(t * 1.45F), -.9F, 1.F}));
            mark(play, aim_, "hazardous:dry_trail", dirt_);
            tick({toward(planar({488,555}) - p, .36F)});
            return;
        }
        if (t < 20.F) {
            const auto bark = planar({497,559});
            const float base = static_cast<float>(play.definition().ground_height(498,559)) * kWorldVoxelSize;
            approach_view(Vec3{bark.x, base + 1.32F + .38F * std::sin((t - 10.F) * .50F), bark.z} - play.eye());
            mark(play, aim_, "hazardous:buttress_bark", bark_);
            tick({toward(planar({491,559}) - play.position(), .31F)});
            return;
        }
        // An editorial cut after the trail segment. The low side of the
        // opposite bluff was checked against the authored terrain profile.
        if (t >= 43.F) {
            if (!stoneTarget_) {
                const auto id = play.definition().materials().find("birch:stone");
                if (!id) throw std::runtime_error("stone material missing from texture tour");
                for (int z : {608,610,607,609,611})
                    for (int x : {532,531,533,530,534,529,535})
                        for (int y : {41,42,43,40,39,44}) {
                            if (stoneTarget_) continue;
                            auto camera = planar({x,z});
                            camera.y = (static_cast<float>(y)+.5F)*kWorldVoxelSize;
                            const auto here = play.definition().material({x,y,z});
                            if (play.definition().materials()[here].visible) continue;
                            for (int yt : {43,42,44,41,40}) {
                                auto p = planar({x,604});
                                p.y=(static_cast<float>(yt)+.5F)*kWorldVoxelSize;
                                const auto ray=play.terrain().visible_ray(camera, normalized(p-camera), 4.F);
                                if (ray.hit && ray.hit->material == *id) {
                                    camera_ = camera;
                                    stoneTarget_ = p;
                                    aim_ = normalized(p-camera);
                                    stone_=true;
                                    std::cout << "Texture recording sightline: birch:stone at tick " << play.time() << '\n';
                                    break;
                                }
                            }
                        }
                if (!stoneTarget_) throw std::runtime_error("no loaded stone sightline for demo cut");
            }
            const auto p = *stoneTarget_ + Vec3{.23F*std::sin(t*.8F), .11F*std::sin(t*.61F), 0.F};
            approach_view(p-*camera_);
            tick();
            return;
        }
        constexpr std::array trail{Stop{489,563}, Stop{492,573}, Stop{495,588}, Stop{505,597},
                                   Stop{505,603}, Stop{503,610}, Stop{504,615}};
        if (leg_ < trail.size()) {
            const auto delta = planar(trail[leg_])-play.position();
            const auto drive = toward(delta,.53F);
            if (lengthSquared(drive) < .01F)
                ++leg_;
            else
                approach_view(drive + Vec3{0.F,-.075F,0.F});
            tick({drive});
        } else {
            const auto target = planar({521,633}) + Vec3{0.F,play.eye().y-.8F,0.F};
            approach_view(target-play.eye());
            tick();
        }
    }

    [[nodiscard]] bool done() const { return ticks_ >= 60 * birch::kWorldTicksPerSecond; }
    [[nodiscard]] birch::Vec3 aim() const { return aim_; }
    [[nodiscard]] std::optional<birch::Vec3> camera() const { return camera_; }
    [[nodiscard]] bool verified() const { return dirt_ && bark_ && stone_; }
private:
    struct Stop {
        int x, z;
        bool operator==(const Stop &) const = default;
    };
    struct BlockedStep { Stop start, end; };
    static Stop stop_at(birch::Vec3 p) {
        return {static_cast<int>(std::floor(p.x / birch::kWorldVoxelSize)),
                static_cast<int>(std::floor(p.z / birch::kWorldVoxelSize))};
    }
    static birch::Vec3 planar(Stop s) {
        return {(static_cast<float>(s.x)+.5F)*birch::kWorldVoxelSize, 0.F,
                (static_cast<float>(s.z)+.5F)*birch::kWorldVoxelSize};
    }
    static birch::Vec3 toward(birch::Vec3 delta, float speed) {
        delta.y = 0.F;
        if (birch::lengthSquared(delta) < .0144F)
            return {};
        return birch::normalized(delta) * speed;
    }
    void approach_view(birch::Vec3 direction) {
        if (birch::lengthSquared(direction) > .0001F)
            aim_ = birch::normalized(birch::lerp(aim_, birch::normalized(direction), .024F));
    }
    static void mark(const birch::WorldPlay &play, birch::Vec3 aim, std::string_view name, bool &seen) {
        if (seen)
            return;
        const auto id = play.definition().materials().find(name);
        const auto ray = play.terrain().visible_ray(play.eye(), aim, 6.F);
        if (id && ray.hit && ray.hit->material == *id) {
            seen = true;
            std::cout << "Texture recording sightline: " << name << " at tick " << play.time() << '\n';
        }
    }
    std::optional<birch::Vec3> camera_, stoneTarget_;
    birch::Vec3 aim_{0.F,-.22F,1.F};
    std::uint64_t ticks_{};
    std::size_t leg_{};
    bool dirt_{}, bark_{}, stone_{};
};
} // namespace birch_demo
