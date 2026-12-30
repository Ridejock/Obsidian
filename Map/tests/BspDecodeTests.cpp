// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "MapBytes.h"

#include <Map/MapSet.h>
#include <Resources/ResourceManager.h>

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

Map::MapSet loadLumps(std::vector<WadBytes::LumpSpec> lumps, Map::MapLimits limits = {})
{
    auto wad_ = WadBytes::build("PWAD", lumps);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    return Map::MapSet::load(manager_, limits);
}

bool hasReason(const Map::MapSet& maps, std::string_view needle)
{
    for (const Map::Diagnostic& diagnostic_ : maps.diagnostics()) {
        if (Map::formatDiagnostic(diagnostic_).find(needle) != std::string::npos) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST(DecodeExactBspRecords)
{
    auto maps_ = loadLumps(MapBytes::bspSplitMap("MAP01"));
    CHECK_EQ(maps_.maps().size(), static_cast<std::size_t>(1));
    const Map::Level& level_ = maps_.maps()[0];
    CHECK(level_.usable());
    CHECK(level_.bspUsable());
    CHECK(level_.thingsLoaded());
    CHECK_EQ(level_.segs().size(), static_cast<std::size_t>(8));
    CHECK_EQ(level_.segs()[1].startVertex, static_cast<std::uint16_t>(1));
    CHECK_EQ(level_.segs()[1].endVertex, static_cast<std::uint16_t>(2));
    CHECK_EQ(level_.segs()[1].angle, static_cast<std::int16_t>(16384));
    CHECK_EQ(level_.segs()[7].direction, static_cast<std::uint16_t>(1));
    CHECK_EQ(level_.subsectors().size(), static_cast<std::size_t>(2));
    CHECK_EQ(level_.subsectors()[1].firstSeg, static_cast<std::uint16_t>(4));
    CHECK_EQ(level_.nodes().size(), static_cast<std::size_t>(1));
    CHECK_EQ(level_.nodes()[0].x, static_cast<std::int16_t>(16));
    CHECK_EQ(level_.nodes()[0].dy, static_cast<std::int16_t>(32));
    CHECK_EQ(level_.nodes()[0].rightBox.left, static_cast<std::int16_t>(16));
    CHECK_EQ(level_.nodes()[0].rightBox.right, static_cast<std::int16_t>(32));
    CHECK(level_.nodes()[0].rightChild.kind == Map::ChildKind::Subsector);
    CHECK_EQ(level_.nodes()[0].rightChild.index, static_cast<std::uint16_t>(1));
    CHECK(level_.nodes()[0].leftChild.kind == Map::ChildKind::Subsector);
    CHECK_EQ(level_.nodes()[0].leftChild.index, static_cast<std::uint16_t>(0));
    CHECK_EQ(level_.things()[0].type, Map::kPlayer1Start);
}

TEST(DecodeRejectsTruncatedAndWrongBspSizes)
{
    auto truncated_ = MapBytes::bspSquareMap("MAP01", 0, 0, 32);
    truncated_[5].payload.push_back(std::byte{1});
    truncated_[5].size = static_cast<std::int32_t>(truncated_[5].payload.size());
    auto mapsTrunc_ = loadLumps(std::move(truncated_));
    CHECK(mapsTrunc_.maps()[0].usable());
    CHECK(!mapsTrunc_.maps()[0].bspUsable());
    CHECK(hasReason(mapsTrunc_, "SEGS size"));

    auto badNodes_ = MapBytes::bspSplitMap("MAP02");
    badNodes_[7].payload.pop_back();
    badNodes_[7].size = static_cast<std::int32_t>(badNodes_[7].payload.size());
    auto mapsNodes_ = loadLumps(std::move(badNodes_));
    CHECK(mapsNodes_.maps()[0].usable());
    CHECK(!mapsNodes_.maps()[0].bspUsable());
    CHECK(hasReason(mapsNodes_, "NODES size"));
}

TEST(MissingBspLumpsLeaveGeometryUsable)
{
    auto lumps_ = MapBytes::squareMap("MAP01", 0, 0, 16);
    lumps_.erase(lumps_.begin() + 5); // SEGS
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(maps_.maps()[0].usable());
    CHECK(!maps_.maps()[0].bspUsable());
    CHECK(hasReason(maps_, "BSP lump is missing"));
}

TEST(ThingsProblemsAffectNeitherGeometryNorBsp)
{
    auto lumps_ = MapBytes::bspSquareMap("MAP01", 0, 0, 32);
    lumps_[1].payload.push_back(std::byte{9});
    lumps_[1].size = static_cast<std::int32_t>(lumps_[1].payload.size());
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(maps_.maps()[0].usable());
    CHECK(maps_.maps()[0].bspUsable());
    CHECK(!maps_.maps()[0].thingsLoaded());
    CHECK(hasReason(maps_, "THINGS size"));
}

TEST(BspLimitsAreCheckedBeforeAllocation)
{
    Map::MapLimits limits_;
    limits_.maxSegs = 2;
    auto maps_ = loadLumps(MapBytes::bspSquareMap("MAP01", 0, 0, 32), limits_);
    CHECK(maps_.maps()[0].usable());
    CHECK(!maps_.maps()[0].bspUsable());
    CHECK(hasReason(maps_, "SEGS count exceeds the configured limit"));
}

TEST(SingleSubsectorMapNeedsNoNodes)
{
    auto maps_ = loadLumps(MapBytes::bspSquareMap("E1M1", 0, 0, 32));
    CHECK(maps_.maps()[0].usable());
    CHECK(maps_.maps()[0].bspUsable());
    CHECK(maps_.maps()[0].nodes().empty());
    CHECK_EQ(maps_.maps()[0].subsectors().size(), static_cast<std::size_t>(1));
}
