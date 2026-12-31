// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Collision.h>

#include <Simulation/Query.h>
#include <Simulation/Registry.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Simulation {
namespace {

constexpr double kEps = 1.0e-12;
constexpr double kTimeEps = 1.0e-10;

[[nodiscard]] double dot(Vec2 a, Vec2 b)
{
    return a.x * b.x + a.y * b.y;
}

[[nodiscard]] double lengthSq(Vec2 v)
{
    return dot(v, v);
}

[[nodiscard]] double length(Vec2 v)
{
    return std::sqrt(lengthSq(v));
}

[[nodiscard]] Vec2 add(Vec2 a, Vec2 b)
{
    return {a.x + b.x, a.y + b.y};
}

[[nodiscard]] Vec2 sub(Vec2 a, Vec2 b)
{
    return {a.x - b.x, a.y - b.y};
}

[[nodiscard]] Vec2 mul(Vec2 v, double s)
{
    return {v.x * s, v.y * s};
}

[[nodiscard]] Vec2 normalizeOrZero(Vec2 v)
{
    const double len_ = length(v);
    if (len_ <= kEps) {
        return {};
    }
    return {v.x / len_, v.y / len_};
}

[[nodiscard]] bool betterHit(const SweepHit& candidate, const SweepHit& best)
{
    if (!candidate.hit) {
        return false;
    }
    if (!best.hit) {
        return true;
    }
    if (candidate.t < best.t - kTimeEps) {
        return true;
    }
    if (candidate.t > best.t + kTimeEps) {
        return false;
    }
    if (candidate.segment != best.segment) {
        return candidate.segment < best.segment;
    }
    return candidate.entity < best.entity;
}

void considerCircleHit(Vec2 origin, Vec2 delta, double radius, Vec2 centre, int segment,
                       SweepHit& best)
{
    const Vec2 oc_ = sub(origin, centre);
    const double a_ = lengthSq(delta);
    const double b_ = 2.0 * dot(oc_, delta);
    const double c_ = lengthSq(oc_) - radius * radius;

    if (c_ <= 0.0) {
        // Already touching or overlapping this cap. Count a hit only when the
        // motion drives further into the circle. A graze within a tiny
        // numerical band is not treated as penetration, so an exact 2r gap
        // stays passable.
        const double dist_ = length(oc_);
        if (dist_ >= radius - 1.0e-6 && dist_ > kEps) {
            const Vec2 n_ = mul(oc_, 1.0 / dist_);
            if (dot(delta, n_) >= -1.0e-6) {
                return;
            }
        }
        if (dot(delta, oc_) < -kEps) {
            SweepHit hit_;
            hit_.hit = true;
            hit_.t = 0.0;
            hit_.normal = normalizeOrZero(oc_);
            if (lengthSq(hit_.normal) <= kEps) {
                hit_.normal = {1.0, 0.0};
            }
            hit_.segment = segment;
            if (betterHit(hit_, best)) {
                best = hit_;
            }
        }
        return;
    }
    if (a_ <= kEps) {
        return;
    }
    const double disc_ = b_ * b_ - 4.0 * a_ * c_;
    if (disc_ < 0.0) {
        return;
    }
    const double sqrtDisc_ = std::sqrt(disc_);
    const double t_ = (-b_ - sqrtDisc_) / (2.0 * a_);
    if (t_ < -kTimeEps || t_ > 1.0 + kTimeEps) {
        return;
    }
    const double clampedT_ = t_ < 0.0 ? 0.0 : (t_ > 1.0 ? 1.0 : t_);
    const Vec2 at_ = add(origin, mul(delta, clampedT_));
    SweepHit hit_;
    hit_.hit = true;
    hit_.t = clampedT_;
    hit_.normal = normalizeOrZero(sub(at_, centre));
    if (lengthSq(hit_.normal) <= kEps) {
        return;
    }
    // Ignore a grazing or receding contact so an exact 2r gap stays passable.
    if (dot(delta, hit_.normal) >= -1.0e-6) {
        return;
    }
    hit_.segment = segment;
    if (betterHit(hit_, best)) {
        best = hit_;
    }
}

void considerLineHit(Vec2 origin, Vec2 delta, double radius, const Segment& segment, int index,
                     SweepHit& best)
{
    const Vec2 ab_ = sub(segment.b, segment.a);
    const double abLen_ = length(ab_);
    if (abLen_ <= kEps) {
        return;
    }
    const Vec2 tangent_{ab_.x / abLen_, ab_.y / abLen_};
    const Vec2 left_{-tangent_.y, tangent_.x};
    const double dist_ = dot(sub(origin, segment.a), left_);
    const double speed_ = dot(delta, left_);

    auto trySide_ = [&](double side) {
        if (std::abs(speed_) <= kEps) {
            return;
        }
        const double t_ = (side * radius - dist_) / speed_;
        if (t_ < -kTimeEps || t_ > 1.0 + kTimeEps) {
            return;
        }
        const double clampedT_ = t_ < 0.0 ? 0.0 : (t_ > 1.0 ? 1.0 : t_);
        const Vec2 at_ = add(origin, mul(delta, clampedT_));
        const double along_ = dot(sub(at_, segment.a), tangent_);
        if (along_ < -kEps || along_ > abLen_ + kEps) {
            return;
        }
        const Vec2 normal_ = mul(left_, side);
        if (dot(delta, normal_) >= -1.0e-6) {
            return;
        }
        SweepHit hit_;
        hit_.hit = true;
        hit_.t = clampedT_;
        hit_.normal = normal_;
        hit_.segment = index;
        if (betterHit(hit_, best)) {
            best = hit_;
        }
    };

    // Already overlapping the infinite strip: collide immediately if moving in.
    if (std::abs(dist_) < radius - 1.0e-6) {
        const double along_ = dot(sub(origin, segment.a), tangent_);
        if (along_ >= -kEps && along_ <= abLen_ + kEps) {
            const double side_ = dist_ >= 0.0 ? 1.0 : -1.0;
            const Vec2 normal_ = mul(left_, side_);
            if (dot(delta, normal_) < -kEps) {
                SweepHit hit_;
                hit_.hit = true;
                hit_.t = 0.0;
                hit_.normal = normal_;
                hit_.segment = index;
                if (betterHit(hit_, best)) {
                    best = hit_;
                }
            }
            return;
        }
    }

    trySide_(1.0);
    trySide_(-1.0);
}

[[nodiscard]] double collisionRadius(const SimulationConfig& config)
{
    // Fit and contact use the configured physical radius. Skin is only a
    // numerical tolerance and must not change what fits.
    return config.player.radius;
}

[[nodiscard]] double contactSlop(const SimulationConfig& config)
{
    if (!(config.contactTolerance > 0.0)) {
        return 0.0;
    }
    // Keep a bad caller from widening the contact band past the documented cap.
    return config.contactTolerance < 0.01 ? config.contactTolerance : 0.01;
}

[[nodiscard]] double cross(Vec2 a, Vec2 b)
{
    return a.x * b.y - a.y * b.x;
}

bool addPlane(Vec2* planes, int& count, int maxPlanes, Vec2 normal)
{
    const Vec2 n_ = normalizeOrZero(normal);
    if (lengthSq(n_) <= kEps) {
        return true;
    }
    for (int i_ = 0; i_ < count; ++i_) {
        if (dot(planes[i_], n_) > 0.999) {
            return true;
        }
    }
    if (count >= maxPlanes) {
        return false;
    }
    planes[count++] = n_;
    return true;
}

[[nodiscard]] Vec2 clipAgainstPlanes(Vec2 velocity, const Vec2* planes, int count)
{
    Vec2 clipped_ = velocity;
    for (int i_ = 0; i_ < count; ++i_) {
        const double into_ = dot(clipped_, planes[i_]);
        if (into_ < 0.0) {
            clipped_ = sub(clipped_, mul(planes[i_], into_));
        }
    }
    return clipped_;
}

[[nodiscard]] bool stillBlocked(Vec2 velocity, const Vec2* planes, int count)
{
    for (int i_ = 0; i_ < count; ++i_) {
        if (dot(velocity, planes[i_]) < -1.0e-9) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] Vec2 clipVelocity(Vec2 velocity, const Vec2* planes, int count)
{
    const Vec2 clipped_ = clipAgainstPlanes(velocity, planes, count);
    if (!stillBlocked(clipped_, planes, count) || count < 2) {
        return clipped_;
    }

    // Opposing contacts are a gap, not a corner. The two jamb normals point
    // at each other, so moving through the opening can reduce both distances
    // even when the gap is exactly passable. Project onto the gap axis
    // instead of stopping.
    for (int i_ = 0; i_ < count; ++i_) {
        for (int j_ = i_ + 1; j_ < count; ++j_) {
            if (dot(planes[i_], planes[j_]) > -0.98) {
                continue;
            }
            Vec2 axis_{-planes[i_].y, planes[i_].x};
            axis_ = normalizeOrZero(axis_);
            if (dot(axis_, velocity) < 0.0) {
                axis_ = mul(axis_, -1.0);
            }
            Vec2 projected_ = mul(axis_, dot(velocity, axis_));
            for (int k_ = 0; k_ < count; ++k_) {
                if (k_ == i_ || k_ == j_) {
                    continue;
                }
                const double into_ = dot(projected_, planes[k_]);
                if (into_ < 0.0) {
                    projected_ = sub(projected_, mul(planes[k_], into_));
                }
            }
            return projected_;
        }
    }

    // True concave corner: non-parallel contacts that are not a gap stop the
    // player. Parallel contacts keep the shared slide direction.
    for (int i_ = 0; i_ < count; ++i_) {
        for (int j_ = i_ + 1; j_ < count; ++j_) {
            if (std::abs(cross(planes[i_], planes[j_])) > 1.0e-6) {
                return {};
            }
        }
    }
    return clipped_;
}

[[nodiscard]] bool entityBlocks(const EntityRegistry& registry, EntityId id, EntityId ignore,
                                const PlayerState& player, double moverHeight)
{
    if (id == ignore) {
        return false;
    }
    const Collider* collider_ = registry.collider(id);
    const Transform* transform_ = registry.transform(id);
    if (collider_ == nullptr || transform_ == nullptr || !collider_->solid) {
        return false;
    }
    return intervalsOverlapZ(player.z, moverHeight, transform_->z, collider_->height);
}

void considerEntityHits(const EntityRegistry& registry, EntityId ignore, const PlayerState& player,
                        double moverHeight, Vec2 origin, Vec2 delta, double radius, SweepHit& best)
{
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (!entityBlocks(registry, id_, ignore, player, moverHeight)) {
            continue;
        }
        const Transform* transform_ = registry.transform(id_);
        const Collider* collider_ = registry.collider(id_);
        SweepHit hit_;
        considerCircleHit(origin, delta, radius + collider_->radius, {transform_->x, transform_->y},
                          -1, hit_);
        hit_.entity = static_cast<int>(index_);
        if (betterHit(hit_, best)) {
            best = hit_;
        }
    }
}

void gatherTouches(const World& world, const PlayerState& player, Vec2 position, Vec2 remaining,
                   const SimulationConfig& config, Vec2* planes, int& count, int maxPlanes,
                   const EntityRegistry* entities, EntityId ignore, double moverHeight)
{
    const double radius_ = collisionRadius(config);
    const double slop_ = contactSlop(config);
    for (const Segment& segment_ : world.segments) {
        if (!segmentBlocksPlayer(world, segment_, player, config.player)) {
            continue;
        }
        const Vec2 closest_ = closestPointOnSegment(position, segment_);
        const Vec2 away_ = sub(position, closest_);
        const double dist_ = length(away_);
        if (dist_ > radius_ + slop_) {
            continue;
        }
        Vec2 normal_ = normalizeOrZero(away_);
        if (lengthSq(normal_) <= kEps) {
            const Vec2 ab_ = sub(segment_.b, segment_.a);
            normal_ = normalizeOrZero({-ab_.y, ab_.x});
        }
        // Record the contact even when the remaining motion is tangent. An
        // exact gap needs both jamb normals, including the far one.
        (void)remaining;
        if (!addPlane(planes, count, maxPlanes, normal_)) {
            count = maxPlanes + 1;
            return;
        }
    }
    if (entities == nullptr) {
        return;
    }
    for (std::uint32_t index_ : entities->liveIndices()) {
        const EntityId id_ = entities->idAt(index_);
        if (!entityBlocks(*entities, id_, ignore, player, moverHeight)) {
            continue;
        }
        const Transform* transform_ = entities->transform(id_);
        const Collider* collider_ = entities->collider(id_);
        const Vec2 away_ = sub(position, {transform_->x, transform_->y});
        const double dist_ = length(away_);
        const double combined_ = radius_ + collider_->radius;
        if (dist_ > combined_ + slop_) {
            continue;
        }
        Vec2 normal_ = normalizeOrZero(away_);
        if (lengthSq(normal_) <= kEps) {
            normal_ = {1.0, 0.0};
        }
        if (!addPlane(planes, count, maxPlanes, normal_)) {
            count = maxPlanes + 1;
            return;
        }
    }
}

} // namespace

