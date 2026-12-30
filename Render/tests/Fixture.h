// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include "../../Graphics/tests/GfxBytes.h"
#include "../../Map/tests/MapBytes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace RenderFixture {

inline std::vector<std::byte> paletteLump()
{
    std::vector<std::byte> data_;
    for (int i_ = 0; i_ < 256; ++i_) {
        WadBytes::appendU8(data_, static_cast<std::uint8_t>(i_));
        WadBytes::appendU8(data_, static_cast<std::uint8_t>(255 - i_));
        WadBytes::appendU8(data_, 64);
    }
    return data_;
}

inline std::vector<std::byte> colormapLump()
{
    std::vector<std::byte> data_;
    for (int t_ = 0; t_ < 34; ++t_) {
        for (int i_ = 0; i_ < 256; ++i_) {
            std::uint8_t mapped_ = static_cast<std::uint8_t>(i_);
            if (t_ >= 32) {
                mapped_ = 255;
            } else if (t_ > 0) {
                mapped_ = static_cast<std::uint8_t>((i_ + t_) & 255);
            }
            WadBytes::appendU8(data_, mapped_);
        }
    }
    return data_;
}

inline std::vector<std::vector<GfxBytes::PostSpec>> gratePatchColumns(int width, int height)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        if ((x_ % 2) != 0) {
            continue;
        }
        GfxBytes::PostSpec post_;
        post_.top = 0;
        post_.pixels.resize(static_cast<std::size_t>(height));
        for (int y_ = 0; y_ < height; ++y_) {
            post_.pixels[static_cast<std::size_t>(y_)] =
                static_cast<std::uint8_t>(40 + ((x_ * 9 + y_ * 5) & 63));
        }
        columns_[static_cast<std::size_t>(x_)].push_back(std::move(post_));
    }
    return columns_;
}

inline std::vector<std::vector<GfxBytes::PostSpec>> asymmetricSpriteColumns(int width, int height)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        GfxBytes::PostSpec post_;
        post_.top = 0;
        post_.pixels.resize(static_cast<std::size_t>(height));
        for (int y_ = 0; y_ < height; ++y_) {
            post_.pixels[static_cast<std::size_t>(y_)] =
                static_cast<std::uint8_t>(20 + x_ * 20 + (y_ & 3));
        }
        columns_[static_cast<std::size_t>(x_)].push_back(std::move(post_));
    }
    return columns_;
}

inline std::vector<std::vector<GfxBytes::PostSpec>> spritePatchColumns(int width, int height)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        GfxBytes::PostSpec post_;
        post_.top = 1;
        post_.pixels.resize(static_cast<std::size_t>(height > 2 ? height - 2 : height));
        for (std::size_t y_ = 0; y_ < post_.pixels.size(); ++y_) {
            post_.pixels[y_] =
                static_cast<std::uint8_t>(80 + ((x_ * 11 + static_cast<int>(y_) * 7) & 63));
        }
        columns_[static_cast<std::size_t>(x_)].push_back(std::move(post_));
    }
    return columns_;
}

inline std::vector<std::vector<GfxBytes::PostSpec>> animPatchColumns(int width, int height)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        GfxBytes::PostSpec post_;
        post_.top = 0;
        post_.pixels.resize(static_cast<std::size_t>(height));
        for (int y_ = 0; y_ < height; ++y_) {
            post_.pixels[static_cast<std::size_t>(y_)] =
                static_cast<std::uint8_t>((x_ * 5 + y_ * 11 + 90) & 255);
        }
        columns_[static_cast<std::size_t>(x_)].push_back(std::move(post_));
    }
    return columns_;
}

inline std::vector<std::vector<GfxBytes::PostSpec>> solidPatchColumns(int width, int height)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        GfxBytes::PostSpec post_;
        post_.top = 0;
        post_.pixels.resize(static_cast<std::size_t>(height));
        for (int y_ = 0; y_ < height; ++y_) {
            post_.pixels[static_cast<std::size_t>(y_)] =
                static_cast<std::uint8_t>((x_ * 17 + y_ * 3) & 255);
        }
        columns_[static_cast<std::size_t>(x_)].push_back(std::move(post_));
    }
    return columns_;
}

