// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Activate.h>
#include <Simulation/Mover.h>
#include <Simulation/Simulator.h>

#include <cmath>
#include <utility>

namespace {

Simulation::World doorWorld()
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
    trigger_.action.waitSeconds = 0.25;
    trigger_.action.manual = true;
    world_.triggers.push_back(trigger_);
    return world_;
}

Simulation::World liftWorld()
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
    return world_;
}

Simulation::Simulator makeSim(Simulation::World world)
{
    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world));
    return sim_;
}

void ticks(Simulation::Simulator& sim, int count, Simulation::MoveCommand command = {})
{
    for (int i_ = 0; i_ < count; ++i_) {
        sim.tick(command);
    }
}

} // namespace

TEST(DoorCycleOpensWaitsAndCloses)
{
    Simulation::Simulator sim_ = makeSim(doorWorld());
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    sim_.tick({});
    CHECK(!sim_.world().doors.empty());
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Opening);
    bool sawOpen_ = false;
    bool sawClosed_ = false;
    bool sawHigh_ = false;
    for (int i_ = 0; i_ < 1200; ++i_) {
        sim_.tick({});
        if (sim_.world().sectors[1].ceilingHeight > 50.0) {
            sawHigh_ = true;
        }
        if (sim_.world().doors[0].phase == Simulation::DoorPhase::Open) {
            sawOpen_ = true;
        }
        if (sawOpen_ && sim_.world().doors[0].phase == Simulation::DoorPhase::Closed) {
            sawClosed_ = true;
            break;
        }
    }
    CHECK(sawHigh_);
    CHECK(sawOpen_);
    CHECK(sawClosed_);
    CHECK(std::abs(sim_.world().sectors[1].ceilingHeight - sim_.world().sectors[1].floorHeight) <
          1.0e-6);
}

TEST(DoorObstructionReversesWithoutPenetration)
{
    Simulation::Simulator sim_ = makeSim(doorWorld());
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    sim_.tick({});
    ticks(sim_, 300);
    CHECK(sim_.world().sectors[1].ceilingHeight > 56.0);
    Simulation::PlayerState pose_ = sim_.player();
    pose_.x = 280.0;
    pose_.z = 0.0;
    sim_.setPlayer(pose_);
    sim_.tick(use_);
    sim_.tick({});
    const double startCeil_ = sim_.world().sectors[1].ceilingHeight;
    ticks(sim_, 200);
    CHECK(sim_.player().z + 56.0 <= sim_.world().sectors[1].ceilingHeight + 1.0e-4);
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Opening ||
          sim_.world().doors[0].phase == Simulation::DoorPhase::Open);
    CHECK(sim_.world().sectors[1].ceilingHeight + 1.0e-6 >= startCeil_ - 60.0);
}

TEST(DoorCollisionOpensPassage)
{
    Simulation::Simulator sim_ = makeSim(doorWorld());
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    ticks(sim_, 80, walk_);
    CHECK(sim_.player().x < 250.0);
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    ticks(sim_, 300);
    CHECK(sim_.world().sectors[1].ceilingHeight >= 56.0);
    ticks(sim_, 200, walk_);
    CHECK(sim_.player().x > 270.0);
}

TEST(LiftTransportsGroundedPlayer)
{
    Simulation::World world_ = liftWorld();
    world_.segments.push_back(Geom::wall(150.0, 16.0, 150.0, 112.0, 1, 1, false));
    world_.triggers[0].segment = static_cast<int>(world_.segments.size() - 1);
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(140.0, 64.0, 0.0));
    CHECK(std::abs(sim_.player().z - 64.0) < 1.0e-6);
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    ticks(sim_, 20, walk_);
    ticks(sim_, 8);
    bool moved_ = false;
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick({});
        if (sim_.player().z < 60.0) {
            moved_ = true;
        }
        if (moved_ && sim_.player().grounded && std::abs(sim_.player().z) < 1.0e-4) {
            break;
        }
    }
    CHECK(moved_);
    CHECK(sim_.player().grounded);
    CHECK(std::abs(sim_.player().eyeOffset) < 1.0e-9);
}

