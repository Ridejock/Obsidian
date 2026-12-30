// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include "Fixture.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace RenderFixture {

struct Rng {
    std::uint32_t state = 1;

    explicit Rng(std::uint32_t seed)
        : state(seed == 0 ? 1u : seed)
    {
    }

    std::uint32_t next()
    {
        state = state * 1664525u + 1013904223u;
        return state;
    }

    int range(int lo, int hi)
    {
        const std::uint32_t span_ = static_cast<std::uint32_t>(hi - lo + 1);
        return lo + static_cast<int>(next() % span_);
    }
};

// Two-room map with a vertical portal. Heights, flags, offsets, sky and light
// vary with the seed. Geometry stays a valid two-subsector BSP.
inline std::vector<WadBytes::LumpSpec> randomSplit(std::uint32_t seed)
{
    Rng rng_(seed);
    auto lumps_ = clockwiseSplitMap();
    MapBytes::LinedefSpec west_;
    west_.end = 1;
    MapBytes::LinedefSpec northW_;
    northW_.start = 1;
    northW_.end = 2;
    northW_.front = 1;
    MapBytes::LinedefSpec mid_;
    mid_.start = 2;
    mid_.end = 3;
    mid_.front = 2;
    mid_.back = 4;
    mid_.flags = 4;
    if ((rng_.next() & 1u) != 0) {
        mid_.flags = static_cast<std::uint16_t>(mid_.flags | 0x0008u);
    }
    if ((rng_.next() & 1u) != 0) {
        mid_.flags = static_cast<std::uint16_t>(mid_.flags | 0x0010u);
    }
    MapBytes::LinedefSpec southW_;
    southW_.start = 3;
    southW_.end = 0;
    southW_.front = 3;
    MapBytes::LinedefSpec northE_;
    northE_.start = 2;
    northE_.end = 4;
    northE_.front = 5;
    MapBytes::LinedefSpec east_;
    east_.start = 4;
    east_.end = 5;
    east_.front = 6;
    MapBytes::LinedefSpec southE_;
    southE_.start = 5;
    southE_.end = 3;
    southE_.front = 7;

    MapBytes::SidedefSpec wall_;
    wall_.middle = (rng_.next() & 1u) != 0 ? "WALLA" : "NPOT";
    wall_.xOff = static_cast<std::int16_t>(rng_.range(-8, 8));
    wall_.yOff = static_cast<std::int16_t>(rng_.range(-8, 8));
    MapBytes::SidedefSpec eastWall_ = wall_;
    eastWall_.sector = 1;
    MapBytes::SidedefSpec portalFront_;
    portalFront_.middle = "-";
    portalFront_.upper = "UPPER1";
    portalFront_.lower = "LOWER1";
    portalFront_.xOff = static_cast<std::int16_t>(rng_.range(-6, 6));
    portalFront_.yOff = static_cast<std::int16_t>(rng_.range(-6, 6));
    MapBytes::SidedefSpec portalBack_ = portalFront_;
    portalBack_.sector = 1;

    MapBytes::SectorSpec westSector_;
    westSector_.floor = static_cast<std::int16_t>(rng_.range(-16, 8));
    westSector_.ceiling = static_cast<std::int16_t>(westSector_.floor + rng_.range(80, 140));
    westSector_.light = static_cast<std::int16_t>(rng_.range(40, 255));
    MapBytes::SectorSpec eastSector_ = westSector_;
    eastSector_.floor = static_cast<std::int16_t>(westSector_.floor + rng_.range(0, 36));
    eastSector_.ceiling = static_cast<std::int16_t>(westSector_.ceiling - rng_.range(0, 36));
    eastSector_.light = static_cast<std::int16_t>(rng_.range(40, 255));
    if (eastSector_.ceiling < eastSector_.floor + 16) {
        eastSector_.ceiling = static_cast<std::int16_t>(eastSector_.floor + 16);
    }
    westSector_.floorTex = (rng_.next() & 1u) != 0 ? "FLOOR0_1" : "FLOOR1";
    westSector_.ceilTex = (rng_.next() & 1u) != 0 ? "CEIL1_1" : "CEIL2";
    eastSector_.floorTex = (rng_.next() & 1u) != 0 ? "FLOOR0_1" : "FLOOR1";
    eastSector_.ceilTex = (rng_.next() & 1u) != 0 ? "CEIL1_1" : "CEIL2";
    if ((rng_.next() & 3u) == 0) {
        westSector_.ceilTex = "F_SKY1";
        eastSector_.ceilTex = "F_SKY1";
        eastSector_.ceiling = static_cast<std::int16_t>(westSector_.ceiling - rng_.range(0, 24));
        if (eastSector_.ceiling < eastSector_.floor + 16) {
            eastSector_.ceiling = static_cast<std::int16_t>(eastSector_.floor + 16);
        }
    }
    if ((rng_.next() & 7u) == 0) {
        eastSector_.floor = 64;
        eastSector_.ceiling = 64;
    }

    lumps_[2] = MapBytes::lump("LINEDEFS",
                               MapBytes::linedefs({west_, northW_, mid_, southW_, northE_, east_, southE_}));
    lumps_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({wall_, wall_, portalFront_, wall_,
                                                               portalBack_, eastWall_, eastWall_,
                                                               eastWall_}));
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({westSector_, eastSector_}));
    return withGraphics(std::move(lumps_));
}

