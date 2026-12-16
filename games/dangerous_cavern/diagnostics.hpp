#pragma once

#include "../../app/playtest_diagnostics.hpp"
#include "knockwater_enemy_data.hpp"
#include "knockwater_props.hpp"
#include "knockwater_scene.hpp"
#include "knockwater_state.hpp"
#include "launch.hpp"
#include "progression.hpp"
#include "birch/net_loopback.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <random>

namespace dangerous_cavern {
static_assert(packRevision == 16 && knockwater::packRevision == 6);
inline constexpr auto diagnosticPacks = "brook16-knockwater6";

inline std::string_view room_tag(birch::Vec3 eye) {
    using namespace knockwater;
    if (eye.y < 32.F && eye.x > 408.F) return "upfall";
    if (lengthSquared(eye - fishery) < 23.F * 23.F ||
        lengthSquared(eye - oldKnock) < 22.F * 22.F) return "fishery";
    const auto at = std::ranges::min_element(route, {}, [eye](auto p) { return lengthSquared(p - eye); });
    const auto i = at - route.begin();
    return i < 7 ? "swallow" : i < 17 ? "flutes" : i < 29 ? "cathedral" :
           i < 38 ? "whalefall" : i < 48 ? "hanging-wood" : "tarn";
}

namespace diagnostic_trace {
inline std::uint64_t number() noexcept {
    try {
        std::random_device random;
        return ((static_cast<std::uint64_t>(random()) << 32) | random()) | 1U;
    } catch (...) {
        return 0;
    }
}

struct Trace {
    std::ofstream file;
    std::mutex mutex;
    unsigned lines{};

    Trace() noexcept {
        try {
#ifdef _WIN32
            wchar_t *value{};
            std::size_t length{};
            if (_wdupenv_s(&value, &length, L"BIRCH_CAVERN_TRACE_DIR") != 0) return;
            const std::unique_ptr<wchar_t, decltype(&std::free)> entry(value, std::free);
            const std::filesystem::path directory = entry ? entry.get() : L"";
#else
            const auto *value = std::getenv("BIRCH_CAVERN_TRACE_DIR");
            const std::filesystem::path directory = value ? value : "";
#endif
            if (!directory.is_absolute() || !std::filesystem::is_directory(directory)) return;
            if (const auto suffix = number()) {
                const auto path = directory / ("cavern-" + std::to_string(suffix) + ".log");
                if (!std::filesystem::exists(path)) file.open(path);
            }
        } catch (...) {
            // The optional trace directory may be missing or unwritable.
        }
    }
};

inline Trace &trace() noexcept {
    static Trace target;
    return target;
}

inline bool enabled() noexcept { return trace().file.is_open(); }

// Callers supply only authored tags and numeric observations. The directory
// is chosen explicitly and this data is never forwarded into player reports.
template<class... Fields> void record(std::string_view tag, Fields... fields) {
    auto &target = trace();
    if (!target.file.is_open()) return;
    const std::scoped_lock lock(target.mutex);
    if (target.lines >= 4096) return;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    target.file << ms << ' ' << tag;
    ((target.file << ' ' << fields), ...);
    target.file << '\n' << std::flush;
    ++target.lines;
}

inline void transport(const birch::net::ConnectionObservation &event) {
    using birch::net::ConnectionEvent;
    const auto label = [event] {
        switch (event.event) {
        case ConnectionEvent::admitted: return "admitted";
        case ConnectionEvent::resumed: return "resumed";
        case ConnectionEvent::join_rejected: return "join-rejected";
        case ConnectionEvent::resume_rejected: return "resume-rejected";
        case ConnectionEvent::closed: return "closed";
        }
        return "unknown";
    }();
    record("host", event.number, label, static_cast<unsigned>(event.close), static_cast<unsigned>(event.rejection));
}
} // namespace diagnostic_trace

// Called after the authoritative tick has applied health and XP changes.
// Segment boundaries also serve as progression samples at entry, Cathedral,
// Hart and clear. XP remains the total on the body across area transfers.
class DiagnosticEncounter {
  public:
    void hurt(float damage, std::string_view mob = {}) noexcept {
        if (!diagnostic_trace::enabled()) return;
        damage_ += damage;
        record_role(mob, damage, true);
    }

