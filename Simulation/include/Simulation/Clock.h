// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>

namespace Simulation {

// Fixed-step accumulator. consume() returns how many ticks to run this frame
// and never exceeds maxTicksPerFrame, so a stall cannot spiral. Leftover time
// is kept for interpolation and does not affect simulation state.
class FixedClock {
public:
    explicit FixedClock(SimulationConfig config = {});

    void reset();
    void setConfig(const SimulationConfig& config);
    [[nodiscard]] const SimulationConfig& config() const { return m_config; }

    // Adds frame time and returns the number of ticks to simulate.
    [[nodiscard]] int consume(double frameSeconds);

    [[nodiscard]] double tickSeconds() const;
    [[nodiscard]] double leftoverSeconds() const { return m_accumulator; }
    // Fraction of a tick still unused, in [0, 1). Safe to use for view lerp.
    [[nodiscard]] double interpolationAlpha() const;
    [[nodiscard]] int lastTickCount() const { return m_lastTickCount; }

private:
    SimulationConfig m_config;
    double m_accumulator = 0.0;
    int m_lastTickCount = 0;
};

} // namespace Simulation
