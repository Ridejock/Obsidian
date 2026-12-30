// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "CollisionWorld.h"

#include <Map/Bsp.h>
#include <Map/Types.h>

namespace Obsidian {
namespace {

[[nodiscard]] Simulation::BspChild convertChild(const Map::BspChild& child)
{
    Simulation::BspChild out_;
    out_.kind = child.kind == Map::ChildKind::Subsector ? Simulation::ChildKind::Subsector
                                                        : Simulation::ChildKind::Node;
    out_.index = static_cast<int>(child.index);
    return out_;
}

} // namespace

Simulation::World collisionWorldFromLevel(const Map::Level& level)
{
    Simulation::World world_;
    world_.sectors.reserve(level.sectors().size());
    for (const Map::Sector& sector_ : level.sectors()) {
        Simulation::Sector out_;
        out_.floorHeight = static_cast<double>(sector_.floorHeight);
        out_.ceilingHeight = static_cast<double>(sector_.ceilingHeight);
        world_.sectors.push_back(out_);
    }

    world_.segments.reserve(level.linedefs().size());
    for (std::size_t i_ = 0; i_ < level.linedefs().size(); ++i_) {
        if (!level.linedefDrawable(i_)) {
            continue;
        }
        const Map::Linedef& line_ = level.linedefs()[i_];
        if (line_.startVertex >= level.vertices().size() ||
            line_.endVertex >= level.vertices().size() ||
            line_.frontSidedef >= level.sidedefs().size()) {
            continue;
        }
        const Map::Sidedef& front_ = level.sidedefs()[line_.frontSidedef];
        if (front_.sector >= level.sectors().size()) {
            continue;
        }
        Simulation::Segment segment_;
        const Map::Vertex& a_ = level.vertices()[line_.startVertex];
        const Map::Vertex& b_ = level.vertices()[line_.endVertex];
        segment_.a = {static_cast<double>(a_.x), static_cast<double>(a_.y)};
        segment_.b = {static_cast<double>(b_.x), static_cast<double>(b_.y)};
        segment_.frontSector = static_cast<int>(front_.sector);
        segment_.backSector = -1;
        const bool twoSided_ =
            line_.backSidedef != Map::kNoSidedef && line_.backSidedef < level.sidedefs().size();
        if (twoSided_) {
            const Map::Sidedef& back_ = level.sidedefs()[line_.backSidedef];
            if (back_.sector < level.sectors().size()) {
                segment_.backSector = static_cast<int>(back_.sector);
            }
        }
        const bool blockingFlag_ = (line_.flags & kLinedefBlocking) != 0;
        segment_.blocking = blockingFlag_ || segment_.backSector < 0;
        world_.segments.push_back(segment_);
    }

    if (level.bspUsable()) {
        bool bspOk_ = true;
        world_.subsectorSectors.reserve(level.subsectors().size());
        for (std::size_t i_ = 0; i_ < level.subsectors().size(); ++i_) {
            const auto sector_ = level.subsectorSector(i_);
            if (!sector_ || *sector_ >= level.sectors().size()) {
                bspOk_ = false;
                break;
            }
            world_.subsectorSectors.push_back(static_cast<int>(*sector_));
        }
        if (bspOk_) {
            world_.nodes.reserve(level.nodes().size());
            for (const Map::Node& node_ : level.nodes()) {
                Simulation::BspNode out_;
                out_.x = static_cast<double>(node_.x);
                out_.y = static_cast<double>(node_.y);
                out_.dx = static_cast<double>(node_.dx);
                out_.dy = static_cast<double>(node_.dy);
                out_.rightChild = convertChild(node_.rightChild);
                out_.leftChild = convertChild(node_.leftChild);
                world_.nodes.push_back(out_);
            }
        } else {
            world_.nodes.clear();
            world_.subsectorSectors.clear();
        }
    }
    return world_;
}

} // namespace Obsidian
