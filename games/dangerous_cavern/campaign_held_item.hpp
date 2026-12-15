#pragma once

#include "campaign_protocol.hpp"
#include "../../app/dangerous_item_visual.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

namespace dangerous_cavern::campaign {

struct PeerTorch {
    birch::Vec3 base;
    std::optional<birch::PointLight> light;

    void draw(birch::DrawList &scene) const {
        using namespace birch;
        const auto &parts = app::dangerous_item_visual::torch;
        for (std::size_t i = 0; i < (light ? parts.size() : 4U); ++i) {
            const auto &part = parts[i];
            const auto first = scene.vertices.size();
            scene.box(base + part.center - part.size * .5F, part.size, i < 4U ? part.cold : part.hot);
            if (i >= 4U)
                for (auto &vertex : std::span{scene.vertices}.subspan(first))
                    vertex.normal = kEmissiveWorldNormal;
        }
    }
};

[[nodiscard]] inline std::optional<PeerTorch> peer_torch(const PlayerView &peer) {
    using namespace birch;
    using birch_demo::DangerousItem;
    if (!peer.connected || peer.dead || peer.mounted || peer.activity != Work::idle ||
        peer.heldItem != birch_demo::dangerous_item_spec(DangerousItem::torch).id)
        return {};
    const auto facing = normalized(Vec3{std::sin(peer.aim.yaw), 0.F, std::cos(peer.aim.yaw)});
    const Vec3 right{facing.z, 0.F, -facing.x};
    const auto base = peer.feet + Vec3{0.F, .90F, 0.F} + right * .35F + facing * .37F;
    constexpr float radius = birch_demo::dangerous_item_detail::torchRadius;
    return PeerTorch{base, peer.lit ? std::optional<PointLight>{{base + Vec3{0.F, .45F, 0.F}, radius,
        {2.26F, 1.28F, .55F}, true}} : std::nullopt};
}

// A press can arrive between a slot change and its owner snapshot. Remember
// the edge until release or cancellation, but only repeat a confirmed blade.
class HeldSlashInput {
  public:
    void press() noexcept { pressed_ = true; }
    void cancel() noexcept { pressed_ = false; }
    [[nodiscard]] bool sample(bool down, bool equipped) noexcept {
        if (!down) cancel();
        return pressed_ && equipped;
    }
  private:
    bool pressed_{};
};

// Client presentation time in fractional host ticks. Held motion advances on
// every rendered frame from the last accepted snapshot. The lead is capped so
// a stalled host freezes cosmetics instead of running ahead, and the clock
// never steps backwards when a snapshot lands earlier than predicted.
class PresentationClock {
  public:
    static constexpr double maxLeadTicks = 12.0; // 100 ms; snapshots normally arrive every 6 ticks.

    double advance(std::uint64_t snapshotTick, double secondsSinceSnapshot, bool rebase) noexcept {
        const double lead = std::isfinite(secondsSinceSnapshot)
            ? std::clamp(secondsSinceSnapshot * static_cast<double>(birch::kWorldTicksPerSecond), 0.0, maxLeadTicks)
            : 0.0;
        const double target = static_cast<double>(snapshotTick) + lead;
        tick_ = rebase ? target : std::max(tick_, target);
        return tick_;
    }

  private:
    double tick_{};
};

// Presentation-only view of the owner's selected item. It rebuilds the shared
// solo clock from snapshot-relative ages; the host still resolves every use.
class HeldActionPresentation {
  public:
    // Call once per rendered frame, after the presentation clock advances.
    // A newly seen use starts its release clip when it first appears, in step
    // with the projectile it launched, rather than partway through. After a
    // rebase (arrival or resume) an older use keeps its true age instead of
    // replaying.
    void observe(const OwnerView &owner, std::uint64_t snapshotTick, double presentTick, bool rebase) noexcept {
        const auto previous = use_ ? std::optional{use_->committed} : std::nullopt;
        if (!owner.held.lastUse) {
            use_.reset();
        } else {
            const auto &use = *owner.held.lastUse;
            const auto committed = snapshotTick >= use.age ? snapshotTick - use.age : 0U;
            if (!use_ || use_->committed != committed || use_->kind != use.kind) {
                const auto tick = static_cast<double>(committed);
                use_ = Anchor{committed, use.kind, rebase ? tick : std::max(tick, presentTick)};
            }
        }
        if (!predicted_)
            return;
        // The host's commit, a cancelled or refused cast, a changed item, or
        // a cast that never appeared all end the local windup.
        const bool committed = use_ && (!previous || use_->committed != *previous);
        const bool ended = predicted_->hostSeen && !owner.held.castOnHeld;
        const bool stale = !predicted_->hostSeen && !predicted_->awaitingRelease &&
            presentTick - predicted_->start > static_cast<double>(predicted_->duration) + predictionTimeoutTicks;
        if (rebase || committed || ended || stale || owner.held.kind != predicted_->kind || !owner.held.inHand)
            predicted_.reset();
        else if (owner.held.castOnHeld)
            predicted_->hostSeen = true;
    }

