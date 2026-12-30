// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "WadBuild.h"

#include <cstddef>

namespace BenchWad {

void appendU8(std::vector<std::byte>& out, std::uint8_t value)
{
    out.push_back(static_cast<std::byte>(value));
}

void appendU16(std::vector<std::byte>& out, std::uint16_t value)
{
    appendU8(out, static_cast<std::uint8_t>(value & 0xffu));
    appendU8(out, static_cast<std::uint8_t>((value >> 8) & 0xffu));
}

void appendI16(std::vector<std::byte>& out, std::int16_t value)
{
    appendU16(out, static_cast<std::uint16_t>(value));
}

void appendI32(std::vector<std::byte>& out, std::int32_t value)
{
    appendU16(out, static_cast<std::uint16_t>(static_cast<std::uint32_t>(value) & 0xffffu));
    appendU16(out, static_cast<std::uint16_t>((static_cast<std::uint32_t>(value) >> 16) & 0xffffu));
}

void appendName8(std::vector<std::byte>& out, std::string_view name)
{
    for (std::size_t i_ = 0; i_ < 8; ++i_) {
        const char ch_ = i_ < name.size() ? name[i_] : '\0';
        appendU8(out, static_cast<std::uint8_t>(ch_));
    }
}

std::vector<std::byte> buildPwad(const std::vector<Lump>& lumps)
{
    std::vector<std::byte> data_;
    appendU8(data_, static_cast<std::uint8_t>('P'));
    appendU8(data_, static_cast<std::uint8_t>('W'));
    appendU8(data_, static_cast<std::uint8_t>('A'));
    appendU8(data_, static_cast<std::uint8_t>('D'));
    appendI32(data_, static_cast<std::int32_t>(lumps.size()));
    const std::size_t directoryPos_ = data_.size();
    appendI32(data_, 0);

    std::vector<std::int32_t> offsets_(lumps.size(), 0);
    std::vector<std::int32_t> sizes_(lumps.size(), 0);
    for (std::size_t i_ = 0; i_ < lumps.size(); ++i_) {
        sizes_[i_] = static_cast<std::int32_t>(lumps[i_].payload.size());
        if (sizes_[i_] > 0) {
            offsets_[i_] = static_cast<std::int32_t>(data_.size());
            data_.insert(data_.end(), lumps[i_].payload.begin(), lumps[i_].payload.end());
        }
    }

    const std::int32_t directoryOffset_ = static_cast<std::int32_t>(data_.size());
    data_[directoryPos_] = static_cast<std::byte>(directoryOffset_ & 0xff);
    data_[directoryPos_ + 1] = static_cast<std::byte>((directoryOffset_ >> 8) & 0xff);
    data_[directoryPos_ + 2] = static_cast<std::byte>((directoryOffset_ >> 16) & 0xff);
    data_[directoryPos_ + 3] = static_cast<std::byte>((directoryOffset_ >> 24) & 0xff);

    for (std::size_t i_ = 0; i_ < lumps.size(); ++i_) {
        appendI32(data_, offsets_[i_]);
        appendI32(data_, sizes_[i_]);
        appendName8(data_, lumps[i_].name);
    }
    return data_;
}

Lump marker(std::string_view name)
{
    Lump lump_;
    lump_.name = std::string(name);
    return lump_;
}

Lump lump(std::string_view name, std::vector<std::byte> payload)
{
    Lump lump_;
    lump_.name = std::string(name);
    lump_.payload = std::move(payload);
    return lump_;
}

std::vector<std::byte> vertices(const std::vector<Vertex>& list)
{
    std::vector<std::byte> out_;
    for (const Vertex& vertex_ : list) {
        appendI16(out_, vertex_.x);
        appendI16(out_, vertex_.y);
    }
    return out_;
}

std::vector<std::byte> linedefs(const std::vector<Linedef>& list)
{
    std::vector<std::byte> out_;
    for (const Linedef& line_ : list) {
        appendU16(out_, line_.start);
        appendU16(out_, line_.end);
        appendU16(out_, line_.flags);
        appendU16(out_, 0);
        appendU16(out_, 0);
        appendU16(out_, line_.front);
        appendU16(out_, line_.back);
    }
    return out_;
}

std::vector<std::byte> sidedefs(const std::vector<Sidedef>& list)
{
    std::vector<std::byte> out_;
    for (const Sidedef& side_ : list) {
        appendI16(out_, side_.xOff);
        appendI16(out_, side_.yOff);
        appendName8(out_, side_.upper);
        appendName8(out_, side_.lower);
        appendName8(out_, side_.middle);
        appendU16(out_, side_.sector);
    }
    return out_;
}

std::vector<std::byte> sectors(const std::vector<Sector>& list)
{
    std::vector<std::byte> out_;
    for (const Sector& sector_ : list) {
        appendI16(out_, sector_.floor);
        appendI16(out_, sector_.ceiling);
        appendName8(out_, sector_.floorTex);
        appendName8(out_, sector_.ceilTex);
        appendI16(out_, sector_.light);
        appendU16(out_, 0);
        appendU16(out_, 0);
    }
    return out_;
}

std::vector<std::byte> segs(const std::vector<Seg>& list)
{
    std::vector<std::byte> out_;
    for (const Seg& seg_ : list) {
        appendU16(out_, seg_.start);
        appendU16(out_, seg_.end);
        appendI16(out_, seg_.angle);
        appendU16(out_, seg_.linedef);
        appendU16(out_, seg_.direction);
        appendI16(out_, seg_.offset);
    }
    return out_;
}

std::vector<std::byte> subsectors(const std::vector<Subsector>& list)
{
    std::vector<std::byte> out_;
    for (const Subsector& sub_ : list) {
        appendU16(out_, sub_.count);
        appendU16(out_, sub_.first);
    }
    return out_;
}

std::vector<std::byte> nodes(const std::vector<Node>& list)
{
    std::vector<std::byte> out_;
    for (const Node& node_ : list) {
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
        appendU16(out_, node_.rightChild);
        appendU16(out_, node_.leftChild);
    }
    return out_;
}

std::vector<std::byte> things(const std::vector<Thing>& list)
{
    std::vector<std::byte> out_;
    for (const Thing& thing_ : list) {
        appendI16(out_, thing_.x);
        appendI16(out_, thing_.y);
        appendI16(out_, thing_.angle);
        appendI16(out_, thing_.type);
        appendI16(out_, thing_.flags);
    }
    return out_;
}

std::vector<std::byte> paletteLump()
{
    std::vector<std::byte> data_;
    for (int i_ = 0; i_ < 256; ++i_) {
        appendU8(data_, static_cast<std::uint8_t>(i_));
        appendU8(data_, static_cast<std::uint8_t>(255 - i_));
        appendU8(data_, 64);
    }
    return data_;
}

std::vector<std::byte> colormapLump()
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
            appendU8(data_, mapped_);
        }
    }
    return data_;
}

