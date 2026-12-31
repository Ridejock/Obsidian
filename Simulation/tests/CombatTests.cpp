// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Hitscan.h>
#include <Simulation/Simulator.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

namespace {

Simulation::WeaponDefinition pistol()
{
    Simulation::WeaponDefinition weapon_;
    weapon_.id = "test_pistol";
    weapon_.damage = 10.0;
    weapon_.range = 512.0;
    weapon_.cooldownTicks = 8;
    weapon_.ammoPerShot = 1;
    weapon_.startingAmmo = 20;
    weapon_.damageType = "bullet";
    weapon_.fireTicks = 2;
    return weapon_;
}

Simulation::Simulator makeCombatSim(Simulation::World world)
{
    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world));
    Simulation::DamageTypeTable types_;
    std::string error_;
    (void)types_.add("bullet", error_);
    sim_.setDamageTypes(std::move(types_));
    Simulation::WeaponTable weapons_;
    (void)weapons_.add(pistol(), error_);
    sim_.setWeapons(std::move(weapons_));
    sim_.setPlayerWeapon("test_pistol");
    return sim_;
}

Simulation::EntityId spawnDummy(Simulation::Simulator& sim, double x, double y, double z,
                                double radius, double height, double health, bool solid = true)
{
    Simulation::SpawnRequest request_;
    request_.transform = {x, y, z, 0.0};
    request_.collider = Simulation::Collider{radius, height, solid, false};
    Simulation::Health hp_;
    hp_.maximum = health;
    hp_.current = health;
    hp_.alive = true;
    request_.health = hp_;
    return sim.spawnEntity(request_);
}

void fireOnce(Simulation::Simulator& sim)
{
    Simulation::MoveCommand command_;
    command_.fire = true;
    sim.tick(command_);
}

void idle(Simulation::Simulator& sim, int ticks)
{
    for (int i_ = 0; i_ < ticks; ++i_) {
        sim.tick({});
    }
}

std::uint64_t mix(std::uint64_t hash, std::uint64_t value)
{
    hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
    return hash;
}

std::uint64_t combatHash(const Simulation::Simulator& sim)
{
    std::uint64_t hash_ = 14695981039346656037ULL;
    const Simulation::CombatSnapshot& combat_ = sim.combatSnapshot();
    hash_ = mix(hash_, static_cast<std::uint64_t>(combat_.ammo));
    hash_ = mix(hash_, static_cast<std::uint64_t>(combat_.cooldownTicks));
    hash_ = mix(hash_, static_cast<std::uint64_t>(combat_.playerHealth * 1000.0));
    for (std::uint32_t index_ : sim.registry().liveIndices()) {
        const Simulation::EntityId id_ = sim.registry().idAt(index_);
        hash_ = mix(hash_, id_.index);
        hash_ = mix(hash_, id_.generation);
        if (const Simulation::Transform* transform_ = sim.registry().transform(id_)) {
            hash_ = mix(hash_, static_cast<std::uint64_t>(transform_->x * 1000.0));
            hash_ = mix(hash_, static_cast<std::uint64_t>(transform_->y * 1000.0));
            hash_ = mix(hash_, static_cast<std::uint64_t>(transform_->z * 1000.0));
        }
        if (const Simulation::Health* health_ = sim.registry().health(id_)) {
            hash_ = mix(hash_, static_cast<std::uint64_t>(health_->current * 1000.0));
            hash_ = mix(hash_, health_->alive ? 1u : 0u);
        }
        if (const Simulation::Collider* collider_ = sim.registry().collider(id_)) {
            hash_ = mix(hash_, collider_->solid ? 1u : 0u);
        }
    }
    return hash_;
}

// Independent stepping caster. It does not call Simulation hitscan helpers or
// copy the production intersection formulas. Documented tolerances:
//   step = 0.05 map units
//   sector membership uses an even-odd +X probe against bounding segments
//   a cylinder is entered only when the sample is strictly inside the radius
constexpr double kRefStep = 0.05;
constexpr double kRefTol = 1.0e-6;

