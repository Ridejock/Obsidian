// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "MapBytes.h"

#include <Map/MapSet.h>
#include <Resources/ResourceManager.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

TEST(DiscoveryFindsSeveralMapsAndMarkers)
{
    auto first_ = MapBytes::squareMap("E1M1", 0, 0, 8);
    auto second_ = MapBytes::squareMap("MAP02", 10, 10, 8);
    auto third_ = MapBytes::squareMap("CUSTOM", 20, 0, 8);
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.insert(lumps_.end(), first_.begin(), first_.end());
    lumps_.insert(lumps_.end(), second_.begin(), second_.end());
    lumps_.insert(lumps_.end(), third_.begin(), third_.end());
    auto wad_ = WadBytes::build("IWAD", lumps_);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Map::MapSet maps_ = Map::MapSet::load(manager_);
    CHECK_EQ(maps_.maps().size(), static_cast<std::size_t>(3));
    CHECK(maps_.find("E1M1") != nullptr);
    CHECK(maps_.find("MAP02") != nullptr);
    CHECK(maps_.find("CUSTOM") != nullptr);
    CHECK_EQ(maps_.find("MAP02")->vertices()[0].x, static_cast<std::int16_t>(10));
}

TEST(LaterArchiveReplacesWholeMapGroup)
{
    auto baseMap_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    auto extraMap_ = MapBytes::squareMap("MAP01", 40, 50, 8);
    auto base_ = WadBytes::build("IWAD", baseMap_);
    auto overlay_ = WadBytes::build("PWAD", extraMap_);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(base_), error_));
    CHECK(manager_.loadMemory(std::move(overlay_), error_));
    const Map::MapSet maps_ = Map::MapSet::load(manager_);
    CHECK_EQ(maps_.maps().size(), static_cast<std::size_t>(1));
    CHECK_EQ(maps_.find("MAP01")->vertices()[0].x, static_cast<std::int16_t>(40));
    CHECK_EQ(maps_.find("MAP01")->vertices()[0].y, static_cast<std::int16_t>(50));
    CHECK_EQ(maps_.find("MAP01")->archiveIndex(), static_cast<std::size_t>(1));
}

TEST(MixedGroupLookupIsNotUsed)
{
    auto first_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    // A later VERTEXES lump outside the group must not replace the group's vertices.
    first_.push_back(MapBytes::lump("PLAYPAL", WadBytes::filled(4, 0)));
    first_.push_back(MapBytes::lump(
        "VERTEXES", MapBytes::vertices({{std::int16_t{99}, std::int16_t{99}}})));
    auto wad_ = WadBytes::build("PWAD", first_);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Map::MapSet maps_ = Map::MapSet::load(manager_);
    CHECK(maps_.find("MAP01") != nullptr);
    CHECK_EQ(maps_.find("MAP01")->vertices().size(), static_cast<std::size_t>(4));
    CHECK_EQ(maps_.find("MAP01")->vertices()[0].x, static_cast<std::int16_t>(0));
}

TEST(HexenAndUdmfAreUnsupported)
{
    auto hexen_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    hexen_.push_back(MapBytes::lump("BEHAVIOR", WadBytes::filled(4, 0)));
    auto udmf_ = std::vector<WadBytes::LumpSpec>{
        MapBytes::marker("MAP02"),
        MapBytes::lump("TEXTMAP", WadBytes::payloadOf("namespace = \"doom\";")),
        MapBytes::marker("ENDMAP"),
    };
    auto good_ = MapBytes::squareMap("MAP03", 1, 2, 8);
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.insert(lumps_.end(), hexen_.begin(), hexen_.end());
    lumps_.insert(lumps_.end(), udmf_.begin(), udmf_.end());
    lumps_.insert(lumps_.end(), good_.begin(), good_.end());
    auto wad_ = WadBytes::build("PWAD", lumps_);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Map::MapSet maps_ = Map::MapSet::load(manager_);
    CHECK(maps_.find("MAP01") != nullptr);
    CHECK(!maps_.find("MAP01")->usable());
    CHECK(maps_.find("MAP02") != nullptr);
    CHECK(!maps_.find("MAP02")->usable());
    CHECK(maps_.find("MAP03") != nullptr);
    CHECK(maps_.find("MAP03")->usable());
    bool sawHexen_ = false;
    bool sawUdmf_ = false;
    for (const Map::Diagnostic& diagnostic_ : maps_.diagnostics()) {
        const std::string text_ = Map::formatDiagnostic(diagnostic_);
        if (text_.find("Hexen-format") != std::string::npos) {
            sawHexen_ = true;
        }
        if (text_.find("UDMF") != std::string::npos) {
            sawUdmf_ = true;
        }
    }
    CHECK(sawHexen_);
    CHECK(sawUdmf_);
}

TEST(OneBadMapDoesNotStopTheOthers)
{
    auto bad_ = MapBytes::squareMap("E1M1", 0, 0, 8);
    bad_.erase(bad_.begin() + 4); // drop VERTEXES
    auto good_ = MapBytes::squareMap("E1M2", 4, 4, 8);
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.insert(lumps_.end(), bad_.begin(), bad_.end());
    lumps_.insert(lumps_.end(), good_.begin(), good_.end());
    auto wad_ = WadBytes::build("PWAD", lumps_);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Map::MapSet maps_ = Map::MapSet::load(manager_);
    CHECK(maps_.find("E1M1") != nullptr);
    CHECK(!maps_.find("E1M1")->usable());
    CHECK(maps_.find("E1M2") != nullptr);
    CHECK(maps_.find("E1M2")->usable());
}