inline void appendGraphics(std::vector<WadBytes::LumpSpec>& lumps)
{
    lumps.push_back(GfxBytes::lump("PLAYPAL", paletteLump()));
    lumps.push_back(GfxBytes::lump("COLORMAP", colormapLump()));
    lumps.push_back(
        GfxBytes::lump("PNAMES", GfxBytes::pnamesLump({"WALLPAT", "GRATEPAT", "ANIMPAT"})));
    lumps.push_back(GfxBytes::marker("P_START"));
    lumps.push_back(
        GfxBytes::lump("WALLPAT", GfxBytes::patchLump(16, 16, 0, 0, solidPatchColumns(16, 16))));
    lumps.push_back(
        GfxBytes::lump("GRATEPAT", GfxBytes::patchLump(16, 16, 0, 0, gratePatchColumns(16, 16))));
    lumps.push_back(
        GfxBytes::lump("ANIMPAT", GfxBytes::patchLump(16, 16, 0, 0, animPatchColumns(16, 16))));
    lumps.push_back(GfxBytes::marker("P_END"));
    lumps.push_back(GfxBytes::marker("S_START"));
    lumps.push_back(
        GfxBytes::lump("TESTA1", GfxBytes::patchLump(8, 16, 4, 16, spritePatchColumns(8, 16))));
    lumps.push_back(
        GfxBytes::lump("TESTA2A8", GfxBytes::patchLump(8, 16, 3, 16, spritePatchColumns(8, 16))));
    lumps.push_back(
        GfxBytes::lump("TESTB1", GfxBytes::patchLump(8, 16, 4, 16, spritePatchColumns(8, 16))));
    lumps.push_back(
        GfxBytes::lump("MIRR1", GfxBytes::patchLump(8, 16, 1, 16, asymmetricSpriteColumns(8, 16))));
    for (int rot_ = 1; rot_ <= 8; ++rot_) {
        const std::string name_ = std::string("DIR") + "A" + static_cast<char>('0' + rot_);
        auto columns_ = spritePatchColumns(8, 16);
        for (auto& column_ : columns_) {
            for (GfxBytes::PostSpec& post_ : column_) {
                for (std::uint8_t& pixel_ : post_.pixels) {
                    pixel_ = static_cast<std::uint8_t>(10 * rot_);
                }
            }
        }
        lumps.push_back(GfxBytes::lump(name_, GfxBytes::patchLump(8, 16, 4, 16, columns_)));
    }
    lumps.push_back(GfxBytes::marker("S_END"));
    lumps.push_back(GfxBytes::lump(
        "TEXTURE1",
        GfxBytes::textureLump({
            GfxBytes::TextureSpec{"WALLA", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"WALLB", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"WALLC", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"WALLD", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"UPPER1", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"LOWER1", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"NPOT", 12, 10, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"SKY1", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"SKY2", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"GRATE", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 1}}},
            GfxBytes::TextureSpec{"ANIM1", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
            GfxBytes::TextureSpec{"ANIM2", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 2}}},
        })));
    lumps.push_back(GfxBytes::marker("F_START"));
    lumps.push_back(GfxBytes::lump("FLOOR0_1", GfxBytes::flatLump(20)));
    lumps.push_back(GfxBytes::lump("CEIL1_1", GfxBytes::flatLump(90)));
    lumps.push_back(GfxBytes::lump("FLOOR1", GfxBytes::flatLump(40)));
    lumps.push_back(GfxBytes::lump("CEIL2", GfxBytes::flatLump(140)));
    lumps.push_back(GfxBytes::lump("FLATANI1", GfxBytes::flatLump(12)));
    lumps.push_back(GfxBytes::lump("FLATANI2", GfxBytes::flatLump(72)));
    lumps.push_back(GfxBytes::marker("F_END"));
}

// Clockwise square so each linedef's right/front side faces the interior.
inline std::vector<WadBytes::LumpSpec> clockwiseSquareMap(std::string_view markerName,
                                                          std::int16_t size)
{
    MapBytes::LinedefSpec west_;
    west_.end = 1;
    MapBytes::LinedefSpec north_;
    north_.start = 1;
    north_.end = 2;
    north_.front = 1;
    MapBytes::LinedefSpec east_;
    east_.start = 2;
    east_.end = 3;
    east_.front = 2;
    MapBytes::LinedefSpec south_;
    south_.start = 3;
    south_.end = 0;
    south_.front = 3;
    MapBytes::SidedefSpec s0_;
    s0_.xOff = 3;
    s0_.yOff = -2;
    s0_.middle = "WALLA";
    MapBytes::SidedefSpec s1_ = s0_;
    s1_.middle = "WALLB";
    MapBytes::SidedefSpec s2_ = s0_;
    s2_.middle = "WALLC";
    MapBytes::SidedefSpec s3_ = s0_;
    s3_.middle = "WALLD";
    MapBytes::SectorSpec sector_;
    sector_.floor = -8;
    sector_.ceiling = 72;
    sector_.light = 144;
    MapBytes::SegSpec g0_{0, 1, static_cast<std::int16_t>(16384), 0, 0, 0};
    MapBytes::SegSpec g1_{1, 2, 0, 1, 0, 0};
    MapBytes::SegSpec g2_{2, 3, static_cast<std::int16_t>(-16384), 2, 0, 0};
    MapBytes::SegSpec g3_{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0};
    const std::int16_t mid_ = static_cast<std::int16_t>(size / 2);
    const std::int16_t zero_ = 0;
    return {
        MapBytes::marker(markerName),
        MapBytes::lump("THINGS", MapBytes::things({MapBytes::ThingSpec{
                                     mid_, mid_, zero_, static_cast<std::int16_t>(1),
                                     static_cast<std::int16_t>(7)}})),
        MapBytes::lump("LINEDEFS", MapBytes::linedefs({west_, north_, east_, south_})),
        MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({s0_, s1_, s2_, s3_})),
        MapBytes::lump(
            "VERTEXES",
            MapBytes::vertices({{zero_, zero_}, {zero_, size}, {size, size}, {size, zero_}})),
        MapBytes::lump("SEGS", MapBytes::segs({g0_, g1_, g2_, g3_})),
        MapBytes::lump("SSECTORS", MapBytes::subsectors({MapBytes::SubsectorSpec{4, 0}})),
        MapBytes::lump("NODES", {}),
        MapBytes::lump("SECTORS", MapBytes::sectors({sector_})),
        MapBytes::lump("REJECT", {}),
        MapBytes::lump("BLOCKMAP", {}),
    };
}

