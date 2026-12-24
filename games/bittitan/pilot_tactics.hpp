#pragma once
// Included inside bittitan after DominationMatch. The advisor may suggest a
// team priority, but only local pilots choose and execute their own routes.
struct PilotAdvice {
    unsigned round{};
    int sampled{-1};
    std::array<int, 2> priority{-1, -1};

    int flag(const DominationMatch &match, int team) const {
        const int k = priority[team];
        return sampled >= 0 && match.round == round && match.elapsed >= sampled &&
                       match.elapsed - sampled < 300 && k >= 0 && k < DominationMatch::flagCount
                   ? k
                   : -1;
    }
};

// 60 Hz starting values from the existing bots, pending human calibration.
struct PilotProfile {
    int reactionTicks{42}, sniperReactionTicks{60}, memoryTicks{180};
    int burstTicks{15}, cycleTicks{48}, closeBurstReduction{5};
    int reviewTicks{120};
    float nearError{.007F}, farError{.028F}, yawLimit{.09F}, pitchLimit{.08F};
};
inline constexpr PilotProfile pilotProfile{};
static_assert(pilotProfile.closeBurstReduction < pilotProfile.burstTicks &&
              pilotProfile.burstTicks < pilotProfile.cycleTicks);

struct PilotPlan {
    int objective{-1}, nextReview{};

    int choose(const DominationMatch &match, Vec3 feet, int team, int lane,
               const PilotAdvice &advice) {
        if (objective >= 0 && !match.flags[objective].secure(team) && match.elapsed < nextReview)
            return objective;

        // Distance is a travel penalty in metres. Keep the three reserves
        // spread across B/C/D when tactical needs are otherwise comparable.
        const int suggested = advice.flag(match, team);
        int best = lane;
        float bestScore = -1.e9F;
        for (int k = 0; k < DominationMatch::flagCount; ++k) {
            const auto &f = match.flags[k];
            if (f.secure(team))
                continue;
            const float urgency = f.owner == team ? 160.F : f.contested ? 120.F : 80.F;
            const float distance = std::sqrt(lengthSquared(match.flag_pos(k) - feet));
            const float score = urgency + (k == lane ? 36.F : 0.F) + (k == objective ? 22.F : 0.F) +
                                (k == suggested ? 45.F : 0.F) - distance * .095F;
            if (score > bestScore) {
                bestScore = score;
                best = k;
            }
        }
        objective = best;
        nextReview = match.elapsed + pilotProfile.reviewTicks;
        return best;
    }
};

// Compare controller intent at the same point for both populations. Count
// completed AR trigger holds only. Death, weapon changes and handoffs censor
// a sample rather than turning it into an artificially short burst.
struct PilotMetrics {
    int ticks{}, moving{}, sprint{}, strafe{}, slide{}, grapple{}, firing{};
    std::array<int, 121> holds{}; // last bin includes holds of two seconds or more
    void observe(const auto &input, bool rifle, int &held) {
        ++ticks;
        moving += std::hypot(input.forward, input.right) > .2F;
        sprint += input.sprint;
        strafe += std::abs(input.right) > .25F;
        slide += input.slide;
        grapple += input.grapple;
        firing += input.fire;
        if (!rifle)
            held = 0;
        else if (input.fire)
            held = std::min(120, held + 1);
        else if (held)
            ++holds[std::exchange(held, 0)];
    }
};
