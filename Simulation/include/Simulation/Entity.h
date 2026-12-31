// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/World.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Simulation {

// Generation 0 is never assigned to a live entity. A default-constructed
// handle is therefore invalid.
struct EntityId {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;

    constexpr auto operator<=>(const EntityId&) const = default;

    [[nodiscard]] constexpr bool valid() const { return generation != 0; }
};

using DefinitionId = std::uint32_t;
inline constexpr DefinitionId kInvalidDefinition = 0xffffffffu;

struct Transform {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yaw = 0.0;
};

struct Collider {
    double radius = 16.0;
    double height = 56.0;
    bool solid = false;
    // Overlap-only volumes never block movement. They emit events when
    // another collidable footprint enters them.
    bool overlap = false;
};

struct Motion {
    double velocityX = 0.0;
    double velocityY = 0.0;
    double velocityZ = 0.0;
    bool gravity = false;
    bool grounded = true;
};

struct Visual {
    std::string sprite;
    std::string animation;
    int frame = 0;
    int ticksPerFrame = 4;
    int frameCount = 1;
    int animTick = 0;
    bool fullBright = false;
};

struct Identity {
    DefinitionId definition = kInvalidDefinition;
};

struct Lifetime {
    int remainingTicks = 0;
};

struct OverlapSensor {
    bool armed = true;
    // Stay events are off by default. Future mechanics can opt in.
    bool stayEvents = false;
};

struct Attach {
    bool floor = true;
};

enum class ScriptKind {
    None,
    Patrol,
};

struct Script {
    ScriptKind kind = ScriptKind::None;
    double speed = 40.0;
    std::vector<Vec2> points;
    int target = 0;
};

struct Health {
    double current = 0.0;
    double maximum = 0.0;
    bool alive = true;
    bool deathFired = false;
    std::string deathAnimation;
    std::string deathSprite;
};

enum class WeaponAnim {
    Idle,
    Fire,
    Cooldown,
};

struct Weapon {
    std::uint32_t definition = 0xffffffffu;
    int ammo = 0;
    int cooldownTicks = 0;
    WeaponAnim anim = WeaponAnim::Idle;
    int animTicks = 0;
};

enum class AiState {
    Idle,
    Alert,
    Investigate,
    Chase,
    Attack,
    Dead,
};

// Runtime perception, memory and intent. Simulation owns the state machine.
struct AiBrain {
    AiState state = AiState::Idle;
    double sightRange = 256.0;
    double fovDegrees = 90.0;
    int alertDurationTicks = 240;
    int reactionDelayTicks = 24;
    double moveSpeed = 80.0;
    double attackRange = 192.0;
    double eyeHeight = 41.0;
    double feelerLength = 32.0;
    int reactionRemaining = 0;
    int alertRemaining = 0;
    bool hasLastKnown = false;
    double lastKnownX = 0.0;
    double lastKnownY = 0.0;
    double lastKnownZ = 0.0;
    bool seesTarget = false;
    bool wantsFire = false;
    EntityId target;
};

struct ColliderDef {
    double radius = 16.0;
    double height = 56.0;
    bool solid = false;
    bool overlap = false;
};

struct MotionDef {
    bool gravity = false;
};

struct VisualDef {
    std::string sprite;
    std::string animation;
    bool fullBright = false;
    int ticksPerFrame = 4;
    int frameCount = 1;
};

struct LifetimeDef {
    int ticks = 0;
};

struct TriggerDef {
    double radius = 16.0;
    double height = 56.0;
    bool stay = false;
};

struct AttachDef {
    bool floor = true;
};

struct ScriptDef {
    ScriptKind kind = ScriptKind::None;
    double speed = 40.0;
    std::vector<Vec2> points;
};

struct HealthDef {
    double maximum = 1.0;
    std::string deathAnimation;
    std::string deathSprite;
};

struct WeaponDefRef {
    std::string id;
};

enum class PickupKind {
    Health,
    Ammo,
    Weapon,
};

// Runtime pickup volume. Pickups are trigger entities. consumed is set when
// the pickup is taken so a second overlap in the same tick cannot grant it.
struct Pickup {
    PickupKind kind = PickupKind::Health;
    double amount = 0.0;
    int ammoAmount = 0;
    double maximum = 0.0;
    int ammoMaximum = 0;
    bool consumeWhenFull = false;
    bool overheal = false;
    std::string weapon;
    std::string ammoType;
    std::uint32_t weaponId = 0xffffffffu;
    std::uint32_t ammoTypeId = 0xffffffffu;
    bool consumed = false;
};

