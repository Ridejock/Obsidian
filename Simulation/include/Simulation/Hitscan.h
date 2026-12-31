// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Combat.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

#include <span>
#include <vector>

namespace Simulation {

// Frozen cylinder used by hitscan and sight. AI builds this list from the
// previous-tick snapshot so later queries never read live registry poses.
struct HitscanBody {
    EntityId id;
    Transform transform;
    Collider collider;
    bool hittable = false;
    bool blocking = false;
};

void collectHitscanBodies(const EntityRegistry& registry, std::vector<HitscanBody>& bodies);

struct HitscanQuery {
    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;
    double yaw = 0.0;
    double range = 0.0;
    EntityId shooter;
    // Same named contact band as SimulationConfig::contactTolerance. A
    // tangential graze within this band is not a hit.
    double contactTolerance = 1.0e-4;
};

struct HitscanHit {
    bool hit = false;
    bool blocked = false;
    EntityId target;
    int segment = -1;
    double t = 0.0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

// Analytic hitscan along a horizontal aim ray. Walls and closed or partly
// open portals block using the current World heights. Entities are vertical
// cylinders. Tangent contact is not a hit, matching the M9/M10 overlap rule.
// A ray that starts on, or numerically at, a blocking line and points into
// it is blocked at t = 0. The nearest hit wins. Equal t within
// kHitscanEpsilon breaks ties by lower EntityId. The shooter is never a
// target. Corpses, non-solid entities and trigger volumes are ignored.
[[nodiscard]] HitscanHit traceHitscan(const World& world, const EntityRegistry& registry,
                                      const HitscanQuery& query);
[[nodiscard]] HitscanHit traceHitscan(const World& world, std::span<const HitscanBody> bodies,
                                      const HitscanQuery& query);

// 3D sight segment. Walls, closed or moving doors and sector openings use
// the same portal test as hitscan, evaluated at the interpolated ray height.
// Solid living cylinders other than observer and ignore block the segment.
struct SightQuery {
    double originX = 0.0;
    double originY = 0.0;
    double originZ = 0.0;
    double targetX = 0.0;
    double targetY = 0.0;
    double targetZ = 0.0;
    double range = 0.0;
    EntityId observer;
    EntityId ignore;
    double contactTolerance = 1.0e-4;
};

// True when the segment reaches the target without a blocking wall, door,
// height portal or solid cylinder. Distance is measured in the XY plane.
[[nodiscard]] bool traceSight(const World& world, const EntityRegistry& registry,
                              const SightQuery& query);
[[nodiscard]] bool traceSight(const World& world, std::span<const HitscanBody> bodies,
                              const SightQuery& query);

// True when any sample on the target cylinder's z-span is inside range, the
// observer's field of view, and has a clear sight segment from originZ.
[[nodiscard]] bool canSeeCylinder(const World& world, const EntityRegistry& registry,
                                  const SightQuery& eye, const Transform& target,
                                  const Collider& body, double fovDegrees, double observerYaw);
[[nodiscard]] bool canSeeCylinder(const World& world, std::span<const HitscanBody> bodies,
                                  const SightQuery& eye, const Transform& target,
                                  const Collider& body, double fovDegrees, double observerYaw);

} // namespace Simulation
