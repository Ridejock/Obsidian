// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "MapBytes.h"

#include <Map/Bsp.h>
#include <Map/MapSet.h>
#include <Resources/ResourceManager.h>

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include <cstddef>

namespace {

Map::MapSet loadLumps(std::vector<WadBytes::LumpSpec> lumps)
{
    auto wad_ = WadBytes::build("PWAD", lumps);
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    return Map::MapSet::load(manager_);
}

// Independent of Map::pointOnSide. Axis-aligned partitions use the classic
// comparisons; every other partition uses the cross-product sign, with child 1
// on an exact tie. A zero-length partition returns child 0.
int referenceSide(double x, double y, const Map::Node& node)
{
    if (node.dx == 0 && node.dy == 0) {
        return 0;
    }
    if (node.dx == 0) {
        if (x <= static_cast<double>(node.x)) {
            return node.dy > 0 ? 1 : 0;
        }
        return node.dy < 0 ? 1 : 0;
    }
    if (node.dy == 0) {
        if (y <= static_cast<double>(node.y)) {
            return node.dx < 0 ? 1 : 0;
        }
        return node.dx > 0 ? 1 : 0;
    }
    const double cross_ = static_cast<double>(node.dx) * (y - static_cast<double>(node.y)) -
                          static_cast<double>(node.dy) * (x - static_cast<double>(node.x));
    return cross_ < 0.0 ? 0 : 1;
}

void referenceWalk(const Map::Level& level, double x, double y, Map::BspChild child,
                   std::vector<std::uint16_t>& out, std::vector<char>& seenNodes, int depth)
{
    if (depth > 64) {
        return;
    }
    if (child.kind == Map::ChildKind::Subsector) {
        if (child.index < level.subsectors().size()) {
            out.push_back(child.index);
        }
        return;
    }
    if (child.index >= level.nodes().size() || seenNodes[child.index] != 0) {
        return;
    }
    seenNodes[child.index] = 1;
    const Map::Node& node_ = level.nodes()[child.index];
    const int side_ = referenceSide(x, y, node_);
    const Map::BspChild near_ = side_ == 0 ? node_.rightChild : node_.leftChild;
    const Map::BspChild far_ = side_ == 0 ? node_.leftChild : node_.rightChild;
    referenceWalk(level, x, y, near_, out, seenNodes, depth + 1);
    referenceWalk(level, x, y, far_, out, seenNodes, depth + 1);
}

std::uint16_t emitSubtree(std::uint16_t firstLeaf, std::uint16_t leafCount,
                          std::vector<MapBytes::NodeSpec>& nodes, std::uint32_t& seed)
{
    auto next_ = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return seed;
    };
    if (leafCount == 1) {
        return static_cast<std::uint16_t>(MapBytes::kLeaf | firstLeaf);
    }
    const std::uint16_t leftCount_ =
        static_cast<std::uint16_t>(1u + (next_() % static_cast<std::uint32_t>(leafCount - 1)));
    const std::uint16_t left_ = emitSubtree(firstLeaf, leftCount_, nodes, seed);
    const std::uint16_t right_ =
        emitSubtree(static_cast<std::uint16_t>(firstLeaf + leftCount_),
                    static_cast<std::uint16_t>(leafCount - leftCount_), nodes, seed);
    MapBytes::NodeSpec node_;
    node_.x = static_cast<std::int16_t>(next_() % 32u);
    node_.y = static_cast<std::int16_t>(next_() % 32u);
    switch (next_() % 4u) {
    case 0:
        node_.dx = 0;
        node_.dy = (next_() & 1u) != 0 ? static_cast<std::int16_t>(8) : static_cast<std::int16_t>(-8);
        break;
    case 1:
        node_.dy = 0;
        node_.dx = (next_() & 1u) != 0 ? static_cast<std::int16_t>(8) : static_cast<std::int16_t>(-8);
        break;
    case 2:
        node_.dx = 6;
        node_.dy = 4;
        break;
    default:
        node_.dx = -5;
        node_.dy = 7;
        break;
    }
    node_.leftChild = left_;
    node_.rightChild = right_;
    nodes.push_back(node_);
    return static_cast<std::uint16_t>(nodes.size() - 1);
}

void checkWalk(const Map::Level& level, double x, double y)
{
    Map::BspWalk walk_;
    Map::traverseFrontToBack(level, x, y, walk_);
    std::vector<std::uint16_t> expected_;
    std::vector<char> seen_(level.nodes().size(), 0);
    Map::BspChild root_{Map::ChildKind::Node, static_cast<std::uint16_t>(level.nodes().size() - 1)};
    referenceWalk(level, x, y, root_, expected_, seen_, 0);
    CHECK_EQ(walk_.subsectors().size(), expected_.size());
    for (std::size_t i_ = 0; i_ < expected_.size(); ++i_) {
        CHECK_EQ(walk_.subsectors()[i_], expected_[i_]);
    }
}

} // namespace

