// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Hitscan.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace Simulation {
namespace {

constexpr double kParallelEps = 1.0e-12;

struct SegmentHit {
    int segment = -1;
    double t = 0.0;
};

[[nodiscard]] double yawRadians(double yaw)
{
    return yaw * (std::numbers::pi / 180.0);
}

[[nodiscard]] bool rayHitsSegment(Vec2 origin, Vec2 dir, double maxT, const Segment& segment,
                                  double& tHit)
{
    const double sx_ = segment.b.x - segment.a.x;
    const double sy_ = segment.b.y - segment.a.y;
    const double denom_ = dir.x * sy_ - dir.y * sx_;
    if (std::abs(denom_) < kParallelEps) {
        return false;
    }
    const double qx_ = segment.a.x - origin.x;
    const double qy_ = segment.a.y - origin.y;
    const double tRay_ = (qx_ * sy_ - qy_ * sx_) / denom_;
    const double tSeg_ = (qx_ * dir.y - qy_ * dir.x) / denom_;
    if (tRay_ <= kHitscanEpsilon || tRay_ > maxT + kHitscanEpsilon || tSeg_ < -kHitscanEpsilon ||
        tSeg_ > 1.0 + kHitscanEpsilon) {
        return false;
    }
    tHit = tRay_;
    return true;
}

[[nodiscard]] bool sectorInRange(const World& world, int sector)
{
    return sector >= 0 && static_cast<std::size_t>(sector) < world.sectors.size();
}

[[nodiscard]] bool portalBlocksRay(const World& world, const Segment& segment, double z)
{
    if (segment.blocking || segmentSolid(segment)) {
        return true;
    }
    if (!sectorInRange(world, segment.frontSector) || !sectorInRange(world, segment.backSector)) {
        return true;
    }
    const Sector& front_ = world.sectors[static_cast<std::size_t>(segment.frontSector)];
    const Sector& back_ = world.sectors[static_cast<std::size_t>(segment.backSector)];
    const double openBottom_ = std::max(front_.floorHeight, back_.floorHeight);
    const double openTop_ = std::min(front_.ceilingHeight, back_.ceilingHeight);
    if (openTop_ - openBottom_ <= kHitscanEpsilon) {
        return true;
    }
    return z < openBottom_ - kHitscanEpsilon || z > openTop_ + kHitscanEpsilon;
}

[[nodiscard]] int otherSector(const Segment& segment, int current)
{
    if (segment.frontSector == current) {
        return segment.backSector;
    }
    if (segment.backSector == current) {
        return segment.frontSector;
    }
    return segment.backSector >= 0 ? segment.backSector : segment.frontSector;
}

[[nodiscard]] bool hittableTarget(const EntityRegistry& registry, EntityId id, EntityId shooter)
{
    if (id == shooter) {
        return false;
    }
    const Health* health_ = registry.health(id);
    const Collider* collider_ = registry.collider(id);
    if (health_ == nullptr || collider_ == nullptr) {
        return false;
    }
    if (!health_->alive) {
        return false;
    }
    if (!collider_->solid || collider_->overlap) {
        return false;
    }
    if (registry.trigger(id) != nullptr) {
        return false;
    }
    return true;
}

[[nodiscard]] bool blockingBody(const EntityRegistry& registry, EntityId id, EntityId shooter)
{
    if (id == shooter) {
        return false;
    }
    const Collider* collider_ = registry.collider(id);
    if (collider_ == nullptr || !collider_->solid || collider_->overlap) {
        return false;
    }
    if (registry.trigger(id) != nullptr) {
        return false;
    }
    if (const Health* health_ = registry.health(id); health_ != nullptr && !health_->alive) {
        return false;
    }
    return true;
}

[[nodiscard]] bool rayHitsCylinder(Vec2 origin, Vec2 dir, double range, const Transform& transform,
                                   const Collider& collider, double originZ, double& tHit)
{
    const double ox_ = origin.x - transform.x;
    const double oy_ = origin.y - transform.y;
    const double a_ = dir.x * dir.x + dir.y * dir.y;
    const double c_ = ox_ * ox_ + oy_ * oy_ - collider.radius * collider.radius;
    double t_ = 0.0;
    if (c_ <= 0.0) {
        t_ = 0.0;
    } else if (a_ <= kParallelEps) {
        return false;
    } else {
        const double b_ = 2.0 * (ox_ * dir.x + oy_ * dir.y);
        const double disc_ = b_ * b_ - 4.0 * a_ * c_;
        if (disc_ < 0.0) {
            return false;
        }
        t_ = (-b_ - std::sqrt(disc_)) / (2.0 * a_);
        if (t_ < 0.0 || t_ > range + kHitscanEpsilon) {
            return false;
        }
    }
    const double z_ = originZ;
    if (z_ < transform.z - kHitscanEpsilon || z_ > transform.z + collider.height + kHitscanEpsilon) {
        return false;
    }
    tHit = t_;
    return true;
}

[[nodiscard]] bool betterEntity(double t, EntityId id, double bestT, EntityId bestId, bool haveBest)
{
    if (!haveBest) {
        return true;
    }
    if (t < bestT - kHitscanEpsilon) {
        return true;
    }
    if (t > bestT + kHitscanEpsilon) {
        return false;
    }
    return id < bestId;
}

} // namespace

