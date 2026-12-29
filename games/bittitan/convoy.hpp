#pragma once
// Fixed host slots. Carried vehicles become independent entities only once
// they have rolled clear. The rear of the reversing flatbed points down lane.
struct Piston {
    static constexpr float armor = 600, range = 45, speed = 2;
    birch::EntityHandle id{};
    Vec3 feet{};
    float hull{}, yaw{}, pitch{}, camera{}, remaining{};
    int settle{}, reload{};
    birch::EntityHandle target{};
};

struct Convoy {
    static constexpr int approach = 1200, deploy = 180, ramp = 60;
    static constexpr float armor = 3500;
    std::array<Piston, 2> units{};
    Transport mule{};
    Vec3 forward{};
    int nextLaunch{3600}, blocked{};
    float heading() const { return std::atan2(forward.x, -forward.z); }
    float roll(int index) const {
        return mule.phase == Transport::unloading && index == mule.released
                   ? std::clamp(float(mule.age - ramp - index * deploy) / deploy, 0.F, 1.F)
                   : 0.F;
    }
    Vec3 load(int index) const {
        const float start = 3.25F - float(index) * 3.5F;
        const float x = start + (10.5F - start) * roll(index);
        return mule.position + forward * x +
               Vec3{0, 1.15F * std::clamp((8.5F - x) / 3.5F, 0.F, 1.F), 0};
    }
};