TEST(PointOnSideMatchesClassicConvention)
{
    Map::Node vertical_;
    vertical_.dx = 0;
    vertical_.dy = 8;
    CHECK_EQ(Map::pointOnSide(1.0, 0.0, vertical_), 0);
    CHECK_EQ(Map::pointOnSide(-1.0, 0.0, vertical_), 1);
    CHECK_EQ(Map::pointOnSide(0.0, 0.0, vertical_), 1);

    vertical_.dy = -8;
    CHECK_EQ(Map::pointOnSide(-1.0, 0.0, vertical_), 0);
    CHECK_EQ(Map::pointOnSide(1.0, 0.0, vertical_), 1);
    CHECK_EQ(Map::pointOnSide(0.0, 3.0, vertical_), 0);

    Map::Node horizontal_;
    horizontal_.dx = 8;
    horizontal_.dy = 0;
    CHECK_EQ(Map::pointOnSide(0.0, -1.0, horizontal_), 0);
    CHECK_EQ(Map::pointOnSide(0.0, 1.0, horizontal_), 1);
    CHECK_EQ(Map::pointOnSide(2.0, 0.0, horizontal_), 0);

    horizontal_.dx = -8;
    CHECK_EQ(Map::pointOnSide(0.0, 1.0, horizontal_), 0);
    CHECK_EQ(Map::pointOnSide(0.0, -1.0, horizontal_), 1);
    CHECK_EQ(Map::pointOnSide(0.0, 0.0, horizontal_), 1);

    Map::Node diagonal_;
    diagonal_.dx = 4;
    diagonal_.dy = 4;
    CHECK_EQ(Map::pointOnSide(0.0, 1.0, diagonal_), 1);
    CHECK_EQ(Map::pointOnSide(1.0, 0.0, diagonal_), 0);
    CHECK_EQ(Map::pointOnSide(0.0, 0.0, diagonal_), 1);

    Map::Node degenerate_;
    CHECK(Map::partitionIsDegenerate(degenerate_));
    CHECK_EQ(Map::pointOnSide(3.0, 4.0, degenerate_), 0);
    CHECK_EQ(Map::pointOnSide(0.0, 0.0, degenerate_), 0);
}

TEST(HandWorkedSplitVisitsFrontToBack)
{
    auto maps_ = loadLumps(MapBytes::bspSplitMap("MAP01"));
    const Map::Level& level_ = maps_.maps()[0];
    CHECK(level_.bspUsable());

    const auto west_ = Map::findSubsector(level_, 8.0, 16.0);
    const auto east_ = Map::findSubsector(level_, 24.0, 16.0);
    CHECK(west_.has_value());
    CHECK(east_.has_value());
    CHECK_EQ(*west_, static_cast<std::size_t>(0));
    CHECK_EQ(*east_, static_cast<std::size_t>(1));
    CHECK_EQ(*Map::findSector(level_, 8.0, 16.0), static_cast<std::size_t>(0));
    CHECK_EQ(*Map::findSector(level_, 24.0, 16.0), static_cast<std::size_t>(1));

    Map::BspWalk walk_;
    Map::traverseFrontToBack(level_, 8.0, 16.0, walk_);
    CHECK_EQ(walk_.subsectors().size(), static_cast<std::size_t>(2));
    CHECK_EQ(walk_.subsectors()[0], static_cast<std::uint16_t>(0));
    CHECK_EQ(walk_.subsectors()[1], static_cast<std::uint16_t>(1));
    CHECK_EQ(walk_.stats().nodesVisited, static_cast<std::size_t>(1));

    Map::traverseFrontToBack(level_, 24.0, 16.0, walk_);
    CHECK_EQ(walk_.subsectors()[0], static_cast<std::uint16_t>(1));
    CHECK_EQ(walk_.subsectors()[1], static_cast<std::uint16_t>(0));

    Map::traverseFrontToBack(level_, 16.0, 16.0, walk_);
    CHECK_EQ(walk_.subsectors()[0], static_cast<std::uint16_t>(0));
}

