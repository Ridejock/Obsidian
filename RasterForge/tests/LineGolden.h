// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

// Golden reference: Ervin Ashley's drawLineDDA, copied for pixel-exact tests
// of fully on-screen lines with major <= 65535.

#include <RasterForge/Framebuffer.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace Golden {

inline bool drawLineDDA(RasterForge::Framebuffer& fb, int x0, int y0, int x1, int y1,
                        RasterForge::Color color)
{
    const auto inside = [&](int x, int y) {
        return x >= 0 && x < fb.width() && y >= 0 && y < fb.height();
    };

    if (!inside(x0, y0) || !inside(x1, y1))
        return false;

    const bool steep = std::abs(y1 - y0) > std::abs(x1 - x0);

    if (steep ? y0 > y1 : x0 > x1) {
        std::swap(x0, x1);
        std::swap(y0, y1);
    }

    const int dx = x1 - x0;
    const int dy = y1 - y0;

    const auto major = static_cast<std::uint32_t>(std::abs(steep ? dy : dx));

    const auto minor = static_cast<std::uint32_t>(std::abs(steep ? dx : dy));

    if (major > 65535u)
        return false;

    const auto step =
        major == 0 ? 0u
                   : static_cast<std::uint32_t>(((std::uint64_t{minor} << 16) + major / 2u) / major);

    std::uint32_t fraction = 0x8000u;

    const std::ptrdiff_t pitch = fb.pitchBytes();

    const std::ptrdiff_t majorStep = steep ? pitch : 4;

    const std::ptrdiff_t minorStep = steep ? (dx < 0 ? -4 : 4) : (dy < 0 ? -pitch : pitch);

    auto* pixel = fb.pixels() + y0 * pitch + std::ptrdiff_t{x0} * 4;

    const auto write = [color](std::uint8_t* p) {
        p[0] = color.r;
        p[1] = color.g;
        p[2] = color.b;
        p[3] = color.a;
    };

    for (std::uint32_t i = 0; i < major; ++i) {
        write(pixel);

        fraction += step;

        const auto carry = static_cast<std::ptrdiff_t>(fraction >> 16);

        fraction &= 0xFFFFu;

        pixel += majorStep + (minorStep & -carry);
    }

    write(pixel);
    return true;
}

} // namespace Golden
