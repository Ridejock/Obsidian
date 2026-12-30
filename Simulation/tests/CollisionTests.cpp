// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Collision.h>
#include <Simulation/Config.h>
#include <Simulation/Simulator.h>

#include <cmath>
#include <utility>

namespace {

Simulation::Simulator makeSim(Simulation::World world)
{
    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world));
    return sim_;
}

void runTicks(Simulation::Simulator& sim, int count, Simulation::MoveCommand command)
{
    for (int i_ = 0; i_ < count; ++i_) {
        sim.tick(command);
    }
}

[[nodiscard]] bool insideRoom(const Simulation::PlayerState& player, double radius, double size)
{
    return player.x >= radius - 0.05 && player.y >= radius - 0.05 &&
           player.x <= size - radius + 0.05 && player.y <= size - radius + 0.05;
}

} // namespace

TEST(SolidWallCannotBePenetrated)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(128.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    command_.run = true;
    runTicks(sim_, 400, command_);
    const Simulation::PlayerState& player_ = sim_.player();
    CHECK(insideRoom(player_, sim_.config().player.radius, 256.0));
    CHECK(player_.x <= 256.0 - sim_.config().player.radius + 0.05);
    CHECK(player_.x >= 256.0 - sim_.config().player.radius - 0.05);
}

TEST(WallSlidingPreservesTangentialMovement)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(230.0, 64.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    command_.strafe = -1.0;
    const double startY_ = sim_.player().y;
    runTicks(sim_, 80, command_);
    const Simulation::PlayerState& player_ = sim_.player();
    CHECK(insideRoom(player_, sim_.config().player.radius, 256.0));
    CHECK(player_.y > startY_ + 8.0);
    CHECK(player_.x <= 256.0 - sim_.config().player.radius + 0.05);
}

TEST(HighSpeedMovementDoesNotTunnel)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom(64.0));
    Simulation::SimulationConfig config_ = sim_.config();
    config_.player.walkSpeed = 20000.0;
    config_.player.runSpeed = 20000.0;
    sim_.setConfig(config_);
    CHECK(sim_.spawn(32.0, 32.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    sim_.tick(command_);
    const Simulation::PlayerState& player_ = sim_.player();
    CHECK(insideRoom(player_, sim_.config().player.radius, 64.0));
    CHECK(player_.x < 64.0);
}

TEST(CornerDoesNotPenetrateOrOscillate)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(220.0, 220.0, 45.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 40, command_);
    const Simulation::PlayerState first_ = sim_.player();
    CHECK(insideRoom(first_, sim_.config().player.radius, 256.0));
    runTicks(sim_, 40, command_);
    const Simulation::PlayerState second_ = sim_.player();
    CHECK(insideRoom(second_, sim_.config().player.radius, 256.0));
    CHECK(std::abs(second_.x - first_.x) < 0.25);
    CHECK(std::abs(second_.y - first_.y) < 0.25);
}

