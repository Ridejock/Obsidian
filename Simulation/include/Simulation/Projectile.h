// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Combat.h>
#include <Simulation/Hitscan.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

#include <span>

namespace Simulation {

enum class ProjectileHitKind {
    None,
    Wall,
    Entity,
};

struct ProjectileHit {
    ProjectileHitKind kind = ProjectileHitKind::None;
    EntityId target;
    int segment = -1;
    double t = 0.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct ProjectileSweepQuery {
    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;
    double dirX = 1.0;
    double dirY = 0.0;
    double distance = 0.0;
    double radius = 4.0;
    double height = 8.0;
    EntityId owner;
    double contactTolerance = 1.0e-4;
};

// Continuous sweep of a vertical cylinder. Walls, closed or moving doors and
// sector floor/ceiling openings use current World heights. The earliest
// time of impact wins. At equal distance a wall beats an entity. The owner
// is never hit. Dead entities and non-solid volumes neither hit nor block.
// In the contact band, including exact tangency, a wall or cylinder blocks
// only when the motion points toward that wall or cylinder center. Parallel
// or away motion is allowed. Any closing component keeps the wall in the
// sweep so a near-wall shot cannot tunnel.
[[nodiscard]] ProjectileHit sweepProjectile(const World& world, const EntityRegistry& registry,
                                            const ProjectileSweepQuery& query);
[[nodiscard]] ProjectileHit sweepProjectile(const World& world, std::span<const HitscanBody> bodies,
                                            const ProjectileSweepQuery& query);

// True when a radius-aware sweep from the muzzle hits the target first.
[[nodiscard]] bool projectileClearShot(const World& world, std::span<const HitscanBody> bodies,
                                       const ProjectileSweepQuery& query, EntityId target);

} // namespace Simulation
