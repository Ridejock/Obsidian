// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

namespace Simulation {

// Playtesting defaults. Every field is a starting value, not a gameplay rule.
struct PlayerConfig {
    // Physical cylinder radius. A gap of exactly 2 * radius is passable.
    double radius = 16.0;
    // Physical cylinder height. Headroom of exactly this height is passable.
    double height = 56.0;
    double eyeHeight = 41.0;
    // A step of exactly this height is climbable.
    double maxStepHeight = 24.0;
    double walkSpeed = 160.0;
    double runSpeed = 240.0;
    // Classic Doom gravity is 1 map unit per 1/35 s tic, or 1225 units/s^2.
    double gravity = 1225.0;
};

struct SimulationConfig {
    double tickHz = 120.0;
    // Maximum simulation ticks consumed from one frame's accumulated time.
    // Extra whole ticks after a stall are dropped; see FixedClock.
    int maxTicksPerFrame = 8;
    int maxSlideIterations = 4;
    int maxDepenetrateIterations = 4;
    // Numerical tolerance only. Contact and fit tests use player.radius.
    // Skin must never change whether a gap, doorway, step, or headroom fits.
    double skin = 0.03125;
    PlayerConfig player;
};

[[nodiscard]] bool playerConfigValid(const PlayerConfig& config);
[[nodiscard]] bool simulationConfigValid(const SimulationConfig& config);
[[nodiscard]] double tickDuration(const SimulationConfig& config);

} // namespace Simulation
