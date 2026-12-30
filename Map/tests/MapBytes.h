// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include "../../Resources/tests/WadBytes.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace MapBytes {

inline void appendI16(std::vector<std::byte>& out, std::int16_t value)
{
    WadBytes::appendU16LE(out, static_cast<std::uint16_t>(value));
}

inline void appendName8(std::vector<std::byte>& out, std::string_view name)
{
    for (std::size_t i_ = 0; i_ < 8; ++i_) {
        const char ch_ = i_ < name.size() ? name[i_] : '\0';
        WadBytes::appendU8(out, static_cast<std::uint8_t>(ch_));
    }
}

inline WadBytes::LumpSpec marker(std::string_view name)
{
    WadBytes::LumpSpec lump_;
    lump_.name = std::string(name);
    lump_.size = 0;
    lump_.offset = 0;
    return lump_;
}

inline WadBytes::LumpSpec lump(std::string_view name, std::vector<std::byte> payload)
{
    WadBytes::LumpSpec spec_;
    spec_.name = std::string(name);
    spec_.size = static_cast<std::int32_t>(payload.size());
    spec_.payload = std::move(payload);
    return spec_;
}

inline std::vector<std::byte> vertices(const std::vector<std::pair<std::int16_t, std::int16_t>>& pts)
{
    std::vector<std::byte> out_;
    for (const auto& pt_ : pts) {
        appendI16(out_, pt_.first);
        appendI16(out_, pt_.second);
    }
    return out_;
}

struct LinedefSpec {
    std::uint16_t start = 0;
    std::uint16_t end = 0;
    std::uint16_t flags = 0;
    std::uint16_t special = 0;
    std::uint16_t tag = 0;
    std::uint16_t front = 0;
    std::uint16_t back = 0xffffu;
};

inline std::vector<std::byte> linedefs(const std::vector<LinedefSpec>& lines)
{
    std::vector<std::byte> out_;
    for (const LinedefSpec& line_ : lines) {
        WadBytes::appendU16LE(out_, line_.start);
        WadBytes::appendU16LE(out_, line_.end);
        WadBytes::appendU16LE(out_, line_.flags);
        WadBytes::appendU16LE(out_, line_.special);
        WadBytes::appendU16LE(out_, line_.tag);
        WadBytes::appendU16LE(out_, line_.front);
        WadBytes::appendU16LE(out_, line_.back);
    }
    return out_;
}

struct SidedefSpec {
    std::int16_t xOff = 0;
    std::int16_t yOff = 0;
    std::string upper = "-";
    std::string lower = "-";
    std::string middle = "STARTAN3";
    std::uint16_t sector = 0;
};

inline std::vector<std::byte> sidedefs(const std::vector<SidedefSpec>& sides)
{
    std::vector<std::byte> out_;
    for (const SidedefSpec& side_ : sides) {
        appendI16(out_, side_.xOff);
        appendI16(out_, side_.yOff);
        appendName8(out_, side_.upper);
        appendName8(out_, side_.lower);
        appendName8(out_, side_.middle);
        WadBytes::appendU16LE(out_, side_.sector);
    }
    return out_;
}

struct SectorSpec {
    std::int16_t floor = 0;
    std::int16_t ceiling = 128;
    std::string floorTex = "FLOOR0_1";
    std::string ceilTex = "CEIL1_1";
    std::int16_t light = 160;
    std::uint16_t special = 0;
    std::uint16_t tag = 0;
};

inline std::vector<std::byte> sectors(const std::vector<SectorSpec>& list)
{
    std::vector<std::byte> out_;
    for (const SectorSpec& sector_ : list) {
        appendI16(out_, sector_.floor);
        appendI16(out_, sector_.ceiling);
        appendName8(out_, sector_.floorTex);
        appendName8(out_, sector_.ceilTex);
        appendI16(out_, sector_.light);
        WadBytes::appendU16LE(out_, sector_.special);
        WadBytes::appendU16LE(out_, sector_.tag);
    }
    return out_;
}