TEST(TraversalMatchesRecursiveReferenceOnGeneratedTrees)
{
    std::uint32_t seed_ = 0xC0FFEEu;
    auto next_ = [&]() {
        seed_ = seed_ * 1664525u + 1013904223u;
        return seed_;
    };

    for (int n_ = 0; n_ < 16; ++n_) {
        const std::uint16_t leafCount_ = static_cast<std::uint16_t>(2u + (next_() % 7u));
        std::vector<MapBytes::SubsectorSpec> subs_;
        for (std::uint16_t i_ = 0; i_ < leafCount_; ++i_) {
            subs_.push_back(MapBytes::SubsectorSpec{4, 0});
        }

        std::vector<MapBytes::NodeSpec> built_;
        if ((n_ & 1) == 0) {
            (void)emitSubtree(0, leafCount_, built_, seed_);
        } else {
            MapBytes::NodeSpec first_;
            first_.dx = (next_() & 1u) != 0 ? static_cast<std::int16_t>(0)
                                           : static_cast<std::int16_t>(6);
            first_.dy = first_.dx == 0 ? static_cast<std::int16_t>((next_() & 1u) != 0 ? 8 : -8)
                                       : static_cast<std::int16_t>(4);
            first_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
            first_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 1);
            built_.push_back(first_);
            for (std::uint16_t i_ = 2; i_ < leafCount_; ++i_) {
                MapBytes::NodeSpec node_;
                node_.x = static_cast<std::int16_t>(i_ * 2);
                node_.dx = (next_() & 1u) != 0 ? static_cast<std::int16_t>(0)
                                               : static_cast<std::int16_t>(6);
                node_.dy = node_.dx == 0 ? static_cast<std::int16_t>((next_() & 1u) != 0 ? 8 : -8)
                                         : static_cast<std::int16_t>(-4);
                node_.leftChild = static_cast<std::uint16_t>(built_.size() - 1);
                node_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | i_);
                built_.push_back(node_);
            }
        }

        auto lumps_ = MapBytes::bspSquareMap("MAP01", 0, 0, 32);
        lumps_[6] = MapBytes::lump("SSECTORS", MapBytes::subsectors(subs_));
        lumps_[7] = MapBytes::lump("NODES", MapBytes::nodes(built_));
        auto generated_ = loadLumps(std::move(lumps_));
        CHECK(generated_.maps()[0].bspUsable());
        const Map::Level& level_ = generated_.maps()[0];
        checkWalk(level_, static_cast<double>(next_() % 32u), static_cast<double>(next_() % 32u));
        const Map::Node& root_ = level_.nodes().back();
        checkWalk(level_, static_cast<double>(root_.x), static_cast<double>(root_.y));
        CHECK_EQ(level_.subsectors().size(), static_cast<std::size_t>(leafCount_));
    }
}

TEST(SpawnSelectsPlayerStartOrFallback)
{
    auto maps_ = loadLumps(MapBytes::bspSplitMap("MAP01"));
    const Map::SpawnPose spawn_ = Map::selectSpawn(maps_.maps()[0]);
    CHECK(spawn_.fromPlayerStart);
    CHECK(spawn_.x == 8.0);
    CHECK(spawn_.y == 16.0);
    CHECK(spawn_.z == 41.0);
    CHECK(spawn_.yaw == 0.0);

    auto angled_ = MapBytes::bspSquareMap("MAP04", 0, 0, 32);
    angled_[1] = MapBytes::lump(
        "THINGS", MapBytes::things({MapBytes::ThingSpec{std::int16_t{8}, std::int16_t{16},
                                                        std::int16_t{-90}, std::int16_t{1},
                                                        std::int16_t{7}}}));
    auto angledMaps_ = loadLumps(std::move(angled_));
    CHECK(Map::selectSpawn(angledMaps_.maps()[0]).yaw == 270.0);

    auto wrapped_ = MapBytes::bspSquareMap("MAP05", 0, 0, 32);
    wrapped_[1] = MapBytes::lump(
        "THINGS", MapBytes::things({MapBytes::ThingSpec{std::int16_t{8}, std::int16_t{16},
                                                        std::int16_t{-360}, std::int16_t{1},
                                                        std::int16_t{7}}}));
    auto wrappedMaps_ = loadLumps(std::move(wrapped_));
    const double wrappedYaw_ = Map::selectSpawn(wrappedMaps_.maps()[0]).yaw;
    CHECK(wrappedYaw_ == 0.0);
    CHECK(!std::signbit(wrappedYaw_));

    auto empty_ = loadLumps(MapBytes::bspSquareMap("MAP02", 0, 0, 32));
    auto lumps_ = MapBytes::bspSquareMap("MAP03", 0, 0, 32);
    lumps_[1] = MapBytes::lump("THINGS", {});
    auto noStart_ = loadLumps(std::move(lumps_));
    const Map::SpawnPose fallback_ = Map::selectSpawn(noStart_.maps()[0]);
    CHECK(!fallback_.fromPlayerStart);
    CHECK(fallback_.x == 16.0);
    CHECK(fallback_.y == 16.0);
    (void)empty_;
}
