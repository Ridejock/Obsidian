// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#pragma once

#include <cstdint>

namespace RasterForge {

// Explicit 32-bit pixel format used by every framebuffer in M0.
// Memory layout is four bytes in order R, G, B, A. Hashing and image output
// walk those bytes, so results do not depend on host endianness.
enum class PixelFormat : std::uint8_t {
    Rgba8888 = 1,
};

inline constexpr int kBytesPerPixel = 4;

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

[[nodiscard]] constexpr bool operator==(Color lhs, Color rhs)
{
    return lhs.r == rhs.r && lhs.g == rhs.g && lhs.b == rhs.b && lhs.a == rhs.a;
}

[[nodiscard]] constexpr bool operator!=(Color lhs, Color rhs)
{
    return !(lhs == rhs);
}

} // namespace RasterForge
