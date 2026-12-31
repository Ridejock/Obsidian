// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Combat.h>
#include <Simulation/Registry.h>

namespace Simulation {

// Resolves pickup consumption from this tick's active overlaps. A pickup is
// consumed at most once. When several eligible entities overlap the same
// pickup, the lowest EntityId receives it. Health and ammo caps, consume-
// when-full, and over-heal come from the pickup definition.
void resolvePickups(EntityRegistry& registry, const WeaponTable& weapons,
                    const AmmoTypeTable& ammoTypes);

void resolvePickupReferences(EntityRegistry& registry, const WeaponTable& weapons,
                             const AmmoTypeTable& ammoTypes);

} // namespace Simulation