    void hit(float damage, std::string_view mob) noexcept {
        if (diagnostic_trace::enabled()) record_role(mob, damage, false);
    }

    void sample(birch::GrowthTick tick, bool cave, birch::Vec3 feet, float xp, unsigned partySize,
                const knockwater::ExpeditionView &view) {
        if (!diagnostic_trace::enabled()) return;
        const auto room = cave ? room_tag(feet) : std::string_view{"brook"};
        const bool boss = cave && room == "tarn" && view.phase > 0 && view.phase < 4;
        const bool clear = cave && room == "tarn" && view.complete;
        const auto segment = boss ? std::string_view{"hart"} : clear ? std::string_view{"clear"} : room;
        if (segment_.empty() || segment != segment_ || (boss && view.attempt != attempt_)) {
            latestXp_ = xp;
            finish(tick);
            if (!number_) number_ = diagnostic_trace::number();
            segment_ = segment;
            startTick_ = tick;
            startXp_ = xp;
            attempt_ = view.attempt;
            diagnostic_trace::record("encounter-start", number_, segment, tick, partySize,
                                     progression(xp).level, xp, view.generation, attempt_);
        }
        latestXp_ = xp;
    }

    void finish(birch::GrowthTick tick) {
        if (segment_.empty()) return;
        diagnostic_trace::record("encounter-end", number_, segment_, tick, tick >= startTick_ ? tick - startTick_ : 0,
                                 progression(latestXp_).level, latestXp_, latestXp_ - startXp_, damage_);
        for (std::size_t i = 0; i < mobs_.size(); ++i) {
            const auto &damage = roles_[i];
            if (damage.taken > 0.F || damage.dealt > 0.F)
                diagnostic_trace::record("encounter-role", number_, segment_, tick,
                    knockwater::enemy_role(mobs_[i]).name, damage.dealt, damage.taken);
        }
        segment_ = {};
        damage_ = 0.F;
        roles_ = {};
    }

  private:
    static constexpr std::array mobs_{knockwater::Species::skipper, knockwater::Species::creelback,
                                      knockwater::Species::shade, knockwater::Species::hart};
    struct RoleDamage { float dealt{}, taken{}; };
    std::array<RoleDamage, mobs_.size()> roles_{};

    void record_role(std::string_view mob, float damage, bool incoming) noexcept {
        for (std::size_t i = 0; i < mobs_.size(); ++i) {
            if (mob == knockwater::enemy_name(mobs_[i])) {
                (incoming ? roles_[i].taken : roles_[i].dealt) += damage;
                break;
            }
        }
    }

    std::string_view segment_;
    std::uint64_t number_{};
    birch::GrowthTick startTick_{};
    std::uint32_t attempt_{};
    float startXp_{}, latestXp_{}, damage_{};
};

inline void observe_focus(bool online, bool cave, birch::Vec3 eye, std::string_view name) {
#ifdef BIRCH_ALPHA_CONSOLE
    // Only these authored IDs can leave the client, even on a modded host.
    auto tag = name.empty() ? "none" : "other";
    if (cave) {
        for (const auto &s : knockwater::stations) {
            if (s.name != name) continue;
            using knockwater::Use;
            tag = s.use == Use::supper ? "ned" : s.use == Use::supply ? "shelf" :
                  s.use == Use::feed ? "chute" : s.use == Use::hammer ? "hammer" : "station";
            break;
        }
    }
    birch::app::diagnostics::location(online ? "multiplayer" : "solo", cave ? room_tag(eye) : "brook", tag);
#else
    (void)online; (void)cave; (void)eye; (void)name;
#endif
}
} // namespace dangerous_cavern
