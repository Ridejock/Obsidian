// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>
#include <Simulation/Player.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

namespace Simulation {

// Documented tick order lives in Simulator::tick. These helpers implement
// mover updates, then carry or obstruct the player and other solid entities.
void updateMovers(World& world, const PlayerState& player, const SimulationConfig& config,
                  double dt);
void updateMovers(World& world, const PlayerState& player, const SimulationConfig& config, double dt,
                  const EntityRegistry* entities);
void carryPlayer(World& world, PlayerState& player, const SimulationConfig& config,
                 const std::vector<double>& previousFloors);
void carryEntities(World& world, EntityRegistry& entities, const SimulationConfig& config,
                   const std::vector<double>& previousFloors);
// After movement, reverse any closing ceiling that would sit below an
// overlapping player's top. Restores the pre-commit height for this tick.
void resolveClosingObstruction(World& world, PlayerState& player, const SimulationConfig& config,
                               const std::vector<double>& previousCeilings);
void resolveClosingObstruction(World& world, PlayerState& player, const SimulationConfig& config,
                               const std::vector<double>& previousCeilings,
                               EntityRegistry* entities);
void clearDoorActivations(World& world);
void tickDoorCooldowns(World& world, double dt);

[[nodiscard]] bool activateDoor(World& world, int doorIndex, bool fromManualUse,
                                double retriggerCooldown = 0.0);
[[nodiscard]] bool activateLift(World& world, int liftIndex);
[[nodiscard]] int ensureDoor(World& world, int sector, const Action& action);
[[nodiscard]] int ensureLift(World& world, int sector, const Action& action);

} // namespace Simulation