TEST(RisingFloorStopsUnderLowCeiling)
{
    Simulation::World world_ = liftWorld();
    world_.sectors[1].floorHeight = 0.0;
    world_.sectors[1].ceilingHeight = 80.0;
    world_.sectors[2].floorHeight = 64.0;
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(160.0, 64.0, 0.0));
    Simulation::Action action_;
    action_.kind = Simulation::ActionKind::LiftRaise;
    action_.speed = 70.0;
    action_.waitSeconds = 0.1;
    const int lift_ = Simulation::ensureLift(const_cast<Simulation::World&>(sim_.world()), 1, action_);
    CHECK(lift_ >= 0);
    Simulation::World copy_ = sim_.world();
    copy_.lifts[static_cast<std::size_t>(lift_)].high = 64.0;
    copy_.lifts[static_cast<std::size_t>(lift_)].low = 0.0;
    copy_.lifts[static_cast<std::size_t>(lift_)].autoReturn = false;
    copy_.lifts[static_cast<std::size_t>(lift_)].phase = Simulation::LiftPhase::Low;
    CHECK(Simulation::activateLift(copy_, lift_));
    sim_.setWorld(copy_);
    CHECK(sim_.spawn(160.0, 64.0, 0.0));
    ticks(sim_, 400);
    CHECK(sim_.world().sectors[1].ceilingHeight - sim_.world().sectors[1].floorHeight + 1.0e-6 >=
          56.0);
    CHECK(sim_.player().z + 56.0 <= sim_.player().ceilingHeight + 1.0e-4);
}

TEST(DistantUseIsRejected)
{
    Simulation::Simulator sim_ = makeSim(doorWorld());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    CHECK(sim_.world().doors.empty() ||
          sim_.world().doors[0].phase == Simulation::DoorPhase::Closed);
    CHECK(std::abs(sim_.world().sectors[1].ceilingHeight) < 1.0e-9);
}

TEST(UseCannotPassThroughSolidWall)
{
    Simulation::World world_ = doorWorld();
    world_.segments.push_back(Geom::wall(220.0, 80.0, 220.0, 176.0, 0, 0, true));
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    CHECK(std::abs(sim_.world().sectors[1].ceilingHeight) < 1.0e-9);
}

TEST(OneShotTriggerNeverActivatesTwice)
{
    Simulation::World world_ = doorWorld();
    world_.segments.push_back(Geom::wall(180.0, 32.0, 180.0, 224.0, 0, 0, false));
    world_.triggers[0].segment = static_cast<int>(world_.segments.size() - 1);
    world_.triggers[0].kind = Simulation::TriggerKind::WalkOver;
    world_.triggers[0].repeat = Simulation::RepeatMode::OneShot;
    world_.triggers[0].action.manual = false;
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(160.0, 128.0, 0.0));
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    ticks(sim_, 30, walk_);
    ticks(sim_, 4);
    CHECK(sim_.world().triggers[0].spent);
    CHECK(!sim_.world().doors.empty());
    const double opened_ = sim_.world().sectors[1].ceilingHeight;
    ticks(sim_, 500);
    CHECK(sim_.world().triggers[0].spent);
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Closed ||
          sim_.world().sectors[1].ceilingHeight <= opened_ + 1.0e-6);
    Simulation::MoveCommand back_;
    back_.forward = -1.0;
    ticks(sim_, 40, back_);
    ticks(sim_, 40, walk_);
    ticks(sim_, 4);
    CHECK(sim_.world().triggers[0].spent);
    if (!sim_.world().doors.empty()) {
        CHECK(sim_.world().doors[0].phase != Simulation::DoorPhase::Opening ||
              sim_.world().sectors[1].ceilingHeight <= opened_ + 8.0);
    }
}

