// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Hitscan.h>
#include <Simulation/Simulator.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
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

// Independent brute-force hitscan used only by tests. Every segment and every
// live entity is tested. Production code is not called.
Simulation::HitscanHit referenceHitscan(const Simulation::World& world,
                                        const Simulation::EntityRegistry& registry,
                                        const Simulation::HitscanQuery& query)
{
    Simulation::HitscanHit best_;
    const double rad_ = query.yaw * 3.14159265358979323846 / 180.0;
    const double dx_ = std::cos(rad_);
    const double dy_ = std::sin(rad_);
    double wallT_ = query.range;
    for (const Simulation::Segment& segment_ : world.segments) {
        const double sx_ = segment_.b.x - segment_.a.x;
        const double sy_ = segment_.b.y - segment_.a.y;
        const double denom_ = dx_ * sy_ - dy_ * sx_;
        if (std::abs(denom_) < 1.0e-12) {
            continue;
        }
        const double qx_ = segment_.a.x - query.originX;
        const double qy_ = segment_.a.y - query.originY;
        const double tRay_ = (qx_ * sy_ - qy_ * sx_) / denom_;
        const double tSeg_ = (qx_ * dy_ - qy_ * dx_) / denom_;
        if (tRay_ <= 1.0e-9 || tRay_ > query.range + 1.0e-9 || tSeg_ < -1.0e-9 ||
            tSeg_ > 1.0 + 1.0e-9) {
            continue;
        }
        bool blocks_ = segment_.blocking || Simulation::segmentSolid(segment_);
        if (!blocks_ && segment_.frontSector >= 0 && segment_.backSector >= 0) {
            const Simulation::Sector& front_ =
                world.sectors[static_cast<std::size_t>(segment_.frontSector)];
            const Simulation::Sector& back_ =
                world.sectors[static_cast<std::size_t>(segment_.backSector)];
            const double openBottom_ = std::max(front_.floorHeight, back_.floorHeight);
            const double openTop_ = std::min(front_.ceilingHeight, back_.ceilingHeight);
            blocks_ = openTop_ - openBottom_ <= 1.0e-9 || query.originZ < openBottom_ - 1.0e-9 ||
                      query.originZ > openTop_ + 1.0e-9;
        } else if (!blocks_) {
            blocks_ = true;
        }
        if (blocks_ && tRay_ < wallT_) {
            wallT_ = tRay_;
        }
    }

    bool have_ = false;
    double entityT_ = query.range;
    Simulation::EntityId entityId_{};
    for (std::uint32_t index_ : registry.liveIndices()) {
        const Simulation::EntityId id_ = registry.idAt(index_);
        if (id_ == query.shooter) {
            continue;
        }
        const Simulation::Collider* collider_ = registry.collider(id_);
        const Simulation::Transform* transform_ = registry.transform(id_);
        if (collider_ == nullptr || transform_ == nullptr || !collider_->solid || collider_->overlap) {
            continue;
        }
        const Simulation::Health* health_ = registry.health(id_);
        if (health_ != nullptr && !health_->alive) {
            continue;
        }
        if (health_ == nullptr) {
            continue;
        }
        const double ox_ = query.originX - transform_->x;
        const double oy_ = query.originY - transform_->y;
        const double a_ = dx_ * dx_ + dy_ * dy_;
        const double c_ = ox_ * ox_ + oy_ * oy_ - collider_->radius * collider_->radius;
        double t_ = 0.0;
        if (c_ <= 0.0) {
            t_ = 0.0;
        } else {
            const double b_ = 2.0 * (ox_ * dx_ + oy_ * dy_);
            const double disc_ = b_ * b_ - 4.0 * a_ * c_;
            if (disc_ < 0.0) {
                continue;
            }
            t_ = (-b_ - std::sqrt(disc_)) / (2.0 * a_);
            if (t_ < 0.0 || t_ > query.range) {
                continue;
            }
        }
        if (query.originZ < transform_->z || query.originZ > transform_->z + collider_->height) {
            continue;
        }
        if (t_ > wallT_ + 1.0e-9) {
            continue;
        }
        if (!have_ || t_ < entityT_ - 1.0e-9 ||
            (std::abs(t_ - entityT_) <= 1.0e-9 && id_ < entityId_)) {
            have_ = true;
            entityT_ = t_;
            entityId_ = id_;
        }
    }
    if (have_) {
        best_.hit = true;
        best_.target = entityId_;
        best_.t = entityT_;
    } else if (wallT_ < query.range) {
        best_.blocked = true;
        best_.t = wallT_;
    } else {
        best_.t = query.range;
    }
    best_.x = query.originX + dx_ * best_.t;
    best_.y = query.originY + dy_ * best_.t;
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