bool referenceSegmentBoundsSector(const Simulation::Segment& segment, int sector)
{
    return segment.frontSector == sector || segment.backSector == sector;
}

bool referencePointInSector(const Simulation::World& world, int sector, double x, double y)
{
    bool inside_ = false;
    for (const Simulation::Segment& segment_ : world.segments) {
        if (!referenceSegmentBoundsSector(segment_, sector)) {
            continue;
        }
        const double y0_ = segment_.a.y;
        const double y1_ = segment_.b.y;
        if ((y0_ > y) == (y1_ > y)) {
            continue;
        }
        const double xHit_ =
            segment_.a.x + (y - y0_) * (segment_.b.x - segment_.a.x) / (y1_ - y0_);
        if (xHit_ > x + kRefTol) {
            inside_ = !inside_;
        }
    }
    return inside_;
}

int referenceLocateSector(const Simulation::World& world, double x, double y)
{
    for (std::size_t i_ = 0; i_ < world.sectors.size(); ++i_) {
        if (referencePointInSector(world, static_cast<int>(i_), x, y)) {
            return static_cast<int>(i_);
        }
    }
    return -1;
}

bool referenceHeightOpen(const Simulation::World& world, int sector, double z)
{
    if (sector < 0 || static_cast<std::size_t>(sector) >= world.sectors.size()) {
        return false;
    }
    const Simulation::Sector& plane_ = world.sectors[static_cast<std::size_t>(sector)];
    return z + kRefTol >= plane_.floorHeight && z - kRefTol <= plane_.ceilingHeight &&
           plane_.ceilingHeight - plane_.floorHeight > kRefTol;
}

Simulation::HitscanHit referenceHitscan(const Simulation::World& world,
                                        const Simulation::EntityRegistry& registry,
                                        const Simulation::HitscanQuery& query)
{
    Simulation::HitscanHit best_;
    const double rad_ = query.yaw * 3.14159265358979323846 / 180.0;
    const double dx_ = std::cos(rad_);
    const double dy_ = std::sin(rad_);
    const int steps_ = static_cast<int>(std::ceil(query.range / kRefStep));
    for (int i_ = 0; i_ <= steps_; ++i_) {
        const double t_ = std::min(query.range, static_cast<double>(i_) * kRefStep);
        const double x_ = query.originX + dx_ * t_;
        const double y_ = query.originY + dy_ * t_;
        const double z_ = query.originZ;
        const int sector_ = referenceLocateSector(world, x_, y_);
        bool blocked_ = !referenceHeightOpen(world, sector_, z_);
        Simulation::EntityId hitId_{};
        bool haveTarget_ = false;
        for (std::uint32_t index_ : registry.liveIndices()) {
            const Simulation::EntityId id_ = registry.idAt(index_);
            if (id_ == query.shooter) {
                continue;
            }
            const Simulation::Collider* collider_ = registry.collider(id_);
            const Simulation::Transform* transform_ = registry.transform(id_);
            const Simulation::Health* health_ = registry.health(id_);
            if (collider_ == nullptr || transform_ == nullptr || health_ == nullptr ||
                !collider_->solid || collider_->overlap || !health_->alive) {
                continue;
            }
            const double ex_ = x_ - transform_->x;
            const double ey_ = y_ - transform_->y;
            if (!(ex_ * ex_ + ey_ * ey_ < collider_->radius * collider_->radius)) {
                continue;
            }
            if (z_ < transform_->z || z_ > transform_->z + collider_->height) {
                continue;
            }
            if (!haveTarget_ || id_ < hitId_) {
                hitId_ = id_;
                haveTarget_ = true;
            }
        }
        // Wall wins when the sample is already outside an open sector.
        if (blocked_) {
            best_.blocked = true;
            best_.t = t_;
            best_.x = x_;
            best_.y = y_;
            best_.z = z_;
            return best_;
        }
        if (haveTarget_) {
            best_.hit = true;
            best_.target = hitId_;
            best_.t = t_;
            best_.x = x_;
            best_.y = y_;
            best_.z = z_;
            return best_;
        }
    }
    best_.t = query.range;
    best_.x = query.originX + dx_ * query.range;
    best_.y = query.originY + dy_ * query.range;
    best_.z = query.originZ;
    return best_;
}

} // namespace