inline std::vector<WadBytes::LumpSpec> clockwiseSplitMap()
{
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
    MapBytes::LinedefSpec midBack_;
    midBack_.start = 3;
    midBack_.end = 2;
    midBack_.front = 4;
    (void)midBack_;
    MapBytes::SidedefSpec side_;
    side_.middle = "-";
    side_.upper = "UPPER1";
    side_.lower = "LOWER1";
    MapBytes::SidedefSpec wall_ = side_;
    wall_.middle = "WALLA";
    wall_.upper = "-";
    wall_.lower = "-";
    MapBytes::SidedefSpec eastSide_ = wall_;
    eastSide_.sector = 1;
    MapBytes::SidedefSpec portalFront_ = side_;
    portalFront_.sector = 0;
    MapBytes::SidedefSpec portalBack_ = side_;
    portalBack_.sector = 1;
    MapBytes::SectorSpec westSector_;
    westSector_.floor = 0;
    westSector_.ceiling = 128;
    westSector_.light = 160;
    MapBytes::SectorSpec eastSector_ = westSector_;
    eastSector_.floor = 48;
    eastSector_.ceiling = 80;
    eastSector_.light = 128;
    MapBytes::NodeSpec root_;
    root_.x = 64;
    root_.y = 0;
    root_.dx = 0;
    root_.dy = 128;
    root_.rightTop = 128;
    root_.rightBottom = 0;
    root_.rightLeft = 64;
    root_.rightRight = 128;
    root_.leftTop = 128;
    root_.leftBottom = 0;
    root_.leftLeft = 0;
    root_.leftRight = 64;
    root_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 1);
    root_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    return {
        MapBytes::marker("MAP01"),
        MapBytes::lump("THINGS", MapBytes::things({MapBytes::ThingSpec{
                                     static_cast<std::int16_t>(32), static_cast<std::int16_t>(64),
                                     static_cast<std::int16_t>(0), static_cast<std::int16_t>(1),
                                     static_cast<std::int16_t>(7)}})),
        MapBytes::lump("LINEDEFS", MapBytes::linedefs(
                                       {west_, northW_, mid_, southW_, northE_, east_, southE_})),
        MapBytes::lump("SIDEDEFS",
                       MapBytes::sidedefs({wall_, wall_, portalFront_, wall_, portalBack_,
                                           eastSide_, eastSide_, eastSide_})),
        MapBytes::lump(
            "VERTEXES",
            MapBytes::vertices({{static_cast<std::int16_t>(0), static_cast<std::int16_t>(0)},
                                {static_cast<std::int16_t>(0), static_cast<std::int16_t>(128)},
                                {static_cast<std::int16_t>(64), static_cast<std::int16_t>(128)},
                                {static_cast<std::int16_t>(64), static_cast<std::int16_t>(0)},
                                {static_cast<std::int16_t>(128), static_cast<std::int16_t>(128)},
                                {static_cast<std::int16_t>(128), static_cast<std::int16_t>(0)}})),
        MapBytes::lump("SEGS",
                       MapBytes::segs({
                           MapBytes::SegSpec{0, 1, static_cast<std::int16_t>(16384), 0, 0, 0},
                           MapBytes::SegSpec{1, 2, 0, 1, 0, 0},
                           MapBytes::SegSpec{2, 3, static_cast<std::int16_t>(-16384), 2, 0, 0},
                           MapBytes::SegSpec{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0},
                           MapBytes::SegSpec{3, 2, static_cast<std::int16_t>(16384), 2, 1, 0},
                           MapBytes::SegSpec{2, 4, 0, 4, 0, 0},
                           MapBytes::SegSpec{4, 5, static_cast<std::int16_t>(-16384), 5, 0, 0},
                           MapBytes::SegSpec{5, 3, static_cast<std::int16_t>(-32768), 6, 0, 0},
                       })),
        MapBytes::lump("SSECTORS", MapBytes::subsectors({MapBytes::SubsectorSpec{4, 0},
                                                         MapBytes::SubsectorSpec{4, 4}})),
        MapBytes::lump("NODES", MapBytes::nodes({root_})),
        MapBytes::lump("SECTORS", MapBytes::sectors({westSector_, eastSector_})),
        MapBytes::lump("REJECT", {}),
        MapBytes::lump("BLOCKMAP", {}),
    };
}