struct PickupDef {
    PickupKind kind = PickupKind::Health;
    double amount = 0.0;
    int ammoAmount = 0;
    double maximum = 0.0;
    int ammoMaximum = 0;
    bool consumeWhenFull = false;
    bool overheal = false;
    std::string weapon;
    std::string ammoType;
};

// Shared ammunition and owned weapons. Reserves are indexed by AmmoTypeId.
struct Inventory {
    std::vector<std::uint32_t> owned;
    std::vector<int> reserves;
    int currentSlot = 0;
    std::uint32_t current = 0xffffffffu;
    int switchRemaining = 0;
    std::uint32_t pending = 0xffffffffu;
    int pendingSlot = 0;
};

struct Projectile {
    EntityId owner;
    std::uint32_t weapon = 0xffffffffu;
    double speed = 0.0;
    double damage = 0.0;
    std::uint32_t damageType = 0xffffffffu;
    double radius = 4.0;
    double height = 8.0;
    int remainingTicks = 0;
    std::uint32_t spawnSequence = 0;
    std::string impactEffect;
    double dirX = 1.0;
    double dirY = 0.0;
};

// Immutable after load. Copied onto each spawned brain.
struct AiDef {
    double sightRange = 256.0;
    double fovDegrees = 90.0;
    int alertDurationTicks = 240;
    int reactionDelayTicks = 24;
    double moveSpeed = 80.0;
    double attackRange = 192.0;
    double eyeHeight = 41.0;
    double feelerLength = 32.0;
};

// Immutable after load. Instances copy the fields they need into runtime
// components. The engine understands components; it does not special-case
// definition identifiers.
struct EntityDefinition {
    std::string id;
    std::optional<ColliderDef> collider;
    std::optional<MotionDef> motion;
    std::optional<VisualDef> visual;
    std::optional<LifetimeDef> lifetime;
    std::optional<TriggerDef> trigger;
    std::optional<AttachDef> attach;
    std::optional<ScriptDef> script;
    std::optional<HealthDef> health;
    std::optional<WeaponDefRef> weapon;
    std::optional<AiDef> ai;
    std::optional<PickupDef> pickup;
};

struct SpawnRequest {
    Transform transform;
    std::optional<Collider> collider;
    std::optional<Motion> motion;
    std::optional<Visual> visual;
    std::optional<Identity> identity;
    std::optional<Lifetime> lifetime;
    std::optional<OverlapSensor> trigger;
    std::optional<Attach> attach;
    std::optional<Script> script;
    std::optional<Health> health;
    std::optional<Weapon> weapon;
    std::optional<AiBrain> ai;
    std::optional<Inventory> inventory;
    std::optional<Pickup> pickup;
    std::optional<Projectile> projectile;
    bool player = false;
};

struct EntityVisualState {
    EntityId id;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yaw = 0.0;
    std::string sprite;
    int frame = 0;
    bool fullBright = false;
};

enum class OverlapKind {
    Enter,
    Stay,
    Exit,
};

struct OverlapEvent {
    EntityId trigger;
    EntityId other;
    OverlapKind kind = OverlapKind::Enter;
};

// Read-only visual and event state published once per tick.
struct EntitySnapshot {
    std::vector<EntityVisualState> visuals;
    std::vector<OverlapEvent> overlaps;
    std::uint64_t version = 0;
};

// Dense table keyed by DefinitionId. Lookup by content id is load-time only.
class DefinitionTable {
public:
    void clear();
    [[nodiscard]] bool add(EntityDefinition definition, std::string& error);
    [[nodiscard]] const EntityDefinition* find(DefinitionId id) const;
    [[nodiscard]] std::optional<DefinitionId> findId(std::string_view contentId) const;
    [[nodiscard]] std::size_t size() const { return m_definitions.size(); }
    [[nodiscard]] const std::vector<EntityDefinition>& definitions() const { return m_definitions; }

private:
    std::vector<EntityDefinition> m_definitions;
};

[[nodiscard]] bool definitionValid(const EntityDefinition& definition, std::string& error);
[[nodiscard]] SpawnRequest spawnFromDefinition(const EntityDefinition& definition, DefinitionId id,
                                               Transform transform);

} // namespace Simulation
