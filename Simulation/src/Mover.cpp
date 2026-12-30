// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Mover.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Simulation {
namespace {

constexpr double kHeightEps = 1.0e-9;

[[nodiscard]] double planeHeight(const Sector& sector, MovePlane plane)
{
    return plane == MovePlane::Floor ? sector.floorHeight : sector.ceilingHeight;
}

void setPlaneHeight(Sector& sector, MovePlane plane, double height)
{
    if (plane == MovePlane::Floor) {
        sector.floorHeight = height;
    } else {
        sector.ceilingHeight = height;
    }
}

[[nodiscard]] double lowestNeighbourCeiling(const World& world, int sector)
{
    double lowest_ = world.sectors[static_cast<std::size_t>(sector)].ceilingHeight;
    bool found_ = false;
    for (const Segment& segment_ : world.segments) {
        int other_ = -1;
        if (segment_.frontSector == sector) {
            other_ = segment_.backSector;
        } else if (segment_.backSector == sector) {
            other_ = segment_.frontSector;
        }
        if (other_ < 0 || static_cast<std::size_t>(other_) >= world.sectors.size()) {
            continue;
        }
        const double ceil_ = world.sectors[static_cast<std::size_t>(other_)].ceilingHeight;
        if (!found_ || ceil_ < lowest_) {
            lowest_ = ceil_;
            found_ = true;
        }
    }
    return lowest_;
}

[[nodiscard]] double lowestNeighbourFloor(const World& world, int sector)
{
    double lowest_ = world.sectors[static_cast<std::size_t>(sector)].floorHeight;
    for (const Segment& segment_ : world.segments) {
        int other_ = -1;
        if (segment_.frontSector == sector) {
            other_ = segment_.backSector;
        } else if (segment_.backSector == sector) {
            other_ = segment_.frontSector;
        }
        if (other_ < 0 || static_cast<std::size_t>(other_) >= world.sectors.size()) {
            continue;
        }
        lowest_ = std::min(lowest_, world.sectors[static_cast<std::size_t>(other_)].floorHeight);
    }
    return lowest_;
}

[[nodiscard]] double playerTop(const PlayerState& player, const PlayerConfig& config,
                               const Support& support)
{
    const double feet_ = player.grounded && support.valid ? support.floorHeight : player.z;
    return feet_ + config.height;
}

[[nodiscard]] bool ceilingObstructs(const World& world, const PlayerState& player,
                                    const PlayerConfig& config, int sector, double proposed)
{
    if (!playerOverlapsSector(world, player.x, player.y, config.radius, sector)) {
        return false;
    }
    const Support support_ = querySupport(world, player.x, player.y, config.radius);
    return proposed + kHeightEps < playerTop(player, config, support_);
}

[[nodiscard]] bool floorObstructs(World& world, const PlayerState& player,
                                  const PlayerConfig& config, int sector, double proposed)
{
    if (!playerOverlapsSector(world, player.x, player.y, config.radius, sector)) {
        return false;
    }
    Sector& data_ = world.sectors[static_cast<std::size_t>(sector)];
    const double previous_ = data_.floorHeight;
    data_.floorHeight = proposed;
    const Support support_ = querySupport(world, player.x, player.y, config.radius);
    data_.floorHeight = previous_;
    if (!support_.valid) {
        return false;
    }
    return support_.ceilingHeight - support_.floorHeight + kHeightEps < config.height;
}

[[nodiscard]] bool entityCeilingObstructs(const World& world, const EntityRegistry& entities,
                                          int sector, double proposed)
{
    for (std::uint32_t index_ : entities.liveIndices()) {
        const EntityId id_ = entities.idAt(index_);
        const Transform* transform_ = entities.transform(id_);
        const Collider* collider_ = entities.collider(id_);
        if (transform_ == nullptr || collider_ == nullptr || !collider_->solid) {
            continue;
        }
        if (!playerOverlapsSector(world, transform_->x, transform_->y, collider_->radius, sector)) {
            continue;
        }
        if (proposed + kHeightEps < transform_->z + collider_->height) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool entityFloorObstructs(World& world, const EntityRegistry& entities, int sector,
                                        double proposed)
{
    for (std::uint32_t index_ : entities.liveIndices()) {
        const EntityId id_ = entities.idAt(index_);
        const Transform* transform_ = entities.transform(id_);
        const Collider* collider_ = entities.collider(id_);
        if (transform_ == nullptr || collider_ == nullptr || !collider_->solid) {
            continue;
        }
        if (!playerOverlapsSector(world, transform_->x, transform_->y, collider_->radius, sector)) {
            continue;
        }
        Sector& data_ = world.sectors[static_cast<std::size_t>(sector)];
        const double previous_ = data_.floorHeight;
        data_.floorHeight = proposed;
        const Support support_ = querySupport(world, transform_->x, transform_->y, collider_->radius);
        data_.floorHeight = previous_;
        if (support_.valid &&
            support_.ceilingHeight - support_.floorHeight + kHeightEps < collider_->height) {
            return true;
        }
    }
    return false;
}

void stopMover(SectorMover& mover)
{
    mover.active = false;
    mover.state = MoverState::Idle;
}

} // namespace

int ensureDoor(World& world, int sector, const Action& action)
{
    if (sector < 0 || static_cast<std::size_t>(sector) >= world.sectors.size()) {
        return -1;
    }
    for (std::size_t i_ = 0; i_ < world.doors.size(); ++i_) {
        if (world.doors[i_].sector == sector) {
            return static_cast<int>(i_);
        }
    }
    Door door_;
    door_.sector = sector;
    const Sector& data_ = world.sectors[static_cast<std::size_t>(sector)];
    door_.closedHeight = data_.floorHeight;
    const double neighbour_ = lowestNeighbourCeiling(world, sector);
    door_.openHeight = neighbour_ - action.openClearance;
    if (door_.openHeight < door_.closedHeight) {
        door_.openHeight = door_.closedHeight;
    }
    door_.speed = action.speed;
    door_.waitSeconds = action.waitSeconds;
    door_.stayOpen = action.stayOpen || action.kind == ActionKind::DoorOpenStay;
    door_.manual = action.manual;
    if (std::abs(data_.ceilingHeight - door_.closedHeight) <= 1.0e-6) {
        door_.phase = DoorPhase::Closed;
    } else if (std::abs(data_.ceilingHeight - door_.openHeight) <= 1.0e-6) {
        door_.phase = DoorPhase::Open;
    }
    world.doors.push_back(door_);
    return static_cast<int>(world.doors.size() - 1);
}

int ensureLift(World& world, int sector, const Action& action)
{
    if (sector < 0 || static_cast<std::size_t>(sector) >= world.sectors.size()) {
        return -1;
    }
    for (std::size_t i_ = 0; i_ < world.lifts.size(); ++i_) {
        if (world.lifts[i_].sector == sector) {
            return static_cast<int>(i_);
        }
    }
    Lift lift_;
    lift_.sector = sector;
    const Sector& data_ = world.sectors[static_cast<std::size_t>(sector)];
    lift_.high = data_.floorHeight;
    lift_.low = lowestNeighbourFloor(world, sector);
    if (lift_.low > lift_.high) {
        lift_.low = lift_.high;
    }
    lift_.speed = action.speed;
    lift_.waitSeconds = action.waitSeconds;
    lift_.autoReturn = action.kind == ActionKind::LiftLowerWaitRaise;
    if (std::abs(data_.floorHeight - lift_.low) <= 1.0e-6) {
        lift_.phase = LiftPhase::Low;
    }
    world.lifts.push_back(lift_);
    return static_cast<int>(world.lifts.size() - 1);
}

bool activateDoor(World& world, int doorIndex, bool fromManualUse, double retriggerCooldown)
{
    if (doorIndex < 0 || static_cast<std::size_t>(doorIndex) >= world.doors.size()) {
        return false;
    }
    Door& door_ = world.doors[static_cast<std::size_t>(doorIndex)];
    if (door_.sector < 0 || static_cast<std::size_t>(door_.sector) >= world.sectors.size()) {
        return false;
    }
    if (door_.activatedThisTick) {
        return true;
    }

    const bool retrigger_ = fromManualUse && door_.manual;
    if (retrigger_ && door_.retriggerRemaining > 0.0 &&
        (door_.phase == DoorPhase::Open || door_.phase == DoorPhase::Opening ||
         door_.phase == DoorPhase::Closing)) {
        return true;
    }
    if (retrigger_) {
        if (door_.phase == DoorPhase::Open || door_.phase == DoorPhase::Opening) {
            if (door_.mover >= 0 && static_cast<std::size_t>(door_.mover) < world.movers.size()) {
                stopMover(world.movers[static_cast<std::size_t>(door_.mover)]);
            }
            SectorMover mover_;
            mover_.sector = door_.sector;
            mover_.plane = MovePlane::Ceiling;
            mover_.targetHeight = door_.closedHeight;
            mover_.speed = door_.speed;
            mover_.obstruction = ObstructionPolicy::Reverse;
            door_.mover = startMover(world, mover_);
            if (door_.mover < 0) {
                return false;
            }
            door_.phase = DoorPhase::Closing;
            door_.waitRemaining = 0.0;
            door_.activatedThisTick = true;
            door_.retriggerRemaining = retriggerCooldown;
            return true;
        }
        if (door_.phase == DoorPhase::Closing) {
            if (door_.mover >= 0 && static_cast<std::size_t>(door_.mover) < world.movers.size()) {
                stopMover(world.movers[static_cast<std::size_t>(door_.mover)]);
            }
            SectorMover mover_;
            mover_.sector = door_.sector;
            mover_.plane = MovePlane::Ceiling;
            mover_.targetHeight = door_.openHeight;
            mover_.speed = door_.speed;
            mover_.obstruction = ObstructionPolicy::Reverse;
            door_.mover = startMover(world, mover_);
            if (door_.mover < 0) {
                return false;
            }
            door_.phase = DoorPhase::Opening;
            door_.activatedThisTick = true;
            door_.retriggerRemaining = retriggerCooldown;
            return true;
        }
    }

    if (door_.phase == DoorPhase::Opening || door_.phase == DoorPhase::Open) {
        if (door_.phase == DoorPhase::Open && !door_.stayOpen) {
            door_.waitRemaining = door_.waitSeconds;
        }
        door_.activatedThisTick = true;
        return true;
    }
    if (door_.phase == DoorPhase::Closing && !retrigger_) {
        return false;
    }

    SectorMover mover_;
    mover_.sector = door_.sector;
    mover_.plane = MovePlane::Ceiling;
    mover_.targetHeight = door_.openHeight;
    mover_.speed = door_.speed;
    mover_.obstruction = ObstructionPolicy::Reverse;
    door_.mover = startMover(world, mover_);
    if (door_.mover < 0) {
        return false;
    }
    door_.phase = DoorPhase::Opening;
    door_.activatedThisTick = true;
    return true;
}

void clearDoorActivations(World& world)
{
    for (Door& door_ : world.doors) {
        door_.activatedThisTick = false;
    }
}

void tickDoorCooldowns(World& world, double dt)
{
    for (Door& door_ : world.doors) {
        if (door_.retriggerRemaining > 0.0) {
            door_.retriggerRemaining -= dt;
            if (door_.retriggerRemaining < 0.0) {
                door_.retriggerRemaining = 0.0;
            }
        }
    }
}

bool activateLift(World& world, int liftIndex)
{
    if (liftIndex < 0 || static_cast<std::size_t>(liftIndex) >= world.lifts.size()) {
        return false;
    }
    Lift& lift_ = world.lifts[static_cast<std::size_t>(liftIndex)];
    if (lift_.phase == LiftPhase::Lowering || lift_.phase == LiftPhase::Raising) {
        return true;
    }
    if (lift_.phase == LiftPhase::WaitingLow) {
        lift_.waitRemaining = lift_.waitSeconds;
        return true;
    }

    const double target_ =
        (lift_.phase == LiftPhase::Low || lift_.phase == LiftPhase::WaitingHigh) ? lift_.high
                                                                                : lift_.low;
    SectorMover mover_;
    mover_.sector = lift_.sector;
    mover_.plane = MovePlane::Floor;
    mover_.targetHeight = target_;
    mover_.speed = lift_.speed;
    mover_.obstruction = ObstructionPolicy::Stop;
    lift_.mover = startMover(world, mover_);
    if (lift_.mover < 0) {
        return false;
    }
    lift_.phase = target_ < lift_.high ? LiftPhase::Lowering : LiftPhase::Raising;
    return true;
}

void updateMovers(World& world, const PlayerState& player, const SimulationConfig& config, double dt)
{
    updateMovers(world, player, config, dt, nullptr);
}

void updateMovers(World& world, const PlayerState& player, const SimulationConfig& config, double dt,
                  const EntityRegistry* entities)
{
    if (!(dt > 0.0)) {
        return;
    }

    for (Door& door_ : world.doors) {
        if (door_.phase == DoorPhase::Open && !door_.stayOpen) {
            door_.waitRemaining -= dt;
            if (door_.waitRemaining <= 0.0) {
                SectorMover mover_;
                mover_.sector = door_.sector;
                mover_.plane = MovePlane::Ceiling;
                mover_.targetHeight = door_.closedHeight;
                mover_.speed = door_.speed;
                mover_.obstruction = ObstructionPolicy::Reverse;
                door_.mover = startMover(world, mover_);
                if (door_.mover >= 0) {
                    door_.phase = DoorPhase::Closing;
                } else {
                    door_.waitRemaining = 0.0;
                }
            }
        }
    }

    for (Lift& lift_ : world.lifts) {
        if (lift_.phase == LiftPhase::WaitingLow) {
            lift_.waitRemaining -= dt;
            if (lift_.waitRemaining <= 0.0 && lift_.autoReturn) {
                SectorMover mover_;
                mover_.sector = lift_.sector;
                mover_.plane = MovePlane::Floor;
                mover_.targetHeight = lift_.high;
                mover_.speed = lift_.speed;
                mover_.obstruction = ObstructionPolicy::Stop;
                lift_.mover = startMover(world, mover_);
                if (lift_.mover >= 0) {
                    lift_.phase = LiftPhase::Raising;
                }
            }
        }
    }

    bool changed_ = false;
    for (std::size_t i_ = 0; i_ < world.movers.size(); ++i_) {
        SectorMover& mover_ = world.movers[i_];
        if (!mover_.active || mover_.state != MoverState::Moving) {
            continue;
        }
        if (mover_.sector < 0 || static_cast<std::size_t>(mover_.sector) >= world.sectors.size()) {
            stopMover(mover_);
            continue;
        }
        Sector& sector_ = world.sectors[static_cast<std::size_t>(mover_.sector)];
        const double current_ = planeHeight(sector_, mover_.plane);
        const double step_ = mover_.speed * dt;
        double proposed_ = current_;
        if (current_ < mover_.targetHeight) {
            proposed_ = std::min(current_ + step_, mover_.targetHeight);
        } else if (current_ > mover_.targetHeight) {
            proposed_ = std::max(current_ - step_, mover_.targetHeight);
        }

        if (mover_.plane == MovePlane::Floor) {
            if (proposed_ > sector_.ceilingHeight) {
                proposed_ = sector_.ceilingHeight;
            }
        } else if (proposed_ < sector_.floorHeight) {
            proposed_ = sector_.floorHeight;
        }

        bool obstructed_ = false;
        if (mover_.plane == MovePlane::Ceiling && proposed_ < current_) {
            obstructed_ = ceilingObstructs(world, player, config.player, mover_.sector, proposed_);
            if (!obstructed_ && entities != nullptr) {
                obstructed_ = entityCeilingObstructs(world, *entities, mover_.sector, proposed_);
            }
        } else if (mover_.plane == MovePlane::Floor && proposed_ > current_) {
            obstructed_ =
                floorObstructs(world, player, config.player, mover_.sector, proposed_);
            if (!obstructed_ && entities != nullptr) {
                obstructed_ = entityFloorObstructs(world, *entities, mover_.sector, proposed_);
            }
        }

        if (obstructed_) {
            if (mover_.obstruction == ObstructionPolicy::Reverse) {
                bool reversed_ = false;
                for (Door& door_ : world.doors) {
                    if (door_.mover == static_cast<int>(i_)) {
                        mover_.targetHeight = door_.openHeight;
                        door_.phase = DoorPhase::Opening;
                        reversed_ = true;
                    }
                }
                for (Lift& lift_ : world.lifts) {
                    if (lift_.mover == static_cast<int>(i_)) {
                        mover_.targetHeight = lift_.high;
                        lift_.phase = LiftPhase::Raising;
                        reversed_ = true;
                    }
                }
                if (!reversed_) {
                    mover_.targetHeight = current_;
                    stopMover(mover_);
                }
            } else {
                stopMover(mover_);
                for (Lift& lift_ : world.lifts) {
                    if (lift_.mover == static_cast<int>(i_)) {
                        lift_.phase = LiftPhase::WaitingLow;
                        lift_.waitRemaining = lift_.waitSeconds;
                    }
                }
            }
            continue;
        }

        if (proposed_ != current_) {
            setPlaneHeight(sector_, mover_.plane, proposed_);
            changed_ = true;
        }
        if (std::abs(proposed_ - mover_.targetHeight) <= kHeightEps) {
            setPlaneHeight(sector_, mover_.plane, mover_.targetHeight);
            stopMover(mover_);
            for (Door& door_ : world.doors) {
                if (door_.mover != static_cast<int>(i_)) {
                    continue;
                }
                if (door_.phase == DoorPhase::Opening) {
                    door_.phase = DoorPhase::Open;
                    door_.waitRemaining = door_.stayOpen ? 0.0 : door_.waitSeconds;
                } else if (door_.phase == DoorPhase::Closing) {
                    door_.phase = DoorPhase::Closed;
                }
            }
            for (Lift& lift_ : world.lifts) {
                if (lift_.mover != static_cast<int>(i_)) {
                    continue;
                }
                if (lift_.phase == LiftPhase::Lowering) {
                    lift_.phase = lift_.autoReturn ? LiftPhase::WaitingLow : LiftPhase::Low;
                    lift_.waitRemaining = lift_.waitSeconds;
                } else if (lift_.phase == LiftPhase::Raising) {
                    lift_.phase = LiftPhase::High;
                }
            }
        }
    }

    if (changed_) {
        ++world.heightVersion;
    }
}

void carryPlayer(World& world, PlayerState& player, const SimulationConfig& config,
                 const std::vector<double>& previousFloors)
{
    const Support support_ = querySupport(world, player.x, player.y, config.player.radius);
    if (!support_.valid) {
        return;
    }
    player.sector = support_.sector;
    player.floorHeight = support_.floorHeight;
    player.ceilingHeight = support_.ceilingHeight;

    if (!player.grounded) {
        return;
    }

    bool supportMoved_ = false;
    if (support_.sector >= 0 &&
        static_cast<std::size_t>(support_.sector) < previousFloors.size()) {
        supportMoved_ = std::abs(support_.floorHeight -
                                 previousFloors[static_cast<std::size_t>(support_.sector)]) >
                        1.0e-12;
    }
    const bool crossed_ = std::abs(player.z - support_.floorHeight) > 1.0e-12;
    if (!supportMoved_ && !crossed_) {
        player.z = support_.floorHeight;
        return;
    }
    if (!supportMoved_ && support_.floorHeight + 1.0e-12 < player.z) {
        // The previous support dropped away, but a stationary floor still
        // holds the player. Stay at that height with no fall and no carry.
        player.z = support_.floorHeight;
        player.velocityZ = 0.0;
        player.grounded = true;
        player.eyeOffset = 0.0;
        player.eyeOffsetRate = 0.0;
        return;
    }
    if (!supportMoved_) {
        return;
    }

    // Platform carry is not stair climbing. Keep the eye offset at rest.
    player.eyeOffset = 0.0;
    player.eyeOffsetRate = 0.0;
    player.z = support_.floorHeight;
    player.velocityZ = 0.0;
    player.grounded = true;
    if (player.z + config.player.height > support_.ceilingHeight) {
        player.z = support_.ceilingHeight - config.player.height;
    }
}

void carryEntities(World& world, EntityRegistry& entities, const SimulationConfig& config,
                   const std::vector<double>& previousFloors)
{
    (void)config;
    for (std::uint32_t index_ : entities.liveIndices()) {
        const EntityId id_ = entities.idAt(index_);
        if (id_ == entities.player()) {
            continue;
        }
        Transform* transform_ = entities.transform(id_);
        Collider* collider_ = entities.collider(id_);
        Motion* motion_ = entities.motion(id_);
        if (transform_ == nullptr || collider_ == nullptr) {
            continue;
        }
        const Support support_ =
            querySupport(world, transform_->x, transform_->y, collider_->radius);
        if (!support_.valid) {
            continue;
        }
        if (motion_ != nullptr && !motion_->grounded) {
            continue;
        }
        bool supportMoved_ = false;
        if (support_.sector >= 0 &&
            static_cast<std::size_t>(support_.sector) < previousFloors.size()) {
            supportMoved_ = std::abs(support_.floorHeight -
                                     previousFloors[static_cast<std::size_t>(support_.sector)]) >
                            1.0e-12;
        }
        const bool crossed_ = std::abs(transform_->z - support_.floorHeight) > 1.0e-12;
        if (!supportMoved_ && !crossed_) {
            transform_->z = support_.floorHeight;
            continue;
        }
        if (!supportMoved_ && support_.floorHeight + 1.0e-12 < transform_->z) {
            transform_->z = support_.floorHeight;
            if (motion_ != nullptr) {
                motion_->velocityZ = 0.0;
                motion_->grounded = true;
            }
            continue;
        }
        if (!supportMoved_) {
            continue;
        }
        transform_->z = support_.floorHeight;
        if (motion_ != nullptr) {
            motion_->velocityZ = 0.0;
            motion_->grounded = true;
        }
        if (transform_->z + collider_->height > support_.ceilingHeight) {
            transform_->z = support_.ceilingHeight - collider_->height;
        }
    }
}

void resolveClosingObstruction(World& world, PlayerState& player, const SimulationConfig& config,
                               const std::vector<double>& previousCeilings)
{
    resolveClosingObstruction(world, player, config, previousCeilings, nullptr);
}

void resolveClosingObstruction(World& world, PlayerState& player, const SimulationConfig& config,
                               const std::vector<double>& previousCeilings, EntityRegistry* entities)
{
    bool changed_ = false;
    for (Door& door_ : world.doors) {
        if (door_.phase != DoorPhase::Closing) {
            continue;
        }
        if (door_.sector < 0 || static_cast<std::size_t>(door_.sector) >= world.sectors.size()) {
            continue;
        }
        Sector& sector_ = world.sectors[static_cast<std::size_t>(door_.sector)];
        bool blocked_ = false;
        double top_ = 0.0;
        if (playerOverlapsSector(world, player.x, player.y, config.player.radius, door_.sector)) {
            const Support support_ = querySupport(world, player.x, player.y, config.player.radius);
            top_ = playerTop(player, config.player, support_);
            blocked_ = sector_.ceilingHeight + kHeightEps < top_;
        }
        if (!blocked_ && entities != nullptr) {
            for (std::uint32_t index_ : entities->liveIndices()) {
                const EntityId id_ = entities->idAt(index_);
                const Transform* transform_ = entities->transform(id_);
                const Collider* collider_ = entities->collider(id_);
                if (transform_ == nullptr || collider_ == nullptr || !collider_->solid) {
                    continue;
                }
                if (!playerOverlapsSector(world, transform_->x, transform_->y, collider_->radius,
                                          door_.sector)) {
                    continue;
                }
                const double entityTop_ = transform_->z + collider_->height;
                if (sector_.ceilingHeight + kHeightEps < entityTop_) {
                    blocked_ = true;
                    if (entityTop_ > top_) {
                        top_ = entityTop_;
                    }
                }
            }
        }
        if (!blocked_) {
            continue;
        }
        double restored_ = sector_.ceilingHeight;
        if (static_cast<std::size_t>(door_.sector) < previousCeilings.size()) {
            restored_ = previousCeilings[static_cast<std::size_t>(door_.sector)];
        }
        if (restored_ < top_) {
            restored_ = top_;
        }
        if (restored_ > door_.openHeight) {
            restored_ = door_.openHeight;
        }
        sector_.ceilingHeight = restored_;
        changed_ = true;
        if (door_.mover >= 0 && static_cast<std::size_t>(door_.mover) < world.movers.size()) {
            SectorMover& mover_ = world.movers[static_cast<std::size_t>(door_.mover)];
            mover_.active = true;
            mover_.state = MoverState::Moving;
            mover_.targetHeight = door_.openHeight;
            mover_.obstruction = ObstructionPolicy::Reverse;
        } else {
            SectorMover mover_;
            mover_.sector = door_.sector;
            mover_.plane = MovePlane::Ceiling;
            mover_.targetHeight = door_.openHeight;
            mover_.speed = door_.speed;
            mover_.obstruction = ObstructionPolicy::Reverse;
            door_.mover = startMover(world, mover_);
        }
        door_.phase = DoorPhase::Opening;
        if (player.z + config.player.height > sector_.ceilingHeight) {
            player.z = sector_.ceilingHeight - config.player.height;
            if (player.z < player.floorHeight) {
                player.z = player.floorHeight;
            }
        }
    }
    const Support support_ = querySupport(world, player.x, player.y, config.player.radius);
    if (support_.valid) {
        player.sector = support_.sector;
        player.floorHeight = support_.floorHeight;
        player.ceilingHeight = support_.ceilingHeight;
    }
    if (changed_) {
        ++world.heightVersion;
    }
}

} // namespace Simulation
