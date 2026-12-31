// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Pickup.h>

#include <Simulation/Inventory.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Simulation {
namespace {

[[nodiscard]] bool livingEligible(const EntityRegistry& registry, EntityId id)
{
    if (!registry.alive(id)) {
        return false;
    }
    if (const Health* health_ = registry.health(id); health_ != nullptr && !health_->alive) {
        return false;
    }
    return true;
}

[[nodiscard]] bool canReceive(const EntityRegistry& registry, EntityId id, const Pickup& pickup)
{
    if (!livingEligible(registry, id)) {
        return false;
    }
    if (pickup.kind == PickupKind::Health) {
        return registry.health(id) != nullptr;
    }
    return registry.inventory(id) != nullptr;
}

[[nodiscard]] int ammoCap(const Pickup& pickup, const AmmoTypeTable& ammoTypes)
{
    if (pickup.ammoMaximum > 0) {
        return pickup.ammoMaximum;
    }
    if (const AmmoTypeDefinition* type_ = ammoTypes.find(pickup.ammoTypeId)) {
        return type_->maximum;
    }
    return 0;
}

bool applyHealth(EntityRegistry& registry, EntityId taker, const Pickup& pickup)
{
    Health* health_ = registry.health(taker);
    if (health_ == nullptr || !health_->alive) {
        return false;
    }
    const double cap_ = pickup.maximum > 0.0
                            ? pickup.maximum
                            : (pickup.overheal ? health_->maximum + pickup.amount : health_->maximum);
    const bool full_ = health_->current >= cap_ - 1.0e-12;
    if (full_) {
        return pickup.consumeWhenFull;
    }
    health_->current += pickup.amount;
    if (health_->current > cap_) {
        health_->current = cap_;
    }
    if (!pickup.overheal && health_->current > health_->maximum) {
        health_->current = health_->maximum;
    }
    return true;
}

bool applyAmmo(EntityRegistry& registry, EntityId taker, const Pickup& pickup,
               const AmmoTypeTable& ammoTypes)
{
    Inventory* inventory_ = registry.inventory(taker);
    if (inventory_ == nullptr) {
        return false;
    }
    const int cap_ = ammoCap(pickup, ammoTypes);
    const int before_ = inventoryReserve(*inventory_, pickup.ammoTypeId);
    if (cap_ > 0 && before_ >= cap_) {
        return pickup.consumeWhenFull;
    }
    (void)inventoryAddReserve(*inventory_, pickup.ammoTypeId, pickup.ammoAmount, cap_);
    if (Weapon* weapon_ = registry.weapon(taker)) {
        weapon_->ammo = inventoryReserve(*inventory_, pickup.ammoTypeId);
    }
    return inventoryReserve(*inventory_, pickup.ammoTypeId) > before_ || pickup.consumeWhenFull;
}

bool applyWeapon(EntityRegistry& registry, EntityId taker, const Pickup& pickup,
                 const WeaponTable& weapons, const AmmoTypeTable& ammoTypes)
{
    Inventory* inventory_ = registry.inventory(taker);
    if (inventory_ == nullptr) {
        return false;
    }
    const WeaponDefinition* def_ = weapons.find(pickup.weaponId);
    if (def_ == nullptr) {
        return false;
    }
    const bool owned_ = inventoryOwns(*inventory_, pickup.weaponId);
    const int cap_ = ammoCap(pickup, ammoTypes);
    const int ammo_ = pickup.ammoAmount > 0 ? pickup.ammoAmount : def_->startingAmmo;
    const AmmoTypeId type_ =
        pickup.ammoTypeId != kInvalidAmmoType ? pickup.ammoTypeId : def_->ammoTypeId;
    if (owned_) {
        const int before_ = inventoryReserve(*inventory_, type_);
        if (type_ != kInvalidAmmoType && cap_ > 0 && before_ >= cap_ && ammo_ > 0) {
            return pickup.consumeWhenFull;
        }
    }
    (void)inventoryGrantWeapon(*inventory_, pickup.weaponId, def_->slot, type_, ammo_, cap_);
    if (Weapon* weapon_ = registry.weapon(taker)) {
        if (inventory_->current == pickup.weaponId) {
            weapon_->definition = pickup.weaponId;
        }
        if (type_ != kInvalidAmmoType) {
            weapon_->ammo = inventoryReserve(*inventory_, type_);
        }
    }
    return true;
}

} // namespace

void resolvePickupReferences(EntityRegistry& registry, const WeaponTable& weapons,
                             const AmmoTypeTable& ammoTypes)
{
    for (std::uint32_t index_ : registry.liveIndices()) {
        Pickup* pickup_ = registry.pickup(registry.idAt(index_));
        if (pickup_ == nullptr) {
            continue;
        }
        if (!pickup_->weapon.empty()) {
            if (const auto id_ = weapons.findId(pickup_->weapon)) {
                pickup_->weaponId = *id_;
            }
        }
        if (!pickup_->ammoType.empty()) {
            if (const auto id_ = ammoTypes.findId(pickup_->ammoType)) {
                pickup_->ammoTypeId = *id_;
            }
        }
    }
}

void resolvePickups(EntityRegistry& registry, const WeaponTable& weapons,
                    const AmmoTypeTable& ammoTypes)
{
    resolvePickupReferences(registry, weapons, ammoTypes);

    std::vector<EntityId> pickups_;
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (registry.pickup(id_) != nullptr) {
            pickups_.push_back(id_);
        }
    }
    std::sort(pickups_.begin(), pickups_.end());

    const std::vector<std::pair<EntityId, EntityId>>& overlaps_ = registry.activeOverlaps();
    for (EntityId pickupId_ : pickups_) {
        Pickup* pickup_ = registry.pickup(pickupId_);
        if (pickup_ == nullptr || pickup_->consumed) {
            continue;
        }
        EntityId taker_{};
        bool have_ = false;
        for (const auto& pair_ : overlaps_) {
            if (pair_.first != pickupId_) {
                continue;
            }
            if (!canReceive(registry, pair_.second, *pickup_)) {
                continue;
            }
            if (!have_ || pair_.second < taker_) {
                taker_ = pair_.second;
                have_ = true;
            }
        }
        if (!have_) {
            continue;
        }
        bool taken_ = false;
        if (pickup_->kind == PickupKind::Health) {
            taken_ = applyHealth(registry, taker_, *pickup_);
        } else if (pickup_->kind == PickupKind::Ammo) {
            taken_ = applyAmmo(registry, taker_, *pickup_, ammoTypes);
        } else {
            taken_ = applyWeapon(registry, taker_, *pickup_, weapons, ammoTypes);
        }
        if (taken_) {
            pickup_->consumed = true;
            registry.queueDestroy(pickupId_);
        }
    }
}

} // namespace Simulation