TEST(LinkedSectorsActivateDeterministically)
{
    Simulation::World world_ = doorWorld();
    world_.sectors.push_back({0.0, 0.0, 1});
    world_.triggers[0].kind = Simulation::TriggerKind::Use;
    Simulation::Simulator a_ = makeSim(world_);
    Simulation::Simulator b_ = makeSim(world_);
    CHECK(a_.spawn(200.0, 128.0, 0.0));
    CHECK(b_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    a_.tick(use_);
    b_.tick(use_);
    ticks(a_, 20);
    ticks(b_, 20);
    CHECK(a_.world().sectors[1].ceilingHeight == b_.world().sectors[1].ceilingHeight);
    CHECK(a_.world().sectors[2].ceilingHeight == b_.world().sectors[2].ceilingHeight);
    CHECK(a_.world().doors.size() == b_.world().doors.size());
}

TEST(ConflictingMoversLeaveValidSector)
{
    Simulation::World world_ = doorWorld();
    Simulation::Action action_;
    action_.kind = Simulation::ActionKind::DoorOpenStay;
    action_.speed = 70.0;
    action_.stayOpen = true;
    const int door_ = Simulation::ensureDoor(world_, 1, action_);
    CHECK(door_ >= 0);
    CHECK(Simulation::activateDoor(world_, door_, false));
    Simulation::SectorMover conflict_;
    conflict_.sector = 1;
    conflict_.plane = Simulation::MovePlane::Ceiling;
    conflict_.targetHeight = 0.0;
    conflict_.speed = 70.0;
    CHECK_EQ(Simulation::startMover(world_, conflict_), -1);
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    ticks(sim_, 20);
    CHECK(sim_.world().sectors[1].ceilingHeight >= sim_.world().sectors[1].floorHeight);
    CHECK(sim_.world().sectors[1].ceilingHeight <= 128.0);
}

Simulation::World splitLiftWorld(double liftFloor)
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 192.0, 0});
    world_.sectors.push_back({liftFloor, 192.0, 2});
    Geom::addBox(world_, 0.0, 0.0, 128.0, 128.0, 0);
    world_.segments[2] = Geom::wall(128.0, 128.0, 128.0, 0.0, 0, 1, false);
    world_.segments.push_back(Geom::wall(128.0, 128.0, 256.0, 128.0, 1));
    world_.segments.push_back(Geom::wall(256.0, 128.0, 256.0, 0.0, 1));
    world_.segments.push_back(Geom::wall(256.0, 0.0, 128.0, 0.0, 1));
    return world_;
}

void startLift(Simulation::Simulator& sim, double high, double low, bool down)
{
    Simulation::World world_ = sim.world();
    Simulation::Action action_;
    action_.kind = down ? Simulation::ActionKind::LiftLowerWaitRaise
                        : Simulation::ActionKind::LiftRaise;
    action_.speed = 70.0;
    action_.waitSeconds = 10.0;
    const int lift_ = Simulation::ensureLift(world_, 1, action_);
    world_.lifts[static_cast<std::size_t>(lift_)].high = high;
    world_.lifts[static_cast<std::size_t>(lift_)].low = low;
    world_.lifts[static_cast<std::size_t>(lift_)].autoReturn = false;
    world_.lifts[static_cast<std::size_t>(lift_)].phase =
        down ? Simulation::LiftPhase::High : Simulation::LiftPhase::Low;
    CHECK(Simulation::activateLift(world_, lift_));
    const Simulation::PlayerState player_ = sim.player();
    sim.setWorld(world_);
    sim.setPlayer(player_);
}

void assertNoPenetration(const Simulation::Simulator& sim)
{
    const Simulation::PlayerState& player_ = sim.player();
    CHECK(player_.z + 1.0e-6 >= player_.floorHeight);
    CHECK(player_.z + 56.0 <= player_.ceilingHeight + 1.0e-4);
}

void assertRideEyeRest(const Simulation::Simulator& sim)
{
    CHECK(std::abs(sim.player().eyeOffset) < 1.0e-9);
}

TEST(SplitFloorLiftRiseCarriesPlayer)
{
    Simulation::Simulator sim_ = makeSim(splitLiftWorld(0.0));
    CHECK(sim_.spawn(128.0, 64.0, 0.0));
    CHECK(std::abs(sim_.player().z - 0.0) < 1.0e-9);
    startLift(sim_, 32.0, 0.0, false);
    double previousZ_ = sim_.player().z;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick({});
        assertNoPenetration(sim_);
        assertRideEyeRest(sim_);
        CHECK(sim_.player().z + 1.0e-9 >= previousZ_);
        previousZ_ = sim_.player().z;
        CHECK(sim_.player().grounded);
    }
    CHECK(sim_.player().z > 16.0);
    CHECK(std::abs(sim_.player().z - sim_.world().sectors[1].floorHeight) < 1.0e-6);
}