inline std::vector<WadBytes::LumpSpec> squareMap(std::string_view markerName, std::int16_t originX,
                                                 std::int16_t originY, std::int16_t size)
{
    const std::int16_t x1_ = static_cast<std::int16_t>(originX + size);
    const std::int16_t y1_ = static_cast<std::int16_t>(originY + size);
    LinedefSpec a_;
    a_.end = 1;
    a_.special = 11;
    a_.tag = 7;
    LinedefSpec b_;
    b_.start = 1;
    b_.end = 2;
    b_.front = 1;
    LinedefSpec c_;
    c_.start = 2;
    c_.end = 3;
    c_.front = 2;
    LinedefSpec d_;
    d_.start = 3;
    d_.end = 0;
    d_.front = 3;
    SidedefSpec s0_;
    s0_.xOff = 3;
    s0_.yOff = -2;
    s0_.middle = "WALLA";
    SidedefSpec s1_ = s0_;
    s1_.middle = "WALLB";
    SidedefSpec s2_ = s0_;
    s2_.middle = "WALLC";
    SidedefSpec s3_ = s0_;
    s3_.middle = "WALLD";
    SectorSpec sector_;
    sector_.floor = -8;
    sector_.ceiling = 72;
    sector_.light = 144;
    sector_.special = 9;
    sector_.tag = 7;
    return {
        marker(markerName),
        lump("THINGS", {}),
        lump("LINEDEFS", linedefs({a_, b_, c_, d_})),
        lump("SIDEDEFS", sidedefs({s0_, s1_, s2_, s3_})),
        lump("VERTEXES", vertices({{originX, originY}, {x1_, originY}, {x1_, y1_}, {originX, y1_}})),
        lump("SEGS", {}),
        lump("SSECTORS", {}),
        lump("NODES", {}),
        lump("SECTORS", sectors({sector_})),
        lump("REJECT", {}),
        lump("BLOCKMAP", {}),
    };
}

struct SegSpec {
    std::uint16_t start = 0;
    std::uint16_t end = 0;
    std::int16_t angle = 0;
    std::uint16_t linedef = 0;
    std::uint16_t direction = 0;
    std::int16_t offset = 0;
};

inline std::vector<std::byte> segs(const std::vector<SegSpec>& list)
{
    std::vector<std::byte> out_;
    for (const SegSpec& seg_ : list) {
        WadBytes::appendU16LE(out_, seg_.start);
        WadBytes::appendU16LE(out_, seg_.end);
        appendI16(out_, seg_.angle);
        WadBytes::appendU16LE(out_, seg_.linedef);
        WadBytes::appendU16LE(out_, seg_.direction);
        appendI16(out_, seg_.offset);
    }
    return out_;
}

struct SubsectorSpec {
    std::uint16_t count = 0;
    std::uint16_t first = 0;
};

inline std::vector<std::byte> subsectors(const std::vector<SubsectorSpec>& list)
{
    std::vector<std::byte> out_;
    for (const SubsectorSpec& sub_ : list) {
        WadBytes::appendU16LE(out_, sub_.count);
        WadBytes::appendU16LE(out_, sub_.first);
    }
    return out_;
}

struct NodeSpec {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t dx = 0;
    std::int16_t dy = 0;
    std::int16_t rightTop = 0;
    std::int16_t rightBottom = 0;
    std::int16_t rightLeft = 0;
    std::int16_t rightRight = 0;
    std::int16_t leftTop = 0;
    std::int16_t leftBottom = 0;
    std::int16_t leftLeft = 0;
    std::int16_t leftRight = 0;
    std::uint16_t rightChild = 0;
    std::uint16_t leftChild = 0;
};

inline std::vector<std::byte> nodes(const std::vector<NodeSpec>& list)
{
    std::vector<std::byte> out_;
    for (const NodeSpec& node_ : list) {
        appendI16(out_, node_.x);
        appendI16(out_, node_.y);
        appendI16(out_, node_.dx);
        appendI16(out_, node_.dy);
        appendI16(out_, node_.rightTop);
        appendI16(out_, node_.rightBottom);
        appendI16(out_, node_.rightLeft);
        appendI16(out_, node_.rightRight);
        appendI16(out_, node_.leftTop);
        appendI16(out_, node_.leftBottom);
        appendI16(out_, node_.leftLeft);
        appendI16(out_, node_.leftRight);
        WadBytes::appendU16LE(out_, node_.rightChild);
        WadBytes::appendU16LE(out_, node_.leftChild);
    }
    return out_;
}

struct ThingSpec {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t angle = 0;
    std::int16_t type = 1;
    std::int16_t flags = 7;
};

inline std::vector<std::byte> things(const std::vector<ThingSpec>& list)
{
    std::vector<std::byte> out_;
    for (const ThingSpec& thing_ : list) {
        appendI16(out_, thing_.x);
        appendI16(out_, thing_.y);
        appendI16(out_, thing_.angle);
        appendI16(out_, thing_.type);
        appendI16(out_, thing_.flags);
    }
    return out_;
}

inline constexpr std::uint16_t kLeaf = 0x8000u;

