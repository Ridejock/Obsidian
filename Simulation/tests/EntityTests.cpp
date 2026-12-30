// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Query.h>
#include <Simulation/Registry.h>
#include <Simulation/Simulator.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

namespace {

Simulation::SpawnRequest solidAt(double x, double y, double z, double radius, double height)
{
    Simulation::SpawnRequest request_;
    request_.transform = {x, y, z, 0.0};
    request_.collider = Simulation::Collider{radius, height, true, false};
    request_.motion = Simulation::Motion{};
    request_.attach = Simulation::Attach{true};
    return request_;
}

bool referenceOverlap(const Simulation::Transform& a, const Simulation::Collider& ac,
                      const Simulation::Transform& b, const Simulation::Collider& bc)
{
    const double dx_ = a.x - b.x;
    const double dy_ = a.y - b.y;
    const double limit_ = ac.radius + bc.radius;
    const bool xy_ = dx_ * dx_ + dy_ * dy_ < limit_ * limit_;
    const bool z_ = a.z + ac.height > b.z && b.z + bc.height > a.z;
    return xy_ && z_;
}

} // namespace

TEST(EntityHandlesAreUniqueAndStable)
{
    Simulation::EntityRegistry registry_;
    Simulation::SpawnRequest request_;
    request_.transform = {1.0, 2.0, 3.0, 0.0};
    const Simulation::EntityId a_ = registry_.create(request_);
    const Simulation::EntityId b_ = registry_.create(request_);
    CHECK(a_.valid());
    CHECK(b_.valid());
    CHECK(a_ != b_);
    CHECK(registry_.alive(a_));
    CHECK(registry_.alive(b_));
    CHECK(registry_.transform(a_)->x == 1.0);
}

TEST(DestroyedHandlesAreRejected)
{
    Simulation::EntityRegistry registry_;
    Simulation::SpawnRequest request_;
    const Simulation::EntityId id_ = registry_.create(request_);
    registry_.queueDestroy(id_);
    CHECK(registry_.alive(id_));
    registry_.processDestroys();
    CHECK(!registry_.alive(id_));
    CHECK(registry_.transform(id_) == nullptr);
}

TEST(SlotReuseRejectsOldHandles)
{
    Simulation::EntityRegistry registry_;
    Simulation::SpawnRequest first_;
    first_.transform.x = 4.0;
    const Simulation::EntityId old_ = registry_.create(first_);
    registry_.queueDestroy(old_);
    registry_.processDestroys();
    Simulation::SpawnRequest second_;
    second_.transform.x = 9.0;
    const Simulation::EntityId fresh_ = registry_.create(second_);
    CHECK_EQ(fresh_.index, old_.index);
    CHECK(fresh_.generation != old_.generation);
    CHECK(!registry_.alive(old_));
    CHECK(registry_.transform(old_) == nullptr);
    CHECK(registry_.transform(fresh_)->x == 9.0);
}

TEST(WorldResetInvalidatesHandles)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    const Simulation::EntityId id_ = sim_.playerId();
    CHECK(sim_.registry().alive(id_));
    sim_.setWorld(Geom::closedRoom());
    CHECK(!sim_.registry().alive(id_));
}

TEST(GenerationOverflowRetiresSlot)
{
    Simulation::EntityRegistry registry_;
    Simulation::SpawnRequest request_;
    const Simulation::EntityId first_ = registry_.create(request_);
    registry_.debugForceGeneration(first_.index, std::numeric_limits<std::uint32_t>::max());
    const Simulation::EntityId live_{first_.index, std::numeric_limits<std::uint32_t>::max()};
    CHECK(registry_.alive(live_));
    registry_.queueDestroy(live_);
    registry_.processDestroys();
    const Simulation::EntityId next_ = registry_.create(request_);
    CHECK(next_.index != first_.index);
}

TEST(DeferredCreateAndDestroy)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::SpawnRequest request_ = solidAt(120.0, 64.0, 0.0, 10.0, 42.0);
    sim_.queueSpawn(request_);
    CHECK_EQ(sim_.registry().liveCount(), 1u);
    sim_.tick({});
    CHECK_EQ(sim_.registry().liveCount(), 2u);
    Simulation::EntityId spawned_{};
    for (std::uint32_t index_ : sim_.registry().liveIndices()) {
        const Simulation::EntityId id_ = sim_.registry().idAt(index_);
        if (id_ != sim_.playerId()) {
            spawned_ = id_;
        }
    }
    sim_.queueDestroy(spawned_);
    CHECK(sim_.registry().alive(spawned_));
    sim_.tick({});
    CHECK(!sim_.registry().alive(spawned_));
}

