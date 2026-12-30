// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "MapBytes.h"

#include <Map/MapSet.h>
#include <Resources/ResourceManager.h>

#include <string>
#include <utility>

TEST(DecodeExactClassicRecords)
{
    auto wad_ = WadBytes::build("PWAD", MapBytes::squareMap("MAP01", -16, 8, 32));
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Map::MapSet maps_ = Map::MapSet::load(manager_);
    CHECK_EQ(maps_.maps().size(), static_cast<std::size_t>(1));
    const Map::Level* level_ = maps_.find("map01");
    CHECK(level_ != nullptr);
    CHECK(level_->usable());
    CHECK_EQ(level_->vertices().size(), static_cast<std::size_t>(4));
    CHECK_EQ(level_->vertices()[0].x, static_cast<std::int16_t>(-16));
    CHECK_EQ(level_->vertices()[0].y, static_cast<std::int16_t>(8));
    CHECK_EQ(level_->vertices()[2].x, static_cast<std::int16_t>(16));
    CHECK_EQ(level_->vertices()[2].y, static_cast<std::int16_t>(40));
    CHECK_EQ(level_->linedefs().size(), static_cast<std::size_t>(4));
    CHECK_EQ(level_->linedefs()[0].startVertex, static_cast<std::uint16_t>(0));
    CHECK_EQ(level_->linedefs()[0].endVertex, static_cast<std::uint16_t>(1));
    CHECK_EQ(level_->linedefs()[0].special, static_cast<std::uint16_t>(11));
    CHECK_EQ(level_->linedefs()[0].tag, static_cast<std::uint16_t>(7));
    CHECK_EQ(level_->linedefs()[0].frontSidedef, static_cast<std::uint16_t>(0));
    CHECK_EQ(level_->linedefs()[0].backSidedef, Map::kNoSidedef);
    CHECK_EQ(level_->sidedefs()[0].xOffset, static_cast<std::int16_t>(3));
    CHECK_EQ(level_->sidedefs()[0].yOffset, static_cast<std::int16_t>(-2));
    CHECK(level_->sidedefs()[0].middleTexture == "WALLA");
    CHECK(level_->sidedefs()[0].upperTexture == "-");
    CHECK_EQ(level_->sectors()[0].floorHeight, static_cast<std::int16_t>(-8));
    CHECK_EQ(level_->sectors()[0].ceilingHeight, static_cast<std::int16_t>(72));
    CHECK_EQ(level_->sectors()[0].lightLevel, static_cast<std::int16_t>(144));
    CHECK_EQ(level_->sectors()[0].special, static_cast<std::uint16_t>(9));
    CHECK_EQ(level_->sectors()[0].tag, static_cast<std::uint16_t>(7));
    CHECK(level_->sectors()[0].floorTexture == "FLOOR0_1");
}

TEST(DecodeRejectsTruncatedRecordSizes)
{
    auto lumps_ = MapBytes::squareMap("E1M1", 0, 0, 16);
    lumps_[4].payload.push_back(std::byte{1});
    lumps_[4].size = static_cast<std::int32_t>(lumps_[4].payload.size());
    auto wad_ = WadBytes::build("PWAD", lumps_);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Map::MapSet maps_ = Map::MapSet::load(manager_);
    CHECK_EQ(maps_.maps().size(), static_cast<std::size_t>(1));
    CHECK(!maps_.maps()[0].usable());
    CHECK(!maps_.diagnostics().empty());
    CHECK(Map::formatDiagnostic(maps_.diagnostics()[0]).find("E1M1") != std::string::npos);
    CHECK(Map::formatDiagnostic(maps_.diagnostics()[0]).find("VERTEXES") != std::string::npos);
}
