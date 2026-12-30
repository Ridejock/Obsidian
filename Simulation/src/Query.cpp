// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Query.h>

#include <cmath>

namespace Simulation {
namespace {

constexpr double kEps = 1.0e-12;

} // namespace

bool cylindersOverlapXY(double ax, double ay, double ar, double bx, double by, double br)
{
    if (!std::isfinite(ax) || !std::isfinite(ay) || !std::isfinite(ar) || !std::isfinite(bx) ||
        !std::isfinite(by) || !std::isfinite(br) || ar < 0.0 || br < 0.0) {
        return false;
    }
    const double dx_ = ax - bx;
    const double dy_ = ay - by;
    const double limit_ = ar + br;
    return dx_ * dx_ + dy_ * dy_ < limit_ * limit_;
}

bool intervalsOverlapZ(double az, double ah, double bz, double bh)
{
    if (!std::isfinite(az) || !std::isfinite(ah) || !std::isfinite(bz) || !std::isfinite(bh)) {
        return false;
    }
    return az + ah > bz && bz + bh > az;
}

bool entitiesOverlap(const Transform& a, const Collider& ac, const Transform& b, const Collider& bc)
{
    return cylindersOverlapXY(a.x, a.y, ac.radius, b.x, b.y, bc.radius) &&
           intervalsOverlapZ(a.z, ac.height, b.z, bc.height);
}

void queryRadius(const EntityRegistry& registry, double x, double y, double radius,
                 std::vector<RadiusHit>& out)
{
    out.clear();
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(radius) || radius < 0.0) {
        return;
    }
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        const Transform* transform_ = registry.transform(id_);
        if (transform_ == nullptr) {
            continue;
        }
        const double dx_ = transform_->x - x;
        const double dy_ = transform_->y - y;
        const double dist_ = std::sqrt(dx_ * dx_ + dy_ * dy_);
        if (dist_ <= radius) {
            out.push_back(RadiusHit{id_, dist_});
        }
    }
}

void queryOverlap(const EntityRegistry& registry, const Transform& transform, const Collider& collider,
                  EntityId ignore, std::vector<EntityId>& out)
{
    out.clear();
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (id_ == ignore) {
            continue;
        }
        const Transform* otherT_ = registry.transform(id_);
        const Collider* otherC_ = registry.collider(id_);
        if (otherT_ == nullptr || otherC_ == nullptr) {
            continue;
        }
        if (entitiesOverlap(transform, collider, *otherT_, *otherC_)) {
            out.push_back(id_);
        }
    }
}

std::optional<EntityId> queryNearest(const EntityRegistry& registry, double x, double y,
                                     double maxDistance, EntityId ignore)
{
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(maxDistance) || maxDistance < 0.0) {
        return std::nullopt;
    }
    std::optional<EntityId> best_;
    double bestDist_ = maxDistance;
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (id_ == ignore) {
            continue;
        }
        const Transform* transform_ = registry.transform(id_);
        if (transform_ == nullptr) {
            continue;
        }
        const double dx_ = transform_->x - x;
        const double dy_ = transform_->y - y;
        const double dist_ = std::sqrt(dx_ * dx_ + dy_ * dy_);
        if (dist_ < bestDist_ - kEps ||
            (std::abs(dist_ - bestDist_) <= kEps && (!best_ || id_.index < best_->index))) {
            if (dist_ <= maxDistance) {
                bestDist_ = dist_;
                best_ = id_;
            }
        }
    }
    return best_;
}

RayHit queryRay(const EntityRegistry& registry, Vec2 origin, Vec2 delta, EntityId ignore)
{
    RayHit best_;
    best_.t = 1.0;
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(delta.x) ||
        !std::isfinite(delta.y)) {
        return best_;
    }
    const double a_ = delta.x * delta.x + delta.y * delta.y;
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (id_ == ignore) {
            continue;
        }
        const Transform* transform_ = registry.transform(id_);
        const Collider* collider_ = registry.collider(id_);
        if (transform_ == nullptr || collider_ == nullptr) {
            continue;
        }
        const double ox_ = origin.x - transform_->x;
        const double oy_ = origin.y - transform_->y;
        const double c_ = ox_ * ox_ + oy_ * oy_ - collider_->radius * collider_->radius;
        double t_ = 0.0;
        if (c_ <= 0.0) {
            t_ = 0.0;
        } else if (a_ <= kEps) {
            continue;
        } else {
            const double b_ = 2.0 * (ox_ * delta.x + oy_ * delta.y);
            const double disc_ = b_ * b_ - 4.0 * a_ * c_;
            if (disc_ < 0.0) {
                continue;
            }
            t_ = (-b_ - std::sqrt(disc_)) / (2.0 * a_);
            if (t_ < 0.0 || t_ > 1.0) {
                continue;
            }
        }
        if (!best_.hit || t_ < best_.t - kEps ||
            (std::abs(t_ - best_.t) <= kEps && id_.index < best_.id.index)) {
            best_.hit = true;
            best_.id = id_;
            best_.t = t_;
            best_.point = {origin.x + delta.x * t_, origin.y + delta.y * t_};
        }
    }
    return best_;
}

} // namespace Simulation
