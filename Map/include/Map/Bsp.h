// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Map/Types.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace Map {

class Level;

// Side 0 is the right/front child. Side 1 is the left/back child.
//
// The cross product
//     dx * (y - node.y) - dy * (x - node.x)
// is negative on the right/front side and positive on the left/back side.
//
// Exact ties follow the classic engine:
// - vertical partition (dx == 0): child 1 if dy > 0, otherwise child 0
// - horizontal partition (dy == 0): child 1 if dx < 0, otherwise child 0
// - any other partition: child 1
//
// A zero-length partition (dx == 0 and dy == 0) is not evaluated as a line.
// The classic engine returns child 0 for that case, and this function does
// the same. Validation still reports the degenerate partition.
[[nodiscard]] int pointOnSide(double x, double y, const Node& node);

[[nodiscard]] bool partitionIsDegenerate(const Node& node);

struct TraversalStats {
    std::size_t nodesVisited = 0;
    std::size_t subsectorsVisited = 0;
    std::size_t steps = 0;
};

// Reusable front-to-back walk. Storage is kept between frames so a visit
// does not allocate once the vectors have grown to the tree size.
class BspWalk {
public:
    void clear();

    [[nodiscard]] const std::vector<std::uint16_t>& subsectors() const { return m_subsectors; }
    [[nodiscard]] const TraversalStats& stats() const { return m_stats; }

private:
    friend void traverseFrontToBack(const Level&, double, double, BspWalk&);

    std::vector<std::uint16_t> m_subsectors;
    std::vector<BspChild> m_stack;
    std::vector<char> m_seenNodes;
    std::vector<char> m_seenSubsectors;
    TraversalStats m_stats;
};

// Locate the subsector containing (x, y). Starts at the last node, the
// classic BSP root. A map with no nodes uses subsector 0. Returns nullopt
// when BSP data is unusable or a child reference is invalid.
[[nodiscard]] std::optional<std::size_t> findSubsector(const Level& level, double x, double y);

[[nodiscard]] std::optional<std::size_t> sectorOfSubsector(const Level& level,
                                                           std::size_t subsector);

[[nodiscard]] std::optional<std::size_t> findSector(const Level& level, double x, double y);

// Visit every reachable subsector front to back. Both subtrees are walked.
// Malformed references stop that branch; the walk always terminates.
void traverseFrontToBack(const Level& level, double x, double y, BspWalk& walk);

struct SpawnPose {
    double x = 0.0;
    double y = 0.0;
    double z = kDefaultEyeHeight;
    double yaw = 0.0;
    bool fromPlayerStart = false;
};

// First thing of type 1. z is that sector's floor plus eyeHeight when the
// sector can be found; otherwise the documented fallback height. If no
// player 1 start exists, the camera sits at the centre of the vertex
// bounds, facing east, at fallback floor plus eyeHeight.
[[nodiscard]] SpawnPose selectSpawn(const Level& level, double eyeHeight = kDefaultEyeHeight);

} // namespace Map
