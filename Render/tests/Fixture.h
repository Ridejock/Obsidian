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
    lumps.push_back(GfxBytes::lump("PNAMES", GfxBytes::pnamesLump({"WALLPAT"})));
    lumps.push_back(GfxBytes::marker("P_START"));
    lumps.push_back(GfxBytes::lump(
        "WALLPAT", GfxBytes::patchLump(16, 16, 0, 0, solidPatchColumns(16, 16))));
    lumps.push_back(GfxBytes::marker("P_END"));
    lumps.push_back(GfxBytes::lump(
        "TEXTURE1", GfxBytes::textureLump({
                        GfxBytes::TextureSpec{"WALLA", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
                        GfxBytes::TextureSpec{"WALLB", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
                        GfxBytes::TextureSpec{"WALLC", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
                        GfxBytes::TextureSpec{"WALLD", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
                        GfxBytes::TextureSpec{"UPPER1", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
                        GfxBytes::TextureSpec{"LOWER1", 16, 16, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
                        GfxBytes::TextureSpec{"NPOT", 12, 10, {GfxBytes::TexturePatchSpec{0, 0, 0}}},
                    })));
}

// Clockwise square so each linedef's right/front side faces the interior.
inline std::vector<WadBytes::LumpSpec> clockwiseSquareMap(std::string_view markerName, std::int16_t size)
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
        MapBytes::lump("VERTEXES", MapBytes::vertices({{zero_, zero_},
                                                       {zero_, size},
                                                       {size, size},
                                                       {size, zero_}})),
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
        MapBytes::lump("LINEDEFS",
                       MapBytes::linedefs({west_, northW_, mid_, southW_, northE_, east_, southE_})),
        MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({wall_, wall_, portalFront_, wall_, portalBack_,
                                                       eastSide_, eastSide_, eastSide_})),
        MapBytes::lump("VERTEXES",
                       MapBytes::vertices({{static_cast<std::int16_t>(0), static_cast<std::int16_t>(0)},
                                           {static_cast<std::int16_t>(0), static_cast<std::int16_t>(128)},
                                           {static_cast<std::int16_t>(64), static_cast<std::int16_t>(128)},
                                           {static_cast<std::int16_t>(64), static_cast<std::int16_t>(0)},
                                           {static_cast<std::int16_t>(128), static_cast<std::int16_t>(128)},
                                           {static_cast<std::int16_t>(128), static_cast<std::int16_t>(0)}})),
        MapBytes::lump("SEGS", MapBytes::segs({
                                   MapBytes::SegSpec{0, 1, static_cast<std::int16_t>(16384), 0, 0, 0},
                                   MapBytes::SegSpec{1, 2, 0, 1, 0, 0},
                                   MapBytes::SegSpec{2, 3, static_cast<std::int16_t>(-16384), 2, 0, 0},
                                   MapBytes::SegSpec{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0},
                                   MapBytes::SegSpec{3, 2, static_cast<std::int16_t>(16384), 2, 1, 0},
                                   MapBytes::SegSpec{2, 4, 0, 4, 0, 0},
                                   MapBytes::SegSpec{4, 5, static_cast<std::int16_t>(-16384), 5, 0, 0},
                                   MapBytes::SegSpec{5, 3, static_cast<std::int16_t>(-32768), 6, 0, 0},
                               })),
        MapBytes::lump("SSECTORS",
                       MapBytes::subsectors({MapBytes::SubsectorSpec{4, 0}, MapBytes::SubsectorSpec{4, 4}})),
        MapBytes::lump("NODES", MapBytes::nodes({root_})),
        MapBytes::lump("SECTORS", MapBytes::sectors({westSector_, eastSector_})),
        MapBytes::lump("REJECT", {}),
        MapBytes::lump("BLOCKMAP", {}),
    };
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
        MapBytes::lump("VERTEXES",
                       MapBytes::vertices({{static_cast<std::int16_t>(0), static_cast<std::int16_t>(0)},
                                           {static_cast<std::int16_t>(0), static_cast<std::int16_t>(128)},
                                           {static_cast<std::int16_t>(128), static_cast<std::int16_t>(128)},
                                           {static_cast<std::int16_t>(128), static_cast<std::int16_t>(0)},
                                           {static_cast<std::int16_t>(128), static_cast<std::int16_t>(64)},
                                           {static_cast<std::int16_t>(0), static_cast<std::int16_t>(64)}})),
        MapBytes::lump("SEGS", MapBytes::segs({
                                   MapBytes::SegSpec{0, 5, static_cast<std::int16_t>(16384), 0, 0, 0},
                                   MapBytes::SegSpec{4, 3, static_cast<std::int16_t>(-16384), 2, 0,
                                                     static_cast<std::int16_t>(64)},
                                   MapBytes::SegSpec{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0},
                                   MapBytes::SegSpec{5, 1, static_cast<std::int16_t>(16384), 0, 0,
                                                     static_cast<std::int16_t>(64)},
                                   MapBytes::SegSpec{1, 2, 0, 1, 0, 0},
                                   MapBytes::SegSpec{2, 4, static_cast<std::int16_t>(-16384), 2, 0, 0},
                               })),
        MapBytes::lump("SSECTORS",
                       MapBytes::subsectors({MapBytes::SubsectorSpec{3, 0}, MapBytes::SubsectorSpec{3, 3}})),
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

inline std::vector<WadBytes::LumpSpec> withGraphics(std::vector<WadBytes::LumpSpec> map)
{
    std::vector<WadBytes::LumpSpec> lumps_;
    appendGraphics(lumps_);
    lumps_.insert(lumps_.end(), map.begin(), map.end());
    return lumps_;
}

} // namespace RenderFixture
