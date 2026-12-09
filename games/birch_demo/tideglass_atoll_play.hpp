#pragma once

#include "tideglass_atoll.hpp"
#include "birch/flight_motion.hpp"
#include "birch/world_play.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace birch_demo {

inline constexpr std::string_view kSunstoneTorchId = "tideglass:sunstone_torch";
inline constexpr std::string_view kSunstoneTorchName = "Sunstone Torch";
inline constexpr std::size_t kTideglassTorchSlot = 0;

inline constexpr birch::ItemAttributeId kSunstoneCharge{0};
inline constexpr birch::ItemAttributeId kSunstoneDrainRate{1};
inline constexpr birch::ItemAttributeId kSunstoneLit{2};
inline constexpr birch::ItemAttributeId kSunstoneTint{3};

// Lightweight coastal wind-glider built strictly on birch::step_flight_motion
// and WorldPlay's mount/collision/streaming contracts.
class TideglassGlider {
  public:
    using Input = birch::FlightControls;
    enum class Blocked { none, streaming, terrain, rider };
    struct Pose {
        birch::Vec3 position, forward, right, up;
        float throttle{}, speed{}, heading{};
        bool grounded{};
        Blocked blocked{};
    };

    static constexpr float kBodyHeight = .52F;
    static constexpr float kGearSkin = .018F;
    static constexpr birch::Vec3 kSeatOffset{0.F, .14F, .05F};

    // High-lift coastal glider with a gentle sunstone thermal boost on W.
    static constexpr birch::FlightTuning kTuning{
        .powerResponse = 3.6F,
        .thrust = 4.9F,
        .gravity = 9.81F,
        .maxSpeed = 24.F,
        .pitchLimit = .35F,
        .groundPitchLimit = .18F,
        .bankLimit = .72F,
        .pitchResponse = 3.5F,
        .bankResponse = 3.6F,
        .stallPitchDrop = .16F,
        .stallRecoveryPitchLimit = .95F,
        .liftScale = .135F,
        .liftAtZero = .48F,
        .liftSlope = 4.5F,
        .maxLiftCoefficient = 1.60F,
        .stallAngle = .29F,
        .detachedAngle = .55F,
        .stallLiftFactor = .32F,
        .parasiticDrag = .0085F,
        .inducedDrag = .0045F,
        .stalledDrag = .028F,
        .sideDamping = 4.2F,
        .rollFriction = .75F,
        .brakeDeceleration = 5.2F,
        .taxiTurnRate = 1.35F,
        .taxiTurnSpeed = 6.0F,
        .coordinationSpeed = 9.0F,
        .liftoffPitch = .045F,
        .yawRate = .72F,
        .yawBankAssist = .42F,
    };

    explicit TideglassGlider(birch::WorldPlay &play);

    [[nodiscard]] static constexpr birch::Vec3 parking_pose() noexcept {
        return birch::Vec3{static_cast<float>(kTideglassGliderCell.x) + .5F,
                           static_cast<float>(kTideglassGliderCell.y),
                           static_cast<float>(kTideglassGliderCell.z) + .5F} *
                   birch::kWorldVoxelSize +
               birch::Vec3{0.F, kBodyHeight + kGearSkin, 0.F};
    }

    [[nodiscard]] birch::EntityHandle entity() const noexcept { return carrier_; }
    [[nodiscard]] bool riding(const birch::WorldPlay &play) const noexcept {
        return play.mounted_on() == carrier_;
    }

    bool interact(birch::WorldPlay &play, birch::Vec3 eye, birch::Vec3 aim);
    bool dismount(birch::WorldPlay &play);
    void step(birch::WorldPlay &play, Input input);

    [[nodiscard]] Pose pose() const noexcept { return pose_from(current_); }
    [[nodiscard]] Pose sample(float alpha) const noexcept;

  private:
    using State = birch::FlightState;
    struct Probe {
        birch::Vec3 local;
        float radius;
    };

