// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Hitscan.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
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

[[nodiscard]] double contactBand(double contactTolerance)
{
    if (!(contactTolerance > 0.0) || !std::isfinite(contactTolerance)) {
        return 0.0;
    }
    return contactTolerance < 0.01 ? contactTolerance : 0.01;
}

[[nodiscard]] double distancePointSegmentSq(Vec2 point, const Segment& segment)
{
    const double sx_ = segment.b.x - segment.a.x;
    const double sy_ = segment.b.y - segment.a.y;
    const double lenSq_ = sx_ * sx_ + sy_ * sy_;
    if (lenSq_ <= kParallelEps) {
        const double dx_ = point.x - segment.a.x;
        const double dy_ = point.y - segment.a.y;
        return dx_ * dx_ + dy_ * dy_;
    }
    double u_ = ((point.x - segment.a.x) * sx_ + (point.y - segment.a.y) * sy_) / lenSq_;
    if (u_ < 0.0) {
        u_ = 0.0;
    } else if (u_ > 1.0) {
        u_ = 1.0;
    }
    const double dx_ = point.x - (segment.a.x + sx_ * u_);
    const double dy_ = point.y - (segment.a.y + sy_ * u_);
    return dx_ * dx_ + dy_ * dy_;
}

[[nodiscard]] bool pointsIntoBlockingSide(const Segment& segment, Vec2 dir)
{
    // Classic front is the negative-cross side. The blocking side of a
    // one-sided or closed line is the back, where the cross product grows.
    const double sx_ = segment.b.x - segment.a.x;
    const double sy_ = segment.b.y - segment.a.y;
    const double crossDir_ = sx_ * dir.y - sy_ * dir.x;
    return crossDir_ > kParallelEps;
}

[[nodiscard]] bool rayHitsSegment(Vec2 origin, Vec2 dir, double maxT, const Segment& segment,
                                  double contactTolerance, double& tHit)
{
    const double band_ = contactBand(contactTolerance);
    const double sx_ = segment.b.x - segment.a.x;
    const double sy_ = segment.b.y - segment.a.y;
    const double denom_ = dir.x * sy_ - dir.y * sx_;
    const double distSq_ = distancePointSegmentSq(origin, segment);
    if (distSq_ <= band_ * band_) {
        // Origin is on, or numerically at, the line. Block or cross only when
        // the ray points into the blocking side. A shot fired away into free
        // space is not a t = 0 hit.
        if (!pointsIntoBlockingSide(segment, dir)) {
            return false;
        }
        tHit = 0.0;
        return true;
    }
    if (std::abs(denom_) < kParallelEps) {
        return false;
    }
    const double qx_ = segment.a.x - origin.x;
    const double qy_ = segment.a.y - origin.y;
    const double tRay_ = (qx_ * sy_ - qy_ * sx_) / denom_;
    const double tSeg_ = (qx_ * dir.y - qy_ * dir.x) / denom_;
    if (tRay_ < -band_ || tRay_ > maxT + kHitscanEpsilon || tSeg_ < -kHitscanEpsilon ||
        tSeg_ > 1.0 + kHitscanEpsilon) {
        return false;
    }
    if (tRay_ <= band_ && !pointsIntoBlockingSide(segment, dir)) {
        return false;
    }
    tHit = tRay_ < 0.0 ? 0.0 : tRay_;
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
                                   const Collider& collider, double originZ,
                                   double contactTolerance, double& tHit)
{
    const double ox_ = origin.x - transform.x;
    const double oy_ = origin.y - transform.y;
    const double a_ = dir.x * dir.x + dir.y * dir.y;
    const double distSq_ = ox_ * ox_ + oy_ * oy_;
    const double radiusSq_ = collider.radius * collider.radius;
    double t_ = 0.0;
    if (distSq_ < radiusSq_) {
        t_ = 0.0;
    } else if (a_ <= kParallelEps) {
        return false;
    } else {
        const double b_ = 2.0 * (ox_ * dir.x + oy_ * dir.y);
        const double c_ = distSq_ - radiusSq_;
        const double disc_ = b_ * b_ - 4.0 * a_ * c_;
        // Tangent contact is not overlap. Reject a graze using the solver's
        // named contactTolerance band, converted into discriminant units for
        // a unit aim ray: disc = 4 * (r^2 - d^2).
        const double band_ = contactBand(contactTolerance);
        const double grazeDisc_ = 4.0 * a_ * (2.0 * collider.radius * band_ + band_ * band_);
        if (disc_ <= grazeDisc_) {
            return false;
        }
        t_ = (-b_ - std::sqrt(disc_)) / (2.0 * a_);
        if (t_ < 0.0 || t_ > range + kHitscanEpsilon) {
            return false;
        }
    }
    const double z_ = originZ;
    if (z_ < transform.z - kHitscanEpsilon ||
        z_ > transform.z + collider.height + kHitscanEpsilon) {
        return false;
    }
    tHit = t_;
    return true;
}