std::vector<std::byte> pnamesLump(const std::vector<std::string>& names)
{
    std::vector<std::byte> data_;
    appendI32(data_, static_cast<std::int32_t>(names.size()));
    for (const std::string& name_ : names) {
        appendName8(data_, name_);
    }
    return data_;
}

std::vector<std::byte> patchLump(std::int16_t width, std::int16_t height, std::int16_t left,
                                 std::int16_t top, const std::vector<std::vector<Post>>& columns)
{
    std::vector<std::byte> data_;
    appendI16(data_, width);
    appendI16(data_, height);
    appendI16(data_, left);
    appendI16(data_, top);
    const std::size_t tablePos_ = data_.size();
    for (int i_ = 0; i_ < width; ++i_) {
        appendI32(data_, 0);
    }
    std::vector<std::uint32_t> offsets_(static_cast<std::size_t>(width), 0);
    for (int x_ = 0; x_ < width; ++x_) {
        offsets_[static_cast<std::size_t>(x_)] = static_cast<std::uint32_t>(data_.size());
        const auto& posts_ = columns[static_cast<std::size_t>(x_)];
        for (const Post& post_ : posts_) {
            appendU8(data_, post_.top);
            appendU8(data_, static_cast<std::uint8_t>(post_.pixels.size()));
            appendU8(data_, 0);
            for (std::uint8_t pixel_ : post_.pixels) {
                appendU8(data_, pixel_);
            }
            appendU8(data_, 0);
        }
        appendU8(data_, 0xff);
    }
    for (int x_ = 0; x_ < width; ++x_) {
        const std::uint32_t offset_ = offsets_[static_cast<std::size_t>(x_)];
        const std::size_t pos_ = tablePos_ + static_cast<std::size_t>(x_) * 4u;
        data_[pos_] = static_cast<std::byte>(offset_ & 0xffu);
        data_[pos_ + 1] = static_cast<std::byte>((offset_ >> 8) & 0xffu);
        data_[pos_ + 2] = static_cast<std::byte>((offset_ >> 16) & 0xffu);
        data_[pos_ + 3] = static_cast<std::byte>((offset_ >> 24) & 0xffu);
    }
    return data_;
}

