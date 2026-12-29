// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#include <RasterForge/Hash.h>

namespace RasterForge {
namespace {

constexpr std::uint64_t kFnvOffset = 14695981039346656037ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

void mixByte(std::uint64_t& hash, std::uint8_t byte)
{
    hash ^= static_cast<std::uint64_t>(byte);
    hash *= kFnvPrime;
}

void mixU32(std::uint64_t& hash, std::uint32_t value)
{
    mixByte(hash, static_cast<std::uint8_t>(value & 0xffu));
    mixByte(hash, static_cast<std::uint8_t>((value >> 8) & 0xffu));
    mixByte(hash, static_cast<std::uint8_t>((value >> 16) & 0xffu));
    mixByte(hash, static_cast<std::uint8_t>((value >> 24) & 0xffu));
}

} // namespace

std::uint64_t hashVisible(const Framebuffer& framebuffer)
{
    std::uint64_t hash_ = kFnvOffset;
    mixU32(hash_, static_cast<std::uint32_t>(framebuffer.width()));
    mixU32(hash_, static_cast<std::uint32_t>(framebuffer.height()));
    mixByte(hash_, static_cast<std::uint8_t>(framebuffer.format()));

    for (int y_ = 0; y_ < framebuffer.height(); ++y_) {
        for (int x_ = 0; x_ < framebuffer.width(); ++x_) {
            const Color color_ = framebuffer.pixel(x_, y_);
            mixByte(hash_, color_.r);
            mixByte(hash_, color_.g);
            mixByte(hash_, color_.b);
            mixByte(hash_, color_.a);
        }
    }
    return hash_;
}

} // namespace RasterForge