TEST(SplitFloorLiftLowerKeepsStationarySupport)
{
    Simulation::Simulator sim_ = makeSim(splitLiftWorld(32.0));
    CHECK(sim_.spawn(128.0, 64.0, 0.0));
    CHECK(std::abs(sim_.player().z - 32.0) < 1.0e-9);
    startLift(sim_, 32.0, 0.0, true);
    bool handedOver_ = false;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick({});
        assertNoPenetration(sim_);
        assertRideEyeRest(sim_);
        CHECK(sim_.player().grounded);
        if (sim_.world().sectors[1].floorHeight <= 0.0 + 1.0e-9) {
            CHECK(std::abs(sim_.player().z - 0.0) < 1.0e-6);
            handedOver_ = true;
        }
    }
    CHECK(handedOver_ || std::abs(sim_.player().z - 0.0) < 1.0e-6);
    CHECK(std::abs(sim_.player().z - 0.0) < 1.0e-6);
}

TEST(SplitFloorLiftCrossesCleanlyBothDirections)
{
    Simulation::Simulator up_ = makeSim(splitLiftWorld(-16.0));
    CHECK(up_.spawn(128.0, 64.0, 0.0));
    startLift(up_, 16.0, -16.0, false);
    double lastZ_ = up_.player().z;
    for (int i_ = 0; i_ < 80; ++i_) {
        up_.tick({});
        assertNoPenetration(up_);
        assertRideEyeRest(up_);
        CHECK(up_.player().grounded);
        CHECK(std::abs(up_.player().z - lastZ_) < 2.0);
        lastZ_ = up_.player().z;
    }
    CHECK(up_.player().z > 8.0);

    Simulation::Simulator down_ = makeSim(splitLiftWorld(16.0));
    CHECK(down_.spawn(128.0, 64.0, 0.0));
    startLift(down_, 16.0, -16.0, true);
    lastZ_ = down_.player().z;
    for (int i_ = 0; i_ < 80; ++i_) {
        down_.tick({});
        assertNoPenetration(down_);
        assertRideEyeRest(down_);
        CHECK(down_.player().grounded);
        CHECK(std::abs(down_.player().z - lastZ_) < 2.0);
        lastZ_ = down_.player().z;
        if (down_.world().sectors[1].floorHeight <= 0.0 + 1.0e-9) {
            CHECK(std::abs(down_.player().z - 0.0) < 1.0e-6);
        }
    }
    CHECK(std::abs(down_.player().z - 0.0) < 1.0e-6);

    Simulation::Simulator a_ = makeSim(splitLiftWorld(-16.0));
    Simulation::Simulator b_ = makeSim(splitLiftWorld(-16.0));
    CHECK(a_.spawn(128.0, 64.0, 0.0));
    CHECK(b_.spawn(128.0, 64.0, 0.0));
    startLift(a_, 16.0, -16.0, false);
    startLift(b_, 16.0, -16.0, false);
    ticks(a_, 40);
    ticks(b_, 40);
    CHECK(a_.player().z == b_.player().z);
}

TEST(EqualHeightPrefersStationaryFloor)
{
    Simulation::World world_ = splitLiftWorld(0.0);
    Simulation::SectorMover mover_;
    mover_.sector = 1;
    mover_.plane = Simulation::MovePlane::Floor;
    mover_.targetHeight = -16.0;
    mover_.speed = 70.0;
    CHECK(Simulation::startMover(world_, mover_) >= 0);
    const Simulation::Support support_ = Simulation::querySupport(world_, 128.0, 64.0, 16.0);
    CHECK(support_.valid);
    CHECK_EQ(support_.sector, 0);
    CHECK(std::abs(support_.floorHeight - 0.0) < 1.0e-9);
}