// Three rooms in a row. Partitions at x=42 and x=84. Heights can step so
// each portal shows an upper and a lower wall.
inline std::vector<WadBytes::LumpSpec>
clockwiseThreeRoomMap(std::int16_t westFloor, std::int16_t westCeil, std::int16_t midFloor,
                      std::int16_t midCeil, std::int16_t eastFloor, std::int16_t eastCeil)
{
    auto line_ = [](std::uint16_t start, std::uint16_t end, std::uint16_t front,
                    std::uint16_t back = 0xffffu, std::uint16_t flags = 0) {
        MapBytes::LinedefSpec spec_;
        spec_.start = start;
        spec_.end = end;
        spec_.front = front;
        spec_.back = back;
        spec_.flags = flags;
        return spec_;
    };
    MapBytes::SidedefSpec wall_;
    wall_.middle = "WALLA";
    wall_.upper = "-";
    wall_.lower = "-";
    MapBytes::SidedefSpec midWall_ = wall_;
    midWall_.sector = 1;
    MapBytes::SidedefSpec eastWall_ = wall_;
    eastWall_.sector = 2;
    MapBytes::SidedefSpec portal_;
    portal_.middle = "-";
    portal_.upper = "UPPER1";
    portal_.lower = "LOWER1";
    MapBytes::SidedefSpec portalMidFront_ = portal_;
    portalMidFront_.sector = 1;
    MapBytes::SidedefSpec portalMidBack_ = portal_;
    portalMidBack_.sector = 1;
    MapBytes::SidedefSpec portalEast_ = portal_;
    portalEast_.sector = 2;
    MapBytes::SectorSpec west_;
    west_.floor = westFloor;
    west_.ceiling = westCeil;
    west_.light = 176;
    MapBytes::SectorSpec mid_ = west_;
    mid_.floor = midFloor;
    mid_.ceiling = midCeil;
    mid_.light = 144;
    MapBytes::SectorSpec east_ = west_;
    east_.floor = eastFloor;
    east_.ceiling = eastCeil;
    east_.light = 112;
    MapBytes::NodeSpec root_;
    root_.x = 84;
    root_.y = 0;
    root_.dx = 0;
    root_.dy = 128;
    root_.rightTop = 128;
    root_.rightBottom = 0;
    root_.rightLeft = 84;
    root_.rightRight = 128;
    root_.leftTop = 128;
    root_.leftBottom = 0;
    root_.leftLeft = 0;
    root_.leftRight = 84;
    root_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 2);
    root_.leftChild = 0;
    MapBytes::NodeSpec inner_;
    inner_.x = 42;
    inner_.y = 0;
    inner_.dx = 0;
    inner_.dy = 128;
    inner_.rightTop = 128;
    inner_.rightBottom = 0;
    inner_.rightLeft = 42;
    inner_.rightRight = 84;
    inner_.leftTop = 128;
    inner_.leftBottom = 0;
    inner_.leftLeft = 0;
    inner_.leftRight = 42;
    inner_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 1);
    inner_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    const auto v_ = [](int x, int y) {
        return std::pair<std::int16_t, std::int16_t>{static_cast<std::int16_t>(x),
                                                     static_cast<std::int16_t>(y)};
    };
    return {
        MapBytes::marker("MAP01"),
        MapBytes::lump("THINGS", MapBytes::things({MapBytes::ThingSpec{
                                     static_cast<std::int16_t>(20), static_cast<std::int16_t>(64),
                                     static_cast<std::int16_t>(0), static_cast<std::int16_t>(1),
                                     static_cast<std::int16_t>(7)}})),
        MapBytes::lump(
            "LINEDEFS",
            MapBytes::linedefs({line_(0, 1, 0), line_(1, 2, 1), line_(2, 3, 2, 4, 4),
                                line_(3, 0, 3), line_(2, 4, 5), line_(4, 5, 6, 8, 4),
                                line_(5, 3, 7), line_(4, 6, 9), line_(6, 7, 10), line_(7, 5, 11)})),
        MapBytes::lump("SIDEDEFS",
                       MapBytes::sidedefs({wall_, wall_, portal_, wall_, portalMidBack_, midWall_,
                                           portalMidFront_, midWall_, portalEast_, eastWall_,
                                           eastWall_, eastWall_})),
        MapBytes::lump("VERTEXES",
                       MapBytes::vertices({v_(0, 0), v_(0, 128), v_(42, 128), v_(42, 0),
                                           v_(84, 128), v_(84, 0), v_(128, 128), v_(128, 0)})),
        MapBytes::lump("SEGS",
                       MapBytes::segs({
                           MapBytes::SegSpec{0, 1, static_cast<std::int16_t>(16384), 0, 0, 0},
                           MapBytes::SegSpec{1, 2, 0, 1, 0, 0},
                           MapBytes::SegSpec{2, 3, static_cast<std::int16_t>(-16384), 2, 0, 0},
                           MapBytes::SegSpec{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0},
                           MapBytes::SegSpec{3, 2, static_cast<std::int16_t>(16384), 2, 1, 0},
                           MapBytes::SegSpec{2, 4, 0, 4, 0, 0},
                           MapBytes::SegSpec{4, 5, static_cast<std::int16_t>(-16384), 5, 0, 0},
                           MapBytes::SegSpec{5, 3, static_cast<std::int16_t>(-32768), 6, 0, 0},
                           MapBytes::SegSpec{5, 4, static_cast<std::int16_t>(16384), 5, 1, 0},
                           MapBytes::SegSpec{4, 6, 0, 7, 0, 0},
                           MapBytes::SegSpec{6, 7, static_cast<std::int16_t>(-16384), 8, 0, 0},
                           MapBytes::SegSpec{7, 5, static_cast<std::int16_t>(-32768), 9, 0, 0},
                       })),
        MapBytes::lump("SSECTORS", MapBytes::subsectors({MapBytes::SubsectorSpec{4, 0},
                                                         MapBytes::SubsectorSpec{4, 4},
                                                         MapBytes::SubsectorSpec{4, 8}})),
        MapBytes::lump("NODES", MapBytes::nodes({inner_, root_})),
        MapBytes::lump("SECTORS", MapBytes::sectors({west_, mid_, east_})),
        MapBytes::lump("REJECT", {}),
        MapBytes::lump("BLOCKMAP", {}),
    };
}

