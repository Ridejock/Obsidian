// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Combat.h>

#include <cmath>
#include <format>

namespace Simulation {

void DamageTypeTable::clear()
{
    m_names.clear();
}

bool DamageTypeTable::add(std::string name, std::string& error)
{
    error.clear();
    if (name.empty()) {
        error = "damage type name is empty";
        return false;
    }
    if (findId(name)) {
        error = std::format("duplicate damage type '{}'", name);
        return false;
    }
    m_names.push_back(std::move(name));
    return true;
}

std::optional<DamageTypeId> DamageTypeTable::findId(std::string_view name) const
{
    for (std::size_t i_ = 0; i_ < m_names.size(); ++i_) {
        if (m_names[i_] == name) {
            return static_cast<DamageTypeId>(i_);
        }
    }
    return std::nullopt;
}

const std::string* DamageTypeTable::name(DamageTypeId id) const
{
    if (id >= m_names.size()) {
        return nullptr;
    }
    return &m_names[id];
}

void WeaponTable::clear()
{
    m_weapons.clear();
}

bool WeaponTable::add(WeaponDefinition definition, std::string& error)
{
    error.clear();
    if (!weaponDefinitionValid(definition, error)) {
        return false;
    }
    if (findId(definition.id)) {
        error = std::format("duplicate weapon id '{}'", definition.id);
        return false;
    }
    m_weapons.push_back(std::move(definition));
    return true;
}

const WeaponDefinition* WeaponTable::find(WeaponId id) const
{
    if (id >= m_weapons.size()) {
        return nullptr;
    }
    return &m_weapons[id];
}

std::optional<WeaponId> WeaponTable::findId(std::string_view contentId) const
{
    for (std::size_t i_ = 0; i_ < m_weapons.size(); ++i_) {
        if (m_weapons[i_].id == contentId) {
            return static_cast<WeaponId>(i_);
        }
    }
    return std::nullopt;
}

void WeaponTable::resolveDamageTypes(const DamageTypeTable& types)
{
    for (WeaponDefinition& weapon_ : m_weapons) {
        if (const auto id_ = types.findId(weapon_.damageType)) {
            weapon_.damageTypeId = *id_;
        } else {
            weapon_.damageTypeId = kInvalidDamageType;
        }
    }
}

void WeaponTable::resolveAmmoTypes(const AmmoTypeTable& types)
{
    for (WeaponDefinition& weapon_ : m_weapons) {
        if (weapon_.ammoType.empty()) {
            weapon_.ammoTypeId = kInvalidAmmoType;
            continue;
        }
        if (const auto id_ = types.findId(weapon_.ammoType)) {
            weapon_.ammoTypeId = *id_;
        } else {
            weapon_.ammoTypeId = kInvalidAmmoType;
        }
    }
}

void AmmoTypeTable::clear()
{
    m_types.clear();
}

bool AmmoTypeTable::add(AmmoTypeDefinition definition, std::string& error)
{
    error.clear();
    if (!ammoTypeDefinitionValid(definition, error)) {
        return false;
    }
    if (findId(definition.id)) {
        error = std::format("duplicate ammo type '{}'", definition.id);
        return false;
    }
    m_types.push_back(std::move(definition));
    return true;
}

std::optional<AmmoTypeId> AmmoTypeTable::findId(std::string_view name) const
{
    for (std::size_t i_ = 0; i_ < m_types.size(); ++i_) {
        if (m_types[i_].id == name) {
            return static_cast<AmmoTypeId>(i_);
        }
    }
    return std::nullopt;
}

const AmmoTypeDefinition* AmmoTypeTable::find(AmmoTypeId id) const
{
    if (id >= m_types.size()) {
        return nullptr;
    }
    return &m_types[id];
}

bool healthDefValid(const HealthDef& definition, std::string& error)
{
    error.clear();
    if (!std::isfinite(definition.maximum) || definition.maximum <= 0.0 ||
        definition.maximum > 1.0e6) {
        error = "health.maximum is out of range";
        return false;
    }
    return true;
}

bool weaponDefinitionValid(const WeaponDefinition& definition, std::string& error)
{
    error.clear();
    if (definition.id.empty()) {
        error = "weapon id is empty";
        return false;
    }
    if (!std::isfinite(definition.damage) || definition.damage <= 0.0 ||
        definition.damage > 1.0e6) {
        error = "weapon.damage is out of range";
        return false;
    }
    if (!std::isfinite(definition.range) || definition.range <= 0.0 || definition.range > 65536.0) {
        error = "weapon.range is out of range";
        return false;
    }
    if (definition.cooldownTicks < 0 || definition.cooldownTicks > 1'000'000) {
        error = "weapon.cooldown_ticks is out of range";
        return false;
    }
    if (definition.ammoPerShot <= 0 || definition.ammoPerShot > 1000) {
        error = "weapon.ammo_per_shot is out of range";
        return false;
    }
    if (definition.startingAmmo < 0 || definition.startingAmmo > 1'000'000) {
        error = "weapon.starting_ammo is out of range";
        return false;
    }
    if (definition.damageType.empty()) {
        error = "weapon.damage_type is empty";
        return false;
    }
    if (definition.fireTicks <= 0 || definition.fireTicks > 1024) {
        error = "weapon.fire_ticks is out of range";
        return false;
    }
    if (definition.slot < 0 || definition.slot > 9) {
        error = "weapon.slot is out of range";
        return false;
    }
    if (definition.switchTicks < 0 || definition.switchTicks > 1'000'000) {
        error = "weapon.switch_ticks is out of range";
        return false;
    }
    if (definition.kind == WeaponKind::Projectile) {
        if (!std::isfinite(definition.projectile.speed) || definition.projectile.speed <= 0.0 ||
            definition.projectile.speed > 65536.0) {
            error = "weapon.projectile.speed is out of range";
            return false;
        }
        if (!std::isfinite(definition.projectile.radius) || definition.projectile.radius <= 0.0 ||
            definition.projectile.radius > 1024.0) {
            error = "weapon.projectile.radius is out of range";
            return false;
        }
        if (!std::isfinite(definition.projectile.height) || definition.projectile.height <= 0.0 ||
            definition.projectile.height > 1024.0) {
            error = "weapon.projectile.height is out of range";
            return false;
        }
        if (definition.projectile.lifetimeTicks <= 0 ||
            definition.projectile.lifetimeTicks > 1'000'000) {
            error = "weapon.projectile.lifetime_ticks is out of range";
            return false;
        }
        if (definition.projectile.sprite.empty()) {
            error = "weapon.projectile.sprite is empty";
            return false;
        }
    }
    return true;
}

bool ammoTypeDefinitionValid(const AmmoTypeDefinition& definition, std::string& error)
{
    error.clear();
    if (definition.id.empty()) {
        error = "ammo type id is empty";
        return false;
    }
    if (definition.maximum <= 0 || definition.maximum > 1'000'000) {
        error = "ammo type maximum is out of range";
        return false;
    }
    return true;
}

} // namespace Simulation
