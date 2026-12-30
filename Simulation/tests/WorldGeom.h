// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/World.h>

#include <cmath>

namespace Geom {

inline Simulation::Segment wall(double x0, double y0, double x1, double y1, int front,
                                int back = -1, bool blocking = false)
{
    Simulation::Segment segment_;
    segment_.a = {x0, y0};
    segment_.b = {x1, y1};
    segment_.frontSector = front;
    segment_.backSector = back;
    segment_.blocking = blocking;
    return segment_;
}

// Clockwise outline so the interior lies on the right/front side, matching
// classic linedef orientation.
inline void addBox(Simulation::World& world, double minX, double minY, double maxX, double maxY,
                   int sector)
{
    world.segments.push_back(wall(minX, minY, minX, maxY, sector));
    world.segments.push_back(wall(minX, maxY, maxX, maxY, sector));
    world.segments.push_back(wall(maxX, maxY, maxX, minY, sector));
    world.segments.push_back(wall(maxX, minY, minX, minY, sector));
}

inline Simulation::World closedRoom(double size = 256.0, double floor = 0.0, double ceiling = 128.0)
{
    Simulation::World world_;
    world_.sectors.push_back({floor, ceiling});
    addBox(world_, 0.0, 0.0, size, size, 0);
    return world_;
}

inline Simulation::World twoRooms(double openingFloorBack, double openingCeilBack, bool blocking)
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 128.0});
    world_.sectors.push_back({openingFloorBack, openingCeilBack});
    addBox(world_, 0.0, 0.0, 256.0, 256.0, 0);
    // East wall of room 0 becomes the portal. Clockwise order stores it at
    // index 2: (256,256) -> (256,0), front = room 0, back = room 1.
    world_.segments[2] = wall(256.0, 256.0, 256.0, 0.0, 0, 1, blocking);
    world_.segments.push_back(wall(256.0, 256.0, 512.0, 256.0, 1));
    world_.segments.push_back(wall(512.0, 256.0, 512.0, 0.0, 1));
    world_.segments.push_back(wall(512.0, 0.0, 256.0, 0.0, 1));
    return world_;
}

inline Simulation::World stairs()
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 192.0});
    world_.sectors.push_back({16.0, 192.0});
    world_.sectors.push_back({32.0, 192.0});
    world_.sectors.push_back({48.0, 192.0});
    addBox(world_, 0.0, 0.0, 128.0, 128.0, 0);
    world_.segments[2] = wall(128.0, 128.0, 128.0, 0.0, 0, 1, false);

    world_.segments.push_back(wall(128.0, 128.0, 160.0, 128.0, 1));
    world_.segments.push_back(wall(160.0, 128.0, 160.0, 0.0, 1, 2, false));
    world_.segments.push_back(wall(160.0, 0.0, 128.0, 0.0, 1));

    world_.segments.push_back(wall(160.0, 128.0, 192.0, 128.0, 2));
    world_.segments.push_back(wall(192.0, 128.0, 192.0, 0.0, 2, 3, false));
    world_.segments.push_back(wall(192.0, 0.0, 160.0, 0.0, 2));

    world_.segments.push_back(wall(192.0, 128.0, 256.0, 128.0, 3));
    world_.segments.push_back(wall(256.0, 128.0, 256.0, 0.0, 3));
    world_.segments.push_back(wall(256.0, 0.0, 192.0, 0.0, 3));
    return world_;
}

// Approach room, a corridor of the given width, then an exit room.
inline Simulation::World corridor(double width)
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 128.0});
    const double mid_ = 64.0;
    const double half_ = width * 0.5;
    const double y0_ = mid_ - half_;
    const double y1_ = mid_ + half_;
    // Left room
    world_.segments.push_back(wall(0.0, 0.0, 0.0, 128.0, 0));
    world_.segments.push_back(wall(0.0, 128.0, 96.0, 128.0, 0));
    world_.segments.push_back(wall(96.0, 128.0, 96.0, y1_, 0));
    world_.segments.push_back(wall(96.0, y0_, 96.0, 0.0, 0));
    world_.segments.push_back(wall(96.0, 0.0, 0.0, 0.0, 0));
    // Corridor
    world_.segments.push_back(wall(96.0, y1_, 160.0, y1_, 0));
    world_.segments.push_back(wall(160.0, y0_, 96.0, y0_, 0));
    // Right room
    world_.segments.push_back(wall(160.0, y1_, 160.0, 128.0, 0));
    world_.segments.push_back(wall(160.0, 128.0, 256.0, 128.0, 0));
    world_.segments.push_back(wall(256.0, 128.0, 256.0, 0.0, 0));
    world_.segments.push_back(wall(256.0, 0.0, 160.0, 0.0, 0));
    world_.segments.push_back(wall(160.0, 0.0, 160.0, y0_, 0));
    return world_;
}

inline Simulation::World doorway(double width)
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 128.0});
    world_.sectors.push_back({0.0, 128.0});
    addBox(world_, 0.0, 0.0, 128.0, 128.0, 0);
    const double mid_ = 64.0;
    const double half_ = width * 0.5;
    const double y0_ = mid_ - half_;
    const double y1_ = mid_ + half_;
    world_.segments[2] = wall(128.0, 128.0, 128.0, y1_, 0);
    world_.segments.push_back(wall(128.0, y1_, 128.0, y0_, 0, 1, false));
    world_.segments.push_back(wall(128.0, y0_, 128.0, 0.0, 0));
    world_.segments.push_back(wall(128.0, 128.0, 256.0, 128.0, 1));
    world_.segments.push_back(wall(256.0, 128.0, 256.0, 0.0, 1));
    world_.segments.push_back(wall(256.0, 0.0, 128.0, 0.0, 1));
    return world_;
}

inline Simulation::World pillarGap(double width)
{
    Simulation::World world_ = closedRoom(256.0);
    const double mid_ = 128.0;
    const double half_ = width * 0.5;
    world_.segments.push_back(wall(128.0, 0.0, 128.0, mid_ - half_, 0));
    world_.segments.push_back(wall(128.0, mid_ + half_, 128.0, 256.0, 0));
    return world_;
}

inline Simulation::World concaveCorner(double degrees)
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 128.0});
    const double rad_ = degrees * 3.14159265358979323846 / 180.0;
    const double x1_ = 200.0;
    const double y1_ = 40.0;
    const double x2_ = x1_ + 120.0 * std::cos(rad_);
    const double y2_ = y1_ + 120.0 * std::sin(rad_);
    world_.segments.push_back(wall(20.0, 20.0, 20.0, 220.0, 0));
    world_.segments.push_back(wall(20.0, 220.0, 240.0, 220.0, 0));
    world_.segments.push_back(wall(240.0, 220.0, x2_, y2_, 0));
    world_.segments.push_back(wall(x2_, y2_, x1_, y1_, 0));
    world_.segments.push_back(wall(x1_, y1_, 240.0, 20.0, 0));
    world_.segments.push_back(wall(240.0, 20.0, 20.0, 20.0, 0));
    return world_;
}

} // namespace Geom

