// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Map/Bsp.h>
#include <Map/Level.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <utility>

namespace Map {
namespace {

void addDiagnostic(std::vector<Diagnostic>& diagnostics, std::string map, std::string lump,
                   std::optional<std::size_t> index, Severity severity, std::string reason)
{
    Diagnostic diagnostic_;
    diagnostic_.map = std::move(map);
    diagnostic_.lump = std::move(lump);
    if (index) {
        diagnostic_.index = *index;
        diagnostic_.hasIndex = true;
    }
    diagnostic_.severity = severity;
    diagnostic_.reason = std::move(reason);
    diagnostics.push_back(std::move(diagnostic_));
}

[[nodiscard]] bool childInRange(const BspChild& child, const Level& level)
{
    if (child.kind == ChildKind::Subsector) {
        return child.index < level.subsectors().size();
    }
    return child.index < level.nodes().size();
}

[[nodiscard]] std::optional<std::uint16_t> selectedSidedef(const Level& level, const Seg& seg)
{
    if (seg.linedef >= level.linedefs().size()) {
        return std::nullopt;
    }
    const Linedef& line_ = level.linedefs()[seg.linedef];
    if (seg.direction == 0) {
        if (line_.frontSidedef == kNoSidedef || line_.frontSidedef >= level.sidedefs().size()) {
            return std::nullopt;
        }
        return line_.frontSidedef;
    }
    if (seg.direction == 1) {
        if (line_.backSidedef == kNoSidedef || line_.backSidedef >= level.sidedefs().size()) {
            return std::nullopt;
        }
        return line_.backSidedef;
    }
    return std::nullopt;
}

void boundsOfVertices(const Level& level, double& minX, double& minY, double& maxX, double& maxY)
{
    minX = 0.0;
    minY = 0.0;
    maxX = 0.0;
    maxY = 0.0;
    if (level.vertices().empty()) {
        return;
    }
    minX = maxX = static_cast<double>(level.vertices()[0].x);
    minY = maxY = static_cast<double>(level.vertices()[0].y);
    for (const Vertex& vertex_ : level.vertices()) {
        minX = std::min(minX, static_cast<double>(vertex_.x));
        minY = std::min(minY, static_cast<double>(vertex_.y));
        maxX = std::max(maxX, static_cast<double>(vertex_.x));
        maxY = std::max(maxY, static_cast<double>(vertex_.y));
    }
}

[[nodiscard]] double fallbackFloor(const Level& level)
{
    if (level.sectors().empty()) {
        return 0.0;
    }
    return static_cast<double>(level.sectors()[0].floorHeight);
}

} // namespace

bool partitionIsDegenerate(const Node& node)
{
    return node.dx == 0 && node.dy == 0;
}

int pointOnSide(double x, double y, const Node& node)
{
    if (partitionIsDegenerate(node)) {
        // Classic R_PointOnSide: dx == 0 is tested first, then x <= node.x
        // returns dy > 0. With both deltas zero that result is child 0.
        return 0;
    }

    const double side_ = static_cast<double>(node.dx) * (y - static_cast<double>(node.y)) -
                         static_cast<double>(node.dy) * (x - static_cast<double>(node.x));
    if (side_ < 0.0) {
        return 0;
    }
    if (side_ > 0.0) {
        return 1;
    }

    // Exact partition tie. Classic axis-aligned special cases, then child 1.
    if (node.dx == 0) {
        return node.dy > 0 ? 1 : 0;
    }
    if (node.dy == 0) {
        return node.dx < 0 ? 1 : 0;
    }
    return 1;
}

void BspWalk::clear()
{
    m_subsectors.clear();
    m_stats = TraversalStats{};
}

void validateBsp(Level& level, std::vector<Diagnostic>& diagnostics)
{
    level.m_bspUsable = false;
    level.m_segDrawable.assign(level.m_segs.size(), 0);
    level.m_subsectorSector.assign(level.m_subsectors.size(), -1);

    bool treeOk_ = true;
    if (level.m_subsectors.empty()) {
        addDiagnostic(diagnostics, level.m_name, "SSECTORS", std::nullopt, Severity::Error,
                      "BSP tree has no subsectors");
        treeOk_ = false;
    }
    if (level.m_nodes.empty() && level.m_subsectors.size() != 1) {
        addDiagnostic(diagnostics, level.m_name, "NODES", std::nullopt, Severity::Error,
                      "a map with no nodes must have exactly one subsector");
        treeOk_ = false;
    }

    for (std::size_t i_ = 0; i_ < level.m_nodes.size(); ++i_) {
        const Node& node_ = level.m_nodes[i_];
        if (partitionIsDegenerate(node_)) {
            addDiagnostic(diagnostics, level.m_name, "NODES", i_, Severity::Warning,
                          "zero-length partition");
        }
        if (!childInRange(node_.rightChild, level)) {
            addDiagnostic(diagnostics, level.m_name, "NODES", i_, Severity::Error,
                          "right child reference is out of range");
            treeOk_ = false;
        }
        if (!childInRange(node_.leftChild, level)) {
            addDiagnostic(diagnostics, level.m_name, "NODES", i_, Severity::Error,
                          "left child reference is out of range");
            treeOk_ = false;
        }
        if (node_.rightBox.top < node_.rightBox.bottom ||
            node_.rightBox.right < node_.rightBox.left) {
            addDiagnostic(diagnostics, level.m_name, "NODES", i_, Severity::Warning,
                          "right bounding box is inverted");
        }
        if (node_.leftBox.top < node_.leftBox.bottom || node_.leftBox.right < node_.leftBox.left) {
            addDiagnostic(diagnostics, level.m_name, "NODES", i_, Severity::Warning,
                          "left bounding box is inverted");
        }
    }

    for (std::size_t i_ = 0; i_ < level.m_subsectors.size(); ++i_) {
        const Subsector& sub_ = level.m_subsectors[i_];
        const std::size_t first_ = sub_.firstSeg;
        const std::size_t count_ = sub_.segCount;
        if (count_ == 0) {
            addDiagnostic(diagnostics, level.m_name, "SSECTORS", i_, Severity::Warning,
                          "subsector has no segs");
        }
        if (first_ > level.m_segs.size() || count_ > level.m_segs.size() - first_) {
            addDiagnostic(diagnostics, level.m_name, "SSECTORS", i_, Severity::Error,
                          "subsector seg range is out of range");
            treeOk_ = false;
        }
    }

    for (std::size_t i_ = 0; i_ < level.m_segs.size(); ++i_) {
        const Seg& seg_ = level.m_segs[i_];
        bool drawable_ = true;
        if (seg_.startVertex >= level.m_vertices.size() ||
            seg_.endVertex >= level.m_vertices.size()) {
            addDiagnostic(diagnostics, level.m_name, "SEGS", i_, Severity::Warning,
                          "vertex index is out of range");
            drawable_ = false;
        }
        if (seg_.linedef >= level.m_linedefs.size()) {
            addDiagnostic(diagnostics, level.m_name, "SEGS", i_, Severity::Warning,
                          "linedef index is out of range");
            drawable_ = false;
        } else if (seg_.direction > 1) {
            addDiagnostic(diagnostics, level.m_name, "SEGS", i_, Severity::Warning,
                          "direction is not 0 or 1");
            drawable_ = false;
        } else if (!selectedSidedef(level, seg_)) {
            addDiagnostic(diagnostics, level.m_name, "SEGS", i_, Severity::Warning,
                          "linedef is missing the side selected by direction");
            drawable_ = false;
        }
        level.m_segDrawable[i_] = drawable_ ? 1 : 0;
    }

    if (level.m_nodes.size() > 32768 || level.m_subsectors.size() > 32768) {
        addDiagnostic(diagnostics, level.m_name, "NODES", std::nullopt, Severity::Error,
                      "classic child indices cannot address this tree");
        treeOk_ = false;
    }

    if (treeOk_ && !level.m_nodes.empty()) {
        std::vector<char> nodeState_(level.m_nodes.size(), 0);
        std::vector<char> subSeen_(level.m_subsectors.size(), 0);
        struct Frame {
            BspChild child;
            bool leaving = false;
        };
        std::vector<Frame> stack_;
        stack_.push_back(
            Frame{BspChild{ChildKind::Node, static_cast<std::uint16_t>(level.m_nodes.size() - 1)},
                  false});

        while (!stack_.empty()) {
            const Frame frame_ = stack_.back();
            stack_.pop_back();
            const BspChild child_ = frame_.child;
            if (child_.kind == ChildKind::Subsector) {
                if (child_.index >= subSeen_.size()) {
                    treeOk_ = false;
                    continue;
                }
                if (subSeen_[child_.index] != 0) {
                    addDiagnostic(diagnostics, level.m_name, "SSECTORS", child_.index,
                                  Severity::Error, "subsector has more than one parent");
                    treeOk_ = false;
                    continue;
                }
                subSeen_[child_.index] = 1;
                continue;
            }
            if (child_.index >= nodeState_.size()) {
                treeOk_ = false;
                continue;
            }
            if (frame_.leaving) {
                nodeState_[child_.index] = 2;
                continue;
            }
            if (nodeState_[child_.index] == 1) {
                addDiagnostic(diagnostics, level.m_name, "NODES", child_.index, Severity::Error,
                              "BSP cycle");
                treeOk_ = false;
                continue;
            }
            if (nodeState_[child_.index] == 2) {
                addDiagnostic(diagnostics, level.m_name, "NODES", child_.index, Severity::Error,
                              "node has more than one parent");
                treeOk_ = false;
                continue;
            }
            nodeState_[child_.index] = 1;
            const Node& node_ = level.m_nodes[child_.index];
            stack_.push_back(Frame{child_, true});
            if (childInRange(node_.leftChild, level)) {
                stack_.push_back(Frame{node_.leftChild, false});
            }
            if (childInRange(node_.rightChild, level)) {
                stack_.push_back(Frame{node_.rightChild, false});
            }
        }

        for (std::size_t i_ = 0; i_ < nodeState_.size(); ++i_) {
            if (nodeState_[i_] == 0) {
                addDiagnostic(diagnostics, level.m_name, "NODES", i_, Severity::Warning,
                              "node is unreachable from the root");
            }
        }
        for (std::size_t i_ = 0; i_ < subSeen_.size(); ++i_) {
            if (subSeen_[i_] == 0) {
                addDiagnostic(diagnostics, level.m_name, "SSECTORS", i_, Severity::Warning,
                              "subsector is unreachable from the root");
            }
        }
    } else if (treeOk_ && level.m_nodes.empty() && level.m_subsectors.size() == 1) {
        // Single-subsector map: the only leaf is the root.
    }

    if (!treeOk_) {
        return;
    }

    for (std::size_t i_ = 0; i_ < level.m_subsectors.size(); ++i_) {
        const Subsector& sub_ = level.m_subsectors[i_];
        std::optional<std::size_t> sector_;
        const std::size_t begin_ = sub_.firstSeg;
        const std::size_t end_ = begin_ + sub_.segCount;
        for (std::size_t s_ = begin_; s_ < end_ && s_ < level.m_segs.size(); ++s_) {
            if (level.m_segDrawable[s_] == 0) {
                continue;
            }
            const auto side_ = selectedSidedef(level, level.m_segs[s_]);
            if (!side_) {
                continue;
            }
            const std::uint16_t sectorIndex_ = level.m_sidedefs[*side_].sector;
            if (sectorIndex_ >= level.m_sectors.size()) {
                continue;
            }
            if (!sector_) {
                sector_ = sectorIndex_;
            } else if (*sector_ != sectorIndex_) {
                addDiagnostic(diagnostics, level.m_name, "SSECTORS", i_, Severity::Warning,
                              "segs disagree on the subsector sector");
            }
        }
        if (sector_) {
            level.m_subsectorSector[i_] = static_cast<int>(*sector_);
        } else {
            addDiagnostic(diagnostics, level.m_name, "SSECTORS", i_, Severity::Warning,
                          "subsector sector could not be determined");
        }
    }

    level.m_bspUsable = true;
}

std::optional<std::size_t> findSubsector(const Level& level, double x, double y)
{
    if (!level.bspUsable() || !std::isfinite(x) || !std::isfinite(y)) {
        return std::nullopt;
    }
    if (level.nodes().empty()) {
        if (level.subsectors().size() == 1) {
            return 0;
        }
        return std::nullopt;
    }

    BspChild child_{ChildKind::Node, static_cast<std::uint16_t>(level.nodes().size() - 1)};
    const std::size_t limit_ = level.nodes().size() + level.subsectors().size() + 1;
    for (std::size_t step_ = 0; step_ < limit_; ++step_) {
        if (child_.kind == ChildKind::Subsector) {
            if (child_.index >= level.subsectors().size()) {
                return std::nullopt;
            }
            return child_.index;
        }
        if (child_.index >= level.nodes().size()) {
            return std::nullopt;
        }
        const Node& node_ = level.nodes()[child_.index];
        const int side_ = pointOnSide(x, y, node_);
        child_ = side_ == 0 ? node_.rightChild : node_.leftChild;
    }
    return std::nullopt;
}

std::optional<std::size_t> sectorOfSubsector(const Level& level, std::size_t subsector)
{
    return level.subsectorSector(subsector);
}

std::optional<std::size_t> findSector(const Level& level, double x, double y)
{
    const auto sub_ = findSubsector(level, x, y);
    if (!sub_) {
        return std::nullopt;
    }
    return sectorOfSubsector(level, *sub_);
}

void traverseFrontToBack(const Level& level, double x, double y, BspWalk& walk)
{
    walk.m_subsectors.clear();
    walk.m_stats = TraversalStats{};
    if (!level.bspUsable() || !std::isfinite(x) || !std::isfinite(y)) {
        return;
    }

    walk.m_seenNodes.assign(level.nodes().size(), 0);
    walk.m_seenSubsectors.assign(level.subsectors().size(), 0);
    walk.m_stack.clear();
    if (walk.m_stack.capacity() < level.nodes().size() + 1) {
        walk.m_stack.reserve(level.nodes().size() + 1);
    }
    if (walk.m_subsectors.capacity() < level.subsectors().size()) {
        walk.m_subsectors.reserve(level.subsectors().size());
    }

    if (level.nodes().empty()) {
        if (!level.subsectors().empty()) {
            walk.m_subsectors.push_back(0);
            walk.m_stats.subsectorsVisited = 1;
            walk.m_stats.steps = 1;
        }
        return;
    }

    walk.m_stack.push_back(
        BspChild{ChildKind::Node, static_cast<std::uint16_t>(level.nodes().size() - 1)});
    const std::size_t limit_ = (level.nodes().size() + level.subsectors().size()) * 2 + 2;
    while (!walk.m_stack.empty() && walk.m_stats.steps < limit_) {
        const BspChild child_ = walk.m_stack.back();
        walk.m_stack.pop_back();
        ++walk.m_stats.steps;
        if (child_.kind == ChildKind::Subsector) {
            if (child_.index >= level.subsectors().size()) {
                continue;
            }
            if (walk.m_seenSubsectors[child_.index] != 0) {
                continue;
            }
            walk.m_seenSubsectors[child_.index] = 1;
            walk.m_subsectors.push_back(child_.index);
            ++walk.m_stats.subsectorsVisited;
            continue;
        }
        if (child_.index >= level.nodes().size()) {
            continue;
        }
        if (walk.m_seenNodes[child_.index] != 0) {
            continue;
        }
        walk.m_seenNodes[child_.index] = 1;
        ++walk.m_stats.nodesVisited;
        const Node& node_ = level.nodes()[child_.index];
        const int side_ = pointOnSide(x, y, node_);
        const BspChild near_ = side_ == 0 ? node_.rightChild : node_.leftChild;
        const BspChild far_ = side_ == 0 ? node_.leftChild : node_.rightChild;
        walk.m_stack.push_back(far_);
        walk.m_stack.push_back(near_);
    }
}

SpawnPose selectSpawn(const Level& level, double eyeHeight)
{
    SpawnPose pose_;
    const double eye_ = std::isfinite(eyeHeight) ? eyeHeight : kDefaultEyeHeight;
    double minX_ = 0.0;
    double minY_ = 0.0;
    double maxX_ = 0.0;
    double maxY_ = 0.0;
    boundsOfVertices(level, minX_, minY_, maxX_, maxY_);
    pose_.x = (minX_ + maxX_) * 0.5;
    pose_.y = (minY_ + maxY_) * 0.5;
    pose_.z = fallbackFloor(level) + eye_;
    pose_.yaw = 0.0;

    if (!level.thingsLoaded()) {
        return pose_;
    }
    for (const Thing& thing_ : level.things()) {
        if (thing_.type != kPlayer1Start) {
            continue;
        }
        pose_.x = static_cast<double>(thing_.x);
        pose_.y = static_cast<double>(thing_.y);
        pose_.yaw = static_cast<double>(thing_.angle);
        pose_.yaw = std::fmod(pose_.yaw, 360.0);
        if (pose_.yaw < 0.0) {
            pose_.yaw += 360.0;
        }
        if (!(pose_.yaw < 360.0) || pose_.yaw == 0.0) {
            pose_.yaw = 0.0;
        }
        pose_.fromPlayerStart = true;
        const auto sector_ = findSector(level, pose_.x, pose_.y);
        if (sector_ && *sector_ < level.sectors().size()) {
            pose_.z = static_cast<double>(level.sectors()[*sector_].floorHeight) + eye_;
        }
        return pose_;
    }
    return pose_;
}

} // namespace Map