// Three rooms in a row. Heights vary, and one portal may be a closed door.
inline std::vector<WadBytes::LumpSpec> randomThreeRoom(std::uint32_t seed)
{
    Rng rng_(seed);
    const std::int16_t westFloor_ = static_cast<std::int16_t>(rng_.range(-8, 8));
    const std::int16_t westCeil_ = static_cast<std::int16_t>(westFloor_ + rng_.range(88, 140));
    std::int16_t midFloor_ = static_cast<std::int16_t>(westFloor_ + rng_.range(0, 28));
    std::int16_t midCeil_ = static_cast<std::int16_t>(westCeil_ - rng_.range(0, 28));
    if (midCeil_ < midFloor_ + 24) {
        midCeil_ = static_cast<std::int16_t>(midFloor_ + 24);
    }
    std::int16_t eastFloor_ = static_cast<std::int16_t>(midFloor_ + rng_.range(-12, 28));
    std::int16_t eastCeil_ = static_cast<std::int16_t>(midCeil_ - rng_.range(-12, 28));
    if (eastCeil_ < eastFloor_ + 24) {
        eastCeil_ = static_cast<std::int16_t>(eastFloor_ + 24);
    }
    if ((rng_.next() & 3u) == 0) {
        midFloor_ = 72;
        midCeil_ = 72;
    } else if ((rng_.next() & 3u) == 0) {
        eastFloor_ = 80;
        eastCeil_ = 80;
    }
    auto lumps_ = clockwiseThreeRoomMap(westFloor_, westCeil_, midFloor_, midCeil_, eastFloor_,
                                        eastCeil_);
    MapBytes::SectorSpec west_;
    west_.floor = westFloor_;
    west_.ceiling = westCeil_;
    west_.light = 176;
    west_.floorTex = (rng_.next() & 1u) != 0 ? "FLOOR0_1" : "FLOOR1";
    west_.ceilTex = (rng_.next() & 1u) != 0 ? "CEIL1_1" : "CEIL2";
    MapBytes::SectorSpec mid_ = west_;
    mid_.floor = midFloor_;
    mid_.ceiling = midCeil_;
    mid_.light = 144;
    mid_.floorTex = (rng_.next() & 1u) != 0 ? "FLOOR0_1" : "FLOOR1";
    mid_.ceilTex = (rng_.next() & 1u) != 0 ? "CEIL1_1" : "CEIL2";
    MapBytes::SectorSpec east_ = west_;
    east_.floor = eastFloor_;
    east_.ceiling = eastCeil_;
    east_.light = 112;
    east_.floorTex = (rng_.next() & 1u) != 0 ? "FLOOR0_1" : "FLOOR1";
    east_.ceilTex = (rng_.next() & 1u) != 0 ? "CEIL1_1" : "CEIL2";
    if ((rng_.next() & 3u) == 0) {
        west_.ceilTex = "F_SKY1";
        mid_.ceilTex = "F_SKY1";
        east_.ceilTex = "F_SKY1";
    }
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, mid_, east_}));
    return withGraphics(std::move(lumps_));
}

} // namespace RenderFixture