TEST(HealthClampsAndDeathFiresOnce)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 160.0, 128.0, 0.0, 16.0, 56.0, 15.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current == 5.0);
    CHECK(sim_.registry().health(dummy_)->alive);
    idle(sim_, 8);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current == 0.0);
    CHECK(!sim_.registry().health(dummy_)->alive);
    CHECK(sim_.registry().health(dummy_)->deathFired);
    CHECK(!sim_.registry().collider(dummy_)->solid);
    Simulation::DamageEvent extra_;
    extra_.source = sim_.playerId();
    extra_.target = dummy_;
    extra_.amount = 5.0;
    sim_.queueDamage(extra_);
    sim_.tick({});
    CHECK(sim_.registry().health(dummy_)->current == 0.0);
    CHECK(sim_.combatSnapshot().ignoredDeadDamage >= 1);
}

TEST(QueuedDamageAppliesInTargetOrder)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId a_ = spawnDummy(sim_, 160.0, 100.0, 0.0, 12.0, 56.0, 30.0);
    const Simulation::EntityId b_ = spawnDummy(sim_, 160.0, 156.0, 0.0, 12.0, 56.0, 30.0);
    Simulation::DamageEvent first_;
    first_.source = sim_.playerId();
    first_.target = b_;
    first_.amount = 4.0;
    Simulation::DamageEvent second_ = first_;
    second_.target = a_;
    second_.amount = 7.0;
    sim_.queueDamage(first_);
    sim_.queueDamage(second_);
    sim_.tick({});
    CHECK(sim_.registry().health(a_)->current == 23.0);
    CHECK(sim_.registry().health(b_)->current == 26.0);
}

TEST(WallsBlockHitscan)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 180.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 20.0, 128.0, 0.0, 8.0, 56.0, 20.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current < 20.0);
    Simulation::Simulator blocked_ = makeCombatSim(Geom::twoRooms(0.0, 128.0, true));
    CHECK(blocked_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId behind_ = spawnDummy(blocked_, 320.0, 128.0, 0.0, 16.0, 56.0, 20.0);
    fireOnce(blocked_);
    CHECK(blocked_.registry().health(behind_)->current == 20.0);
}

TEST(ClosedAndPartialDoorsBlockByHeight)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 0.0, false);
    world_.sectors[1].ceilingHeight = 0.0;
    Simulation::Simulator sim_ = makeCombatSim(world_);
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 320.0, 128.0, 0.0, 16.0, 56.0, 40.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current == 40.0);

    Simulation::World partial_ = Geom::twoRooms(0.0, 20.0, false);
    Simulation::Simulator low_ = makeCombatSim(partial_);
    CHECK(low_.spawn(200.0, 128.0, 0.0));
    const Simulation::EntityId lowDummy_ = spawnDummy(low_, 320.0, 128.0, 0.0, 16.0, 56.0, 40.0);
    fireOnce(low_);
    CHECK(low_.registry().health(lowDummy_)->current == 40.0);

    Simulation::World open_ = Geom::twoRooms(0.0, 80.0, false);
    Simulation::Simulator high_ = makeCombatSim(open_);
    CHECK(high_.spawn(200.0, 128.0, 0.0));
    const Simulation::EntityId highDummy_ = spawnDummy(high_, 320.0, 128.0, 0.0, 16.0, 56.0, 40.0);
    fireOnce(high_);
    CHECK(high_.registry().health(highDummy_)->current < 40.0);
}

