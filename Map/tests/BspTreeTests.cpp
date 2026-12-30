// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "MapBytes.h"

#include <Map/MapSet.h>
#include <Resources/ResourceManager.h>

#include <string_view>
#include <utility>
#include <vector>

namespace {

Map::MapSet loadLumps(std::vector<WadBytes::LumpSpec> lumps)
{
    auto wad_ = WadBytes::build("PWAD", lumps);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    return Map::MapSet::load(manager_);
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

TEST(InvalidChildReferenceIsAnError)
{
    auto lumps_ = MapBytes::bspSplitMap("MAP01");
    MapBytes::NodeSpec root_;
    root_.x = 16;
    root_.dy = 32;
    root_.rightChild = 9;
    root_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    lumps_[7] = MapBytes::lump("NODES", MapBytes::nodes({root_}));
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(maps_.maps()[0].usable());
    CHECK(!maps_.maps()[0].bspUsable());
    CHECK(hasReason(maps_, "right child reference is out of range"));
}

TEST(CycleAndSharedChildAreErrors)
{
    auto cycle_ = MapBytes::bspSplitMap("MAP01");
    MapBytes::NodeSpec loop_;
    loop_.x = 16;
    loop_.dy = 32;
    loop_.rightChild = 0;
    loop_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    cycle_[7] = MapBytes::lump("NODES", MapBytes::nodes({loop_}));
    auto mapsCycle_ = loadLumps(std::move(cycle_));
    CHECK(!mapsCycle_.maps()[0].bspUsable());
    CHECK(hasReason(mapsCycle_, "BSP cycle"));

    auto shared_ = MapBytes::bspSplitMap("MAP02");
    MapBytes::NodeSpec child_;
    child_.dy = 8;
    child_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    child_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 1);
    MapBytes::NodeSpec root_;
    root_.x = 16;
    root_.dy = 32;
    root_.rightChild = 0;
    root_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    shared_[7] = MapBytes::lump("NODES", MapBytes::nodes({child_, root_}));
    auto mapsShared_ = loadLumps(std::move(shared_));
    CHECK(!mapsShared_.maps()[0].bspUsable());
    CHECK(hasReason(mapsShared_, "more than one parent"));
}

TEST(UnreachableNodesAreWarnings)
{
    auto lumps_ = MapBytes::bspSplitMap("MAP01");
    MapBytes::NodeSpec unused_;
    unused_.dy = 4;
    unused_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    unused_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 1);
    MapBytes::NodeSpec root_;
    root_.x = 16;
    root_.dy = 32;
    root_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 1);
    root_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    lumps_[7] = MapBytes::lump("NODES", MapBytes::nodes({unused_, root_}));
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(maps_.maps()[0].bspUsable());
    CHECK(hasReason(maps_, "unreachable from the root"));
}

TEST(InvalidSubsectorRangeIsAnError)
{
    auto lumps_ = MapBytes::bspSquareMap("MAP01", 0, 0, 32);
    lumps_[6] = MapBytes::lump("SSECTORS", MapBytes::subsectors({MapBytes::SubsectorSpec{9, 0}}));
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(maps_.maps()[0].usable());
    CHECK(!maps_.maps()[0].bspUsable());
    CHECK(hasReason(maps_, "subsector seg range is out of range"));
}

TEST(MissingSelectedSideIsAWarning)
{
    auto lumps_ = MapBytes::bspSquareMap("MAP01", 0, 0, 32);
    lumps_[5] = MapBytes::lump("SEGS", MapBytes::segs({
                                           MapBytes::SegSpec{0, 1, std::int16_t{0}, 0, 1,
                                                             std::int16_t{0}},
                                           MapBytes::SegSpec{1, 2, std::int16_t{16384}, 1, 0,
                                                             std::int16_t{0}},
                                           MapBytes::SegSpec{2, 3, static_cast<std::int16_t>(-32768),
                                                             2, 0, std::int16_t{0}},
                                           MapBytes::SegSpec{3, 0, static_cast<std::int16_t>(-16384),
                                                             3, 0, std::int16_t{0}},
                                       }));
    auto maps_ = loadLumps(std::move(lumps_));
    CHECK(maps_.maps()[0].bspUsable());
    CHECK(!maps_.maps()[0].segDrawable(0));
    CHECK(hasReason(maps_, "missing the side selected by direction"));
}
