// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

namespace Simulation {

// Scripted actors, gravity, and swept collision for non-player entities.
// Iteration is ascending entity index. The player is moved by the existing
// controller and is skipped here.
void updateEntityMotion(World& world, EntityRegistry& registry, const SimulationConfig& config,
                        double dt);

// Overlap-only volumes emit events when another collidable footprint enters.
void detectOverlapEvents(EntityRegistry& registry);
// After destruction, emit Exit for any tracked pair whose trigger or other
// entity is no longer alive.
void emitDestroyedOverlapExits(EntityRegistry& registry);

// Tick-driven animation frames and lifetime counters. Expired lifetimes
// queue destruction; they do not destroy during this pass.
void updateAnimationAndLifetime(EntityRegistry& registry);

} // namespace Simulation