inline std::vector<WadBytes::LumpSpec> bspSquareMap(std::string_view markerName, std::int16_t originX,
                                                    std::int16_t originY, std::int16_t size)
{
    auto lumps_ = squareMap(markerName, originX, originY, size);
    const std::int16_t midX_ = static_cast<std::int16_t>(originX + size / 2);
    const std::int16_t midY_ = static_cast<std::int16_t>(originY + size / 2);
    lumps_[1] = lump("THINGS", things({ThingSpec{midX_, midY_, std::int16_t{0}, std::int16_t{1},
                                                 std::int16_t{7}}}));
    lumps_[5] = lump("SEGS", segs({
                                 SegSpec{0, 1, std::int16_t{0}, 0, 0, std::int16_t{0}},
                                 SegSpec{1, 2, std::int16_t{16384}, 1, 0, std::int16_t{0}},
                                 SegSpec{2, 3, static_cast<std::int16_t>(-32768), 2, 0,
                                         std::int16_t{0}},
                                 SegSpec{3, 0, static_cast<std::int16_t>(-16384), 3, 0,
                                         std::int16_t{0}},
                             }));
    lumps_[6] = lump("SSECTORS", subsectors({SubsectorSpec{4, 0}}));
    lumps_[7] = lump("NODES", {});
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> bspSplitMap(std::string_view markerName)
{
    LinedefSpec southW_;
    southW_.end = 1;
    LinedefSpec mid_;
    mid_.start = 1;
    mid_.end = 2;
    mid_.front = 1;
    mid_.back = 4;
    mid_.flags = 4;
    LinedefSpec northW_;
    northW_.start = 2;
    northW_.end = 3;
    northW_.front = 2;
    LinedefSpec west_;
    west_.start = 3;
    west_.end = 0;
    west_.front = 3;
    LinedefSpec southE_;
    southE_.start = 1;
    southE_.end = 4;
    southE_.front = 5;
    LinedefSpec east_;
    east_.start = 4;
    east_.end = 5;
    east_.front = 6;
    LinedefSpec northE_;
    northE_.start = 5;
    northE_.end = 2;
    northE_.front = 7;
    SidedefSpec side_;
    SidedefSpec eastSide_ = side_;
    eastSide_.sector = 1;
    SectorSpec westSector_;
    westSector_.floor = 0;
    westSector_.ceiling = 128;
    SectorSpec eastSector_ = westSector_;
    eastSector_.floor = 16;
    eastSector_.ceiling = 96;
    NodeSpec root_;
    root_.x = 16;
    root_.y = 0;
    root_.dx = 0;
    root_.dy = 32;
    root_.rightTop = 32;
    root_.rightBottom = 0;
    root_.rightLeft = 16;
    root_.rightRight = 32;
    root_.leftTop = 32;
    root_.leftBottom = 0;
    root_.leftLeft = 0;
    root_.leftRight = 16;
    root_.rightChild = static_cast<std::uint16_t>(kLeaf | 1);
    root_.leftChild = static_cast<std::uint16_t>(kLeaf | 0);
    return {
        marker(markerName),
        lump("THINGS", things({ThingSpec{std::int16_t{8}, std::int16_t{16}, std::int16_t{0},
                                         std::int16_t{1}, std::int16_t{7}}})),
        lump("LINEDEFS", linedefs({southW_, mid_, northW_, west_, southE_, east_, northE_})),
        lump("SIDEDEFS", sidedefs({side_, side_, side_, side_, eastSide_, eastSide_, eastSide_,
                                   eastSide_})),
        lump("VERTEXES", vertices({{std::int16_t{0}, std::int16_t{0}},
                                   {std::int16_t{16}, std::int16_t{0}},
                                   {std::int16_t{16}, std::int16_t{32}},
                                   {std::int16_t{0}, std::int16_t{32}},
                                   {std::int16_t{32}, std::int16_t{0}},
                                   {std::int16_t{32}, std::int16_t{32}}})),
        lump("SEGS", segs({
                         SegSpec{0, 1, std::int16_t{0}, 0, 0, std::int16_t{0}},
                         SegSpec{1, 2, std::int16_t{16384}, 1, 0, std::int16_t{0}},
                         SegSpec{2, 3, static_cast<std::int16_t>(-32768), 2, 0, std::int16_t{0}},
                         SegSpec{3, 0, static_cast<std::int16_t>(-16384), 3, 0, std::int16_t{0}},
                         SegSpec{1, 4, std::int16_t{0}, 4, 0, std::int16_t{0}},
                         SegSpec{4, 5, std::int16_t{16384}, 5, 0, std::int16_t{0}},
                         SegSpec{5, 2, static_cast<std::int16_t>(-32768), 6, 0, std::int16_t{0}},
                         SegSpec{2, 1, static_cast<std::int16_t>(-16384), 1, 1, std::int16_t{0}},
                     })),
        lump("SSECTORS", subsectors({SubsectorSpec{4, 0}, SubsectorSpec{4, 4}})),
        lump("NODES", nodes({root_})),
        lump("SECTORS", sectors({westSector_, eastSector_})),
        lump("REJECT", {}),
        lump("BLOCKMAP", {}),
    };
}

} // namespace MapBytes