TEST(MovingDoorTimingBlocksThenPasses)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 0.0, false);
    world_.sectors[1].tag = 1;
    Simulation::Trigger trigger_;
    trigger_.segment = 2;
    trigger_.kind = Simulation::TriggerKind::Use;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::DoorOpenStay;
    trigger_.action.tag = 1;
    trigger_.action.speed = 70.0;
    trigger_.action.manual = true;
    world_.triggers.push_back(trigger_);
    Simulation::Simulator sim_ = makeCombatSim(std::move(world_));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 320.0, 128.0, 0.0, 16.0, 56.0, 80.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current == 80.0);
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    for (int i_ = 0; i_ < 280; ++i_) {
        sim_.tick({});
    }
    idle(sim_, 8);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current < 80.0);
}

TEST(NearestTargetWinsAndEqualDistanceUsesEntityId)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId far_ = spawnDummy(sim_, 200.0, 128.0, 0.0, 16.0, 56.0, 30.0);
    const Simulation::EntityId near_ = spawnDummy(sim_, 140.0, 128.0, 0.0, 16.0, 56.0, 30.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(near_)->current < 30.0);
    CHECK(sim_.registry().health(far_)->current == 30.0);

    Simulation::Simulator tie_ = makeCombatSim(Geom::closedRoom());
    CHECK(tie_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId first_ = spawnDummy(tie_, 160.0, 128.0, 0.0, 16.0, 56.0, 30.0);
    const Simulation::EntityId second_ = spawnDummy(tie_, 160.0, 128.0, 0.0, 16.0, 56.0, 30.0);
    CHECK(first_ < second_);
    fireOnce(tie_);
    CHECK(tie_.registry().health(first_)->current < 30.0);
    CHECK(tie_.registry().health(second_)->current == 30.0);
}

TEST(ShotsPassAboveShortAndBelowFloatingTargets)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId short_ = spawnDummy(sim_, 160.0, 128.0, 0.0, 16.0, 24.0, 20.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(short_)->current == 20.0);

    Simulation::Simulator high_ = makeCombatSim(Geom::closedRoom());
    CHECK(high_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId floating_ = spawnDummy(high_, 160.0, 128.0, 52.0, 16.0, 24.0, 20.0);
    fireOnce(high_);
    CHECK(high_.registry().health(floating_)->current == 20.0);

    Simulation::Simulator hit_ = makeCombatSim(Geom::closedRoom());
    CHECK(hit_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId tall_ = spawnDummy(hit_, 160.0, 128.0, 0.0, 16.0, 56.0, 20.0);
    fireOnce(hit_);
    CHECK(hit_.registry().health(tall_)->current < 20.0);
}

TEST(CooldownCannotBeBypassedBySpam)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 160.0, 128.0, 0.0, 16.0, 56.0, 100.0);
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    const int ammoAfterFirst_ = sim_.combatSnapshot().ammo;
    for (int i_ = 0; i_ < 7; ++i_) {
        sim_.tick(fire_);
    }
    CHECK_EQ(sim_.combatSnapshot().ammo, ammoAfterFirst_);
    CHECK(sim_.registry().health(dummy_)->current == 90.0);
    sim_.tick(fire_);
    CHECK_EQ(sim_.combatSnapshot().ammo, ammoAfterFirst_ - 1);
}

TEST(DeadEntitiesDoNotBlockMovement)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 120.0, 128.0, 0.0, 16.0, 56.0, 10.0);
    fireOnce(sim_);
    CHECK(!sim_.registry().health(dummy_)->alive);
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(walk_);
    }
    CHECK(sim_.player().x > 120.0);
}

TEST(NonSolidAndTriggersAreNotTargets)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest fern_;
    fern_.transform = {120.0, 128.0, 0.0, 0.0};
    fern_.collider = Simulation::Collider{12.0, 24.0, false, false};
    Simulation::Health hp_;
    hp_.maximum = 10.0;
    hp_.current = 10.0;
    fern_.health = hp_;
    const Simulation::EntityId fernId_ = sim_.spawnEntity(fern_);
    Simulation::SpawnRequest pad_;
    pad_.transform = {140.0, 128.0, 0.0, 0.0};
    pad_.collider = Simulation::Collider{20.0, 56.0, false, true};
    pad_.trigger = Simulation::OverlapSensor{};
    pad_.health = hp_;
    const Simulation::EntityId padId_ = sim_.spawnEntity(pad_);
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 180.0, 128.0, 0.0, 16.0, 56.0, 20.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(fernId_)->current == 10.0);
    CHECK(sim_.registry().health(padId_)->current == 10.0);
    CHECK(sim_.registry().health(dummy_)->current < 20.0);
}

