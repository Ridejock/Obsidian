// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/World.h>

#include <cmath>
#include <limits>

namespace Simulation {
namespace {

constexpr double kEps = 1.0e-12;

[[nodiscard]] bool finiteVec(Vec2 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y);
}

[[nodiscard]] double length(Vec2 v)
{
    return std::sqrt(v.x * v.x + v.y * v.y);
}

[[nodiscard]] int sectorOnSide(const Segment& segment, double x, double y)
{
    const double dx_ = segment.b.x - segment.a.x;
    const double dy_ = segment.b.y - segment.a.y;
    const double cross_ = dx_ * (y - segment.a.y) - dy_ * (x - segment.a.x);
    if (cross_ <= 0.0) {
        return segment.frontSector;
    }
    return segment.backSector;
}

[[nodiscard]] std::optional<int> findSectorByRay(const World& world, double x, double y,
                                                 double dirX, double dirY)
{
    double bestT_ = std::numeric_limits<double>::infinity();
    const Segment* best_ = nullptr;
    for (const Segment& segment_ : world.segments) {
        const double sx_ = segment_.b.x - segment_.a.x;
        const double sy_ = segment_.b.y - segment_.a.y;
        const double denom_ = dirX * sy_ - dirY * sx_;
        if (std::abs(denom_) < kEps) {
            continue;
        }
        const double qx_ = segment_.a.x - x;
        const double qy_ = segment_.a.y - y;
        const double tRay_ = (qx_ * sy_ - qy_ * sx_) / denom_;
        const double tSeg_ = (qx_ * dirY - qy_ * dirX) / denom_;
        if (tRay_ <= kEps || tSeg_ < -kEps || tSeg_ > 1.0 + kEps || tRay_ >= bestT_) {
            continue;
        }
        bestT_ = tRay_;
        best_ = &segment_;
    }
    if (best_ == nullptr) {
        return std::nullopt;
    }
    int sector_ = sectorOnSide(*best_, x, y);
    if (sector_ < 0 || static_cast<std::size_t>(sector_) >= world.sectors.size()) {
        // One-sided lines store the only valid sector on one side. If the
        // geometric side is empty, take the other side so a reversed linedef
        // still locates the interior. Spawn uses a separate crossing test so
        // this fallback cannot place a player outside the map.
        sector_ = sector_ == best_->frontSector ? best_->backSector : best_->frontSector;
    }
    if (sector_ < 0 || static_cast<std::size_t>(sector_) >= world.sectors.size()) {
        return std::nullopt;
    }
    return sector_;
}

[[nodiscard]] std::optional<int> findSectorByRays(const World& world, double x, double y)
{
    if (const auto east_ = findSectorByRay(world, x, y, 1.0, 0.0)) {
        return east_;
    }
    if (const auto north_ = findSectorByRay(world, x, y, 0.0, 1.0)) {
        return north_;
    }
    if (const auto west_ = findSectorByRay(world, x, y, -1.0, 0.0)) {
        return west_;
    }
    return findSectorByRay(world, x, y, 0.0, -1.0);
}

[[nodiscard]] std::optional<int> findSectorByBsp(const World& world, double x, double y)
{
    if (world.nodes.empty()) {
        if (world.subsectorSectors.empty()) {
            return std::nullopt;
        }
        const int sector_ = world.subsectorSectors[0];
        if (sector_ < 0 || static_cast<std::size_t>(sector_) >= world.sectors.size()) {
            return std::nullopt;
        }
        return sector_;
    }

    BspChild child_{ChildKind::Node, static_cast<int>(world.nodes.size() - 1)};
    const std::size_t limit_ = (world.nodes.size() + world.subsectorSectors.size()) * 2 + 2;
    for (std::size_t step_ = 0; step_ < limit_; ++step_) {
        if (child_.kind == ChildKind::Subsector) {
            if (child_.index < 0 ||
                static_cast<std::size_t>(child_.index) >= world.subsectorSectors.size()) {
                return std::nullopt;
            }
            const int sector_ = world.subsectorSectors[static_cast<std::size_t>(child_.index)];
            if (sector_ < 0 || static_cast<std::size_t>(sector_) >= world.sectors.size()) {
                return std::nullopt;
            }
            return sector_;
        }
        if (child_.index < 0 || static_cast<std::size_t>(child_.index) >= world.nodes.size()) {
            return std::nullopt;
        }
        const BspNode& node_ = world.nodes[static_cast<std::size_t>(child_.index)];
        const int side_ = pointOnSide(x, y, node_);
        child_ = side_ == 0 ? node_.rightChild : node_.leftChild;
    }
    return std::nullopt;
}

[[nodiscard]] bool sectorFloorMoves(const World& world, int sector)
{
    for (const SectorMover& mover_ : world.movers) {
        if (mover_.active && mover_.sector == sector && mover_.plane == MovePlane::Floor) {
            return true;
        }
    }
    return false;
}

void considerSector(const World& world, int sector, Support& support)
{
    if (sector < 0 || static_cast<std::size_t>(sector) >= world.sectors.size()) {
        return;
    }
    const Sector& data_ = world.sectors[static_cast<std::size_t>(sector)];
    if (!support.valid) {
        support.valid = true;
        support.sector = sector;
        support.floorHeight = data_.floorHeight;
        support.ceilingHeight = data_.ceilingHeight;
        return;
    }
    if (data_.floorHeight > support.floorHeight + 1.0e-12) {
        support.floorHeight = data_.floorHeight;
        support.sector = sector;
    } else if (std::abs(data_.floorHeight - support.floorHeight) <= 1.0e-12) {
        // Equal heights prefer a stationary floor so a lowering lift does not
        // drag a player who is also standing on unmoving ground.
        if (sectorFloorMoves(world, support.sector) && !sectorFloorMoves(world, sector)) {
            support.sector = sector;
            support.floorHeight = data_.floorHeight;
        }
    }
    if (data_.ceilingHeight < support.ceilingHeight) {
        support.ceilingHeight = data_.ceilingHeight;
    }
}

} // namespace

