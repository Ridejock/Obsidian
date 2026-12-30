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

TEST(MissingAndDuplicateRequiredLumpsAreErrors)
{
    auto missing_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    missing_.erase(missing_.begin() + 8); // SECTORS
    auto mapsMissing_ = loadLumps(missing_);
    CHECK(!mapsMissing_.maps()[0].usable());
    CHECK(hasReason(mapsMissing_, "required lump is missing"));

    auto duplicate_ = MapBytes::squareMap("MAP02", 0, 0, 8);
    duplicate_.insert(duplicate_.begin() + 5, duplicate_[4]);
    auto mapsDup_ = loadLumps(duplicate_);
    CHECK(!mapsDup_.maps()[0].usable());
    CHECK(hasReason(mapsDup_, "required lump is duplicated"));
}

TEST(OutOfRangeReferencesAndOddGeometryAreWarnings)
{
    auto lumps_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    MapBytes::LinedefSpec badVertex_;
    badVertex_.start = 0;
    badVertex_.end = 99;
    MapBytes::LinedefSpec missingFront_;
    missingFront_.start = 0;
    missingFront_.end = 1;
    missingFront_.front = Map::kNoSidedef;
    MapBytes::LinedefSpec zero_;
    zero_.start = 1;
    zero_.end = 1;
    zero_.front = 0;
    MapBytes::LinedefSpec flagMismatch_;
    flagMismatch_.start = 1;
    flagMismatch_.end = 2;
    flagMismatch_.front = 0;
    flagMismatch_.back = Map::kNoSidedef;
    flagMismatch_.flags = Map::kLinedefTwoSided;
    MapBytes::LinedefSpec badSide_;
    badSide_.start = 2;
    badSide_.end = 3;
    badSide_.front = 40;
    lumps_[2] = MapBytes::lump(
        "LINEDEFS", MapBytes::linedefs({badVertex_, missingFront_, zero_, flagMismatch_, badSide_}));
    MapBytes::SidedefSpec side_;
    side_.sector = 12;
    lumps_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({side_}));
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(maps_.maps()[0].usable());
    CHECK(!maps_.maps()[0].linedefDrawable(0));
    CHECK(hasReason(maps_, "vertex index is out of range"));
    CHECK(hasReason(maps_, "missing front sidedef"));
    CHECK(hasReason(maps_, "zero-length linedef"));
    CHECK(hasReason(maps_, "two-sided flag disagrees"));
    CHECK(hasReason(maps_, "front sidedef index is out of range"));
    CHECK(hasReason(maps_, "sector index is out of range"));
    CHECK(Map::formatDiagnostic(maps_.diagnostics()[0]).find("MAP01") != std::string::npos);
    CHECK(Map::formatDiagnostic(maps_.diagnostics()[0]).find("LINEDEFS") != std::string::npos);
}

TEST(LimitsAreCheckedBeforeAllocation)
{
    auto lumps_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    Map::MapLimits limits_;
    limits_.maxVertices = 2;
    auto maps_ = loadLumps(std::move(lumps_), limits_);
    CHECK(!maps_.maps()[0].usable());
    CHECK(hasReason(maps_, "VERTEXES count exceeds the configured limit"));
}

TEST(HexenLinedefSizeIsUnsupported)
{
    auto lumps_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    lumps_[2] = MapBytes::lump("LINEDEFS", WadBytes::filled(16, 0));
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(!maps_.maps()[0].usable());
    CHECK(hasReason(maps_, "Hexen-format maps are unsupported"));
}
