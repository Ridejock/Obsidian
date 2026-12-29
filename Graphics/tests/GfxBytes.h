// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include "../../Resources/tests/WadBytes.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace GfxBytes {

inline void appendI16LE(std::vector<std::byte>& out, std::int16_t value)
{
    WadBytes::appendU16LE(out, static_cast<std::uint16_t>(value));
}

inline std::vector<std::byte> paletteLump(int count)
{
    std::vector<std::byte> data_;
    for (int p_ = 0; p_ < count; ++p_) {
        for (int i_ = 0; i_ < 256; ++i_) {
            WadBytes::appendU8(data_, static_cast<std::uint8_t>(p_ + 1));
            WadBytes::appendU8(data_, static_cast<std::uint8_t>(i_));
            WadBytes::appendU8(data_, static_cast<std::uint8_t>(255 - i_));
        }
    }
    return data_;
}

inline std::vector<std::byte> identityColormap(int tables)
{
    std::vector<std::byte> data_;
    for (int t_ = 0; t_ < tables; ++t_) {
        for (int i_ = 0; i_ < 256; ++i_) {
            WadBytes::appendU8(data_, static_cast<std::uint8_t>(i_));
        }
    }
    return data_;
}

inline std::vector<std::byte> flatLump(std::uint8_t base)
{
    std::vector<std::byte> data_;
    data_.reserve(4096);
    for (int y_ = 0; y_ < 64; ++y_) {
        for (int x_ = 0; x_ < 64; ++x_) {
            WadBytes::appendU8(data_, static_cast<std::uint8_t>(base + x_ + y_ * 64));
        }
    }
    return data_;
}

struct PostSpec {
    std::uint8_t top = 0;
    std::vector<std::uint8_t> pixels;
};

inline std::vector<std::byte> patchLump(std::int16_t width, std::int16_t height, std::int16_t left,
                                        std::int16_t top,
                                        const std::vector<std::vector<PostSpec>>& columns,
                                        bool shareFirstColumn = false)
{
    std::vector<std::byte> data_;
    appendI16LE(data_, width);
    appendI16LE(data_, height);
    appendI16LE(data_, left);
    appendI16LE(data_, top);
    const std::size_t tablePos_ = data_.size();
    for (int i_ = 0; i_ < width; ++i_) {
        WadBytes::appendU32LE(data_, 0);
    }

    std::vector<std::uint32_t> offsets_(static_cast<std::size_t>(width), 0);
    for (int x_ = 0; x_ < width; ++x_) {
        if (shareFirstColumn && x_ > 0) {
            offsets_[static_cast<std::size_t>(x_)] = offsets_[0];
            continue;
        }
        offsets_[static_cast<std::size_t>(x_)] = static_cast<std::uint32_t>(data_.size());
        const auto& posts_ = columns[static_cast<std::size_t>(x_)];
        for (const PostSpec& post_ : posts_) {
            WadBytes::appendU8(data_, post_.top);
            WadBytes::appendU8(data_, static_cast<std::uint8_t>(post_.pixels.size()));
            WadBytes::appendU8(data_, 0);
            for (std::uint8_t pixel_ : post_.pixels) {
                WadBytes::appendU8(data_, pixel_);
            }
            WadBytes::appendU8(data_, 0);
        }
        WadBytes::appendU8(data_, 0xff);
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

inline std::vector<std::byte> pnamesLump(const std::vector<std::string>& names)
{
    std::vector<std::byte> data_;
    WadBytes::appendI32LE(data_, static_cast<std::int32_t>(names.size()));
    for (const std::string& name_ : names) {
        WadBytes::appendName(data_, name_);
    }
    return data_;
}

struct TexturePatchSpec {
    std::int16_t originX = 0;
    std::int16_t originY = 0;
    std::int16_t patch = 0;
};

struct TextureSpec {
    std::string name;
    std::int16_t width = 0;
    std::int16_t height = 0;
    std::vector<TexturePatchSpec> patches;
};

inline std::vector<std::byte> textureLump(const std::vector<TextureSpec>& textures)
{
    std::vector<std::byte> data_;
    WadBytes::appendI32LE(data_, static_cast<std::int32_t>(textures.size()));
    const std::size_t tablePos_ = data_.size();
    for (std::size_t i_ = 0; i_ < textures.size(); ++i_) {
        WadBytes::appendI32LE(data_, 0);
    }
    std::vector<std::int32_t> offsets_(textures.size());
    for (std::size_t i_ = 0; i_ < textures.size(); ++i_) {
        offsets_[i_] = static_cast<std::int32_t>(data_.size());
        WadBytes::appendName(data_, textures[i_].name);
        WadBytes::appendI32LE(data_, 0);
        appendI16LE(data_, textures[i_].width);
        appendI16LE(data_, textures[i_].height);
        WadBytes::appendI32LE(data_, 0);
        appendI16LE(data_, static_cast<std::int16_t>(textures[i_].patches.size()));
        for (const TexturePatchSpec& patch_ : textures[i_].patches) {
            appendI16LE(data_, patch_.originX);
            appendI16LE(data_, patch_.originY);
            appendI16LE(data_, patch_.patch);
            appendI16LE(data_, 1);
            appendI16LE(data_, 0);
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

inline WadBytes::LumpSpec lump(std::string name, std::vector<std::byte> payload)
{
    WadBytes::LumpSpec spec_;
    spec_.name = std::move(name);
    spec_.size = static_cast<std::int32_t>(payload.size());
    spec_.payload = std::move(payload);
    return spec_;
}

inline WadBytes::LumpSpec marker(std::string name)
{
    WadBytes::LumpSpec spec_;
    spec_.name = std::move(name);
    spec_.size = 0;
    spec_.offset = 0;
    return spec_;
}

} // namespace GfxBytes