TEST(TargetPressedAgainstWallStillReceivesHit)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(128.0, 128.0, 180.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 16.0, 128.0, 0.0, 16.0, 56.0, 20.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current < 20.0);
}

TEST(OverlappingTargetsPreferNearestThenId)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId a_ = spawnDummy(sim_, 150.0, 120.0, 0.0, 16.0, 56.0, 30.0);
    const Simulation::EntityId b_ = spawnDummy(sim_, 158.0, 136.0, 0.0, 16.0, 56.0, 30.0);
    fireOnce(sim_);
    const bool hitA_ = sim_.registry().health(a_)->current < 30.0;
    const bool hitB_ = sim_.registry().health(b_)->current < 30.0;
    CHECK(hitA_ != hitB_);
}

TEST(DifferingSectorHeightsUseCurrentOpening)
{
    Simulation::World world_ = Geom::twoRooms(32.0, 96.0, false);
    Simulation::Simulator sim_ = makeCombatSim(world_);
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 320.0, 128.0, 32.0, 16.0, 56.0, 20.0);
    fireOnce(sim_);
    CHECK(sim_.registry().health(dummy_)->current < 20.0);

    Simulation::World low_ = Geom::twoRooms(0.0, 30.0, false);
    Simulation::Simulator blocked_ = makeCombatSim(low_);
    CHECK(blocked_.spawn(200.0, 128.0, 0.0));
    const Simulation::EntityId hidden_ = spawnDummy(blocked_, 320.0, 128.0, 0.0, 16.0, 56.0, 20.0);
    fireOnce(blocked_);
    CHECK(blocked_.registry().health(hidden_)->current == 20.0);
}

TEST(IdenticalCommandStreamsMatchCombatHashes)
{
    auto run_ = []() {
        Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
        CHECK(sim_.spawn(64.0, 128.0, 0.0));
        (void)spawnDummy(sim_, 160.0, 128.0, 0.0, 16.0, 56.0, 40.0);
        Simulation::CommandLog log_;
        for (int i_ = 0; i_ < 40; ++i_) {
            Simulation::MoveCommand command_;
            command_.fire = (i_ % 3) == 0;
            command_.forward = (i_ % 5) == 0 ? 1.0 : 0.0;
            sim_.tick(command_, log_);
        }
        return combatHash(sim_);
    };
    CHECK_EQ(run_(), run_());
}

TEST(TangentialGrazeIsNotAHit)
{
    Simulation::World world_ = Geom::closedRoom();
    Simulation::EntityRegistry registry_;
    Simulation::SpawnRequest player_;
    player_.player = true;
    player_.transform = {64.0, 128.0, 0.0, 0.0};
    const Simulation::EntityId shooter_ = registry_.create(player_);
    Simulation::SpawnRequest dummy_;
    dummy_.transform = {160.0, 128.0, 0.0, 0.0};
    dummy_.collider = Simulation::Collider{16.0, 56.0, true, false};
    Simulation::Health hp_;
    hp_.maximum = 20.0;
    hp_.current = 20.0;
    dummy_.health = hp_;
    const Simulation::EntityId target_ = registry_.create(dummy_);

    auto shoot_ = [&](double y) {
        Simulation::HitscanQuery query_;
        query_.originX = 64.0;
        query_.originY = y;
        query_.originZ = 41.0;
        query_.yaw = 0.0;
        query_.range = 400.0;
        query_.shooter = shooter_;
        return Simulation::traceHitscan(world_, registry_, query_);
    };
    CHECK(!shoot_(128.0 + 16.0).hit);
    CHECK(shoot_(128.0 + 15.9).hit);
    CHECK(shoot_(128.0 + 15.9).target == target_);
    CHECK(!shoot_(128.0 + 16.1).hit);
}