inline std::vector<WadBytes::LumpSpec> nestedOpeningMap()
{
    return clockwiseThreeRoomMap(40, 80, 48, 72, 56, 64);
}

inline std::vector<WadBytes::LumpSpec> nearerCeilingMap()
{
    auto lumps_ = clockwiseSplitMap();
    MapBytes::SectorSpec west_;
    west_.floor = 0;
    west_.ceiling = 64;
    west_.light = 160;
    MapBytes::SectorSpec east_ = west_;
    east_.ceiling = 128;
    east_.light = 128;
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, east_}));
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> nearerFloorMap()
{
    auto lumps_ = clockwiseSplitMap();
    MapBytes::SectorSpec west_;
    west_.floor = 32;
    west_.ceiling = 128;
    west_.light = 160;
    MapBytes::SectorSpec east_ = west_;
    east_.floor = 0;
    east_.light = 128;
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, east_}));
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> invertedSquareMap()
{
    auto lumps_ = clockwiseSquareMap("MAP01", 128);
    MapBytes::SectorSpec sector_;
    sector_.floor = 80;
    sector_.ceiling = 16;
    sector_.light = 144;
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({sector_}));
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> closedDoorMap()
{
    auto lumps_ = clockwiseSplitMap();
    MapBytes::SectorSpec west_;
    west_.floor = 0;
    west_.ceiling = 128;
    west_.light = 160;
    MapBytes::SectorSpec door_ = west_;
    door_.floor = 80;
    door_.ceiling = 80;
    door_.light = 128;
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, door_}));
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> splitSegSquareMap()
{
    MapBytes::LinedefSpec west_;
    west_.end = 1;
    MapBytes::LinedefSpec north_;
    north_.start = 1;
    north_.end = 2;
    north_.front = 1;
    MapBytes::LinedefSpec east_;
    east_.start = 2;
    east_.end = 3;
    east_.front = 2;
    MapBytes::LinedefSpec south_;
    south_.start = 3;
    south_.end = 0;
    south_.front = 3;
    MapBytes::SidedefSpec s0_;
    s0_.xOff = 3;
    s0_.yOff = -2;
    s0_.middle = "WALLA";
    MapBytes::SidedefSpec s1_ = s0_;
    s1_.middle = "WALLB";
    MapBytes::SidedefSpec s2_ = s0_;
    s2_.middle = "WALLC";
    MapBytes::SidedefSpec s3_ = s0_;
    s3_.middle = "WALLD";
    MapBytes::SectorSpec sector_;
    sector_.floor = -8;
    sector_.ceiling = 72;
    sector_.light = 144;
    MapBytes::NodeSpec root_;
    root_.x = 0;
    root_.y = 64;
    root_.dx = 128;
    root_.dy = 0;
    root_.rightTop = 64;
    root_.rightBottom = 0;
    root_.rightLeft = 0;
    root_.rightRight = 128;
    root_.leftTop = 128;
    root_.leftBottom = 64;
    root_.leftLeft = 0;
    root_.leftRight = 128;
    root_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
    root_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 1);
    return {
        MapBytes::marker("MAP01"),
        MapBytes::lump("THINGS", MapBytes::things({MapBytes::ThingSpec{
                                     static_cast<std::int16_t>(64), static_cast<std::int16_t>(32),
                                     static_cast<std::int16_t>(0), static_cast<std::int16_t>(1),
                                     static_cast<std::int16_t>(7)}})),
        MapBytes::lump("LINEDEFS", MapBytes::linedefs({west_, north_, east_, south_})),
        MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({s0_, s1_, s2_, s3_})),
        MapBytes::lump(
            "VERTEXES",
            MapBytes::vertices({{static_cast<std::int16_t>(0), static_cast<std::int16_t>(0)},
                                {static_cast<std::int16_t>(0), static_cast<std::int16_t>(128)},
                                {static_cast<std::int16_t>(128), static_cast<std::int16_t>(128)},
                                {static_cast<std::int16_t>(128), static_cast<std::int16_t>(0)},
                                {static_cast<std::int16_t>(128), static_cast<std::int16_t>(64)},
                                {static_cast<std::int16_t>(0), static_cast<std::int16_t>(64)}})),
        MapBytes::lump("SEGS",
                       MapBytes::segs({
                           MapBytes::SegSpec{0, 5, static_cast<std::int16_t>(16384), 0, 0, 0},
                           MapBytes::SegSpec{4, 3, static_cast<std::int16_t>(-16384), 2, 0,
                                             static_cast<std::int16_t>(64)},
                           MapBytes::SegSpec{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0},
                           MapBytes::SegSpec{5, 1, static_cast<std::int16_t>(16384), 0, 0,
                                             static_cast<std::int16_t>(64)},
                           MapBytes::SegSpec{1, 2, 0, 1, 0, 0},
                           MapBytes::SegSpec{2, 4, static_cast<std::int16_t>(-16384), 2, 0, 0},
                       })),
        MapBytes::lump("SSECTORS", MapBytes::subsectors({MapBytes::SubsectorSpec{3, 0},
                                                         MapBytes::SubsectorSpec{3, 3}})),
        MapBytes::lump("NODES", MapBytes::nodes({root_})),
        MapBytes::lump("SECTORS", MapBytes::sectors({sector_})),
        MapBytes::lump("REJECT", {}),
        MapBytes::lump("BLOCKMAP", {}),
    };
}

