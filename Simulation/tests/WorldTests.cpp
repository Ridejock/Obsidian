// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/World.h>

#include <cmath>

TEST(ClosedRoomFindsInteriorSector)
{
    const Simulation::World world_ = Geom::closedRoom();
    CHECK(Simulation::worldValid(world_));
    const auto sector_ = Simulation::findSector(world_, 128.0, 128.0);
    CHECK(sector_.has_value());
    CHECK_EQ(*sector_, 0);
}

TEST(SupportUsesHighestFloorAndLowestCeilingAtBoundary)
{
    Simulation::World world_ = Geom::twoRooms(16.0, 96.0, false);
    const Simulation::Support mid_ = Simulation::querySupport(world_, 128.0, 128.0, 16.0);
    CHECK(mid_.valid);
    CHECK_EQ(mid_.sector, 0);
    CHECK(std::abs(mid_.floorHeight - 0.0) < 1e-9);
    CHECK(std::abs(mid_.ceilingHeight - 128.0) < 1e-9);

    const Simulation::Support edge_ = Simulation::querySupport(world_, 250.0, 128.0, 16.0);
    CHECK(edge_.valid);
    CHECK(std::abs(edge_.floorHeight - 16.0) < 1e-9);
    CHECK(std::abs(edge_.ceilingHeight - 96.0) < 1e-9);

    const Simulation::Support far_ = Simulation::querySupport(world_, 400.0, 128.0, 16.0);
    CHECK(far_.valid);
    CHECK_EQ(far_.sector, 1);
    CHECK(std::abs(far_.floorHeight - 16.0) < 1e-9);
    CHECK(std::abs(far_.ceilingHeight - 96.0) < 1e-9);
}

TEST(TangentContactDoesNotPullNeighbourCeiling)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 0.0, false);
    const Simulation::Support flush_ = Simulation::querySupport(world_, 240.0, 128.0, 16.0);
    CHECK(flush_.valid);
    CHECK(std::abs(flush_.ceilingHeight - 128.0) < 1e-9);
    CHECK(!Simulation::playerOverlapsSector(world_, 240.0, 128.0, 16.0, 1));
    CHECK(Simulation::playerOverlapsSector(world_, 240.001, 128.0, 16.0, 1));
}

TEST(OneSidedAndBlockingSegmentsAreSolid)
{
    Simulation::Segment oneSided_ = Geom::wall(0.0, 0.0, 10.0, 0.0, 0);
    Simulation::Segment portal_ = Geom::wall(0.0, 0.0, 10.0, 0.0, 0, 1, false);
    Simulation::Segment blocked_ = Geom::wall(0.0, 0.0, 10.0, 0.0, 0, 1, true);
    CHECK(Simulation::segmentSolid(oneSided_));
    CHECK(!Simulation::segmentSolid(portal_));
    CHECK(Simulation::segmentSolid(blocked_));
}
