// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Collision.h>

#include <algorithm>
#include <cmath>
#include <limits>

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
    return candidate.segment < best.segment;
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
    const double skin_ = config.skin > 0.0 ? config.skin : 0.0;
    // Keep the tolerance well below the 0.01 fit tests.
    return skin_ < 1.0e-4 ? skin_ : 1.0e-4;
}

[[nodiscard]] double cross(Vec2 a, Vec2 b)
{
    return a.x * b.y - a.y * b.x;
}

void addPlane(Vec2* planes, int& count, int maxPlanes, Vec2 normal)
{
    const Vec2 n_ = normalizeOrZero(normal);
    if (lengthSq(n_) <= kEps || count >= maxPlanes) {
        return;
    }
    for (int i_ = 0; i_ < count; ++i_) {
        if (dot(planes[i_], n_) > 0.999) {
            return;
        }
    }
    planes[count++] = n_;
}

[[nodiscard]] Vec2 clipVelocity(Vec2 velocity, const Vec2* planes, int count)
{
    Vec2 clipped_ = velocity;
    for (int i_ = 0; i_ < count; ++i_) {
        const double into_ = dot(clipped_, planes[i_]);
        if (into_ < 0.0) {
            clipped_ = sub(clipped_, mul(planes[i_], into_));
        }
    }
    bool blocked_ = false;
    for (int i_ = 0; i_ < count; ++i_) {
        if (dot(clipped_, planes[i_]) < -1.0e-9) {
            blocked_ = true;
            break;
        }
    }
    if (!blocked_ || count < 2) {
        return clipped_;
    }

    // Two or more contacts: slide along a crease if the planes leave a free
    // direction, otherwise stop. In 2D, non-parallel planes meet at a point.
    for (int i_ = 0; i_ < count; ++i_) {
        for (int j_ = i_ + 1; j_ < count; ++j_) {
            if (std::abs(cross(planes[i_], planes[j_])) > 1.0e-6) {
                return {};
            }
        }
    }
    return clipped_;
}

void gatherTouches(const World& world, const PlayerState& player, Vec2 position, Vec2 remaining,
                   const SimulationConfig& config, Vec2* planes, int& count, int maxPlanes)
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
        if (dot(remaining, normal_) < -kEps) {
            addPlane(planes, count, maxPlanes, normal_);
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

SlideResult slideMove(const World& world, const PlayerState& player, Vec2 delta,
                      const SimulationConfig& config)
{
    SlideResult result_;
    result_.position = {player.x, player.y};
    result_.remaining = delta;
    if (!std::isfinite(delta.x) || !std::isfinite(delta.y)) {
        result_.remaining = {};
        return result_;
    }

    const double radius_ = collisionRadius(config);
    const int maxIter_ = config.maxSlideIterations > 0 ? config.maxSlideIterations : 1;
    Vec2 remaining_ = delta;
    constexpr int kMaxPlanes = 5;
    Vec2 planes_[kMaxPlanes];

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
        addPlane(planes_, planeCount_, kMaxPlanes, best_.normal);
        for (std::size_t i_ = 0; i_ < world.segments.size(); ++i_) {
            const Segment& segment_ = world.segments[i_];
            if (!segmentBlocksPlayer(world, segment_, player, config.player)) {
                continue;
            }
            SweepHit hit_ = sweepCircleSegment(origin_, step_, radius_, segment_);
            if (hit_.hit && hit_.t <= best_.t + 1.0e-8) {
                addPlane(planes_, planeCount_, kMaxPlanes, hit_.normal);
            }
        }
        gatherTouches(world, player, result_.position, remaining_, config, planes_, planeCount_,
                      kMaxPlanes);
        remaining_ = clipVelocity(remaining_, planes_, planeCount_);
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
        if (!pushed_) {
            break;
        }
    }
}

} // namespace Simulation