Simulation::World thinDoorWorld()
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 128.0, 0});
    world_.sectors.push_back({0.0, 0.0, 1});
    world_.sectors.push_back({0.0, 128.0, 0});
    Geom::addBox(world_, 0.0, 0.0, 192.0, 128.0, 0);
    world_.segments[2] = Geom::wall(192.0, 128.0, 192.0, 0.0, 0, 1, false);
    world_.segments.push_back(Geom::wall(192.0, 128.0, 224.0, 128.0, 1));
    world_.segments.push_back(Geom::wall(224.0, 128.0, 224.0, 0.0, 1, 2, false));
    world_.segments.push_back(Geom::wall(224.0, 0.0, 192.0, 0.0, 1));
    world_.segments.push_back(Geom::wall(224.0, 128.0, 416.0, 128.0, 2));
    world_.segments.push_back(Geom::wall(416.0, 128.0, 416.0, 0.0, 2));
    world_.segments.push_back(Geom::wall(416.0, 0.0, 224.0, 0.0, 2));
    Simulation::Trigger trigger_;
    trigger_.segment = 2;
    trigger_.kind = Simulation::TriggerKind::Use;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::DoorOpenStay;
    trigger_.action.tag = 1;
    trigger_.action.speed = 70.0;
    trigger_.action.stayOpen = true;
    trigger_.action.manual = true;
    world_.triggers.push_back(trigger_);
    return world_;
}

void openDoorFully(Simulation::Simulator& sim)
{
    Simulation::MoveCommand use_;
    use_.use = true;
    sim.tick(use_);
    sim.tick({});
    ticks(sim, 400);
    CHECK(sim.world().sectors[1].ceilingHeight >= 56.0);
}

void beginClose(Simulation::Simulator& sim)
{
    Simulation::MoveCommand use_;
    use_.use = true;
    sim.tick(use_);
    sim.tick({});
    CHECK(sim.world().doors[0].phase == Simulation::DoorPhase::Closing ||
          sim.world().doors[0].phase == Simulation::DoorPhase::Open);
}

TEST(ClosingDoorReversesWhenPlayerWalksIn)
{
    Simulation::Simulator sim_ = makeSim(thinDoorWorld());
    CHECK(sim_.spawn(160.0, 64.0, 0.0));
    openDoorFully(sim_);
    beginClose(sim_);
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    for (int i_ = 0; i_ < 200; ++i_) {
        sim_.tick(walk_);
        assertNoPenetration(sim_);
        if (sim_.player().x > 192.0 && sim_.player().x < 224.0) {
            CHECK(sim_.world().sectors[1].ceilingHeight + 1.0e-4 >= sim_.player().z + 56.0);
        }
    }
}

TEST(ClosingDoorBlocksWhenClearanceDropsBelowHeight)
{
    Simulation::Simulator sim_ = makeSim(thinDoorWorld());
    CHECK(sim_.spawn(170.0, 64.0, 0.0));
    openDoorFully(sim_);
    beginClose(sim_);
    while (sim_.world().sectors[1].ceilingHeight >= 56.0) {
        sim_.tick({});
        assertNoPenetration(sim_);
    }
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    for (int i_ = 0; i_ < 40; ++i_) {
        sim_.tick(walk_);
        assertNoPenetration(sim_);
        if (sim_.world().sectors[1].ceilingHeight + 1.0e-6 < 56.0) {
            CHECK(sim_.player().x < 192.0);
        }
    }
}

TEST(ClosingDoorReversesWhenPlayerWalksOut)
{
    Simulation::Simulator sim_ = makeSim(thinDoorWorld());
    CHECK(sim_.spawn(160.0, 64.0, 0.0));
    openDoorFully(sim_);
    Simulation::PlayerState pose_ = sim_.player();
    pose_.x = 208.0;
    sim_.setPlayer(pose_);
    beginClose(sim_);
    Simulation::MoveCommand walk_;
    walk_.forward = -1.0;
    for (int i_ = 0; i_ < 80; ++i_) {
        sim_.tick(walk_);
        assertNoPenetration(sim_);
    }
}

TEST(SprintingThroughClosingDoorNeverPenetrates)
{
    Simulation::Simulator sim_ = makeSim(thinDoorWorld());
    CHECK(sim_.spawn(150.0, 64.0, 0.0));
    openDoorFully(sim_);
    beginClose(sim_);
    Simulation::MoveCommand run_;
    run_.forward = 1.0;
    run_.run = true;
    for (int i_ = 0; i_ < 180; ++i_) {
        sim_.tick(run_);
        assertNoPenetration(sim_);
        CHECK(sim_.player().z + 56.0 <= sim_.player().ceilingHeight + 1.0e-4);
    }
}

