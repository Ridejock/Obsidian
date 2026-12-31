// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Entity.h>
#include <Simulation/World.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Simulation {

using DamageTypeId = std::uint32_t;
using WeaponId = std::uint32_t;
using AmmoTypeId = std::uint32_t;

inline constexpr DamageTypeId kInvalidDamageType = 0xffffffffu;
inline constexpr WeaponId kInvalidWeapon = 0xffffffffu;
inline constexpr AmmoTypeId kInvalidAmmoType = 0xffffffffu;

// Hitscan and damage comparisons treat distances within this many map units
// as equal. Equal-distance entity hits then break ties by EntityId.
inline constexpr double kHitscanEpsilon = 1.0e-9;

enum class WeaponKind {
    Hitscan,
    Projectile,
};

// Projectile flight parameters. Speed is map units per second. Lifetime is
// counted in simulation ticks. Radius and height describe the swept cylinder.
struct ProjectileDef {
    double speed = 0.0;
    double radius = 4.0;
    double height = 8.0;
    int lifetimeTicks = 120;
    std::string sprite;
};

// Immutable after load. Simulation never sees JSON.
// ammoType empty keeps the M12 per-weapon ammo counter. A named ammo type
// draws from the owner's shared reserve for that type.
struct WeaponDefinition {
    std::string id;
    double damage = 0.0;
    double range = 0.0;
    int cooldownTicks = 0;
    int ammoPerShot = 1;
    int startingAmmo = 0;
    std::string damageType;
    DamageTypeId damageTypeId = kInvalidDamageType;
    int fireTicks = 1;
    std::string impactEffect;
    WeaponKind kind = WeaponKind::Hitscan;
    std::string ammoType;
    AmmoTypeId ammoTypeId = kInvalidAmmoType;
    int slot = 0;
    int switchTicks = 0;
    ProjectileDef projectile;
};

struct AmmoTypeDefinition {
    std::string id;
    int maximum = 0;
};

struct DamageEvent {
    EntityId source;
    EntityId target;
    double amount = 0.0;
    DamageTypeId type = kInvalidDamageType;
    double hitX = 0.0;
    double hitY = 0.0;
    double hitZ = 0.0;
    std::uint64_t tick = 0;
    // Assigned when the event is queued. Orders events from the same source.
    std::uint32_t sequence = 0;
    // Set for projectile impacts. Hitscan events leave this invalid.
    EntityId projectile;
    std::uint32_t spawnSequence = 0;
};

enum class CombatEventKind {
    Fired,
    Miss,
    Hit,
    Damaged,
    Death,
    IgnoredDead,
    Blocked,
    Impact,
};

struct CombatEvent {
    CombatEventKind kind = CombatEventKind::Fired;
    EntityId source;
    EntityId target;
    double amount = 0.0;
    DamageTypeId type = kInvalidDamageType;
    double hitX = 0.0;
    double hitY = 0.0;
    double hitZ = 0.0;
    std::uint64_t tick = 0;
};

struct HitscanDebug {
    bool valid = false;
    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;
    double endX = 0.0;
    double endY = 0.0;
    double endZ = 0.0;
    double impactX = 0.0;
    double impactY = 0.0;
    double impactZ = 0.0;
    bool hit = false;
    EntityId target;
    int segment = -1;
};

struct CombatSnapshot {
    double playerHealth = 0.0;
    double playerMaxHealth = 0.0;
    bool playerAlive = true;
    int ammo = 0;
    int cooldownTicks = 0;
    WeaponAnim weaponAnim = WeaponAnim::Idle;
    std::string weaponId;
    int weaponSlot = 0;
    int reserve = 0;
    int switchTicks = 0;
    int damageFlashTicks = 0;
    HitscanDebug lastRay;
    EntityId aimedTarget;
    double aimedHealth = 0.0;
    double aimedMaxHealth = 0.0;
    bool aimedAlive = false;
    std::vector<CombatEvent> recentEvents;
    std::uint64_t ignoredDeadDamage = 0;
    std::uint64_t rejectedInvalidDamage = 0;
    std::uint64_t version = 0;
};

class DamageTypeTable {
public:
    void clear();
    [[nodiscard]] bool add(std::string name, std::string& error);
    [[nodiscard]] std::optional<DamageTypeId> findId(std::string_view name) const;
    [[nodiscard]] const std::string* name(DamageTypeId id) const;
    [[nodiscard]] std::size_t size() const { return m_names.size(); }
    [[nodiscard]] const std::vector<std::string>& names() const { return m_names; }

private:
    std::vector<std::string> m_names;
};

class WeaponTable {
public:
    void clear();
    [[nodiscard]] bool add(WeaponDefinition definition, std::string& error);
    [[nodiscard]] const WeaponDefinition* find(WeaponId id) const;
    [[nodiscard]] std::optional<WeaponId> findId(std::string_view contentId) const;
    [[nodiscard]] std::size_t size() const { return m_weapons.size(); }
    [[nodiscard]] const std::vector<WeaponDefinition>& weapons() const { return m_weapons; }
    void resolveDamageTypes(const DamageTypeTable& types);
    void resolveAmmoTypes(const class AmmoTypeTable& types);

private:
    std::vector<WeaponDefinition> m_weapons;
};

class AmmoTypeTable {
public:
    void clear();
    [[nodiscard]] bool add(AmmoTypeDefinition definition, std::string& error);
    [[nodiscard]] std::optional<AmmoTypeId> findId(std::string_view name) const;
    [[nodiscard]] const AmmoTypeDefinition* find(AmmoTypeId id) const;
    [[nodiscard]] std::size_t size() const { return m_types.size(); }
    [[nodiscard]] const std::vector<AmmoTypeDefinition>& types() const { return m_types; }

private:
    std::vector<AmmoTypeDefinition> m_types;
};

[[nodiscard]] bool healthDefValid(const HealthDef& definition, std::string& error);
[[nodiscard]] bool weaponDefinitionValid(const WeaponDefinition& definition, std::string& error);
[[nodiscard]] bool ammoTypeDefinitionValid(const AmmoTypeDefinition& definition,
                                           std::string& error);

} // namespace Simulation
