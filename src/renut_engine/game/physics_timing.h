#pragma once

#include <algorithm>
#include <cmath>

namespace renut::physics {

// Keep the exact float passed by sub_8224B3A8, including for the hook's equality check.
inline constexpr float kStep = 0.016666668f;
inline constexpr int kMaxSteps = 4;
inline constexpr float kMinStep = kStep / 8;

struct Advance {
    double delta;
    double step;
};

// Owned by the physics thread. The guest delta may differ from wall time, e.g. in slow motion.
class Timing {
public:
    Advance Schedule(double delta, double guest_step, double interval,
                     bool whole_steps, bool substeps, bool use_game_delta) {
        if (!substeps)
            average_ = 0.0;
        else if (interval > 0.0 && interval < 0.1)
            average_ = average_ > 0.0 ? average_ + (interval - average_) * 0.1 : interval;

        if (!whole_steps || float(guest_step) != kStep) {
            carry_ = 0.0;
            return {delta, guest_step};
        }

        const bool direct = substeps && use_game_delta;
        if (direct != direct_) {
            carry_ = 0.0;
            direct_ = direct;
        }
        if (direct)
            return FromGameDelta(delta);

        // Original scheduler. Shorten steps using the smoothed wall-clock frame interval.
        const double split = average_ > 0.0 ? std::clamp(double(kStep) / average_, 1.0, 8.0) : 1.0;
        float step = float(double(kStep) / split);
        double wanted = delta + carry_;
        if (step < kStep && wanted > kMaxSteps * double(step)) {
            step = kStep;
            wanted = delta;
        }
        int steps = int(std::floor(wanted / step + 0.5));
        if (step < kStep && delta >= 0.5 * step && wanted >= 0.25 * step)
            steps = std::max(steps, 1);
        steps = std::clamp(steps, 0, kMaxSteps);
        const double sent = double(float(steps) * step);
        carry_ = std::clamp(wanted - sent, -double(step), double(step));
        return {sent, step};
    }

private:
    // Experiment: match the game's time budget without waiting for the host clock to settle.
    // Keep the original step bounds and work limit. A pause must never consume leftover time.
    Advance FromGameDelta(double delta) {
        if (!(delta > 0.0) || !std::isfinite(delta)) {
            carry_ = 0.0;
            return {0.0, kStep};
        }
        const double wanted = std::min(delta + carry_, kMaxSteps * double(kStep));
        // Round to the nearest minimum step. A double 1/480 is just below the guest float.
        if (wanted <= 0.5 * kMinStep) {
            carry_ = wanted;
            return {0.0, kMinStep};
        }
        const int steps = int(std::ceil(wanted / double(kStep)));
        const float step = std::max(kMinStep, float(wanted / steps));
        const float sent = float(steps) * step;
        carry_ = wanted - sent;
        return {sent, step};
    }

    double average_ = 0.0;
    double carry_ = 0.0;
    bool direct_ = false;
};

} // namespace renut::physics