bool segmentBlocksPlayer(const World& world, const Segment& segment, const PlayerState& player,
                         const PlayerConfig& config)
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
    const double openingFloor_ = std::max(front_.floorHeight, back_.floorHeight);
    const double openingCeil_ = std::min(front_.ceilingHeight, back_.ceilingHeight);
    if (openingCeil_ - openingFloor_ < config.height) {
        return true;
    }
    if (player.z + config.height > openingCeil_ + 1.0e-6) {
        return true;
    }
    if (openingFloor_ - player.z > config.maxStepHeight + 1.0e-6) {
        return true;
    }
    return false;
}

SweepHit sweepCircleSegment(Vec2 origin, Vec2 delta, double radius, const Segment& segment)
{
    SweepHit best_;
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(delta.x) ||
        !std::isfinite(delta.y) || !std::isfinite(radius) || radius < 0.0) {
        return best_;
    }
    considerCircleHit(origin, delta, radius, segment.a, 0, best_);
    considerCircleHit(origin, delta, radius, segment.b, 0, best_);
    considerLineHit(origin, delta, radius, segment, 0, best_);
    return best_;
}

SweepHit sweepCircleCircle(Vec2 origin, Vec2 delta, double radius, Vec2 centre, double otherRadius)
{
    SweepHit best_;
    if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(delta.x) ||
        !std::isfinite(delta.y) || !std::isfinite(radius) || radius < 0.0 ||
        !std::isfinite(otherRadius) || otherRadius < 0.0) {
        return best_;
    }
    considerCircleHit(origin, delta, radius + otherRadius, centre, -1, best_);
    return best_;
}

