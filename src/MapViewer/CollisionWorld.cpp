// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "CollisionWorld.h"

#include <Map/Bsp.h>
#include <Map/Types.h>

#include <iostream>
#include <unordered_set>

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
        out_.tag = static_cast<int>(sector_.tag);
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
    attachMapActions(level, world_);
    return world_;
}

namespace {

constexpr double kDoorSpeed = 70.0;
constexpr double kFastDoorSpeed = 140.0;
constexpr double kLiftSpeed = 70.0;
constexpr double kFastLiftSpeed = 140.0;
constexpr double kDoorWait = 150.0 / 35.0;
constexpr double kLiftWait = 105.0 / 35.0;

struct SpecialMap {
    Simulation::TriggerKind kind = Simulation::TriggerKind::Use;
    Simulation::RepeatMode repeat = Simulation::RepeatMode::Repeatable;
    Simulation::ActionKind action = Simulation::ActionKind::None;
    double speed = kDoorSpeed;
    double wait = kDoorWait;
    bool stayOpen = false;
    bool manual = false;
};

[[nodiscard]] bool translateSpecial(std::uint16_t special, SpecialMap& out)
{
    switch (special) {
    case 1:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorOpenWaitClose, kDoorSpeed, kDoorWait, false, true};
        return true;
    case 31:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorOpenStay, kDoorSpeed, kDoorWait, true, true};
        return true;
    case 117:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorOpenWaitClose, kFastDoorSpeed, kDoorWait, false, true};
        return true;
    case 118:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorOpenStay, kFastDoorSpeed, kDoorWait, true, true};
        return true;
    case 63:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorOpenWaitClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 61:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorOpenStay, kDoorSpeed, kDoorWait, true, false};
        return true;
    case 29:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorOpenWaitClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 103:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorOpenStay, kDoorSpeed, kDoorWait, true, false};
        return true;
    case 86:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorOpenStay, kDoorSpeed, kDoorWait, true, false};
        return true;
    case 90:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorOpenWaitClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 4:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorOpenWaitClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 2:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorOpenStay, kDoorSpeed, kDoorWait, true, false};
        return true;
    case 3:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 42:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 50:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::DoorClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 75:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::DoorClose, kDoorSpeed, kDoorWait, false, false};
        return true;
    case 62:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::LiftLowerWaitRaise, kLiftSpeed, kLiftWait, false, false};
        return true;
    case 21:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::LiftLowerWaitRaise, kLiftSpeed, kLiftWait, false, false};
        return true;
    case 88:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::LiftLowerWaitRaise, kLiftSpeed, kLiftWait, false, false};
        return true;
    case 10:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::LiftLowerWaitRaise, kLiftSpeed, kLiftWait, false, false};
        return true;
    case 123:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::LiftLowerWaitRaise, kFastLiftSpeed, kLiftWait, false, false};
        return true;
    case 122:
        out = {Simulation::TriggerKind::Use, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::LiftLowerWaitRaise, kFastLiftSpeed, kLiftWait, false, false};
        return true;
    case 120:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::Repeatable,
               Simulation::ActionKind::LiftLowerWaitRaise, kFastLiftSpeed, kLiftWait, false, false};
        return true;
    case 121:
        out = {Simulation::TriggerKind::WalkOver, Simulation::RepeatMode::OneShot,
               Simulation::ActionKind::LiftLowerWaitRaise, kFastLiftSpeed, kLiftWait, false, false};
        return true;
    default:
        return false;
    }
}

[[nodiscard]] bool keyedDoor(std::uint16_t special)
{
    return special == 26 || special == 27 || special == 28 || special == 32 || special == 33 ||
           special == 34;
}

} // namespace

void attachMapActions(const Map::Level& level, Simulation::World& world)
{
    world.triggers.clear();
    std::unordered_set<std::uint16_t> logged_;
    std::size_t segment_ = 0;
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
        if (segment_ >= world.segments.size()) {
            break;
        }
        if (line_.special != 0) {
            SpecialMap mapped_;
            if (translateSpecial(line_.special, mapped_)) {
                Simulation::Trigger trigger_;
                trigger_.segment = static_cast<int>(segment_);
                trigger_.kind = mapped_.kind;
                trigger_.repeat = mapped_.repeat;
                trigger_.action.kind = mapped_.action;
                trigger_.action.tag = static_cast<int>(line_.tag);
                trigger_.action.speed = mapped_.speed;
                trigger_.action.waitSeconds = mapped_.wait;
                trigger_.action.stayOpen = mapped_.stayOpen;
                trigger_.action.manual = mapped_.manual;
                world.triggers.push_back(trigger_);
            } else if (logged_.insert(line_.special).second) {
                if (keyedDoor(line_.special)) {
                    std::cerr << "linedef special " << line_.special
                              << " is a keyed door and stays inert in M10\n";
                } else {
                    std::cerr << "ignoring unsupported linedef special " << line_.special << '\n';
                }
            }
        }
        ++segment_;
    }
}

LinedefSpecialMap mapLinedefSpecial(std::uint16_t special)
{
    LinedefSpecialMap mapped_;
    SpecialMap raw_;
    if (!translateSpecial(special, raw_)) {
        return mapped_;
    }
    mapped_.matched = true;
    mapped_.kind = raw_.kind;
    mapped_.repeat = raw_.repeat;
    mapped_.action = raw_.action;
    mapped_.stayOpen = raw_.stayOpen;
    mapped_.manual = raw_.manual;
    mapped_.speed = raw_.speed;
    return mapped_;
}

} // namespace Obsidian