TEST(PlayerPositionHasOneSource)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(80.0, 90.0, 0.0));
    const Simulation::Transform* transform_ = sim_.registry().transform(sim_.playerId());
    CHECK(transform_ != nullptr);
    CHECK(transform_->x == sim_.player().x);
    CHECK(transform_->y == sim_.player().y);
    CHECK(transform_->z == sim_.player().z);
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    sim_.tick(command_);
    transform_ = sim_.registry().transform(sim_.playerId());
    CHECK(transform_->x == sim_.player().x);
    CHECK(transform_->y == sim_.player().y);
    CHECK(transform_->z == sim_.player().z);
}

TEST(SolidEntityBlocksPlayer)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom(256.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    (void)sim_.spawnEntity(solidAt(128.0, 128.0, 0.0, 16.0, 56.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(command_);
    }
    CHECK(sim_.player().x < 128.0 - 16.0 - 16.0 + 1.0);
}

TEST(HighSpeedDoesNotTunnel)
{
    Simulation::Simulator sim_;
    Simulation::SimulationConfig config_;
    config_.player.walkSpeed = 4000.0;
    sim_.setConfig(config_);
    sim_.setWorld(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    (void)sim_.spawnEntity(solidAt(200.0, 128.0, 0.0, 16.0, 56.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    sim_.tick(command_);
    CHECK(sim_.player().x < 200.0);
}

TEST(NonSolidAllowsPassage)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom(256.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest request_;
    request_.transform = {128.0, 128.0, 0.0, 0.0};
    request_.collider = Simulation::Collider{16.0, 56.0, false, false};
    (void)sim_.spawnEntity(request_);
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(command_);
    }
    CHECK(sim_.player().x > 140.0);
}

TEST(VerticalSeparationDoesNotCollide)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom(256.0, 0.0, 256.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest floating_ = solidAt(128.0, 128.0, 80.0, 16.0, 32.0);
    floating_.motion->gravity = false;
    floating_.motion->grounded = false;
    (void)sim_.spawnEntity(floating_);
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(command_);
    }
    CHECK(sim_.player().x > 140.0);
}

TEST(ExactTwoRadiusGapPasses)
{
    CHECK(!Simulation::cylindersOverlapXY(0.0, 0.0, 16.0, 32.0, 0.0, 16.0));
    CHECK(Simulation::cylindersOverlapXY(0.0, 0.0, 16.0, 31.9, 0.0, 16.0));
    CHECK(!Simulation::intervalsOverlapZ(0.0, 56.0, 56.0, 16.0));
}

TEST(AnimationAdvancesOnTicks)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::SpawnRequest request_;
    request_.transform = {100.0, 100.0, 0.0, 0.0};
    request_.visual = Simulation::Visual{"spark", "idle", 0, 2, 3, 0, true};
    const Simulation::EntityId id_ = sim_.spawnEntity(request_);
    sim_.tick({});
    CHECK_EQ(sim_.registry().visual(id_)->animTick, 1);
    sim_.tick({});
    CHECK_EQ(sim_.registry().visual(id_)->frame, 1);
}

TEST(LifetimeExpiresAtSafePoint)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::SpawnRequest request_;
    request_.transform = {100.0, 100.0, 0.0, 0.0};
    request_.visual = Simulation::Visual{"spark", "idle", 0, 1, 1, 0, true};
    request_.lifetime = Simulation::Lifetime{2};
    const Simulation::EntityId id_ = sim_.spawnEntity(request_);
    sim_.tick({});
    CHECK(sim_.registry().alive(id_));
    sim_.tick({});
    CHECK(!sim_.registry().alive(id_));
}

TEST(TriggerEmitsOverlapEvents)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::SpawnRequest trigger_;
    trigger_.transform = {64.0, 64.0, 0.0, 0.0};
    trigger_.collider = Simulation::Collider{24.0, 56.0, false, true};
    trigger_.trigger = Simulation::OverlapSensor{};
    (void)sim_.spawnEntity(trigger_);
    sim_.tick({});
    CHECK(!sim_.entitySnapshot().overlaps.empty());
    CHECK(sim_.entitySnapshot().overlaps.front().kind == Simulation::OverlapKind::Enter);
    sim_.tick({});
    for (const Simulation::OverlapEvent& event_ : sim_.entitySnapshot().overlaps) {
        CHECK(event_.kind != Simulation::OverlapKind::Stay);
        CHECK(event_.kind != Simulation::OverlapKind::Enter);
    }
}

