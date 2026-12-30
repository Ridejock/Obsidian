// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace Simulation {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

struct Sector {
    double floorHeight = 0.0;
    double ceilingHeight = 128.0;
};

// Generic collision segment. One-sided lines have backSector < 0 and are solid.
// blocking is a translated impassable flag; Simulation never inspects map bits.
struct Segment {
    Vec2 a;
    Vec2 b;
    int frontSector = 0;
    int backSector = -1;
    bool blocking = false;
};

enum class ChildKind {
    Node,
    Subsector,
};

struct BspChild {
    ChildKind kind = ChildKind::Node;
    int index = 0;
};

// Optional partition used only for point-to-sector queries. Collision itself
// walks every segment.
struct BspNode {
    double x = 0.0;
    double y = 0.0;
    double dx = 0.0;
    double dy = 0.0;
    BspChild rightChild;
    BspChild leftChild;
};

struct World {
    std::vector<Sector> sectors;
    std::vector<Segment> segments;
    std::vector<BspNode> nodes;
    std::vector<int> subsectorSectors;
};

struct Support {
    bool valid = false;
    int sector = -1;
    double floorHeight = 0.0;
    double ceilingHeight = 0.0;
};

[[nodiscard]] bool worldValid(const World& world);
[[nodiscard]] bool segmentSolid(const Segment& segment);
[[nodiscard]] double segmentLength(const Segment& segment);
[[nodiscard]] double distancePointSegment(Vec2 point, const Segment& segment);
[[nodiscard]] Vec2 closestPointOnSegment(Vec2 point, const Segment& segment);

// Point-on-side matches the classic BSP rule used by Map: negative cross is
// the right/front child. Exact ties follow the same axis-aligned choices.
[[nodiscard]] int pointOnSide(double x, double y, const BspNode& node);

[[nodiscard]] std::optional<int> findSector(const World& world, double x, double y);
// Even-odd crossing test against blocking segments. Independent of linedef
// winding, so a point outside a closed map is rejected even when a BSP leaf
// still names a sector.
[[nodiscard]] bool pointInsideWorld(const World& world, double x, double y);

// Highest floor and lowest ceiling among sectors the cylinder footprint
// touches. A sector is touched when it contains the centre or when the
// footprint overlaps one of its bounding segments.
[[nodiscard]] Support querySupport(const World& world, double x, double y, double radius);

} // namespace Simulation
