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
    // Lowest camera height above the feet while step-up smoothing is active.
    double minEyeHeight = 8.0;
    // Seconds for the eye to recover after a step-up. 0 disables smoothing.
    // The per-tick step is derived from this time and the simulation tick
    // rate, so the recovery lasts the same real time at any tick or frame rate.
    double viewHeightSmoothTime = 0.1;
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
    // Maximum simultaneous contact planes kept by the slide solver. Extra
    // contacts are not dropped silently: the move stops for that iteration.
    int maxContactPlanes = 8;
    // Contact tolerance in map units. Fit still uses player.radius. A gap of
    // exactly 2 * radius remains passable. This value only decides when a
    // near-touch counts as a contact. Valid range is 0 to 0.01 inclusive.
    double contactTolerance = 1.0e-4;
    // Use interaction reach in map units, measured to the linedef.
    double useReach = 64.0;
    // Optional facing cone in degrees. 0 traces only along yaw.
    double useConeDegrees = 30.0;
    // Seconds after a Use retrigger before another Use may reverse the same
    // door. 0 matches classic Doom and is the default.
    double retriggerCooldown = 0.0;
    // Player combat defaults used when the player entity is spawned.
    double playerMaxHealth = 100.0;
    int damageFlashTicks = 18;
    int combatEventCapacity = 16;
    PlayerConfig player;
};

[[nodiscard]] bool playerConfigValid(const PlayerConfig& config);
[[nodiscard]] bool simulationConfigValid(const SimulationConfig& config);
[[nodiscard]] double tickDuration(const SimulationConfig& config);

} // namespace Simulation