TEST(TriggerEnterExitAndDestroy)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(40.0, 40.0, 0.0));
    Simulation::SpawnRequest trigger_;
    trigger_.transform = {128.0, 128.0, 0.0, 0.0};
    trigger_.collider = Simulation::Collider{16.0, 56.0, false, true};
    trigger_.trigger = Simulation::OverlapSensor{};
    (void)sim_.spawnEntity(trigger_);
    Simulation::SpawnRequest body_ = solidAt(128.0, 128.0, 0.0, 8.0, 32.0);
    const Simulation::EntityId id_ = sim_.spawnEntity(body_);
    sim_.tick({});
    bool entered_ = false;
    for (const Simulation::OverlapEvent& event_ : sim_.entitySnapshot().overlaps) {
        if (event_.other == id_ && event_.kind == Simulation::OverlapKind::Enter) {
            entered_ = true;
        }
    }
    CHECK(entered_);
    sim_.queueDestroy(id_);
    sim_.tick({});
    bool exited_ = false;
    for (const Simulation::OverlapEvent& event_ : sim_.entitySnapshot().overlaps) {
        if (event_.other == id_ && event_.kind == Simulation::OverlapKind::Exit) {
            exited_ = true;
        }
    }
    CHECK(exited_);
    CHECK(!sim_.registry().alive(id_));
    for (const auto& pair_ : sim_.registry().activeOverlaps()) {
        CHECK(sim_.registry().alive(pair_.first));
        CHECK(sim_.registry().alive(pair_.second));
    }
}

TEST(TriggerReentryAndStayFlag)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(40.0, 128.0, 0.0));
    Simulation::SpawnRequest trigger_;
    trigger_.transform = {128.0, 128.0, 0.0, 0.0};
    trigger_.collider = Simulation::Collider{16.0, 56.0, false, true};
    trigger_.trigger = Simulation::OverlapSensor{true, true};
    (void)sim_.spawnEntity(trigger_);
    Simulation::MoveCommand forward_;
    forward_.forward = 1.0;
    bool entered_ = false;
    bool stayed_ = false;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(forward_);
        for (const Simulation::OverlapEvent& event_ : sim_.entitySnapshot().overlaps) {
            if (event_.other == sim_.playerId() && event_.kind == Simulation::OverlapKind::Enter) {
                entered_ = true;
            }
            if (event_.other == sim_.playerId() && event_.kind == Simulation::OverlapKind::Stay) {
                stayed_ = true;
            }
        }
    }
    CHECK(entered_);
    CHECK(stayed_);
    Simulation::MoveCommand back_;
    back_.forward = -1.0;
    bool exited_ = false;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(back_);
        for (const Simulation::OverlapEvent& event_ : sim_.entitySnapshot().overlaps) {
            if (event_.other == sim_.playerId() && event_.kind == Simulation::OverlapKind::Exit) {
                exited_ = true;
            }
        }
    }
    CHECK(exited_);
    bool reentered_ = false;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(forward_);
        for (const Simulation::OverlapEvent& event_ : sim_.entitySnapshot().overlaps) {
            if (event_.other == sim_.playerId() && event_.kind == Simulation::OverlapKind::Enter) {
                reentered_ = true;
            }
        }
    }
    CHECK(reentered_);
}

TEST(ElevatedNonGravityEntityStaysPut)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom(256.0, 0.0, 256.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest floating_;
    floating_.transform = {128.0, 128.0, 56.0, 0.0};
    floating_.collider = Simulation::Collider{16.0, 32.0, true, false};
    const Simulation::EntityId id_ = sim_.spawnEntity(floating_);
    sim_.tick({});
    CHECK(std::abs(sim_.registry().transform(id_)->z - 56.0) < 1.0e-9);
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(command_);
    }
    CHECK(sim_.player().x > 140.0);
    CHECK(std::abs(sim_.registry().transform(id_)->z - 56.0) < 1.0e-9);
}