    // Starts the windup on the local press instead of a round trip later. It
    // is cosmetic: nothing is spent or committed, the host's own cast takes
    // over when it arrives, and a refused request cancels it.
    void predict_cast(std::uint8_t kind, std::uint32_t duration, bool awaitingRelease, double presentTick) noexcept {
        if (duration > 0)
            predicted_ = Predicted{kind, presentTick, duration, awaitingRelease};
    }
    void cancel_predicted_cast() noexcept { predicted_.reset(); }
    // A release before full draw is refused by the host, so the local draw
    // ends too. After full draw it holds until the host's commit arrives.
    void release_predicted_cast(double presentTick) noexcept {
        if (!predicted_)
            return;
        if (presentTick - predicted_->start < static_cast<double>(predicted_->duration))
            predicted_.reset();
        else
            predicted_->awaitingRelease = false;
    }
    [[nodiscard]] bool predicting_cast() const noexcept { return predicted_.has_value(); }

    // Ticks since the last observed use of this kind, or nothing.
    [[nodiscard]] std::optional<double> use_age(std::uint8_t kind, double presentTick) const noexcept {
        if (!use_ || use_->kind != kind)
            return {};
        return std::max(0.0, presentTick - use_->anchor);
    }

    [[nodiscard]] std::optional<birch_demo::HeldItemClock>
    clock(const OwnerView &owner, std::uint64_t snapshotTick, double presentTick) const noexcept {
        using birch_demo::DangerousItem;
        using birch_demo::HeldItemClock;
        const auto &held = owner.held;
        if (held.kind >= wire::heldKindCount)
            return {};
        HeldItemClock clock{.kind = static_cast<DangerousItem>(held.kind), .owned = held.owned,
                            .inHand = held.inHand};
        const auto split = [](double ticks, birch::GrowthTick &whole, float &fraction) {
            const auto floor = std::floor(std::max(0.0, ticks));
            whole = static_cast<birch::GrowthTick>(floor);
            fraction = static_cast<float>(std::max(0.0, ticks) - floor);
        };
        if (held.lastUse && use_) {
            HeldItemClock::Use use{static_cast<DangerousItem>(held.lastUse->kind), 0U, held.lastUse->heavy,
                                   held.lastUse->matchesHeld};
            const double age = std::max(0.0, presentTick - use_->anchor);
            split(age, use.age, clock.subTick);
            clock.clipSeconds = age / static_cast<double>(birch::kWorldTicksPerSecond);
            clock.lastUse = use;
        }
        if (const auto timing = cast_timing(owner, snapshotTick, presentTick)) {
            HeldItemClock::Cast cast{0U, timing->duration};
            split(timing->ticks, cast.elapsed, clock.subTick);
            if (!timing->awaitingRelease && cast.elapsed >= cast.duration) {
                // Hold the completed windup until the host's commit arrives.
                cast.elapsed = cast.duration;
                clock.subTick = 0.F;
            }
            clock.cast = cast;
        }
        return clock;
    }

    // The cast bar shows the local windup too, so it starts with the hand.
    [[nodiscard]] std::optional<float> cast_fraction(const OwnerView &owner, std::uint64_t snapshotTick,
                                                     double presentTick) const noexcept {
        const auto timing = cast_timing(owner, snapshotTick, presentTick);
        if (!timing && owner.castDuration > 0) // A host cast of another item.
            return static_cast<float>(std::clamp(cast_ticks(owner, snapshotTick, presentTick) /
                                                 static_cast<double>(owner.castDuration), 0.0, 1.0));
        if (!timing)
            return {};
        return static_cast<float>(std::clamp(timing->ticks / static_cast<double>(timing->duration), 0.0, 1.0));
    }

  private:
    // A predicted cast that the host never shows is dropped after this.
    static constexpr double predictionTimeoutTicks = 30.0;

    struct CastTiming {
        double ticks{};
        std::uint32_t duration{};
        bool awaitingRelease{};
    };

    // The host cast on the held item, advanced to presentTick. A local windup
    // runs ahead of it by the round trip; take whichever is further along so
    // the hand never steps back when the host's cast arrives.
    [[nodiscard]] std::optional<CastTiming> cast_timing(const OwnerView &owner, std::uint64_t snapshotTick,
                                                        double presentTick) const noexcept {
        std::optional<CastTiming> timing;
        if (owner.held.castOnHeld && owner.castDuration > 0)
            timing = CastTiming{cast_ticks(owner, snapshotTick, presentTick), owner.castDuration,
                                owner.castAwaitingRelease};
        if (predicted_ && predicted_->kind == owner.held.kind) {
            const double local = std::max(0.0, presentTick - predicted_->start);
            if (timing)
                timing->ticks = std::max(timing->ticks, local);
            else
                timing = CastTiming{local, predicted_->duration, predicted_->awaitingRelease};
        }
        return timing;
    }

    [[nodiscard]] static double cast_ticks(const OwnerView &owner, std::uint64_t snapshotTick,
                                           double presentTick) noexcept {
        return static_cast<double>(owner.castElapsed) +
               std::max(0.0, presentTick - static_cast<double>(snapshotTick));
    }

    struct Anchor {
        std::uint64_t committed{};
        std::uint8_t kind{};
        double anchor{};
    };
    struct Predicted {
        std::uint8_t kind{};
        double start{};
        std::uint32_t duration{};
        bool awaitingRelease{};
        bool hostSeen{};
    };
    std::optional<Anchor> use_;
    std::optional<Predicted> predicted_;
};

} // namespace dangerous_cavern::campaign
