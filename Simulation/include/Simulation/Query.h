// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Entity.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

#include <optional>
#include <vector>

namespace Simulation {

struct RadiusHit {
    EntityId id;
    double distance = 0.0;
};

struct RayHit {
    bool hit = false;
    EntityId id;
    double t = 1.0;
    Vec2 point;
};

// Horizontal cylinders overlap only when the centre distance is strictly
// less than the sum of the radii. Tangent contact is not overlap.
[[nodiscard]] bool cylindersOverlapXY(double ax, double ay, double ar, double bx, double by,
                                      double br);

// Vertical intervals overlap only on an open interval. Bodies that merely
// touch at a shared plane do not overlap.
[[nodiscard]] bool intervalsOverlapZ(double az, double ah, double bz, double bh);

[[nodiscard]] bool entitiesOverlap(const Transform& a, const Collider& ac, const Transform& b,
                                   const Collider& bc);

// Brute-force queries. Results are ordered by entity index for determinism.
void queryRadius(const EntityRegistry& registry, double x, double y, double radius,
                 std::vector<RadiusHit>& out);
void queryOverlap(const EntityRegistry& registry, const Transform& transform, const Collider& collider,
                  EntityId ignore, std::vector<EntityId>& out);
[[nodiscard]] std::optional<EntityId> queryNearest(const EntityRegistry& registry, double x, double y,
                                                   double maxDistance, EntityId ignore = {});
[[nodiscard]] RayHit queryRay(const EntityRegistry& registry, Vec2 origin, Vec2 delta,
                              EntityId ignore = {});

} // namespace Simulation