TEST(HoldingUseDoesNotRetrigger)
{
    Simulation::Simulator sim_ = makeSim(thinDoorWorld());
    CHECK(sim_.spawn(160.0, 64.0, 0.0));
    Simulation::MoveCommand hold_;
    hold_.use = true;
    sim_.tick(hold_);
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Opening);
    ticks(sim_, 20, hold_);
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Opening ||
          sim_.world().doors[0].phase == Simulation::DoorPhase::Open);
}

void burstPresses(int period, Simulation::Simulator& sim)
{
    Simulation::MoveCommand press_;
    press_.use = true;
    for (int i_ = 0; i_ < 600; ++i_) {
        if (i_ % period == 0) {
            sim.tick(press_);
            sim.tick({});
        } else {
            sim.tick({});
        }
        const double ceil_ = sim.world().sectors[1].ceilingHeight;
        CHECK(ceil_ + 1.0e-6 >= sim.world().doors[0].closedHeight);
        CHECK(ceil_ <= sim.world().doors[0].openHeight + 1.0e-6);
        int active_ = 0;
        for (const Simulation::SectorMover& mover_ : sim.world().movers) {
            if (mover_.active && mover_.sector == 1 &&
                mover_.plane == Simulation::MovePlane::Ceiling) {
                ++active_;
            }
        }
        CHECK(active_ <= 1);
        assertNoPenetration(sim);
    }
}

TEST(RepeatedUseBurstsStayDeterministic)
{
    const int periods_[] = {1, 2, 5, 13};
    for (const int period_ : periods_) {
        Simulation::Simulator a_ = makeSim(thinDoorWorld());
        Simulation::Simulator b_ = makeSim(thinDoorWorld());
        CHECK(a_.spawn(160.0, 64.0, 0.0));
        CHECK(b_.spawn(160.0, 64.0, 0.0));
        burstPresses(period_, a_);
        burstPresses(period_, b_);
        CHECK(a_.world().sectors[1].ceilingHeight == b_.world().sectors[1].ceilingHeight);
        CHECK(a_.world().doors[0].phase == b_.world().doors[0].phase);
        CHECK(Simulation::playerStatesEqual(a_.player(), b_.player()));
    }
}

TEST(FlushClosedDoorKeepsNormalEyeHeight)
{
    Simulation::Simulator sim_ = makeSim(doorWorld());
    CHECK(sim_.spawn(240.0, 128.0, 0.0));
    CHECK(std::abs(sim_.player().x - 240.0) < 1.0e-6);
    sim_.tick({});
    CHECK(std::abs(sim_.cameraPose().z - (sim_.player().z + 41.0)) < 1.0e-6);
    CHECK(sim_.cameraPose().z > sim_.player().z);
    const Simulation::Support support_ =
        Simulation::querySupport(sim_.world(), 240.0, 128.0, 16.0);
    CHECK(std::abs(support_.ceilingHeight - 128.0) < 1.0e-6);
}

TEST(FlushOutsideClosingDoorLetsItClose)
{
    Simulation::World world_ = doorWorld();
    world_.triggers[0].action.stayOpen = true;
    world_.triggers[0].action.kind = Simulation::ActionKind::DoorOpenStay;
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    sim_.tick({});
    ticks(sim_, 300);
    CHECK(sim_.world().sectors[1].ceilingHeight > 56.0);
    Simulation::PlayerState pose_ = sim_.player();
    pose_.x = 240.0;
    sim_.setPlayer(pose_);
    sim_.tick(use_);
    sim_.tick({});
    ticks(sim_, 400);
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Closed);
    CHECK(std::abs(sim_.world().sectors[1].ceilingHeight - sim_.world().sectors[1].floorHeight) <
          1.0e-6);
}

TEST(SlightlyInsideClosingDoorReverses)
{
    Simulation::World world_ = doorWorld();
    world_.triggers[0].action.stayOpen = true;
    world_.triggers[0].action.kind = Simulation::ActionKind::DoorOpenStay;
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    sim_.tick({});
    ticks(sim_, 300);
    Simulation::PlayerState pose_ = sim_.player();
    pose_.x = 240.001;
    sim_.setPlayer(pose_);
    sim_.tick(use_);
    sim_.tick({});
    ticks(sim_, 200);
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Opening ||
          sim_.world().doors[0].phase == Simulation::DoorPhase::Open);
    CHECK(sim_.player().z + 56.0 <= sim_.player().ceilingHeight + 1.0e-4);
}

