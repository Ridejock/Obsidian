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

} // namespace MapBytes