    static constexpr float kHullExtent = 2.45F;
    static constexpr float kWheelRadius = .13F;
    static constexpr std::array<birch::Vec3, 3> kGearLocal{{
        {-.44F, -kBodyHeight, -.18F},
        {.44F, -kBodyHeight, -.18F},
        {0.F, -kBodyHeight, .95F},
    }};
    static constexpr std::array<Probe, 13> kHull{{
        {{0.F, .04F, 1.15F}, .24F},
        {{0.F, .04F, .45F}, .30F},
        {{0.F, .05F, -.35F}, .28F},
        {{0.F, .10F, -1.15F}, .22F},
        {{0.F, .22F, -1.65F}, .20F},
        {{0.F, .44F, .12F}, .24F},
        {{-.60F, .44F, .08F}, .24F},
        {{.60F, .44F, .08F}, .24F},
        {{-1.20F, .44F, .02F}, .22F},
        {{1.20F, .44F, .02F}, .22F},
        {{-1.80F, .44F, -.06F}, .20F},
        {{1.80F, .44F, -.06F}, .20F},
        {{0.F, .38F, -1.65F}, .18F},
    }};

    [[nodiscard]] static birch::Vec3 seat(const State &state) noexcept;
    [[nodiscard]] Pose pose_from(const State &state) const noexcept;
    [[nodiscard]] std::optional<float> boarding_ray(birch::Vec3 eye,
                                                    birch::Vec3 aim) const noexcept;
    [[nodiscard]] static bool terrain_ready(const birch::WorldPlay &play, birch::Vec3 from,
                                            birch::Vec3 to, float halo);
    [[nodiscard]] static std::optional<float> ground_under_gear(const birch::WorldPlay &play,
                                                                const State &state,
                                                                float tolerance);
    [[nodiscard]] static std::optional<birch::PhysicsRayHit> swept_hull(const birch::WorldPlay &play,
                                                                        const State &from,
                                                                        const State &to);

    birch::EntityHandle carrier_{};
    State current_{};
    State previous_{};
    Blocked blocked_ = Blocked::none;
};

// Session-local Tideglass Atoll gameplay orchestrator: Sunstone Torch item,
// 3 Signal Beacons + ObjectiveStore progression, and cliffside TideglassGlider.
class TideglassAtollPlay {
  public:
    explicit TideglassAtollPlay(birch::WorldPlay &play);

    // Call once per fixed simulation tick (after WorldPlay::tick or alongside mount stepping).
    void step(birch::WorldPlay &play);

    // Handle F-interact for glider boarding/dismounting or beacon ignition when holding the torch.
    // Returns true if Tideglass Atoll consumed the interaction.
    bool interact(birch::WorldPlay &play, birch::Vec3 eye, birch::Vec3 aim);

    // Handle primary use when the Sunstone Torch is equipped (ignites aimed beacon or toggles flame).
    // Returns an ItemUseRequest if the engine should process the Sunstone Torch toggle.
    [[nodiscard]] std::optional<birch::ItemUseRequest> primary_use(birch::WorldPlay &play,
                                                                   birch::Vec3 eye,
                                                                   birch::Vec3 aim);

    [[nodiscard]] std::optional<birch::ItemUseRequest> torch_request(
        const birch::WorldPlay &play) const noexcept;
    [[nodiscard]] bool owns_torch(const birch::WorldPlay &play) const noexcept;
    [[nodiscard]] bool torch_lit(const birch::WorldPlay &play) const noexcept;
    [[nodiscard]] birch::EntityHandle torch_handle() const noexcept { return torch_; }

    [[nodiscard]] std::array<bool, 3> beacons_lit() const noexcept { return beaconsLit_; }
    [[nodiscard]] std::size_t lit_count() const noexcept;
    [[nodiscard]] bool all_beacons_lit() const noexcept { return lit_count() == beaconsLit_.size(); }
    [[nodiscard]] std::span<const birch::EntityHandle, 3> beacon_entities() const noexcept {
        return beaconEntities_;
    }
    [[nodiscard]] birch::ObjectiveHandle objective() const noexcept { return objective_; }

    [[nodiscard]] TideglassGlider &glider() noexcept { return glider_; }
    [[nodiscard]] const TideglassGlider &glider() const noexcept { return glider_; }

  private:
    std::optional<std::size_t> aimed_unlit_beacon(birch::Vec3 eye, birch::Vec3 aim,
                                                  float maxDistance) const noexcept;
    bool ignite_beacon(birch::WorldPlay &play, std::size_t index);
    void sync_objective_marker(birch::WorldPlay &play);

    TideglassGlider glider_;
    birch::EntityHandle torch_{};
    std::array<birch::EntityHandle, 3> beaconEntities_{};
    std::array<bool, 3> beaconsLit_{};
    birch::ObjectiveHandle objective_{};
    std::optional<std::size_t> markedBeacon_{};
    bool markedTorch_{true};
};

} // namespace birch_demo