TEST(GravityEntityFallsFromAboveFloor)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::SpawnRequest falling_ = solidAt(160.0, 160.0, 48.0, 10.0, 32.0);
    falling_.motion->gravity = true;
    falling_.motion->grounded = false;
    const Simulation::EntityId id_ = sim_.spawnEntity(falling_);
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick({});
    }
    CHECK(sim_.registry().transform(id_)->z < 1.0);
}

TEST(DeterministicReplayWithEntities)
{
    auto run_ = []() {
        Simulation::Simulator sim_;
        sim_.setWorld(Geom::closedRoom());
        (void)sim_.spawn(64.0, 64.0, 0.0);
        (void)sim_.spawnEntity(solidAt(140.0, 80.0, 0.0, 12.0, 42.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        command_.strafe = 0.25;
        for (int i_ = 0; i_ < 40; ++i_) {
            sim_.tick(command_);
        }
        return sim_.player();
    };
    const Simulation::PlayerState a_ = run_();
    const Simulation::PlayerState b_ = run_();
    CHECK(Simulation::playerStatesEqual(a_, b_));
}

TEST(RandomizedCreateDestroyMoveAgreesWithReference)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    std::mt19937 rng_(11);
    std::uniform_real_distribution<double> pos_(40.0, 470.0);
    std::vector<Simulation::EntityId> ids_;
    for (int step_ = 0; step_ < 80; ++step_) {
        if (ids_.size() < 12 && (rng_() % 2u) == 0u) {
            ids_.push_back(sim_.spawnEntity(solidAt(pos_(rng_), pos_(rng_), 0.0, 10.0, 40.0)));
        } else if (!ids_.empty() && (rng_() % 3u) == 0u) {
            sim_.queueDestroy(ids_.back());
            ids_.pop_back();
        }
        Simulation::MoveCommand command_;
        command_.forward = 0.4;
        command_.yawDelta = 3.0;
        sim_.tick(command_);
        std::vector<Simulation::EntityId> overlap_;
        Simulation::Collider playerC_{sim_.config().player.radius, sim_.config().player.height, true,
                                      false};
        Simulation::Transform playerT_{sim_.player().x, sim_.player().y, sim_.player().z,
                                       sim_.player().yaw};
        Simulation::queryOverlap(sim_.registry(), playerT_, playerC_, sim_.playerId(), overlap_);
        for (std::uint32_t index_ : sim_.registry().liveIndices()) {
            const Simulation::EntityId id_ = sim_.registry().idAt(index_);
            if (id_ == sim_.playerId()) {
                continue;
            }
            const Simulation::Transform* transform_ = sim_.registry().transform(id_);
            const Simulation::Collider* collider_ = sim_.registry().collider(id_);
            if (transform_ == nullptr || collider_ == nullptr) {
                continue;
            }
            const bool expected_ = referenceOverlap(playerT_, playerC_, *transform_, *collider_);
            bool found_ = false;
            for (Simulation::EntityId hit_ : overlap_) {
                if (hit_ == id_) {
                    found_ = true;
                }
            }
            CHECK_EQ(found_, expected_);
        }
    }
}

TEST(LiftCarriesGroundedEntity)
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 192.0, 0});
    world_.sectors.push_back({64.0, 192.0, 2});
    world_.sectors.push_back({0.0, 192.0, 0});
    Geom::addBox(world_, 0.0, 0.0, 128.0, 128.0, 0);
    world_.segments[2] = Geom::wall(128.0, 128.0, 128.0, 0.0, 0, 1, false);
    world_.segments.push_back(Geom::wall(128.0, 128.0, 192.0, 128.0, 1));
    world_.segments.push_back(Geom::wall(192.0, 128.0, 192.0, 0.0, 1, 2, false));
    world_.segments.push_back(Geom::wall(192.0, 0.0, 128.0, 0.0, 1));
    world_.segments.push_back(Geom::wall(192.0, 128.0, 320.0, 128.0, 2));
    world_.segments.push_back(Geom::wall(320.0, 128.0, 320.0, 0.0, 2));
    world_.segments.push_back(Geom::wall(320.0, 0.0, 192.0, 0.0, 2));
    Simulation::Trigger trigger_;
    trigger_.segment = 2;
    trigger_.kind = Simulation::TriggerKind::WalkOver;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::LiftLowerWaitRaise;
    trigger_.action.tag = 2;
    trigger_.action.speed = 70.0;
    trigger_.action.waitSeconds = 0.2;
    world_.triggers.push_back(trigger_);
    world_.segments.push_back(Geom::wall(150.0, 16.0, 150.0, 112.0, 1, 1, false));
    world_.triggers[0].segment = static_cast<int>(world_.segments.size() - 1);

    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world_));
    CHECK(sim_.spawn(140.0, 64.0, 0.0));
    Simulation::SpawnRequest crate_ = solidAt(170.0, 96.0, 64.0, 10.0, 32.0);
    crate_.motion->gravity = true;
    crate_.motion->grounded = true;
    const Simulation::EntityId id_ = sim_.spawnEntity(crate_);
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    for (int i_ = 0; i_ < 20; ++i_) {
        sim_.tick(walk_);
    }
    const double startZ_ = sim_.registry().transform(id_)->z;
    bool carried_ = false;
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick({});
        if (sim_.registry().transform(id_)->z < startZ_ - 1.0) {
            carried_ = true;
            break;
        }
    }
    CHECK(carried_);
}

