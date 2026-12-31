// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Combat.h>
#include <Simulation/Entity.h>
#include <Simulation/Player.h>
#include <Simulation/Registry.h>

namespace Simulation {

[[nodiscard]] bool inventoryOwns(const Inventory& inventory, WeaponId weapon);
[[nodiscard]] int inventoryReserve(const Inventory& inventory, AmmoTypeId type);
void inventorySetReserve(Inventory& inventory, AmmoTypeId type, int amount, int maximum);
[[nodiscard]] bool inventoryAddReserve(Inventory& inventory, AmmoTypeId type, int amount,
                                       int maximum);

// Grants a weapon and optional ammo. Returns false when the weapon id is
// invalid. Already-owned weapons still receive the ammo grant.
[[nodiscard]] bool inventoryGrantWeapon(Inventory& inventory, WeaponId weapon, int slot,
                                        AmmoTypeId ammoType, int ammoAmount, int ammoMaximum);

// Starts a switch when the slot is owned and is not already current. Firing
// is blocked while switchRemaining > 0. Selecting an unowned slot is ignored.
void inventorySelectSlot(Inventory& inventory, const WeaponTable& weapons, int slot);
void inventoryCycle(Inventory& inventory, const WeaponTable& weapons);
void inventoryTickSwitch(Inventory& inventory, Weapon* weapon);

// Auto-switch: when the current weapon cannot fire because its reserve is
// below ammo_per_shot, request the next owned slot, wrapping from the current
// slot, that has enough ammo. Switch delay still applies. If none qualify,
// the empty weapon stays selected and fire does nothing.
void inventoryAutoSwitchIfEmpty(Inventory& inventory, const WeaponTable& weapons);

[[nodiscard]] int weaponAmmoAvailable(const Weapon& weapon, const WeaponDefinition& definition,
                                      const Inventory* inventory);
[[nodiscard]] bool consumeWeaponAmmo(Weapon& weapon, const WeaponDefinition& definition,
                                     Inventory* inventory);

void applyInventoryCommand(EntityRegistry& registry, const WeaponTable& weapons,
                           const MoveCommand& command);

} // namespace Simulation
