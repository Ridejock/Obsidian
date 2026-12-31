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

inline constexpr DamageTypeId kInvalidDamageType = 0xffffffffu;
inline constexpr WeaponId kInvalidWeapon = 0xffffffffu;

// Hitscan and damage comparisons treat distances within this many map units
// as equal. Equal-distance entity hits then break ties by EntityId.
inline constexpr double kHitscanEpsilon = 1.0e-9;

// Immutable after load. Simulation never sees JSON.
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
};

enum class CombatEventKind {
    Fired,
    Miss,
    Hit,
    Damaged,
    Death,
    IgnoredDead,
    Blocked,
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

private:
    std::vector<WeaponDefinition> m_weapons;
};

[[nodiscard]] bool healthDefValid(const HealthDef& definition, std::string& error);
[[nodiscard]] bool weaponDefinitionValid(const WeaponDefinition& definition, std::string& error);

} // namespace Simulation