TEST(LiftCarriesNonColliderDecoration)
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 192.0, 0});
    world_.sectors.push_back({64.0, 192.0, 2});
    world_.sectors.push_back({0.0, 192.0, 0});
    Geom::addBox(world_, 0.0, 0.0, 128.0, 128.0, 0);
    world_.segments[2] = Geom::wall(128.0, 128.0, 128.0, 0.0, 0, 1, false);
    world_.segments.push_back(Geom::wall(128.0, 128.0, 192.0, 128.0, 1));
    world_.segments.push_back(Geom::wall(192.0, 128.0, 192.0, 0.0, 1, 2, false));
    world_.segments.push_back(Geom::wall(192.0, 0.0, 128.0, 0.0, 1));
    world_.segments.push_back(Geom::wall(192.0, 128.0, 320.0, 128.0, 2));
    world_.segments.push_back(Geom::wall(320.0, 128.0, 320.0, 0.0, 2));
    world_.segments.push_back(Geom::wall(320.0, 0.0, 192.0, 0.0, 2));
    world_.segments.push_back(Geom::wall(150.0, 16.0, 150.0, 112.0, 1, 1, false));
    Simulation::Trigger trigger_;
    trigger_.segment = static_cast<int>(world_.segments.size() - 1);
    trigger_.kind = Simulation::TriggerKind::WalkOver;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::LiftLowerWaitRaise;
    trigger_.action.tag = 2;
    trigger_.action.speed = 70.0;
    trigger_.action.waitSeconds = 2.0;
    world_.triggers.push_back(trigger_);

    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world_));
    CHECK(sim_.spawn(140.0, 64.0, 0.0));
    Simulation::SpawnRequest fern_;
    fern_.transform = {176.0, 96.0, 64.0, 0.0};
    fern_.visual = Simulation::Visual{"fern", "idle", 0, 1, 1, 0, false};
    fern_.attach = Simulation::Attach{true};
    const Simulation::EntityId id_ = sim_.spawnEntity(fern_);
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    for (int i_ = 0; i_ < 20; ++i_) {
        sim_.tick(walk_);
    }
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick({});
        if (sim_.world().sectors[1].floorHeight < 1.0) {
            break;
        }
    }
    CHECK(sim_.world().sectors[1].floorHeight < 1.0);
    CHECK(std::abs(sim_.registry().transform(id_)->z) < 1.0);
}

TEST(DoorObstructsForSolidEntity)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 0.0, false);
    world_.sectors[1].ceilingHeight = 0.0;
    world_.sectors[1].floorHeight = 0.0;
    world_.sectors[1].tag = 1;
    Simulation::Trigger trigger_;
    trigger_.segment = 2;
    trigger_.kind = Simulation::TriggerKind::Use;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::DoorOpenWaitClose;
    trigger_.action.tag = 1;
    trigger_.action.speed = 70.0;
    trigger_.action.waitSeconds = 0.15;
    trigger_.action.manual = true;
    world_.triggers.push_back(trigger_);

    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world_));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    sim_.tick({});
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick({});
    }
    (void)sim_.spawnEntity(solidAt(272.0, 128.0, 0.0, 12.0, 42.0));
    bool reversed_ = false;
    for (int i_ = 0; i_ < 200; ++i_) {
        sim_.tick({});
        if (!sim_.world().doors.empty() &&
            sim_.world().doors[0].phase == Simulation::DoorPhase::Opening) {
            reversed_ = true;
            break;
        }
    }
    CHECK(reversed_ || sim_.world().sectors[1].ceilingHeight > 8.0);
}