TEST(BlockingLinedefStopsThePlayer)
{
    Simulation::Simulator sim_ = makeSim(Geom::twoRooms(0.0, 128.0, true));
    CHECK(sim_.spawn(128.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 300, command_);
    CHECK(sim_.player().x <= 256.0 - sim_.config().player.radius + 0.05);
}

TEST(OpenPortalCanBeCrossed)
{
    Simulation::Simulator sim_ = makeSim(Geom::twoRooms(0.0, 128.0, false));
    CHECK(sim_.spawn(128.0, 128.0, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 300, command_);
    CHECK(sim_.player().x > 256.0);
    CHECK(sim_.player().x < 512.0 - sim_.config().player.radius + 0.05);
}

[[nodiscard]] bool noPenetration(const Simulation::World& world, const Simulation::PlayerState& player,
                                 double radius)
{
    for (const Simulation::Segment& segment_ : world.segments) {
        if (!Simulation::segmentSolid(segment_)) {
            continue;
        }
        if (Simulation::distancePointSegment({player.x, player.y}, segment_) < radius - 1.0e-4) {
            return false;
        }
    }
    return true;
}

void checkCorridor(double width, double yaw, bool shouldPass)
{
    Simulation::World world_ = Geom::corridor(width);
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(48.0, 64.0, yaw));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(sim_, 400, command_);
    CHECK(noPenetration(world_, sim_.player(), sim_.config().player.radius));
    if (shouldPass) {
        CHECK(sim_.player().x > 170.0);
    } else {
        CHECK(sim_.player().x < 120.0);
    }
}

TEST(ExactFitCorridorUsesPhysicalRadius)
{
    const double diameter_ = 32.0;
    checkCorridor(diameter_ - 0.01, 0.0, false);
    checkCorridor(diameter_, 0.0, true);
    checkCorridor(diameter_ + 0.01, 0.0, true);
    checkCorridor(diameter_ - 0.01, 12.0, false);
    checkCorridor(diameter_, 12.0, true);
    checkCorridor(diameter_ + 0.01, 12.0, true);
}

void checkOffsetPassage(Simulation::World world, double startX, double centreY, double passX,
                        bool run)
{
    const double offsets_[] = {0.001, 0.5, 2.0, 6.0};
    for (double offset_ : offsets_) {
        for (double sign_ : {1.0, -1.0}) {
            Simulation::Simulator sim_ = makeSim(world);
            CHECK(sim_.spawn(startX, centreY + sign_ * offset_, 0.0));
            Simulation::MoveCommand command_;
            command_.forward = 1.0;
            command_.run = run;
            runTicks(sim_, run ? 240 : 400, command_);
            CHECK(sim_.player().x > passX);
            CHECK(noPenetration(world, sim_.player(), sim_.config().player.radius));
        }
    }
}

TEST(OffCentreExactFitOpeningsPass)
{
    checkOffsetPassage(Geom::doorway(32.0), 64.0, 64.0, 140.0, false);
    checkOffsetPassage(Geom::doorway(32.0), 64.0, 64.0, 140.0, true);
    checkOffsetPassage(Geom::pillarGap(32.0), 64.0, 128.0, 140.0, false);
    checkOffsetPassage(Geom::pillarGap(32.0), 64.0, 128.0, 140.0, true);
    checkOffsetPassage(Geom::corridor(32.0), 48.0, 64.0, 170.0, false);
    checkOffsetPassage(Geom::corridor(32.0), 48.0, 64.0, 170.0, true);

    Simulation::Simulator blocked_ = makeSim(Geom::doorway(31.99));
    CHECK(blocked_.spawn(64.0, 64.5, 0.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    runTicks(blocked_, 300, command_);
    CHECK(blocked_.player().x < 128.0);
    CHECK(noPenetration(Geom::doorway(31.99), blocked_.player(), blocked_.config().player.radius));
}

TEST(ExactFitDoorwayAndPillarGap)
{
    const double diameter_ = 32.0;
    {
        Simulation::World world_ = Geom::doorway(diameter_);
        Simulation::Simulator sim_ = makeSim(world_);
        CHECK(sim_.spawn(64.0, 64.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        runTicks(sim_, 300, command_);
        CHECK(sim_.player().x > 140.0);
        CHECK(noPenetration(world_, sim_.player(), sim_.config().player.radius));
    }
    {
        Simulation::World world_ = Geom::pillarGap(diameter_);
        Simulation::Simulator sim_ = makeSim(world_);
        CHECK(sim_.spawn(64.0, 128.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        runTicks(sim_, 300, command_);
        CHECK(sim_.player().x > 140.0);
        CHECK(noPenetration(world_, sim_.player(), sim_.config().player.radius));
    }
}

void holdIntoCorner(Simulation::World world, double x, double y, double yaw, bool expectSlide,
                    double slideXSign, double slideYSign)
{
    Simulation::Simulator sim_ = makeSim(world);
    CHECK(sim_.spawn(x, y, yaw));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    Simulation::PlayerState prev_ = sim_.player();
    double maxJump_ = 0.0;
    for (int i_ = 0; i_ < 180; ++i_) {
        sim_.tick(command_);
        const Simulation::PlayerState& now_ = sim_.player();
        CHECK(noPenetration(world, now_, sim_.config().player.radius));
        const double jump_ = std::hypot(now_.x - prev_.x, now_.y - prev_.y);
        if (jump_ > maxJump_) {
            maxJump_ = jump_;
        }
        prev_ = now_;
    }
    CHECK(maxJump_ < 4.0);
    const Simulation::PlayerState settled_ = sim_.player();
    runTicks(sim_, 30, command_);
    CHECK(std::abs(sim_.player().x - settled_.x) < 0.05);
    CHECK(std::abs(sim_.player().y - settled_.y) < 0.05);
    if (expectSlide) {
        CHECK((sim_.player().x - x) * slideXSign + (sim_.player().y - y) * slideYSign > 4.0);
    }
}

TEST(ShallowWallGrazeDoesNotBounceOrOvershoot)
{
    Simulation::World world_ = Geom::closedRoom();
    Simulation::Simulator sim_ = makeSim(world_);
    CHECK(sim_.spawn(64.0, 16.0, -1.0));
    Simulation::MoveCommand command_;
    command_.forward = 1.0;
    const double commanded_ =
        sim_.config().player.walkSpeed * Simulation::tickDuration(sim_.config());
    Simulation::PlayerState prev_ = sim_.player();
    double prevDy_ = 0.0;
    for (int i_ = 0; i_ < 120; ++i_) {
        sim_.tick(command_);
        const Simulation::PlayerState& now_ = sim_.player();
        CHECK(noPenetration(world_, now_, sim_.config().player.radius));
        const double step_ = std::hypot(now_.x - prev_.x, now_.y - prev_.y);
        CHECK(step_ <= commanded_ + 1.0e-6);
        const double dy_ = now_.y - prev_.y;
        if (i_ > 0 && prevDy_ * dy_ < 0.0 && std::abs(prevDy_) > 1.0e-6 && std::abs(dy_) > 1.0e-6) {
            CHECK(false);
        }
        prevDy_ = dy_;
        prev_ = now_;
        CHECK(std::abs(now_.y - sim_.config().player.radius) < 1.0e-4);
    }
}

TEST(ConcaveCornersDoNotStickOrJitter)
{
    holdIntoCorner(Geom::concaveCorner(30.0), 80.0, 80.0, 0.0, false, 0.0, 0.0);
    holdIntoCorner(Geom::concaveCorner(45.0), 80.0, 80.0, 0.0, false, 0.0, 0.0);
    holdIntoCorner(Geom::concaveCorner(120.0), 80.0, 80.0, 0.0, false, 0.0, 0.0);
    {
        Simulation::World world_ = Geom::closedRoom();
        Simulation::Simulator sim_ = makeSim(world_);
        CHECK(sim_.spawn(200.0, 16.0, 0.0));
        Simulation::MoveCommand command_;
        command_.forward = 1.0;
        command_.strafe = 1.0;
        Simulation::PlayerState prev_ = sim_.player();
        for (int i_ = 0; i_ < 180; ++i_) {
            sim_.tick(command_);
            CHECK(noPenetration(world_, sim_.player(), sim_.config().player.radius));
            prev_ = sim_.player();
        }
        const Simulation::PlayerState settled_ = sim_.player();
        CHECK(settled_.x > 230.0);
        CHECK(settled_.y < 16.05);
        runTicks(sim_, 30, command_);
        CHECK(std::abs(sim_.player().x - settled_.x) < 0.05);
        CHECK(std::abs(sim_.player().y - settled_.y) < 0.05);
        (void)prev_;
    }
}
