#pragma once
// Included inside bittitan, after the match and drone slot definitions.
struct Transport {
    enum Phase { idle, inbound, unloading, returning, wreck };
    Phase phase{};
    int team{};
    bool carrier{};
    Vec3 position{};
    float hull{}, shield{};
    int age{}, stall{}, count{}, released{}, doors{};
    struct Rider {
        int actor{};
        float height{}, speed{}, fall{};
    };
    std::array<Rider, 2> riders{};
    bool active() const {
        return phase >= inbound && phase <= returning;
    }
    float direction() const {
        return (team ? -1.F : 1.F) * (phase == returning ? -1.F : 1.F);
    }
    float yaw() const {
        const float turn = phase == returning ? std::min(1.F, float(age) / 160.F) : 0;
        return 3.14159265F * (float(team) + turn);
    }
    float bank() const {
        return .14F * std::min(1.F, float(stall) / 45.F);
    }
    float fan_angle() const {
        return 1.49F * std::clamp(phase == returning ? 1.F - float(age) / 245
                                  : phase == inbound ? float(age - 660) / 210
                                                     : 1.F,
                                  0.F, 1.F);
    }
    Vec3 rope(int lane) const {
        return position + Vec3{0, 0, lane ? 1.65F : -1.65F};
    }
    // Host only. A negative queue stamp means reserved by this sortie.
    birch::EntityHandle id{};
    std::array<int, 10> manifest{};
    std::array<int, DominationMatch::lastActor + 1> waiting{};
    std::array<float, DominationMatch::seats + 1> damage{};
    std::array<Vec3, 2> feet{};
    Vec3 hover{}, entry{};
    float sink{};
    int next{}, available{};
};
