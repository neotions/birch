#pragma once

#include "birch/physics.hpp"
#include "birch/render.hpp"
#include "first_light_pod.hpp"
#include "first_light_report.hpp"
#include "locomotion.hpp"
#include <algorithm>
#include <array>
#include <memory>

namespace bittitan {
enum class Chassis;

// Solo campaign state. The map owns static collision; a run owns its moving
// carriage and the section replacing it after the impact.
struct FirstLight {
    using Vec3 = birch::Vec3;
    static constexpr Vec3 hangar{90, .12F, -54};
    static constexpr birch::SectionCoord wreckSection{-720, 0, 1};
    enum class Stage { inbound, bridge, freight, sortie, defend, retreat, extraction };
    Stage stage{Stage::inbound};
    birch::PhysicsWorld &world;
    StationLife life;
    StationReport report;
    int visible_strike() const {
        if (report.recording())
            return report.tick - StationReport::replay;
        return report.field() ? strike + report.tick - StationReport::occupation : strike;
    }
    struct CarPanel {
        Vec3 offset{};
        std::unique_ptr<birch::SolidBox> body;
    };
    std::vector<CarPanel> car;
    int arrival{}, strike{-1}, boarding{}, sortie{-1}, hold{-1}, retreat{-1};
    bool secondWave{}, wreckInstalled{};
    struct Escort {
        static constexpr float holdPoint = -103.F;
        WalkerPose gait{};
        Vec3 feet{};
        float speed{}, heading{-1.5707963F};
        int sealing{};
        bool departed{};
        static float berth_x(size_t i) {
            return -111.68F - 9.F * float(3 - int(i / 2));
        }
        static float side(size_t i) {
            return i % 2 ? 1.F : -1.F;
        }
        static Chassis chassis(size_t i);
        void advance(size_t i, float stop);
    };
    std::array<Escort, 7> column{};
    WalkerPose parked{};
    int eject{-1}, reel{-1}, airTicks{}, impact{-1}, freight{-1};
    Vec3 wreck{}, reelFrom{}, entryDirection{};
    float entryFov{};

    explicit FirstLight(birch::PhysicsWorld &physics);
    ~FirstLight();
    float train_x() const {
        const float t = 1.F - float(std::min(arrival, 480)) / 480.F;
        return 88.F * t * t;
    }
    bool allows(Vec3 to, float radius) const;
    void step_car(birch::CharacterMotor &motor);
    void install_wreck();
    void shake(birch::CameraView &camera) const;
    bool aiming() const {
        return eject >= 0 && reel < 0 && airTicks >= 14 && airTicks < 74;
    }
    // The pilot still samples look and grapple at 60 Hz. Only the scene's
    // motion is retimed, with fractional poses through the one-second window.
    float flight_time() const {
        if (eject < 0)
            return -1.F;
        const int slow = std::clamp(airTicks - std::max(0, reel) - 14, 0, 60);
        return float(airTicks) - float(slow) * .75F;
    }
    Vec3 latch() const {
        return reel < DropPod::ignition ? DropPod::cradle : DropPod(reel).position;
    }
    birch::CameraView boarding_view(float fov) const;
};
} // namespace bittitan