std::vector<std::byte> textureLump(const std::vector<Texture>& textures)
{
    std::vector<std::byte> data_;
    appendI32(data_, static_cast<std::int32_t>(textures.size()));
    const std::size_t tablePos_ = data_.size();
    for (std::size_t i_ = 0; i_ < textures.size(); ++i_) {
        appendI32(data_, 0);
    }
    std::vector<std::int32_t> offsets_(textures.size());
    for (std::size_t i_ = 0; i_ < textures.size(); ++i_) {
        offsets_[i_] = static_cast<std::int32_t>(data_.size());
        appendName8(data_, textures[i_].name);
        appendI32(data_, 0);
        appendI16(data_, textures[i_].width);
        appendI16(data_, textures[i_].height);
        appendI32(data_, 0);
        appendI16(data_, static_cast<std::int16_t>(textures[i_].patches.size()));
        for (const TexturePatch& patch_ : textures[i_].patches) {
            appendI16(data_, patch_.originX);
            appendI16(data_, patch_.originY);
            appendI16(data_, patch_.patch);
            appendI16(data_, 1);
            appendI16(data_, 0);
        }
    }
    for (std::size_t i_ = 0; i_ < textures.size(); ++i_) {
        const std::int32_t offset_ = offsets_[i_];
        const std::size_t pos_ = tablePos_ + i_ * 4u;
        data_[pos_] = static_cast<std::byte>(offset_ & 0xff);
        data_[pos_ + 1] = static_cast<std::byte>((offset_ >> 8) & 0xff);
        data_[pos_ + 2] = static_cast<std::byte>((offset_ >> 16) & 0xff);
        data_[pos_ + 3] = static_cast<std::byte>((offset_ >> 24) & 0xff);
    }
    return data_;
}

std::vector<std::byte> flatLump(std::uint8_t base)
{
    std::vector<std::byte> data_;
    data_.reserve(4096);
    for (int y_ = 0; y_ < 64; ++y_) {
        for (int x_ = 0; x_ < 64; ++x_) {
            appendU8(data_, static_cast<std::uint8_t>(base + x_ + y_ * 3));
        }
    }
    return data_;
}

std::vector<std::vector<Post>> solidPosts(int width, int height, int seed)
{
    std::vector<std::vector<Post>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        Post post_;
        post_.top = 0;
        post_.pixels.resize(static_cast<std::size_t>(height));
        for (int y_ = 0; y_ < height; ++y_) {
            post_.pixels[static_cast<std::size_t>(y_)] =
                static_cast<std::uint8_t>((x_ * 17 + y_ * 3 + seed) & 255);
        }
        columns_[static_cast<std::size_t>(x_)].push_back(std::move(post_));
    }
    return columns_;
}

