// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Combat.h>
#include <Simulation/Registry.h>
#include <Simulation/World.h>

namespace Simulation {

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

} // namespace Simulation