bool worldValid(const World& world)
{
    if (world.sectors.empty()) {
        return false;
    }
    for (const Sector& sector_ : world.sectors) {
        if (!std::isfinite(sector_.floorHeight) || !std::isfinite(sector_.ceilingHeight)) {
            return false;
        }
    }
    for (const Segment& segment_ : world.segments) {
        if (!finiteVec(segment_.a) || !finiteVec(segment_.b)) {
            return false;
        }
        if (segment_.frontSector < 0 ||
            static_cast<std::size_t>(segment_.frontSector) >= world.sectors.size()) {
            return false;
        }
        if (segment_.backSector >= 0 &&
            static_cast<std::size_t>(segment_.backSector) >= world.sectors.size()) {
            return false;
        }
    }
    return true;
}

bool segmentSolid(const Segment& segment)
{
    return segment.blocking || segment.backSector < 0;
}

double segmentLength(const Segment& segment)
{
    return length({segment.b.x - segment.a.x, segment.b.y - segment.a.y});
}

Vec2 closestPointOnSegment(Vec2 point, const Segment& segment)
{
    const Vec2 ab_{segment.b.x - segment.a.x, segment.b.y - segment.a.y};
    const double abLenSq_ = ab_.x * ab_.x + ab_.y * ab_.y;
    if (abLenSq_ <= kEps) {
        return segment.a;
    }
    double t_ = ((point.x - segment.a.x) * ab_.x + (point.y - segment.a.y) * ab_.y) / abLenSq_;
    if (t_ < 0.0) {
        t_ = 0.0;
    } else if (t_ > 1.0) {
        t_ = 1.0;
    }
    return {segment.a.x + ab_.x * t_, segment.a.y + ab_.y * t_};
}

double distancePointSegment(Vec2 point, const Segment& segment)
{
    const Vec2 closest_ = closestPointOnSegment(point, segment);
    return length({point.x - closest_.x, point.y - closest_.y});
}

int pointOnSide(double x, double y, const BspNode& node)
{
    if (node.dx == 0.0 && node.dy == 0.0) {
        return 0;
    }
    if (node.dx == 0.0) {
        if (x <= node.x) {
            return node.dy > 0.0 ? 1 : 0;
        }
        return node.dy < 0.0 ? 1 : 0;
    }
    if (node.dy == 0.0) {
        if (y <= node.y) {
            return node.dx < 0.0 ? 1 : 0;
        }
        return node.dx > 0.0 ? 1 : 0;
    }
    const double cross_ = node.dx * (y - node.y) - node.dy * (x - node.x);
    return cross_ < 0.0 ? 0 : 1;
}