HitscanHit traceHitscan(const World& world, const EntityRegistry& registry, const HitscanQuery& query)
{
    HitscanHit result_;
    if (!std::isfinite(query.originX) || !std::isfinite(query.originY) ||
        !std::isfinite(query.originZ) || !std::isfinite(query.yaw) || !std::isfinite(query.range) ||
        query.range <= 0.0) {
        return result_;
    }

    const double rad_ = yawRadians(query.yaw);
    const Vec2 origin_{query.originX, query.originY};
    const Vec2 dir_{std::cos(rad_), std::sin(rad_)};
    const double range_ = query.range;

    std::vector<SegmentHit> crossings_;
    crossings_.reserve(world.segments.size());
    for (std::size_t i_ = 0; i_ < world.segments.size(); ++i_) {
        double tHit_ = 0.0;
        if (rayHitsSegment(origin_, dir_, range_, world.segments[i_], tHit_)) {
            crossings_.push_back(SegmentHit{static_cast<int>(i_), tHit_});
        }
    }
    std::sort(crossings_.begin(), crossings_.end(), [](const SegmentHit& a, const SegmentHit& b) {
        if (std::abs(a.t - b.t) > kHitscanEpsilon) {
            return a.t < b.t;
        }
        return a.segment < b.segment;
    });

    int sector_ = -1;
    if (const auto found_ = findSector(world, query.originX, query.originY)) {
        sector_ = *found_;
    }

    double wallT_ = range_;
    int wallSegment_ = -1;
    bool blocked_ = false;
    for (const SegmentHit& crossing_ : crossings_) {
        const Segment& segment_ = world.segments[static_cast<std::size_t>(crossing_.segment)];
        if (portalBlocksRay(world, segment_, query.originZ)) {
            wallT_ = crossing_.t;
            wallSegment_ = crossing_.segment;
            blocked_ = true;
            break;
        }
        const int next_ = otherSector(segment_, sector_);
        if (next_ >= 0) {
            sector_ = next_;
        }
    }

    bool haveEntity_ = false;
    double entityT_ = range_;
    EntityId entityId_{};
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        const bool target_ = hittableTarget(registry, id_, query.shooter);
        const bool blocker_ = blockingBody(registry, id_, query.shooter);
        if (!target_ && !blocker_) {
            continue;
        }
        const Transform* transform_ = registry.transform(id_);
        const Collider* collider_ = registry.collider(id_);
        if (transform_ == nullptr || collider_ == nullptr) {
            continue;
        }
        double tHit_ = 0.0;
        if (!rayHitsCylinder(origin_, dir_, range_, *transform_, *collider_, query.originZ, tHit_)) {
            continue;
        }
        if (tHit_ > wallT_ + kHitscanEpsilon) {
            continue;
        }
        if (betterEntity(tHit_, id_, entityT_, entityId_, haveEntity_)) {
            haveEntity_ = true;
            entityT_ = tHit_;
            entityId_ = id_;
        }
    }

    const double endT_ = haveEntity_ ? entityT_ : wallT_;
    result_.t = endT_;
    result_.x = query.originX + dir_.x * endT_;
    result_.y = query.originY + dir_.y * endT_;
    result_.z = query.originZ;
    if (haveEntity_ && hittableTarget(registry, entityId_, query.shooter) &&
        entityT_ <= wallT_ + kHitscanEpsilon) {
        result_.hit = true;
        result_.target = entityId_;
        result_.blocked = false;
        return result_;
    }
    if (haveEntity_ || blocked_) {
        result_.blocked = true;
        result_.segment = haveEntity_ ? -1 : wallSegment_;
        if (haveEntity_) {
            result_.target = entityId_;
        }
    }
    return result_;
}

} // namespace Simulation
