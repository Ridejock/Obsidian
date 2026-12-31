// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Inventory.h>

#include <algorithm>

namespace Simulation {
namespace {

[[nodiscard]] int slotOf(const WeaponTable& weapons, WeaponId id)
{
    if (const WeaponDefinition* def_ = weapons.find(id)) {
        return def_->slot;
    }
    return 0;
}

[[nodiscard]] WeaponId weaponInSlot(const Inventory& inventory, const WeaponTable& weapons,
                                    int slot)
{
    if (slot < 1 || slot > 9) {
        return kInvalidWeapon;
    }
    for (WeaponId id_ : inventory.owned) {
        if (slotOf(weapons, id_) == slot) {
            return id_;
        }
    }
    return kInvalidWeapon;
}

void beginSwitch(Inventory& inventory, const WeaponTable& weapons, WeaponId weapon, int slot)
{
    if (weapon == kInvalidWeapon || weapon == inventory.current) {
        return;
    }
    const WeaponDefinition* def_ = weapons.find(weapon);
    inventory.pending = weapon;
    inventory.pendingSlot = slot;
    inventory.switchRemaining = def_ != nullptr ? def_->switchTicks : 0;
    if (inventory.switchRemaining <= 0) {
        inventory.current = weapon;
        inventory.currentSlot = slot;
        inventory.pending = kInvalidWeapon;
        inventory.pendingSlot = 0;
        inventory.switchRemaining = 0;
    }
}

} // namespace

bool inventoryOwns(const Inventory& inventory, WeaponId weapon)
{
    return std::find(inventory.owned.begin(), inventory.owned.end(), weapon) !=
           inventory.owned.end();
}

int inventoryReserve(const Inventory& inventory, AmmoTypeId type)
{
    if (type >= inventory.reserves.size()) {
        return 0;
    }
    return inventory.reserves[type];
}

void inventorySetReserve(Inventory& inventory, AmmoTypeId type, int amount, int maximum)
{
    if (type == kInvalidAmmoType) {
        return;
    }
    if (type >= inventory.reserves.size()) {
        inventory.reserves.resize(static_cast<std::size_t>(type) + 1u, 0);
    }
    int capped_ = amount;
    if (capped_ < 0) {
        capped_ = 0;
    }
    if (maximum > 0 && capped_ > maximum) {
        capped_ = maximum;
    }
    inventory.reserves[type] = capped_;
}

bool inventoryAddReserve(Inventory& inventory, AmmoTypeId type, int amount, int maximum)
{
    if (type == kInvalidAmmoType || amount <= 0) {
        return false;
    }
    const int before_ = inventoryReserve(inventory, type);
    if (maximum > 0 && before_ >= maximum) {
        return false;
    }
    inventorySetReserve(inventory, type, before_ + amount, maximum);
    return inventoryReserve(inventory, type) > before_;
}

bool inventoryGrantWeapon(Inventory& inventory, WeaponId weapon, int slot, AmmoTypeId ammoType,
                          int ammoAmount, int ammoMaximum)
{
    if (weapon == kInvalidWeapon) {
        return false;
    }
    if (!inventoryOwns(inventory, weapon)) {
        inventory.owned.push_back(weapon);
        std::sort(inventory.owned.begin(), inventory.owned.end());
    }
    if (ammoType != kInvalidAmmoType && ammoAmount > 0) {
        (void)inventoryAddReserve(inventory, ammoType, ammoAmount, ammoMaximum);
    }
    if (inventory.current == kInvalidWeapon) {
        inventory.current = weapon;
        inventory.currentSlot = slot;
    }
    return true;
}

void inventorySelectSlot(Inventory& inventory, const WeaponTable& weapons, int slot)
{
    const WeaponId weapon_ = weaponInSlot(inventory, weapons, slot);
    if (weapon_ == kInvalidWeapon) {
        return;
    }
    beginSwitch(inventory, weapons, weapon_, slot);
}

void inventoryCycle(Inventory& inventory, const WeaponTable& weapons)
{
    if (inventory.owned.empty()) {
        return;
    }
    int start_ = inventory.currentSlot;
    if (inventory.pendingSlot > 0) {
        start_ = inventory.pendingSlot;
    }
    for (int step_ = 1; step_ <= 9; ++step_) {
        int slot_ = start_ + step_;
        if (slot_ > 9) {
            slot_ -= 9;
        }
        const WeaponId weapon_ = weaponInSlot(inventory, weapons, slot_);
        if (weapon_ != kInvalidWeapon) {
            beginSwitch(inventory, weapons, weapon_, slot_);
            return;
        }
    }
}

void inventoryTickSwitch(Inventory& inventory, Weapon* weapon)
{
    if (inventory.switchRemaining > 0) {
        --inventory.switchRemaining;
    }
    if (inventory.switchRemaining <= 0 && inventory.pending != kInvalidWeapon) {
        inventory.current = inventory.pending;
        inventory.currentSlot = inventory.pendingSlot;
        inventory.pending = kInvalidWeapon;
        inventory.pendingSlot = 0;
        inventory.switchRemaining = 0;
        if (weapon != nullptr) {
            weapon->definition = inventory.current;
            weapon->anim = WeaponAnim::Idle;
            weapon->animTicks = 0;
        }
    } else if (weapon != nullptr && inventory.current != kInvalidWeapon) {
        weapon->definition = inventory.current;
    }
}

void inventoryAutoSwitchIfEmpty(Inventory& inventory, const WeaponTable& weapons)
{
    if (inventory.switchRemaining > 0 || inventory.current == kInvalidWeapon) {
        return;
    }
    const WeaponDefinition* current_ = weapons.find(inventory.current);
    if (current_ == nullptr) {
        return;
    }
    const int available_ = current_->ammoTypeId == kInvalidAmmoType
                               ? 0
                               : inventoryReserve(inventory, current_->ammoTypeId);
    if (current_->ammoTypeId == kInvalidAmmoType || available_ >= current_->ammoPerShot) {
        return;
    }
    int start_ = inventory.currentSlot;
    for (int step_ = 1; step_ <= 9; ++step_) {
        int slot_ = start_ + step_;
        if (slot_ > 9) {
            slot_ -= 9;
        }
        const WeaponId weapon_ = weaponInSlot(inventory, weapons, slot_);
        const WeaponDefinition* def_ = weapons.find(weapon_);
        if (def_ == nullptr) {
            continue;
        }
        const int ammo_ = def_->ammoTypeId == kInvalidAmmoType
                              ? 0
                              : inventoryReserve(inventory, def_->ammoTypeId);
        if (def_->ammoTypeId != kInvalidAmmoType && ammo_ >= def_->ammoPerShot) {
            beginSwitch(inventory, weapons, weapon_, slot_);
            return;
        }
    }
}

int weaponAmmoAvailable(const Weapon& weapon, const WeaponDefinition& definition,
                        const Inventory* inventory)
{
    if (!definition.ammoType.empty() && definition.ammoTypeId == kInvalidAmmoType) {
        return 0;
    }
    if (inventory != nullptr && definition.ammoTypeId != kInvalidAmmoType) {
        return inventoryReserve(*inventory, definition.ammoTypeId);
    }
    return weapon.ammo;
}

bool consumeWeaponAmmo(Weapon& weapon, const WeaponDefinition& definition, Inventory* inventory)
{
    if (weaponAmmoAvailable(weapon, definition, inventory) < definition.ammoPerShot) {
        return false;
    }
    if (inventory != nullptr && definition.ammoTypeId != kInvalidAmmoType) {
        const int next_ =
            inventoryReserve(*inventory, definition.ammoTypeId) - definition.ammoPerShot;
        int maximum_ = 0;
        inventorySetReserve(*inventory, definition.ammoTypeId, next_, maximum_);
        weapon.ammo = inventoryReserve(*inventory, definition.ammoTypeId);
        return true;
    }
    weapon.ammo -= definition.ammoPerShot;
    return true;
}

void applyInventoryCommand(EntityRegistry& registry, const WeaponTable& weapons,
                           const MoveCommand& command)
{
    const EntityId player_ = registry.player();
    Inventory* inventory_ = registry.inventory(player_);
    if (inventory_ == nullptr) {
        return;
    }
    if (command.weaponSlot >= 1 && command.weaponSlot <= 9) {
        inventorySelectSlot(*inventory_, weapons, command.weaponSlot);
    } else if (command.cycleWeapon) {
        inventoryCycle(*inventory_, weapons);
    }
}

} // namespace Simulation