SlideResult slideMove(const World& world, const PlayerState& player, Vec2 delta,
                      const SimulationConfig& config)
{
    return slideMove(world, player, delta, config, nullptr, {});
}

SlideResult slideMove(const World& world, const PlayerState& player, Vec2 delta,
                      const SimulationConfig& config, const EntityRegistry* entities, EntityId ignore)
{
    SlideResult result_;
    result_.position = {player.x, player.y};
    result_.remaining = delta;
    if (!std::isfinite(delta.x) || !std::isfinite(delta.y)) {
        result_.remaining = {};
        return result_;
    }

    const double radius_ = collisionRadius(config);
    const double moverHeight_ = config.player.height;
    const int maxIter_ = config.maxSlideIterations > 0 ? config.maxSlideIterations : 1;
    Vec2 remaining_ = delta;
    const int maxPlanes_ = config.maxContactPlanes > 0 ? config.maxContactPlanes : 1;
    std::vector<Vec2> planes_(static_cast<std::size_t>(maxPlanes_));

    for (int iter_ = 0; iter_ < maxIter_; ++iter_) {
        if (lengthSq(remaining_) <= kEps) {
            remaining_ = {};
            break;
        }
        SweepHit best_;
        for (std::size_t i_ = 0; i_ < world.segments.size(); ++i_) {
            const Segment& segment_ = world.segments[i_];
            if (!segmentBlocksPlayer(world, segment_, player, config.player)) {
                continue;
            }
            SweepHit hit_ = sweepCircleSegment(result_.position, remaining_, radius_, segment_);
            hit_.segment = static_cast<int>(i_);
            if (betterHit(hit_, best_)) {
                best_ = hit_;
            }
        }
        if (entities != nullptr) {
            considerEntityHits(*entities, ignore, player, moverHeight_, result_.position, remaining_,
                               radius_, best_);
        }
        if (!best_.hit) {
            result_.position = add(result_.position, remaining_);
            remaining_ = {};
            break;
        }

        ++result_.hits;
        const Vec2 origin_ = result_.position;
        const Vec2 step_ = remaining_;
        const double travel_ = best_.t < 0.0 ? 0.0 : best_.t;
        result_.position = add(origin_, mul(step_, travel_));
        remaining_ = mul(step_, 1.0 - travel_);

        int planeCount_ = 0;
        bool overflow_ = !addPlane(planes_.data(), planeCount_, maxPlanes_, best_.normal);
        for (std::size_t i_ = 0; i_ < world.segments.size(); ++i_) {
            const Segment& segment_ = world.segments[i_];
            if (!segmentBlocksPlayer(world, segment_, player, config.player)) {
                continue;
            }
            SweepHit hit_ = sweepCircleSegment(origin_, step_, radius_, segment_);
            if (hit_.hit && hit_.t <= best_.t + 1.0e-8) {
                overflow_ = !addPlane(planes_.data(), planeCount_, maxPlanes_, hit_.normal) || overflow_;
            }
        }
        if (entities != nullptr) {
            SweepHit entityHits_;
            considerEntityHits(*entities, ignore, player, moverHeight_, origin_, step_, radius_,
                               entityHits_);
            if (entityHits_.hit && entityHits_.t <= best_.t + 1.0e-8) {
                overflow_ =
                    !addPlane(planes_.data(), planeCount_, maxPlanes_, entityHits_.normal) || overflow_;
            }
            for (std::uint32_t index_ : entities->liveIndices()) {
                const EntityId id_ = entities->idAt(index_);
                if (!entityBlocks(*entities, id_, ignore, player, moverHeight_)) {
                    continue;
                }
                const Transform* transform_ = entities->transform(id_);
                const Collider* collider_ = entities->collider(id_);
                SweepHit hit_;
                considerCircleHit(origin_, step_, radius_ + collider_->radius,
                                  {transform_->x, transform_->y}, -1, hit_);
                if (hit_.hit && hit_.t <= best_.t + 1.0e-8) {
                    overflow_ =
                        !addPlane(planes_.data(), planeCount_, maxPlanes_, hit_.normal) || overflow_;
                }
            }
        }
        gatherTouches(world, player, result_.position, remaining_, config, planes_.data(), planeCount_,
                      maxPlanes_, entities, ignore, moverHeight_);
        if (overflow_ || planeCount_ > maxPlanes_) {
            remaining_ = {};
            break;
        }
        remaining_ = clipVelocity(remaining_, planes_.data(), planeCount_);
        if (lengthSq(remaining_) <= kEps) {
            remaining_ = {};
            break;
        }
    }

    result_.remaining = remaining_;
    return result_;
}