[[nodiscard]] bool discSqInside(double distSq, double radiusSq)
{
    return distSq < radiusSq;
}

// XY entry/exit of a ray against a cylinder. Tangent grazes are rejected.
[[nodiscard]] bool rayCylinderInterval(Vec2 origin, Vec2 dir, double range,
                                       const Transform& transform, const Collider& collider,
                                       double contactTolerance, double& tEnter, double& tExit)
{
    const double ox_ = origin.x - transform.x;
    const double oy_ = origin.y - transform.y;
    const double a_ = dir.x * dir.x + dir.y * dir.y;
    const double distSq_ = ox_ * ox_ + oy_ * oy_;
    const double radiusSq_ = collider.radius * collider.radius;
    if (a_ <= kParallelEps) {
        return false;
    }
    const double b_ = 2.0 * (ox_ * dir.x + oy_ * dir.y);
    const double c_ = distSq_ - radiusSq_;
    const double band_ = contactBand(contactTolerance);
    const double grazeDisc_ = 4.0 * a_ * (2.0 * collider.radius * band_ + band_ * band_);
    const double disc_ = b_ * b_ - 4.0 * a_ * c_;
    if (discSqInside(distSq_, radiusSq_)) {
        tEnter = 0.0;
        const double sqrtDisc_ = disc_ > 0.0 ? std::sqrt(disc_) : 0.0;
        tExit = (-b_ + sqrtDisc_) / (2.0 * a_);
        if (tExit < 0.0) {
            return false;
        }
        if (tExit > range) {
            tExit = range;
        }
        return true;
    }
    if (disc_ <= grazeDisc_) {
        return false;
    }
    const double sqrtDisc_ = std::sqrt(disc_);
    tEnter = (-b_ - sqrtDisc_) / (2.0 * a_);
    tExit = (-b_ + sqrtDisc_) / (2.0 * a_);
    if (tExit < 0.0 || tEnter > range + kHitscanEpsilon) {
        return false;
    }
    if (tEnter < 0.0) {
        tEnter = 0.0;
    }
    if (tExit > range) {
        tExit = range;
    }
    return tEnter <= tExit + kHitscanEpsilon;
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

void collectHitscanBodies(const EntityRegistry& registry, std::vector<HitscanBody>& bodies)
{
    bodies.clear();
    bodies.reserve(registry.liveCount());
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        const Transform* transform_ = registry.transform(id_);
        const Collider* collider_ = registry.collider(id_);
        if (transform_ == nullptr || collider_ == nullptr) {
            continue;
        }
        HitscanBody body_;
        body_.id = id_;
        body_.transform = *transform_;
        body_.collider = *collider_;
        const bool projectile_ = registry.projectile(id_) != nullptr;
        body_.hittable = !projectile_ && hittableTarget(registry, id_, {});
        body_.blocking = !projectile_ && blockingBody(registry, id_, {});
        bodies.push_back(body_);
    }
}