std::vector<std::vector<Post>> gratePosts(int width, int height)
{
    std::vector<std::vector<Post>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        if ((x_ % 2) != 0) {
            continue;
        }
        Post post_;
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

std::vector<std::vector<Post>> spritePosts(int width, int height)
{
    std::vector<std::vector<Post>> columns_(static_cast<std::size_t>(width));
    for (int x_ = 0; x_ < width; ++x_) {
        Post post_;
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

void appendGraphics(std::vector<Lump>& lumps)
{
    lumps.push_back(lump("PLAYPAL", paletteLump()));
    lumps.push_back(lump("COLORMAP", colormapLump()));
    lumps.push_back(lump("PNAMES", pnamesLump({"WALLPAT", "GRATEPAT", "NPOTPAT"})));
    lumps.push_back(marker("P_START"));
    lumps.push_back(lump("WALLPAT", patchLump(64, 128, 0, 0, solidPosts(64, 128, 11))));
    lumps.push_back(lump("GRATEPAT", patchLump(64, 128, 0, 0, gratePosts(64, 128))));
    lumps.push_back(lump("NPOTPAT", patchLump(12, 10, 0, 0, solidPosts(12, 10, 40))));
    lumps.push_back(marker("P_END"));
    lumps.push_back(marker("S_START"));
    lumps.push_back(lump("BENCHA1", patchLump(16, 32, 8, 32, spritePosts(16, 32))));
    lumps.push_back(marker("S_END"));
    lumps.push_back(lump("TEXTURE1", textureLump({
                                        Texture{"WALLA", 64, 128, {TexturePatch{0, 0, 0}}},
                                        Texture{"WALLB", 64, 128, {TexturePatch{0, 0, 0}}},
                                        Texture{"WALLC", 64, 128, {TexturePatch{0, 0, 0}}},
                                        Texture{"WALLD", 64, 128, {TexturePatch{0, 0, 0}}},
                                        Texture{"UPPER1", 64, 128, {TexturePatch{0, 0, 0}}},
                                        Texture{"LOWER1", 64, 128, {TexturePatch{0, 0, 0}}},
                                        Texture{"NPOT", 12, 10, {TexturePatch{0, 0, 2}}},
                                        Texture{"SKY1", 64, 128, {TexturePatch{0, 0, 0}}},
                                        Texture{"GRATE", 64, 128, {TexturePatch{0, 0, 1}}},
                                    })));
    lumps.push_back(marker("F_START"));
    lumps.push_back(lump("FLOOR0_1", flatLump(20)));
    lumps.push_back(lump("CEIL1_1", flatLump(90)));
    lumps.push_back(lump("FLOOR1", flatLump(40)));
    lumps.push_back(lump("CEIL2", flatLump(140)));
    lumps.push_back(marker("F_END"));
}

void appendMap(std::vector<Lump>& lumps, std::string_view markerName,
               const std::vector<Thing>& thingsList, const std::vector<Linedef>& lines,
               const std::vector<Sidedef>& sides, const std::vector<Vertex>& verts,
               const std::vector<Seg>& segsList, const std::vector<Subsector>& subs,
               const std::vector<Node>& nodeList, const std::vector<Sector>& sectorList)
{
    lumps.push_back(marker(markerName));
    lumps.push_back(lump("THINGS", things(thingsList)));
    lumps.push_back(lump("LINEDEFS", linedefs(lines)));
    lumps.push_back(lump("SIDEDEFS", sidedefs(sides)));
    lumps.push_back(lump("VERTEXES", vertices(verts)));
    lumps.push_back(lump("SEGS", segs(segsList)));
    lumps.push_back(lump("SSECTORS", subsectors(subs)));
    lumps.push_back(lump("NODES", nodes(nodeList)));
    lumps.push_back(lump("SECTORS", sectors(sectorList)));
    lumps.push_back(lump("REJECT", {}));
    lumps.push_back(lump("BLOCKMAP", {}));
}

} // namespace BenchWad