TEST(RayStartingOnBlockingLineIsBlocked)
{
    Simulation::World world_ = Geom::closedRoom();
    Simulation::EntityRegistry registry_;
    Simulation::HitscanQuery query_;
    query_.originX = 0.0;
    query_.originY = 128.0;
    query_.originZ = 41.0;
    query_.yaw = 180.0;
    query_.range = 64.0;
    const Simulation::HitscanHit intoWall_ = Simulation::traceHitscan(world_, registry_, query_);
    CHECK(intoWall_.blocked);
    query_.originX = 1.0e-10;
    const Simulation::HitscanHit nearIntoWall_ = Simulation::traceHitscan(world_, registry_, query_);
    CHECK(nearIntoWall_.blocked);

    query_.originX = 0.0;
    query_.yaw = 0.0;
    const Simulation::HitscanHit awayFromWall_ = Simulation::traceHitscan(world_, registry_, query_);
    CHECK(!awayFromWall_.blocked);
    CHECK(!awayFromWall_.hit);
    query_.originX = 1.0e-10;
    const Simulation::HitscanHit nearAway_ = Simulation::traceHitscan(world_, registry_, query_);
    CHECK(!nearAway_.blocked);
    CHECK(!nearAway_.hit);
}

TEST(WallWinsEqualDistanceEntityTie)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 128.0, true);
    Simulation::EntityRegistry registry_;
    Simulation::SpawnRequest player_;
    player_.player = true;
    player_.transform = {200.0, 128.0, 0.0, 0.0};
    const Simulation::EntityId shooter_ = registry_.create(player_);
    Simulation::SpawnRequest dummy_;
    dummy_.transform = {272.0, 128.0, 0.0, 0.0};
    dummy_.collider = Simulation::Collider{16.0, 56.0, true, false};
    Simulation::Health hp_;
    hp_.maximum = 20.0;
    hp_.current = 20.0;
    dummy_.health = hp_;
    (void)registry_.create(dummy_);
    Simulation::HitscanQuery query_;
    query_.originX = 200.0;
    query_.originY = 128.0;
    query_.originZ = 41.0;
    query_.yaw = 0.0;
    query_.range = 400.0;
    query_.shooter = shooter_;
    const Simulation::HitscanHit hit_ = Simulation::traceHitscan(world_, registry_, query_);
    CHECK(!hit_.hit);
    CHECK(hit_.blocked);

    Simulation::World door_ = Geom::twoRooms(0.0, 0.0, false);
    dummy_.transform = {272.0, 128.0, 0.0, 0.0};
    Simulation::EntityRegistry doorRegistry_;
    const Simulation::EntityId doorShooter_ = doorRegistry_.create(player_);
    (void)doorRegistry_.create(dummy_);
    query_.shooter = doorShooter_;
    const Simulation::HitscanHit doorHit_ = Simulation::traceHitscan(door_, doorRegistry_, query_);
    CHECK(!doorHit_.hit);
    CHECK(doorHit_.blocked);
}

TEST(InvalidDamageIsRejectedAndCounted)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 160.0, 128.0, 0.0, 16.0, 56.0, 20.0);
    Simulation::DamageEvent bad_;
    bad_.source = sim_.playerId();
    bad_.target = dummy_;
    bad_.amount = -4.0;
    sim_.queueDamage(bad_);
    bad_.amount = std::numeric_limits<double>::quiet_NaN();
    sim_.queueDamage(bad_);
    sim_.tick({});
    CHECK(sim_.registry().health(dummy_)->current == 20.0);
    CHECK(sim_.combatSnapshot().rejectedInvalidDamage >= 2);
}

