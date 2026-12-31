// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Projectile.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Simulation {
namespace {

constexpr double kParallelEps = 1.0e-12;

struct SegmentHit {
    int segment = -1;
    double t = 0.0;
};

[[nodiscard]] double contactBand(double contactTolerance)
{
    if (!(contactTolerance > 0.0) || !std::isfinite(contactTolerance)) {
        return 0.0;
    }
    return contactTolerance < 0.01 ? contactTolerance : 0.01;
}

[[nodiscard]] bool sectorInRange(const World& world, int sector)
{
    return sector >= 0 && static_cast<std::size_t>(sector) < world.sectors.size();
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

[[nodiscard]] bool projectileFitsOpening(const World& world, const Segment& segment, double z,
                                         double height)
{
    if (segment.blocking || segmentSolid(segment)) {
        return false;
    }
    if (!sectorInRange(world, segment.frontSector) || !sectorInRange(world, segment.backSector)) {
        return false;
    }
    const Sector& front_ = world.sectors[static_cast<std::size_t>(segment.frontSector)];
    const Sector& back_ = world.sectors[static_cast<std::size_t>(segment.backSector)];
    const double openBottom_ = std::max(front_.floorHeight, back_.floorHeight);
    const double openTop_ = std::min(front_.ceilingHeight, back_.ceilingHeight);
    if (openTop_ - openBottom_ <= kHitscanEpsilon) {
        return false;
    }
    return z + kHitscanEpsilon >= openBottom_ && z + height - kHitscanEpsilon <= openTop_;
}

[[nodiscard]] bool sectorBlocksProjectile(const World& world, int sector, double z, double height)
{
    if (!sectorInRange(world, sector)) {
        return true;
    }
    const Sector& plane_ = world.sectors[static_cast<std::size_t>(sector)];
    if (plane_.ceilingHeight - plane_.floorHeight <= kHitscanEpsilon) {
        return true;
    }
    return z + kHitscanEpsilon < plane_.floorHeight ||
           z + height - kHitscanEpsilon > plane_.ceilingHeight;
}

[[nodiscard]] bool hittableTarget(const HitscanBody& body, EntityId owner)
{
    if (body.id == owner) {
        return false;
    }
    return body.hittable;
}

[[nodiscard]] bool blockingBody(const HitscanBody& body, EntityId owner)
{
    if (body.id == owner) {
        return false;
    }
    return body.blocking;
}

// Sweep a circle against a segment. Returns the earliest t in [0, distance]
// where the circle first touches the segment. Tangent grazes inside the
// contact band are rejected.
[[nodiscard]] bool sweepCircleSegment(Vec2 origin, Vec2 dir, double distance, double radius,
                                      const Segment& segment, double contactTolerance, double& tHit)
{
    const double band_ = contactBand(contactTolerance);
    const double sx_ = segment.b.x - segment.a.x;
    const double sy_ = segment.b.y - segment.a.y;
    const double lenSq_ = sx_ * sx_ + sy_ * sy_;
    if (lenSq_ <= kParallelEps) {
        return false;
    }
    const double len_ = std::sqrt(lenSq_);
    const double nx_ = -sy_ / len_;
    const double ny_ = sx_ / len_;
    const double dist0_ = (origin.x - segment.a.x) * nx_ + (origin.y - segment.a.y) * ny_;
    const double denom_ = dir.x * nx_ + dir.y * ny_;

    double best_ = -1.0;
    auto consider_ = [&](double t) {
        if (t < -band_ || t > distance + kHitscanEpsilon) {
            return;
        }
        const double clamped_ = t < 0.0 ? 0.0 : t;
        if (best_ < 0.0 || clamped_ < best_) {
            best_ = clamped_;
        }
    };

    const double startDist_ = distancePointSegment(origin, segment);
    if (startDist_ <= radius + band_) {
        // Contact band, including exact tangency. Block only when the motion
        // points toward the wall. Parallel or away motion is allowed. A tiny
        // closing component still counts as toward, so a near-wall shot
        // cannot skip the rest of the sweep and tunnel.
        const Vec2 closest_ = closestPointOnSegment(origin, segment);
        const double awayX_ = origin.x - closest_.x;
        const double awayY_ = origin.y - closest_.y;
        const double awayLen_ = std::sqrt(awayX_ * awayX_ + awayY_ * awayY_);
        double closing_ = 1.0;
        if (awayLen_ > kParallelEps) {
            closing_ = -(dir.x * awayX_ + dir.y * awayY_) / awayLen_;
        }
        if (closing_ > 0.0) {
            consider_(0.0);
            tHit = best_;
            return true;
        }
        return false;
    }
    if (std::abs(denom_) > kParallelEps) {
        const double tPos_ = (radius - dist0_) / denom_;
        const double tNeg_ = (-radius - dist0_) / denom_;
        auto onSegment_ = [&](double t) {
            if (t < -band_ || t > distance + kHitscanEpsilon) {
                return;
            }
            const double sample_ = t < 0.0 ? 0.0 : t;
            const double hitX_ = origin.x + dir.x * sample_;
            const double hitY_ = origin.y + dir.y * sample_;
            const double along_ =
                ((hitX_ - segment.a.x) * sx_ + (hitY_ - segment.a.y) * sy_) / lenSq_;
            if (along_ < -kHitscanEpsilon || along_ > 1.0 + kHitscanEpsilon) {
                return;
            }
            consider_(t);
        };
        onSegment_(tPos_);
        onSegment_(tNeg_);
    }

    auto sweepEndpoint_ = [&](Vec2 centre) {
        const double ox_ = origin.x - centre.x;
        const double oy_ = origin.y - centre.y;
        const double a_ = dir.x * dir.x + dir.y * dir.y;
        const double b_ = 2.0 * (ox_ * dir.x + oy_ * dir.y);
        const double c_ = ox_ * ox_ + oy_ * oy_ - radius * radius;
        const double disc_ = b_ * b_ - 4.0 * a_ * c_;
        const double graze_ = 4.0 * a_ * (2.0 * radius * band_ + band_ * band_);
        if (disc_ <= graze_) {
            return;
        }
        consider_((-b_ - std::sqrt(disc_)) / (2.0 * a_));
    };
    sweepEndpoint_(segment.a);
    sweepEndpoint_(segment.b);
    if (best_ < 0.0) {
        return false;
    }
    tHit = best_;
    return true;
}

[[nodiscard]] bool sweepCircleCylinder(Vec2 origin, Vec2 dir, double distance, double radius,
                                       const Transform& transform, const Collider& collider,
                                       double originZ, double height, double contactTolerance,
                                       double& tHit)
{
    const double combined_ = radius + collider.radius;
    const double ox_ = origin.x - transform.x;
    const double oy_ = origin.y - transform.y;
    const double a_ = dir.x * dir.x + dir.y * dir.y;
    const double distSq_ = ox_ * ox_ + oy_ * oy_;
    const double radiusSq_ = combined_ * combined_;
    const double band_ = contactBand(contactTolerance);
    double t_ = 0.0;
    const double dist_ = std::sqrt(distSq_);
    if (dist_ <= combined_ + band_) {
        // Same directional rule as walls, including exact tangency: block
        // only when the motion points toward the cylinder center. A
        // projectile at the exact center has no outward direction, so an
        // overlapping vertical range is an immediate hit.
        const double outward_ = ox_ * dir.x + oy_ * dir.y;
        if (dist_ <= kParallelEps || outward_ < 0.0) {
            t_ = 0.0;
        } else {
            return false;
        }
    } else if (a_ <= kParallelEps) {
        return false;
    } else {
        const double b_ = 2.0 * (ox_ * dir.x + oy_ * dir.y);
        const double c_ = distSq_ - radiusSq_;
        const double disc_ = b_ * b_ - 4.0 * a_ * c_;
        const double grazeDisc_ = 4.0 * a_ * (2.0 * combined_ * band_ + band_ * band_);
        if (disc_ <= grazeDisc_) {
            return false;
        }
        t_ = (-b_ - std::sqrt(disc_)) / (2.0 * a_);
        if (t_ < 0.0 || t_ > distance + kHitscanEpsilon) {
            return false;
        }
    }
    const double bottom_ = transform.z;
    const double top_ = transform.z + collider.height;
    if (originZ + height + kHitscanEpsilon < bottom_ || originZ - kHitscanEpsilon > top_) {
        return false;
    }
    tHit = t_;
    return true;
}

[[nodiscard]] bool betterHit(double t, bool wall, EntityId id, const ProjectileHit& best)
{
    if (best.kind == ProjectileHitKind::None) {
        return true;
    }
    if (t < best.t - kHitscanEpsilon) {
        return true;
    }
    if (t > best.t + kHitscanEpsilon) {
        return false;
    }
    if (wall && best.kind != ProjectileHitKind::Wall) {
        return true;
    }
    if (!wall && best.kind == ProjectileHitKind::Wall) {
        return false;
    }
    if (!wall && best.kind == ProjectileHitKind::Entity) {
        return id < best.target;
    }
    return false;
}

} // namespace

ProjectileHit sweepProjectile(const World& world, std::span<const HitscanBody> bodies,
                              const ProjectileSweepQuery& query)
{
    ProjectileHit result_;
    if (!std::isfinite(query.originX) || !std::isfinite(query.originY) ||
        !std::isfinite(query.originZ) || !std::isfinite(query.dirX) || !std::isfinite(query.dirY) ||
        !std::isfinite(query.distance) || !std::isfinite(query.radius) ||
        !std::isfinite(query.height) || query.distance < 0.0 || query.radius <= 0.0 ||
        query.height <= 0.0) {
        return result_;
    }
    const double dirLen_ = std::sqrt(query.dirX * query.dirX + query.dirY * query.dirY);
    if (dirLen_ <= kParallelEps) {
        return result_;
    }
    const Vec2 origin_{query.originX, query.originY};
    const Vec2 dir_{query.dirX / dirLen_, query.dirY / dirLen_};
    const double distance_ = query.distance;

    int sector_ = -1;
    if (const auto found_ = findSector(world, query.originX, query.originY)) {
        sector_ = *found_;
    }
    if (sectorBlocksProjectile(world, sector_, query.originZ, query.height)) {
        result_.kind = ProjectileHitKind::Wall;
        result_.t = 0.0;
        result_.x = query.originX;
        result_.y = query.originY;
        result_.z = query.originZ;
        return result_;
    }

    std::vector<SegmentHit> crossings_;
    crossings_.reserve(world.segments.size());
    for (std::size_t i_ = 0; i_ < world.segments.size(); ++i_) {
        double tHit_ = -1.0;
        if (sweepCircleSegment(origin_, dir_, distance_, query.radius, world.segments[i_],
                               query.contactTolerance, tHit_)) {
            crossings_.push_back(SegmentHit{static_cast<int>(i_), tHit_});
        }
    }
    std::sort(crossings_.begin(), crossings_.end(), [](const SegmentHit& a, const SegmentHit& b) {
        if (std::abs(a.t - b.t) > kHitscanEpsilon) {
            return a.t < b.t;
        }
        return a.segment < b.segment;
    });

    for (const SegmentHit& crossing_ : crossings_) {
        const Segment& segment_ = world.segments[static_cast<std::size_t>(crossing_.segment)];
        const bool fits_ = projectileFitsOpening(world, segment_, query.originZ, query.height);
        if (!fits_) {
            if (betterHit(crossing_.t, true, {}, result_)) {
                result_.kind = ProjectileHitKind::Wall;
                result_.target = {};
                result_.segment = crossing_.segment;
                result_.t = crossing_.t;
                result_.x = query.originX + dir_.x * crossing_.t;
                result_.y = query.originY + dir_.y * crossing_.t;
                result_.z = query.originZ;
            }
            break;
        }
        const int next_ = otherSector(segment_, sector_);
        if (next_ >= 0) {
            sector_ = next_;
            if (sectorBlocksProjectile(world, sector_, query.originZ, query.height)) {
                if (betterHit(crossing_.t, true, {}, result_)) {
                    result_.kind = ProjectileHitKind::Wall;
                    result_.target = {};
                    result_.segment = crossing_.segment;
                    result_.t = crossing_.t;
                    result_.x = query.originX + dir_.x * crossing_.t;
                    result_.y = query.originY + dir_.y * crossing_.t;
                    result_.z = query.originZ;
                }
                break;
            }
        }
    }

    const double endX_ = query.originX + dir_.x * distance_;
    const double endY_ = query.originY + dir_.y * distance_;
    int endSector_ = sector_;
    if (const auto found_ = findSector(world, endX_, endY_)) {
        endSector_ = *found_;
    }
    if (result_.kind == ProjectileHitKind::None &&
        sectorBlocksProjectile(world, endSector_, query.originZ, query.height)) {
        result_.kind = ProjectileHitKind::Wall;
        result_.t = distance_;
        result_.x = endX_;
        result_.y = endY_;
        result_.z = query.originZ;
    }

    for (const HitscanBody& body_ : bodies) {
        if (!hittableTarget(body_, query.owner) && !blockingBody(body_, query.owner)) {
            continue;
        }
        double tHit_ = 0.0;
        if (!sweepCircleCylinder(origin_, dir_, distance_, query.radius, body_.transform,
                                 body_.collider, query.originZ, query.height,
                                 query.contactTolerance, tHit_)) {
            continue;
        }
        if (result_.kind == ProjectileHitKind::Wall && tHit_ >= result_.t - kHitscanEpsilon) {
            continue;
        }
        if (betterHit(tHit_, false, body_.id, result_)) {
            result_.kind = body_.hittable ? ProjectileHitKind::Entity : ProjectileHitKind::Wall;
            result_.target = body_.id;
            result_.segment = -1;
            result_.t = tHit_;
            result_.x = query.originX + dir_.x * tHit_;
            result_.y = query.originY + dir_.y * tHit_;
            result_.z = query.originZ;
        }
    }
    return result_;
}

ProjectileHit sweepProjectile(const World& world, const EntityRegistry& registry,
                              const ProjectileSweepQuery& query)
{
    std::vector<HitscanBody> bodies_;
    collectHitscanBodies(registry, bodies_);
    return sweepProjectile(world, bodies_, query);
}

bool projectileClearShot(const World& world, std::span<const HitscanBody> bodies,
                         const ProjectileSweepQuery& query, EntityId target)
{
    const ProjectileHit hit_ = sweepProjectile(world, bodies, query);
    return hit_.kind == ProjectileHitKind::Entity && hit_.target == target;
}

} // namespace Simulation