void depenetrate(const World& world, PlayerState& player, const SimulationConfig& config)
{
    depenetrate(world, player, config, nullptr, {});
}

void depenetrate(const World& world, PlayerState& player, const SimulationConfig& config,
                 const EntityRegistry* entities, EntityId ignore)
{
    const double radius_ = collisionRadius(config);
    const int maxIter_ = config.maxDepenetrateIterations > 0 ? config.maxDepenetrateIterations : 1;
    for (int iter_ = 0; iter_ < maxIter_; ++iter_) {
        bool pushed_ = false;
        for (const Segment& segment_ : world.segments) {
            if (!segmentBlocksPlayer(world, segment_, player, config.player)) {
                continue;
            }
            const Vec2 centre_{player.x, player.y};
            const Vec2 closest_ = closestPointOnSegment(centre_, segment_);
            Vec2 away_ = sub(centre_, closest_);
            double dist_ = length(away_);
            if (dist_ >= radius_ - 1.0e-6) {
                continue;
            }
            if (dist_ <= kEps) {
                const Vec2 ab_ = sub(segment_.b, segment_.a);
                away_ = normalizeOrZero({-ab_.y, ab_.x});
                if (lengthSq(away_) <= kEps) {
                    away_ = {1.0, 0.0};
                }
                dist_ = 0.0;
            } else {
                away_ = mul(away_, 1.0 / dist_);
            }
            const double push_ = radius_ - dist_;
            player.x += away_.x * push_;
            player.y += away_.y * push_;
            pushed_ = true;
        }
        if (entities != nullptr) {
            for (std::uint32_t index_ : entities->liveIndices()) {
                const EntityId id_ = entities->idAt(index_);
                if (!entityBlocks(*entities, id_, ignore, player, config.player.height)) {
                    continue;
                }
                const Transform* transform_ = entities->transform(id_);
                const Collider* collider_ = entities->collider(id_);
                Vec2 away_ = sub({player.x, player.y}, {transform_->x, transform_->y});
                double dist_ = length(away_);
                const double combined_ = radius_ + collider_->radius;
                if (dist_ >= combined_ - 1.0e-6) {
                    continue;
                }
                if (dist_ <= kEps) {
                    away_ = {1.0, 0.0};
                    dist_ = 0.0;
                } else {
                    away_ = mul(away_, 1.0 / dist_);
                }
                const double push_ = combined_ - dist_;
                const double beforeX_ = player.x;
                const double beforeY_ = player.y;
                const Vec2 delta_{away_.x * push_, away_.y * push_};
                const SlideResult slide_ = slideMove(world, player, delta_, config);
                player.x = slide_.position.x;
                player.y = slide_.position.y;
                bool insideWall_ = false;
                for (const Segment& segment_ : world.segments) {
                    if (!segmentBlocksPlayer(world, segment_, player, config.player)) {
                        continue;
                    }
                    if (distancePointSegment({player.x, player.y}, segment_) < radius_ - 1.0e-4) {
                        insideWall_ = true;
                        break;
                    }
                }
                if (insideWall_) {
                    player.x = beforeX_;
                    player.y = beforeY_;
                } else {
                    pushed_ = true;
                }
            }
        }
        if (!pushed_) {
            break;
        }
    }
}

} // namespace Simulation