TEST(SameSourceDamageOrderKillsOnce)
{
    Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 160.0, 128.0, 0.0, 16.0, 56.0, 10.0);
    Simulation::DamageEvent first_;
    first_.source = sim_.playerId();
    first_.target = dummy_;
    first_.amount = 10.0;
    first_.tick = 1;
    Simulation::DamageEvent second_ = first_;
    second_.amount = 4.0;
    sim_.queueDamage(first_);
    sim_.queueDamage(second_);
    sim_.tick({});
    CHECK(!sim_.registry().health(dummy_)->alive);
    CHECK(sim_.registry().health(dummy_)->deathFired);
    CHECK(sim_.combatSnapshot().ignoredDeadDamage >= 1);
}

TEST(ShuffledMultiSourceDamageIsDeterministic)
{
    struct Outcome {
        std::uint64_t hash = 0;
        std::vector<Simulation::CombatEvent> damaged;
    };
    auto run_ = [](bool shuffle) {
        Simulation::Simulator sim_ = makeCombatSim(Geom::closedRoom());
        CHECK(sim_.spawn(64.0, 128.0, 0.0));
        const Simulation::EntityId a_ = spawnDummy(sim_, 160.0, 100.0, 0.0, 12.0, 56.0, 30.0);
        const Simulation::EntityId b_ = spawnDummy(sim_, 160.0, 156.0, 0.0, 12.0, 56.0, 30.0);
        Simulation::DamageEvent one_;
        one_.source = a_;
        one_.target = b_;
        one_.amount = 3.0;
        one_.tick = 1;
        Simulation::DamageEvent two_;
        two_.source = b_;
        two_.target = a_;
        two_.amount = 5.0;
        two_.tick = 1;
        Simulation::DamageEvent three_;
        three_.source = a_;
        three_.target = a_;
        three_.amount = 2.0;
        three_.tick = 1;
        if (shuffle) {
            // Keep each source's fire order. Only the interleaving across
            // sources changes.
            sim_.queueDamage(two_);
            sim_.queueDamage(one_);
            sim_.queueDamage(three_);
        } else {
            sim_.queueDamage(one_);
            sim_.queueDamage(two_);
            sim_.queueDamage(three_);
        }
        sim_.tick({});
        Outcome out_;
        out_.hash = combatHash(sim_);
        for (const Simulation::CombatEvent& event_ : sim_.combatSnapshot().recentEvents) {
            if (event_.kind == Simulation::CombatEventKind::Damaged) {
                out_.damaged.push_back(event_);
            }
        }
        CHECK_EQ(out_.damaged.size(), 3u);
        if (out_.damaged.size() == 3u) {
            CHECK(out_.damaged[0].source == a_);
            CHECK(out_.damaged[0].target == b_);
            CHECK(out_.damaged[0].amount == 3.0);
            CHECK(out_.damaged[1].source == a_);
            CHECK(out_.damaged[1].target == a_);
            CHECK(out_.damaged[1].amount == 2.0);
            CHECK(out_.damaged[2].source == b_);
            CHECK(out_.damaged[2].target == a_);
            CHECK(out_.damaged[2].amount == 5.0);
        }
        return out_;
    };
    const Outcome first_ = run_(false);
    const Outcome second_ = run_(true);
    CHECK_EQ(first_.hash, second_.hash);
    CHECK_EQ(first_.damaged.size(), second_.damaged.size());
}

