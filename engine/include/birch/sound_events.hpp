#pragma once

#include "birch/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace birch {

enum class SoundCue : std::uint8_t {
    none, wood, gravel, grass, wet, landing, splash, creek, drop, shore, loon, ui, dirt, count
};

struct SoundEvent {
    std::uint64_t session{}, tick{}, source{};
    Vec3 position{};
    SoundCue cue{};
    SoundCue surface{};
    std::uint8_t order{};
    float strength{1.F};
};

struct SoundSource {
    std::uint64_t key{};
    Vec3 position{};
    SoundCue cue{};
    float strength{};
};

inline constexpr std::size_t kWorldSoundSources = 12;

struct SoundSnapshot {
    std::uint64_t session{}, tick{};
    Vec3 listener{}, forward{0, 0, 1};
    std::array<SoundSource, kWorldSoundSources> sources{};
    std::size_t count{};
    bool submerged{}, paused{};
};

// Single simulation owner. A presentation sink may drain this ring after several
// ticks; it never calls back into the world. Unknown contacts are kept silent.
class WorldSoundFacts {
  public:
    explicit WorldSoundFacts(std::uint64_t session) : session_(session) {}
    [[nodiscard]] std::uint64_t session() const { return session_; }
    void movement(std::uint64_t tick, Vec3 feet, Vec3 travel, bool grounded, bool wasGrounded,
                  bool wasWet, bool wet, bool swimming, float preVelocity,
                  SoundCue support);
    void call(std::uint64_t tick, std::uint64_t source, Vec3 position);
    [[nodiscard]] bool call_due(std::uint64_t tick) const;
    void request_call() { tryCall_ = true; }
    void reset_contact();
    [[nodiscard]] std::optional<SoundEvent> pop();
    [[nodiscard]] std::size_t dropped() const { return dropped_; }

  private:
    void emit(std::uint64_t tick, SoundCue cue, SoundCue surface, Vec3 at, float strength,
              std::uint64_t source = 0);
    std::array<SoundEvent, 64> events_{};
    std::size_t read_{}, size_{}, dropped_{};
    std::uint64_t session_{}, lastTick_{}, callAt_{6600};
    float stepPhase_{}, fallSpeed_{};
    std::uint8_t order_{};
    bool tryCall_{};
};

} // namespace birch
