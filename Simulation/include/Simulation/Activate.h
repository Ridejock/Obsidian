// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>
#include <Simulation/Player.h>
#include <Simulation/World.h>

namespace Simulation {

// Nearest eligible Use trigger within reach. Solid walls and closed portals
// block the trace. Ties break by distance, then segment index. Returns -1
// when nothing is usable.
[[nodiscard]] int findUseTarget(const World& world, const PlayerState& player,
                                const SimulationConfig& config);

// Apply one trigger. Returns true when the action ran. One-shot triggers that
// already fired are ignored.
[[nodiscard]] bool activateTrigger(World& world, int triggerIndex, const PlayerState& player,
                                   const SimulationConfig& config, bool fromManualUse);

void resolveUse(World& world, const PlayerState& player, const SimulationConfig& config);
void resolvePendingCrossings(World& world, const PlayerState& player,
                             const SimulationConfig& config);

// Record walk-over crossings between the previous and current centre. Events
// are stored for the next tick and ordered by segment index.
void recordCrossings(World& world, Vec2 previous, Vec2 current);

} // namespace Simulation