inline std::vector<WadBytes::LumpSpec> texturedSquare(std::string_view name = "MAP01")
{
    std::vector<WadBytes::LumpSpec> lumps_;
    appendGraphics(lumps_);
    auto map_ = clockwiseSquareMap(name, 128);
    lumps_.insert(lumps_.end(), map_.begin(), map_.end());
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> texturedSplit()
{
    std::vector<WadBytes::LumpSpec> lumps_;
    appendGraphics(lumps_);
    auto map_ = clockwiseSplitMap();
    lumps_.insert(lumps_.end(), map_.begin(), map_.end());
    return lumps_;
}

// West subsector keeps sector 0 on its first segs, but the portal sidedef and
// the south wall sidedef name sector 1. The loader warns and keeps sector 0.
inline std::vector<WadBytes::LumpSpec> disagreeingSubsectorMap()
{
    auto lumps_ = clockwiseSplitMap();
    MapBytes::SidedefSpec wall_;
    wall_.middle = "WALLA";
    MapBytes::SidedefSpec north_ = wall_;
    north_.sector = 1;
    north_.middle = "WALLD";
    MapBytes::SidedefSpec south_ = wall_;
    MapBytes::SidedefSpec portal_;
    portal_.middle = "-";
    portal_.upper = "-";
    portal_.lower = "LOWER1";
    portal_.sector = 1;
    MapBytes::SidedefSpec portalBack_ = portal_;
    portalBack_.sector = 2;
    MapBytes::SidedefSpec east_ = wall_;
    east_.sector = 2;
    east_.middle = "WALLC";
    MapBytes::SectorSpec owner_;
    owner_.floor = 0;
    owner_.ceiling = 64;
    owner_.light = 200;
    MapBytes::SectorSpec ghost_ = owner_;
    ghost_.ceiling = 112;
    ghost_.light = 48;
    MapBytes::SectorSpec back_ = owner_;
    back_.ceiling = 80;
    back_.light = 96;
    lumps_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({wall_, north_, portal_, south_,
                                                               portalBack_, east_, east_, east_}));
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({owner_, ghost_, back_}));
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> withGraphics(std::vector<WadBytes::LumpSpec> map)
{
    std::vector<WadBytes::LumpSpec> lumps_;
    appendGraphics(lumps_);
    lumps_.insert(lumps_.end(), map.begin(), map.end());
    return lumps_;
}

