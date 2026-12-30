// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Collision.h>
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
    CHECK(player_.x >= 256.0 - sim_.config().player.radius - sim_.config().skin - 0.5);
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
