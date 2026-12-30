// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>
#include <Simulation/Player.h>
#include <Simulation/World.h>

namespace Simulation {

struct SweepHit {
    bool hit = false;
    double t = 1.0;
    Vec2 normal;
    int segment = -1;
};

// True when the segment blocks this player at the given feet height.
[[nodiscard]] bool segmentBlocksPlayer(const World& world, const Segment& segment,
                                       const PlayerState& player, const PlayerConfig& config);

// Swept circle versus one segment, treating endpoints as circles. t is in
// [0, 1] along delta. A miss leaves hit.t at 1.
[[nodiscard]] SweepHit sweepCircleSegment(Vec2 origin, Vec2 delta, double radius,
                                          const Segment& segment);

struct SlideResult {
    Vec2 position;
    Vec2 remaining;
    int hits = 0;
};

// Move a circle by delta, sliding along blocking segments. Iterations are
// bounded by config.maxSlideIterations. The brute-force path tests every
// segment.
[[nodiscard]] SlideResult slideMove(const World& world, const PlayerState& player, Vec2 delta,
                                    const SimulationConfig& config);

void depenetrate(const World& world, PlayerState& player, const SimulationConfig& config);

} // namespace Simulation
