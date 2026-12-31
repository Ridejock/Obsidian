// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>
#include <Simulation/Entity.h>
#include <Simulation/Hitscan.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Simulation {

[[nodiscard]] const char* aiStateName(AiState state);

struct AiDebugAgent {
    EntityId id;
    AiState state = AiState::Idle;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yaw = 0.0;
    double sightRange = 0.0;
    double fovDegrees = 0.0;
    double eyeHeight = 0.0;
    bool seesTarget = false;
    bool hasLastKnown = false;
    double lastKnownX = 0.0;
    double lastKnownY = 0.0;
    double lastKnownZ = 0.0;
};

struct AiSnapshot {
    std::vector<AiDebugAgent> agents;
    std::uint64_t version = 0;
};

// Decision input. Position is valid only when seen is true. The AI never
// reads the player's live transform except through this result.
struct PerceptionResult {
    bool seen = false;
    Transform seenAt;
};

enum class AiProcessOrder {
    Forward,
    Reverse,
    Shuffle,
};

// Minimal static data the decision function may read. It does not contain
// the player entity or any live pose other than the deciding actor.
struct AiSelfState {
    EntityId id;
    Transform transform;
    bool alive = true;
    bool hasWeapon = false;
};

struct AiSense {
    PerceptionResult perception;
    EntityId seenTarget;
    bool clearShot = false;
    bool feelerCenterBlocked = false;
    bool feelerLeftBlocked = false;
    bool feelerRightBlocked = false;
    double centerYaw = 0.0;
    double leftYaw = 0.0;
    double rightYaw = 0.0;
};

// Frozen previous-tick actors. AI reads this view so iteration order cannot
// change perception or decisions.
struct AiActorView {
    EntityId id;
    Transform transform;
    Collider collider;
    bool hasCollider = false;
    bool alive = true;
    bool hasHealth = false;
    bool player = false;
    bool hasWeapon = false;
    double shotRange = 0.0;
    double shotRadius = 0.0;
    double shotHeight = 0.0;
    bool projectileWeapon = false;
    AiBrain brain;
    bool hasBrain = false;
};

struct AiWorldView {
    World world;
    std::vector<AiActorView> actors;
    std::vector<HitscanBody> bodies;
    EntityId player;
};

struct AiIntent {
    EntityId id;
    AiBrain brain;
    double yaw = 0.0;
    double velocityX = 0.0;
    double velocityY = 0.0;
    bool applyYaw = false;
    bool applyMotion = false;
};

[[nodiscard]] bool aiDefValid(const AiDef& definition, std::string& error);
[[nodiscard]] AiBrain brainFromDef(const AiDef& definition);

void captureAiWorldView(const World& world, const EntityRegistry& registry, AiWorldView& view);

// Perception against the frozen view. Dead observers never call this.
[[nodiscard]] PerceptionResult perceivePlayer(const AiWorldView& view, EntityId observer,
                                              const AiBrain& brain);

// Clear-shot check. Uses the M12 hitscan ray from the enemy muzzle along yaw.
// Seeing the player is not enough: the ray must hit the player first.
[[nodiscard]] bool hasClearShot(const AiWorldView& view, EntityId observer, const AiBrain& brain,
                                const Transform& seenAt, double yaw);

// Decide from the frozen view only. Writes intents; does not mutate actors.
void decideAi(const AiWorldView& view, AiProcessOrder order, std::uint32_t shuffleSeed,
              std::vector<AiIntent>& intents);

// Apply collected intents in ascending EntityId order.
void applyAiIntents(EntityRegistry& registry, std::span<const AiIntent> intents);

void updateAi(const AiWorldView& view, EntityRegistry& registry, const SimulationConfig& config,
              AiProcessOrder order = AiProcessOrder::Forward, std::uint32_t shuffleSeed = 1);

void publishAiSnapshot(const EntityRegistry& registry, AiSnapshot& snapshot);

} // namespace Simulation