Simulation::World walkLineWorld(Simulation::RepeatMode repeat)
{
    Simulation::World world_ = Geom::closedRoom(256.0);
    world_.segments.push_back(Geom::wall(100.0, 16.0, 100.0, 240.0, 0, 0, false));
    Simulation::Trigger trigger_;
    trigger_.segment = static_cast<int>(world_.segments.size() - 1);
    trigger_.kind = Simulation::TriggerKind::WalkOver;
    trigger_.repeat = repeat;
    trigger_.action.kind = Simulation::ActionKind::DoorOpenStay;
    trigger_.action.tag = 0;
    trigger_.action.stayOpen = true;
    world_.triggers.push_back(trigger_);
    return world_;
}

TEST(WalkOverFiresOnceWhenTickLandsOnLine)
{
    Simulation::Simulator sim_ = makeSim(walkLineWorld(Simulation::RepeatMode::Repeatable));
    CHECK(sim_.spawn(98.0, 128.0, 0.0));
    Simulation::PlayerState pose_ = sim_.player();
    pose_.x = 98.0;
    sim_.setPlayer(pose_);
    Simulation::MoveCommand run_;
    run_.forward = 1.0;
    run_.run = true;
    sim_.tick(run_);
    CHECK(std::abs(sim_.player().x - 100.0) < 1.0e-9);
    sim_.tick(run_);
    CHECK(std::abs(sim_.player().x - 102.0) < 1.0e-9);
    sim_.tick({});
    CHECK(!sim_.world().doors.empty());
    const double opened_ = sim_.world().sectors[0].ceilingHeight;
    ticks(sim_, 20);
    CHECK(sim_.world().sectors[0].ceilingHeight == opened_ ||
          sim_.world().doors[0].phase == Simulation::DoorPhase::Open ||
          sim_.world().doors[0].phase == Simulation::DoorPhase::Opening);
    CHECK_EQ(sim_.world().pendingCrossings.size(), static_cast<std::size_t>(0));
}

TEST(WalkOverLandAndBackFiresOnce)
{
    Simulation::Simulator sim_ = makeSim(walkLineWorld(Simulation::RepeatMode::OneShot));
    CHECK(sim_.spawn(98.0, 128.0, 0.0));
    Simulation::PlayerState pose_ = sim_.player();
    pose_.x = 98.0;
    sim_.setPlayer(pose_);
    Simulation::MoveCommand run_;
    run_.forward = 1.0;
    run_.run = true;
    sim_.tick(run_);
    CHECK(std::abs(sim_.player().x - 100.0) < 1.0e-9);
    Simulation::MoveCommand back_;
    back_.forward = -1.0;
    back_.run = true;
    sim_.tick(back_);
    CHECK(std::abs(sim_.player().x - 98.0) < 1.0e-9);
    sim_.tick({});
    CHECK(sim_.world().triggers[0].spent);
    CHECK(!sim_.world().doors.empty());
}

TEST(UseAimRayHitsWideDoorOutsideClosestPointCone)
{
    Simulation::World world_ = doorWorld();
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(216.0, 40.0, 40.0));
    Simulation::PlayerState pose_ = sim_.player();
    pose_.x = 216.0;
    pose_.y = 40.0;
    pose_.yaw = 40.0;
    sim_.setPlayer(pose_);
    CHECK(Simulation::findUseTarget(sim_.world(), sim_.player(), sim_.config()) >= 0);
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    CHECK(!sim_.world().doors.empty());
}

TEST(InteractiveDeterminismMatchesCommandStream)
{
    Simulation::Simulator a_ = makeSim(doorWorld());
    Simulation::Simulator b_ = makeSim(doorWorld());
    CHECK(a_.spawn(200.0, 128.0, 0.0));
    CHECK(b_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    a_.tick(use_);
    b_.tick(use_);
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    ticks(a_, 50, walk_);
    ticks(b_, 50, walk_);
    CHECK(Simulation::playerStatesEqual(a_.player(), b_.player()));
    CHECK(a_.world().sectors[1].ceilingHeight == b_.world().sectors[1].ceilingHeight);
    CHECK(a_.snapshot().version == b_.snapshot().version);
}