HitscanHit traceHitscan(const World& world, std::span<const HitscanBody> bodies,
                        const HitscanQuery& query)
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
        if (rayHitsSegment(origin_, dir_, range_, world.segments[i_], query.contactTolerance,
                           tHit_)) {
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
    for (const HitscanBody& body_ : bodies) {
        const EntityId id_ = body_.id;
        if (id_ == query.shooter) {
            continue;
        }
        const bool target_ = body_.hittable;
        const bool blocker_ = body_.blocking;
        if (!target_ && !blocker_) {
            continue;
        }
        double tHit_ = 0.0;
        if (!rayHitsCylinder(origin_, dir_, range_, body_.transform, body_.collider, query.originZ,
                             query.contactTolerance, tHit_)) {
            continue;
        }
        // A wall or door at the same distance wins. The entity is hit only
        // when it is strictly closer than the blocking line.
        if (blocked_ && tHit_ >= wallT_ - kHitscanEpsilon) {
            continue;
        }
        if (!blocked_ && tHit_ > wallT_ + kHitscanEpsilon) {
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
    bool entityHittable_ = false;
    if (haveEntity_) {
        for (const HitscanBody& body_ : bodies) {
            if (body_.id == entityId_) {
                entityHittable_ = body_.hittable;
                break;
            }
        }
    }
    if (haveEntity_ && entityHittable_ && (!blocked_ || entityT_ < wallT_ - kHitscanEpsilon)) {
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

HitscanHit traceHitscan(const World& world, const EntityRegistry& registry,
                        const HitscanQuery& query)
{
    std::vector<HitscanBody> bodies_;
    collectHitscanBodies(registry, bodies_);
    return traceHitscan(world, bodies_, query);
}

[[nodiscard]] double wrapYawDelta(double degrees)
{
    double delta_ = degrees;
    while (delta_ > 180.0) {
        delta_ -= 360.0;
    }
    while (delta_ < -180.0) {
        delta_ += 360.0;
    }
    return delta_;
}

bool traceSight(const World& world, std::span<const HitscanBody> bodies, const SightQuery& query)
{
    if (!std::isfinite(query.originX) || !std::isfinite(query.originY) ||
        !std::isfinite(query.originZ) || !std::isfinite(query.targetX) ||
        !std::isfinite(query.targetY) || !std::isfinite(query.targetZ) ||
        !std::isfinite(query.range) || query.range <= 0.0) {
        return false;
    }
    const double dx_ = query.targetX - query.originX;
    const double dy_ = query.targetY - query.originY;
    const double dist_ = std::sqrt(dx_ * dx_ + dy_ * dy_);
    if (dist_ > query.range + kHitscanEpsilon) {
        return false;
    }
    if (dist_ <= kHitscanEpsilon) {
        return true;
    }
    const Vec2 origin_{query.originX, query.originY};
    const Vec2 dir_{dx_ / dist_, dy_ / dist_};

    std::vector<SegmentHit> crossings_;
    crossings_.reserve(world.segments.size());
    for (std::size_t i_ = 0; i_ < world.segments.size(); ++i_) {
        double tHit_ = 0.0;
        if (rayHitsSegment(origin_, dir_, dist_, world.segments[i_], query.contactTolerance,
                           tHit_)) {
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
    for (const SegmentHit& crossing_ : crossings_) {
        if (crossing_.t > dist_ + kHitscanEpsilon) {
            break;
        }
        const double z_ = query.originZ + (query.targetZ - query.originZ) * (crossing_.t / dist_);
        const Segment& segment_ = world.segments[static_cast<std::size_t>(crossing_.segment)];
        if (portalBlocksRay(world, segment_, z_)) {
            return false;
        }
        const int next_ = otherSector(segment_, sector_);
        if (next_ >= 0) {
            sector_ = next_;
        }
    }

    for (const HitscanBody& body_ : bodies) {
        if (body_.id == query.observer || body_.id == query.ignore) {
            continue;
        }
        if (!body_.blocking) {
            continue;
        }
        double tEnter_ = 0.0;
        double tExit_ = 0.0;
        // A sloped sight ray can enter above a cylinder and still pass
        // through its volume later. Test z overlap across the whole XY
        // interval, not only at the footprint entry.
        if (!rayCylinderInterval(origin_, dir_, dist_, body_.transform, body_.collider,
                                 query.contactTolerance, tEnter_, tExit_)) {
            continue;
        }
        const double zEnter_ = query.originZ + (query.targetZ - query.originZ) * (tEnter_ / dist_);
        const double zExit_ = query.originZ + (query.targetZ - query.originZ) * (tExit_ / dist_);
        const double zMin_ = std::min(zEnter_, zExit_);
        const double zMax_ = std::max(zEnter_, zExit_);
        const double bottom_ = body_.transform.z;
        const double top_ = body_.transform.z + body_.collider.height;
        if (zMax_ + kHitscanEpsilon < bottom_ || zMin_ - kHitscanEpsilon > top_) {
            continue;
        }
        if (tEnter_ < dist_ - kHitscanEpsilon) {
            return false;
        }
    }
    return true;
}

bool traceSight(const World& world, const EntityRegistry& registry, const SightQuery& query)
{
    std::vector<HitscanBody> bodies_;
    collectHitscanBodies(registry, bodies_);
    return traceSight(world, bodies_, query);
}

bool canSeeCylinder(const World& world, std::span<const HitscanBody> bodies, const SightQuery& eye,
                    const Transform& target, const Collider& body, double fovDegrees,
                    double observerYaw)
{
    if (!std::isfinite(fovDegrees) || fovDegrees <= 0.0) {
        return false;
    }
    const double dx_ = target.x - eye.originX;
    const double dy_ = target.y - eye.originY;
    const double dist_ = std::sqrt(dx_ * dx_ + dy_ * dy_);
    if (dist_ > eye.range + kHitscanEpsilon) {
        return false;
    }
    if (dist_ > kHitscanEpsilon) {
        const double targetYaw_ = std::atan2(dy_, dx_) * (180.0 / std::numbers::pi);
        const double delta_ = std::abs(wrapYawDelta(targetYaw_ - observerYaw));
        const double half_ = fovDegrees * 0.5;
        if (delta_ > half_ + 1.0e-9) {
            return false;
        }
    }
    const double samples_[] = {target.z + 1.0e-3, target.z + body.height * 0.5,
                               target.z + body.height - 1.0e-3};
    for (double sampleZ_ : samples_) {
        SightQuery query_ = eye;
        query_.targetX = target.x;
        query_.targetY = target.y;
        query_.targetZ = sampleZ_;
        if (traceSight(world, bodies, query_)) {
            return true;
        }
    }
    return false;
}

bool canSeeCylinder(const World& world, const EntityRegistry& registry, const SightQuery& eye,
                    const Transform& target, const Collider& body, double fovDegrees,
                    double observerYaw)
{
    std::vector<HitscanBody> bodies_;
    collectHitscanBodies(registry, bodies_);
    return canSeeCylinder(world, bodies_, eye, target, body, fovDegrees, observerYaw);
}

} // namespace Simulation