bool pointInsideWorld(const World& world, double x, double y)
{
    if (!std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    int crossings_ = 0;
    for (const Segment& segment_ : world.segments) {
        if (segment_.backSector >= 0) {
            continue;
        }
        const double y0_ = segment_.a.y;
        const double y1_ = segment_.b.y;
        if ((y0_ > y) == (y1_ > y)) {
            continue;
        }
        const double t_ = (y - y0_) / (y1_ - y0_);
        const double hitX_ = segment_.a.x + t_ * (segment_.b.x - segment_.a.x);
        if (hitX_ > x) {
            ++crossings_;
        }
    }
    return (crossings_ % 2) == 1;
}

std::optional<int> findSector(const World& world, double x, double y)
{
    if (!std::isfinite(x) || !std::isfinite(y) || world.sectors.empty()) {
        return std::nullopt;
    }
    if (!world.nodes.empty()) {
        return findSectorByBsp(world, x, y);
    }
    return findSectorByRays(world, x, y);
}

Support querySupport(const World& world, double x, double y, double radius)
{
    Support support_;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(radius) || radius < 0.0) {
        return support_;
    }
    if (const auto sector_ = findSector(world, x, y)) {
        considerSector(world, *sector_, support_);
    }
    const Vec2 centre_{x, y};
    // A neighbouring sector counts only when the cylinder strictly enters it.
    // Tangent contact, distance == radius, is not overlap. That matches the M9
    // rule that a gap of exactly 2 * radius is passable.
    const double enter_ = radius - 1.0e-6;
    for (const Segment& segment_ : world.segments) {
        if (distancePointSegment(centre_, segment_) >= enter_) {
            continue;
        }
        considerSector(world, segment_.frontSector, support_);
        considerSector(world, segment_.backSector, support_);
    }
    return support_;
}

bool playerOverlapsSector(const World& world, double x, double y, double radius, int sector)
{
    if (sector < 0 || static_cast<std::size_t>(sector) >= world.sectors.size()) {
        return false;
    }
    if (const auto found_ = findSector(world, x, y); found_ && *found_ == sector) {
        return true;
    }
    const Vec2 centre_{x, y};
    const double enter_ = radius - 1.0e-6;
    for (const Segment& segment_ : world.segments) {
        if (segment_.frontSector != sector && segment_.backSector != sector) {
            continue;
        }
        if (distancePointSegment(centre_, segment_) < enter_) {
            return true;
        }
    }
    return false;
}

void captureRestHeights(World& world)
{
    world.restSectors = world.sectors;
}

void publishHeightSnapshot(World& world)
{
    world.snapshot.floor.resize(world.sectors.size());
    world.snapshot.ceiling.resize(world.sectors.size());
    for (std::size_t i_ = 0; i_ < world.sectors.size(); ++i_) {
        world.snapshot.floor[i_] = world.sectors[i_].floorHeight;
        world.snapshot.ceiling[i_] = world.sectors[i_].ceilingHeight;
    }
    world.snapshot.version = world.heightVersion;
}

bool planeHasActiveMover(const World& world, int sector, MovePlane plane)
{
    for (const SectorMover& mover_ : world.movers) {
        if (mover_.active && mover_.sector == sector && mover_.plane == plane) {
            return true;
        }
    }
    return false;
}

int startMover(World& world, SectorMover mover)
{
    if (mover.sector < 0 || static_cast<std::size_t>(mover.sector) >= world.sectors.size()) {
        return -1;
    }
    if (!(mover.speed > 0.0) || !std::isfinite(mover.speed) || !std::isfinite(mover.targetHeight)) {
        return -1;
    }
    if (planeHasActiveMover(world, mover.sector, mover.plane)) {
        return -1;
    }
    mover.active = true;
    mover.state = MoverState::Moving;
    for (std::size_t i_ = 0; i_ < world.movers.size(); ++i_) {
        if (!world.movers[i_].active) {
            world.movers[i_] = mover;
            return static_cast<int>(i_);
        }
    }
    world.movers.push_back(mover);
    return static_cast<int>(world.movers.size() - 1);
}

} // namespace Simulation

