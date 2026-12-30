// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Activate.h>
#include <Simulation/Collision.h>
#include <Simulation/Mover.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace Simulation {
namespace {

constexpr double kEps = 1.0e-9;

[[nodiscard]] double yawRadians(double yaw)
{
    return yaw * (std::numbers::pi / 180.0);
}

[[nodiscard]] bool portalClosed(const World& world, const Segment& segment, const PlayerConfig& player)
{
    if (segmentSolid(segment)) {
        return true;
    }
    if (segment.frontSector < 0 ||
        static_cast<std::size_t>(segment.frontSector) >= world.sectors.size() ||
        segment.backSector < 0 ||
        static_cast<std::size_t>(segment.backSector) >= world.sectors.size()) {
        return true;
    }
    const Sector& front_ = world.sectors[static_cast<std::size_t>(segment.frontSector)];
    const Sector& back_ = world.sectors[static_cast<std::size_t>(segment.backSector)];
    const double opening_ =
        std::min(front_.ceilingHeight, back_.ceilingHeight) -
        std::max(front_.floorHeight, back_.floorHeight);
    return opening_ + 1.0e-6 < player.height;
}

[[nodiscard]] bool rayHitsSegment(Vec2 origin, Vec2 dir, double maxT, const Segment& segment,
                                  double& tHit)
{
    const double sx_ = segment.b.x - segment.a.x;
    const double sy_ = segment.b.y - segment.a.y;
    const double denom_ = dir.x * sy_ - dir.y * sx_;
    if (std::abs(denom_) < kEps) {
        return false;
    }
    const double qx_ = segment.a.x - origin.x;
    const double qy_ = segment.a.y - origin.y;
    const double tRay_ = (qx_ * sy_ - qy_ * sx_) / denom_;
    const double tSeg_ = (qx_ * dir.y - qy_ * dir.x) / denom_;
    if (tRay_ <= kEps || tRay_ > maxT + kEps || tSeg_ < -kEps || tSeg_ > 1.0 + kEps) {
        return false;
    }
    tHit = tRay_;
    return true;
}

[[nodiscard]] bool lineOfSightClear(const World& world, Vec2 origin, Vec2 target, int ignoreSegment,
                                    const PlayerConfig& player)
{
    const Vec2 delta_{target.x - origin.x, target.y - origin.y};
    const double dist_ = std::sqrt(delta_.x * delta_.x + delta_.y * delta_.y);
    if (dist_ <= kEps) {
        return true;
    }
    const Vec2 dir_{delta_.x / dist_, delta_.y / dist_};
    for (std::size_t i_ = 0; i_ < world.segments.size(); ++i_) {
        if (static_cast<int>(i_) == ignoreSegment) {
            continue;
        }
        double tHit_ = 0.0;
        if (!rayHitsSegment(origin, dir_, dist_ - 1.0e-4, world.segments[i_], tHit_)) {
            continue;
        }
        if (portalClosed(world, world.segments[i_], player)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool facingLine(const PlayerState& player, Vec2 closest, double coneDegrees)
{
    const double rad_ = yawRadians(player.yaw);
    const Vec2 forward_{std::cos(rad_), std::sin(rad_)};
    Vec2 to_{closest.x - player.x, closest.y - player.y};
    const double len_ = std::sqrt(to_.x * to_.x + to_.y * to_.y);
    if (len_ <= kEps) {
        return true;
    }
    to_.x /= len_;
    to_.y /= len_;
    const double dot_ = forward_.x * to_.x + forward_.y * to_.y;
    if (coneDegrees <= 0.0) {
        return dot_ > 0.0;
    }
    const double minDot_ = std::cos(coneDegrees * (std::numbers::pi / 180.0));
    return dot_ + 1.0e-9 >= minDot_;
}

void collectTaggedSectors(const World& world, int tag, int fallback, std::vector<int>& sectors)
{
    sectors.clear();
    if (tag == 0) {
        if (fallback >= 0) {
            sectors.push_back(fallback);
        }
        return;
    }
    for (std::size_t i_ = 0; i_ < world.sectors.size(); ++i_) {
        if (world.sectors[i_].tag == tag) {
            sectors.push_back(static_cast<int>(i_));
        }
    }
}

[[nodiscard]] int triggerBackSector(const World& world, const Trigger& trigger)
{
    if (trigger.segment < 0 ||
        static_cast<std::size_t>(trigger.segment) >= world.segments.size()) {
        return -1;
    }
    const Segment& segment_ = world.segments[static_cast<std::size_t>(trigger.segment)];
    if (segment_.backSector >= 0) {
        return segment_.backSector;
    }
    return segment_.frontSector;
}

[[nodiscard]] double sideOf(Vec2 point, const Segment& segment)
{
    return (segment.b.x - segment.a.x) * (point.y - segment.a.y) -
           (segment.b.y - segment.a.y) * (point.x - segment.a.x);
}

[[nodiscard]] bool onLine(double side)
{
    return std::abs(side) <= 1.0e-9;
}

// Half-open crossing: a step that begins off the line fires when the centre
// lands on the line or passes through it. A step that begins on the line does
// not fire again, so landing and then backing off records the crossing once.
[[nodiscard]] bool crossedSegment(Vec2 previous, Vec2 current, const Segment& segment)
{
    const double s0_ = sideOf(previous, segment);
    const double s1_ = sideOf(current, segment);
    if (onLine(s0_)) {
        return false;
    }
    const bool landed_ = onLine(s1_);
    const bool passed_ = (s0_ > 0.0) != (s1_ > 0.0);
    if (!landed_ && !passed_) {
        return false;
    }
    const Vec2 d_{current.x - previous.x, current.y - previous.y};
    const double denom_ = (segment.b.x - segment.a.x) * d_.y - (segment.b.y - segment.a.y) * d_.x;
    if (std::abs(denom_) < kEps) {
        return false;
    }
    const double qx_ = previous.x - segment.a.x;
    const double qy_ = previous.y - segment.a.y;
    const double tSeg_ = (qx_ * d_.y - qy_ * d_.x) / denom_;
    return tSeg_ >= -1.0e-6 && tSeg_ <= 1.0 + 1.0e-6;
}

} // namespace

[[nodiscard]] bool aimRayHits(Vec2 origin, Vec2 forward, double reach, const Segment& segment,
                              double& distance, Vec2& hit)
{
    double tHit_ = 0.0;
    if (!rayHitsSegment(origin, forward, reach, segment, tHit_)) {
        return false;
    }
    distance = tHit_;
    hit = {origin.x + forward.x * tHit_, origin.y + forward.y * tHit_};
    return true;
}

void considerUseCandidate(int triggerIndex, int segmentIndex, double distance, int& bestTrigger,
                          double& bestDist, int& bestSegment)
{
    if (bestTrigger < 0 || distance < bestDist - 1.0e-9 ||
        (std::abs(distance - bestDist) <= 1.0e-9 && segmentIndex < bestSegment)) {
        bestTrigger = triggerIndex;
        bestDist = distance;
        bestSegment = segmentIndex;
    }
}

int findUseTarget(const World& world, const PlayerState& player, const SimulationConfig& config)
{
    int bestTrigger_ = -1;
    double bestDist_ = config.useReach + 1.0;
    int bestSegment_ = 0;
    const Vec2 origin_{player.x, player.y};
    const double rad_ = yawRadians(player.yaw);
    const Vec2 forward_{std::cos(rad_), std::sin(rad_)};

    // Prefer the aim ray. A wide door can be hit even when the closest point
    // lies outside the facing cone.
    for (std::size_t i_ = 0; i_ < world.triggers.size(); ++i_) {
        const Trigger& trigger_ = world.triggers[i_];
        if (trigger_.kind != TriggerKind::Use) {
            continue;
        }
        if (trigger_.repeat == RepeatMode::OneShot && trigger_.spent) {
            continue;
        }
        if (trigger_.segment < 0 ||
            static_cast<std::size_t>(trigger_.segment) >= world.segments.size()) {
            continue;
        }
        const Segment& segment_ = world.segments[static_cast<std::size_t>(trigger_.segment)];
        double distance_ = 0.0;
        Vec2 hit_{};
        if (!aimRayHits(origin_, forward_, config.useReach, segment_, distance_, hit_)) {
            continue;
        }
        if (!lineOfSightClear(world, origin_, hit_, trigger_.segment, config.player)) {
            continue;
        }
        considerUseCandidate(static_cast<int>(i_), trigger_.segment, distance_, bestTrigger_,
                             bestDist_, bestSegment_);
    }
    if (bestTrigger_ >= 0) {
        return bestTrigger_;
    }

    for (std::size_t i_ = 0; i_ < world.triggers.size(); ++i_) {
        const Trigger& trigger_ = world.triggers[i_];
        if (trigger_.kind != TriggerKind::Use) {
            continue;
        }
        if (trigger_.repeat == RepeatMode::OneShot && trigger_.spent) {
            continue;
        }
        if (trigger_.segment < 0 ||
            static_cast<std::size_t>(trigger_.segment) >= world.segments.size()) {
            continue;
        }
        const Segment& segment_ = world.segments[static_cast<std::size_t>(trigger_.segment)];
        const double dist_ = distancePointSegment(origin_, segment_);
        if (dist_ > config.useReach + 1.0e-6) {
            continue;
        }
        const Vec2 closest_ = closestPointOnSegment(origin_, segment_);
        if (!facingLine(player, closest_, config.useConeDegrees)) {
            continue;
        }
        if (!lineOfSightClear(world, origin_, closest_, trigger_.segment, config.player)) {
            continue;
        }
        considerUseCandidate(static_cast<int>(i_), trigger_.segment, dist_, bestTrigger_, bestDist_,
                             bestSegment_);
    }
    return bestTrigger_;
}

bool activateTrigger(World& world, int triggerIndex, const PlayerState& player,
                     const SimulationConfig& config, bool fromManualUse)
{
    (void)player;
    if (triggerIndex < 0 || static_cast<std::size_t>(triggerIndex) >= world.triggers.size()) {
        return false;
    }
    Trigger& trigger_ = world.triggers[static_cast<std::size_t>(triggerIndex)];
    if (trigger_.repeat == RepeatMode::OneShot && trigger_.spent) {
        return false;
    }
    if (trigger_.action.kind == ActionKind::None) {
        return false;
    }

    std::vector<int> sectors_;
    collectTaggedSectors(world, trigger_.action.tag, triggerBackSector(world, trigger_), sectors_);
    bool any_ = false;
    const bool manual_ =
        fromManualUse && trigger_.kind == TriggerKind::Use && trigger_.action.manual;
    for (const int sector_ : sectors_) {
        switch (trigger_.action.kind) {
        case ActionKind::DoorOpenWaitClose:
        case ActionKind::DoorOpenStay: {
            const int door_ = ensureDoor(world, sector_, trigger_.action);
            any_ = activateDoor(world, door_, manual_, config.retriggerCooldown) || any_;
            break;
        }
        case ActionKind::DoorClose: {
            Action open_ = trigger_.action;
            open_.kind = ActionKind::DoorOpenWaitClose;
            const int door_ = ensureDoor(world, sector_, open_);
            if (door_ >= 0) {
                Door& doorRef_ = world.doors[static_cast<std::size_t>(door_)];
                if (doorRef_.phase == DoorPhase::Closed || doorRef_.phase == DoorPhase::Closing) {
                    any_ = true;
                    break;
                }
                if (doorRef_.mover >= 0 &&
                    static_cast<std::size_t>(doorRef_.mover) < world.movers.size()) {
                    world.movers[static_cast<std::size_t>(doorRef_.mover)].active = false;
                    world.movers[static_cast<std::size_t>(doorRef_.mover)].state = MoverState::Idle;
                }
                SectorMover mover_;
                mover_.sector = doorRef_.sector;
                mover_.plane = MovePlane::Ceiling;
                mover_.targetHeight = doorRef_.closedHeight;
                mover_.speed = doorRef_.speed;
                mover_.obstruction = ObstructionPolicy::Reverse;
                doorRef_.mover = startMover(world, mover_);
                if (doorRef_.mover >= 0) {
                    doorRef_.phase = DoorPhase::Closing;
                    any_ = true;
                }
            }
            break;
        }
        case ActionKind::LiftLowerWaitRaise:
        case ActionKind::LiftRaise: {
            const int lift_ = ensureLift(world, sector_, trigger_.action);
            any_ = activateLift(world, lift_) || any_;
            break;
        }
        case ActionKind::None:
            break;
        }
    }
    if (any_ && trigger_.repeat == RepeatMode::OneShot) {
        trigger_.spent = true;
    }
    return any_;
}

void resolveUse(World& world, const PlayerState& player, const SimulationConfig& config)
{
    const int target_ = findUseTarget(world, player, config);
    if (target_ >= 0) {
        (void)activateTrigger(world, target_, player, config, true);
    }
}

void resolvePendingCrossings(World& world, const PlayerState& player,
                             const SimulationConfig& config)
{
    std::vector<int> pending_ = world.pendingCrossings;
    world.pendingCrossings.clear();
    std::sort(pending_.begin(), pending_.end());
    pending_.erase(std::unique(pending_.begin(), pending_.end()), pending_.end());
    for (const int segment_ : pending_) {
        for (std::size_t i_ = 0; i_ < world.triggers.size(); ++i_) {
            const Trigger& trigger_ = world.triggers[i_];
            if (trigger_.kind != TriggerKind::WalkOver || trigger_.segment != segment_) {
                continue;
            }
            (void)activateTrigger(world, static_cast<int>(i_), player, config, false);
        }
    }
}

void recordCrossings(World& world, Vec2 previous, Vec2 current)
{
    world.pendingCrossings.clear();
    for (const Trigger& trigger_ : world.triggers) {
        if (trigger_.kind != TriggerKind::WalkOver) {
            continue;
        }
        if (trigger_.segment < 0 ||
            static_cast<std::size_t>(trigger_.segment) >= world.segments.size()) {
            continue;
        }
        if (crossedSegment(previous, current,
                           world.segments[static_cast<std::size_t>(trigger_.segment)])) {
            world.pendingCrossings.push_back(trigger_.segment);
        }
    }
    std::sort(world.pendingCrossings.begin(), world.pendingCrossings.end());
}

} // namespace Simulation
