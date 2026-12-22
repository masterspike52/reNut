#include "renut_engine/game/physics_timing.h"

#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace renut::physics;

static void Check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static void CheckAdvance(Advance result) {
    Check(result.step >= kMinStep && result.step <= kStep, "step outside guest limits");
    const double count = result.delta / result.step;
    Check(count >= 0 && count <= kMaxSteps + 1e-6, "invalid step count");
    Check(std::abs(count - std::round(count)) < 1e-6, "fractional step sent");
}

// The wall clock and the game delta are independent inputs to the hook.
static int Transition(int hz, bool direct) {
    Timing timing;
    timing.Schedule(kStep, kStep, 1.0 / 60, true, true, direct);
    int skipped = 0;
    for (int i = 0; i < 60; ++i) {
        const float delta = 1.0f / hz;
        const auto result = timing.Schedule(delta, kStep, 1.0 / hz, true, true, direct);
        CheckAdvance(result);
        skipped += result.delta == 0;
        if (direct)
            Check(result.delta == delta, "unexpected elapsed time after refresh change");
    }
    return skipped;
}

int main() {
    for (int hz : {30, 60, 90, 120, 144, 165, 239, 240, 360, 480}) {
        const int baseline = Transition(hz, false);
        const int experiment = Transition(hz, true);
        std::printf("60 -> %3d Hz: zero advances in 60 calls: original %2d, experimental %d\n",
                    hz, baseline, experiment);
        Check(experiment == 0, "experimental scheduler skipped a normal frame");
        if (hz == 240)
            Check(baseline == 13, "original 60 to 240 regression case changed");
    }

    Timing timing;
    double elapsed = 0, simulated = 0;
    for (int i = 0; i < 100000; ++i) {
        const float delta = 1.0f / (30 + (i * 73) % 451);
        const double wall = i % 97 == 0 ? 0.125 : 1.0 / 144;
        const auto result = timing.Schedule(delta, kStep, wall, true, true, true);
        CheckAdvance(result);
        Check(result.delta > 0, "skipped frame during rate sweep");
        elapsed += delta;
        simulated += result.delta;
        Check(std::abs(elapsed - simulated) < 1e-6, "time drift during rate sweep");
    }

    Timing boundary;
    for (int i = 0; i < 10000; ++i) {
        const auto result = boundary.Schedule(1.0 / 480, kStep, 1.0 / 480, true, true, true);
        Check(result.delta == kMinStep, "480 Hz boundary skipped a frame");
    }

    auto run = [&](double delta) { return timing.Schedule(delta, kStep, 0.01, true, true, true); };
    Check(run(0.0).delta == 0, "pause");
    Check(run(kMinStep / 2).delta == 0 && run(kMinStep / 2).delta == kMinStep, "tiny deltas accumulate");
    Check(run(0.5).delta == kMaxSteps * kStep && run(kStep).delta == kStep, "hitch recovery");
    Check(run(-1).delta == 0 && run(std::numeric_limits<double>::quiet_NaN()).delta == 0, "invalid delta");
    Check(run(kMinStep / 2).delta == 0 && run(0).delta == 0 && run(kMinStep / 2).delta == 0, "pause clears carry");
    const auto bypass = timing.Schedule(0.01, 0.02, 0.01, true, true, true);
    Check(bypass.delta == 0.01 && bypass.step == 0.02, "unrecognized guest step");
    Check(timing.Schedule(0.01, kStep, 0.01, false, true, true).delta == 0.01, "whole steps disabled");
    Check(timing.Schedule(0.004, kStep, 0.004, true, false, true).delta == 0, "substeps disabled");
    Check(run(kStep).delta == kStep, "mode change clears carry");
    std::puts("Timing checks passed.");
}