inline std::vector<WadBytes::LumpSpec> gratedSplit()
{
    auto map_ = clockwiseSplitMap();
    MapBytes::SidedefSpec wall_;
    wall_.middle = "WALLA";
    MapBytes::SidedefSpec east_ = wall_;
    east_.sector = 1;
    MapBytes::SidedefSpec portal_;
    portal_.middle = "GRATE";
    portal_.upper = "UPPER1";
    portal_.lower = "LOWER1";
    MapBytes::SidedefSpec portalBack_ = portal_;
    portalBack_.sector = 1;
    map_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({wall_, wall_, portal_, wall_,
                                                             portalBack_, east_, east_, east_}));
    return withGraphics(std::move(map_));
}

inline std::vector<WadBytes::LumpSpec> skySplit()
{
    auto map_ = clockwiseSplitMap();
    MapBytes::SectorSpec west_;
    west_.floor = 0;
    west_.ceiling = 64;
    west_.ceilTex = "F_SKY1";
    west_.light = 160;
    MapBytes::SectorSpec east_ = west_;
    east_.ceiling = 128;
    east_.light = 128;
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, east_}));
    return withGraphics(std::move(map_));
}

inline std::vector<WadBytes::LumpSpec> animatedSquare()
{
    auto map_ = clockwiseSquareMap("MAP01", 128);
    MapBytes::SidedefSpec side_;
    side_.middle = "ANIM1";
    map_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({side_, side_, side_, side_}));
    MapBytes::SectorSpec sector_;
    sector_.floor = -8;
    sector_.ceiling = 72;
    sector_.floorTex = "FLATANI1";
    sector_.ceilTex = "CEIL1_1";
    sector_.light = 192;
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({sector_}));
    return withGraphics(std::move(map_));
}

