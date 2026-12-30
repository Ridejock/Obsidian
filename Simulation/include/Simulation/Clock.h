// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>

#include <cstdint>

namespace Simulation {

// Fixed-step accumulator.
//
// consume() adds wall-clock frame time and returns how many ticks to run.
// The return value never exceeds maxTicksPerFrame. After a long stall the
// accumulator can contain more whole ticks than that clamp. Those extra
// ticks are dropped: leftover time keeps only the fractional part of one
// tick. Simulated time then falls behind wall-clock time. That is
// intentional. Catching up without a clamp can spiral: a slow frame asks
// for more ticks, which makes the next frame slower still.
//
// Dropping ticks is a simulation-time compromise, not a change to the
// command stream. The simulation is deterministic for a given command
// stream. It is not locked to wall-clock time after a stall.
class FixedClock {
public:
    explicit FixedClock(SimulationConfig config = {});

    void reset();
    void setConfig(const SimulationConfig& config);
    void setMaxTicksPerFrame(int maxTicksPerFrame);
    [[nodiscard]] const SimulationConfig& config() const { return m_config; }

    // Adds frame time and returns the number of ticks to simulate.
    [[nodiscard]] int consume(double frameSeconds);

    [[nodiscard]] double tickSeconds() const;
    [[nodiscard]] double leftoverSeconds() const { return m_accumulator; }
    // Fraction of a tick still unused, in [0, 1). Safe to use for view lerp.
    [[nodiscard]] double interpolationAlpha() const;
    [[nodiscard]] int lastTickCount() const { return m_lastTickCount; }
    [[nodiscard]] int lastDroppedTicks() const { return m_lastDroppedTicks; }
    [[nodiscard]] std::uint64_t droppedTicks() const { return m_droppedTicks; }

private:
    SimulationConfig m_config;
    double m_accumulator = 0.0;
    int m_lastTickCount = 0;
    int m_lastDroppedTicks = 0;
    std::uint64_t m_droppedTicks = 0;
};

} // namespace Simulation