TEST(MovingDoorAndLiftStressMatchesReferenceAndReplay)
{
    auto run_ = []() {
        Simulation::World world_ = Geom::twoRooms(0.0, 0.0, false);
        world_.sectors[1].tag = 1;
        Simulation::Trigger trigger_;
        trigger_.segment = 2;
        trigger_.kind = Simulation::TriggerKind::Use;
        trigger_.repeat = Simulation::RepeatMode::Repeatable;
        trigger_.action.kind = Simulation::ActionKind::DoorOpenStay;
        trigger_.action.tag = 1;
        trigger_.action.speed = 70.0;
        trigger_.action.manual = true;
        world_.triggers.push_back(trigger_);
        Simulation::Simulator sim_ = makeCombatSim(std::move(world_));
        CHECK(sim_.spawn(200.0, 128.0, 0.0));
        (void)spawnDummy(sim_, 320.0, 128.0, 0.0, 16.0, 56.0, 80.0);
        std::mt19937 rng_(21);
        std::uniform_int_distribution<int> coin_(0, 4);
        std::uniform_real_distribution<double> lift_(0.0, 48.0);
        Simulation::CommandLog log_;
        for (int i_ = 0; i_ < 180; ++i_) {
            Simulation::MoveCommand command_;
            command_.use = coin_(rng_) == 0;
            command_.fire = coin_(rng_) <= 1;
            sim_.tick(command_, log_);
            Simulation::World lifted_ = sim_.world();
            lifted_.sectors[1].floorHeight = lift_(rng_);
            if (lifted_.sectors[1].ceilingHeight < lifted_.sectors[1].floorHeight + 8.0) {
                lifted_.sectors[1].ceilingHeight = lifted_.sectors[1].floorHeight + 8.0;
            }
            Simulation::HitscanQuery query_;
            query_.originX = sim_.player().x;
            query_.originY = sim_.player().y;
            query_.originZ = sim_.player().z + 41.0;
            query_.yaw = sim_.player().yaw;
            query_.range = 512.0;
            query_.shooter = sim_.playerId();
            const Simulation::HitscanHit production_ =
                Simulation::traceHitscan(lifted_, sim_.registry(), query_);
            const Simulation::HitscanHit reference_ =
                referenceHitscan(lifted_, sim_.registry(), query_);
            CHECK(production_.hit == reference_.hit);
            if (production_.hit && reference_.hit) {
                CHECK(production_.target == reference_.target);
            }
        }
        return combatHash(sim_);
    };
    CHECK_EQ(run_(), run_());
}

TEST(ReferenceHitscanMatchesProductionOnRandomScenes)
{
    std::mt19937 rng_(12);
    std::uniform_real_distribution<double> pos_(48.0, 208.0);
    std::uniform_real_distribution<double> yaw_(0.0, 360.0);
    int compared_ = 0;
    for (int scene_ = 0; scene_ < 250; ++scene_) {
        Simulation::World world_ = Geom::closedRoom();
        if ((scene_ % 3) == 0) {
            world_ = Geom::twoRooms(0.0, (scene_ % 2) == 0 ? 0.0 : 80.0, false);
        }
        Simulation::EntityRegistry registry_;
        Simulation::SpawnRequest player_;
        player_.player = true;
        player_.transform = {64.0, 128.0, 0.0, yaw_(rng_)};
        player_.collider = Simulation::Collider{16.0, 56.0, true, false};
        const Simulation::EntityId shooter_ = registry_.create(player_);
        const int count_ = 3 + (scene_ % 4);
        for (int i_ = 0; i_ < count_; ++i_) {
            Simulation::SpawnRequest dummy_;
            dummy_.transform = {pos_(rng_), pos_(rng_), (i_ % 2) == 0 ? 0.0 : 20.0, 0.0};
            dummy_.collider = Simulation::Collider{10.0 + (i_ % 5), 20.0 + (i_ % 40), true, false};
            Simulation::Health hp_;
            hp_.maximum = 20.0;
            hp_.current = 20.0;
            dummy_.health = hp_;
            (void)registry_.create(dummy_);
        }
        Simulation::HitscanQuery query_;
        query_.originX = 64.0;
        query_.originY = 128.0;
        query_.originZ = 41.0;
        query_.yaw = yaw_(rng_);
        query_.range = 400.0;
        query_.shooter = shooter_;
        const Simulation::HitscanHit production_ =
            Simulation::traceHitscan(world_, registry_, query_);
        const Simulation::HitscanHit reference_ = referenceHitscan(world_, registry_, query_);
        CHECK(production_.hit == reference_.hit);
        if (production_.hit && reference_.hit) {
            CHECK(production_.target == reference_.target);
        }
        ++compared_;
    }
    CHECK(compared_ >= 250);
}