inline std::vector<WadBytes::LumpSpec> gratedCorridor()
{
    auto line_ = [](std::uint16_t start, std::uint16_t end, std::uint16_t front,
                    std::uint16_t back = 0xffffu, std::uint16_t flags = 0) {
        MapBytes::LinedefSpec spec_;
        spec_.start = start;
        spec_.end = end;
        spec_.front = front;
        spec_.back = back;
        spec_.flags = flags;
        return spec_;
    };
    MapBytes::SidedefSpec wall_;
    wall_.middle = "WALLA";
    wall_.upper = "-";
    wall_.lower = "-";
    MapBytes::SidedefSpec grate_;
    grate_.middle = "GRATE";
    grate_.upper = "UPPER1";
    grate_.lower = "LOWER1";
    std::vector<MapBytes::SidedefSpec> sides_;
    std::vector<MapBytes::LinedefSpec> lines_;
    std::vector<MapBytes::SegSpec> segs_;
    std::vector<MapBytes::SubsectorSpec> subs_;
    std::vector<MapBytes::SectorSpec> sectors_;
    std::uint16_t portalLine_ = 0;
    const auto v_ = [](int x, int y) {
        return std::pair<std::int16_t, std::int16_t>{static_cast<std::int16_t>(x),
                                                     static_cast<std::int16_t>(y)};
    };
    std::vector<std::pair<std::int16_t, std::int16_t>> verts_ = {v_(0, 0), v_(0, 128)};
    for (int room_ = 0; room_ < 4; ++room_) {
        const int x1_ = (room_ + 1) * 64;
        verts_.push_back(v_(x1_, 128));
        verts_.push_back(v_(x1_, 0));
        MapBytes::SectorSpec sector_;
        sector_.floor = 0;
        sector_.ceiling = 128;
        sector_.light = static_cast<std::int16_t>(160 - room_ * 16);
        sectors_.push_back(sector_);
        MapBytes::SidedefSpec roomWall_ = wall_;
        roomWall_.sector = static_cast<std::uint16_t>(room_);
        const std::uint16_t west0_ = static_cast<std::uint16_t>(room_ == 0 ? 0 : room_ * 2 + 1);
        const std::uint16_t west1_ = static_cast<std::uint16_t>(room_ == 0 ? 1 : room_ * 2);
        const std::uint16_t east1_ = static_cast<std::uint16_t>(room_ * 2 + 2);
        const std::uint16_t east0_ = static_cast<std::uint16_t>(room_ * 2 + 3);
        const std::uint16_t firstSeg_ = static_cast<std::uint16_t>(segs_.size());
        if (room_ == 0) {
            sides_.push_back(roomWall_);
            lines_.push_back(line_(west0_, west1_, static_cast<std::uint16_t>(sides_.size() - 1)));
            segs_.push_back(MapBytes::SegSpec{west0_, west1_, static_cast<std::int16_t>(16384),
                                              static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        } else {
            MapBytes::SidedefSpec back_ = grate_;
            back_.sector = static_cast<std::uint16_t>(room_);
            sides_.push_back(back_);
            segs_.push_back(MapBytes::SegSpec{static_cast<std::uint16_t>(west0_),
                                              static_cast<std::uint16_t>(west1_),
                                              static_cast<std::int16_t>(16384), portalLine_, 1, 0});
        }
        sides_.push_back(roomWall_);
        lines_.push_back(line_(west1_, east1_, static_cast<std::uint16_t>(sides_.size() - 1)));
        segs_.push_back(MapBytes::SegSpec{west1_, east1_, 0,
                                          static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        if (room_ < 3) {
            MapBytes::SidedefSpec front_ = grate_;
            front_.sector = static_cast<std::uint16_t>(room_);
            sides_.push_back(front_);
            const std::uint16_t frontSide_ = static_cast<std::uint16_t>(sides_.size() - 1);
            sides_.push_back(grate_);
            sides_.back().sector = static_cast<std::uint16_t>(room_ + 1);
            const std::uint16_t backSide_ = static_cast<std::uint16_t>(sides_.size() - 1);
            lines_.push_back(line_(east1_, east0_, frontSide_, backSide_, 4));
            portalLine_ = static_cast<std::uint16_t>(lines_.size() - 1);
            segs_.push_back(MapBytes::SegSpec{east1_, east0_, static_cast<std::int16_t>(-16384),
                                              portalLine_, 0, 0});
        } else {
            sides_.push_back(roomWall_);
            lines_.push_back(line_(east1_, east0_, static_cast<std::uint16_t>(sides_.size() - 1)));
            segs_.push_back(MapBytes::SegSpec{east1_, east0_, static_cast<std::int16_t>(-16384),
                                              static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        }
        sides_.push_back(roomWall_);
        lines_.push_back(line_(east0_, west0_, static_cast<std::uint16_t>(sides_.size() - 1)));
        segs_.push_back(MapBytes::SegSpec{east0_, west0_, static_cast<std::int16_t>(-32768),
                                          static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        subs_.push_back(MapBytes::SubsectorSpec{4, firstSeg_});
    }
    std::vector<MapBytes::NodeSpec> nodes_;
    for (int split_ = 0; split_ < 3; ++split_) {
        const int x_ = (split_ + 1) * 64;
        MapBytes::NodeSpec node_;
        node_.x = static_cast<std::int16_t>(x_);
        node_.y = 0;
        node_.dx = 0;
        node_.dy = 128;
        node_.rightTop = 128;
        node_.rightBottom = 0;
        node_.rightLeft = static_cast<std::int16_t>(x_);
        node_.rightRight = 256;
        node_.leftTop = 128;
        node_.leftBottom = 0;
        node_.leftLeft = 0;
        node_.leftRight = static_cast<std::int16_t>(x_);
        node_.rightChild = static_cast<std::uint16_t>(MapBytes::kLeaf | (split_ + 1));
        if (split_ == 0) {
            node_.leftChild = static_cast<std::uint16_t>(MapBytes::kLeaf | 0);
        } else {
            node_.leftChild = static_cast<std::uint16_t>(split_ - 1);
        }
        nodes_.push_back(node_);
    }
    return withGraphics({
        MapBytes::marker("MAP01"),
        MapBytes::lump("THINGS", MapBytes::things({MapBytes::ThingSpec{
                                     static_cast<std::int16_t>(16), static_cast<std::int16_t>(64),
                                     static_cast<std::int16_t>(0), static_cast<std::int16_t>(1),
                                     static_cast<std::int16_t>(7)}})),
        MapBytes::lump("LINEDEFS", MapBytes::linedefs(lines_)),
        MapBytes::lump("SIDEDEFS", MapBytes::sidedefs(sides_)),
        MapBytes::lump("VERTEXES", MapBytes::vertices(verts_)),
        MapBytes::lump("SEGS", MapBytes::segs(segs_)),
        MapBytes::lump("SSECTORS", MapBytes::subsectors(subs_)),
        MapBytes::lump("NODES", MapBytes::nodes(nodes_)),
        MapBytes::lump("SECTORS", MapBytes::sectors(sectors_)),
        MapBytes::lump("REJECT", {}),
        MapBytes::lump("BLOCKMAP", {}),
    });
}

} // namespace RenderFixture
