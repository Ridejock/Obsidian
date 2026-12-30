// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>
#include <RasterForge/PixelFormat.h>

#include <cstdint>

namespace RasterForge {

// Integer endpoints in framebuffer space. Values may lie outside the buffer.
struct LinePoint {
    std::int32_t x = 0;
    std::int32_t y = 0;
};

// Selects the rasterizer behind drawLine. Callers stay on drawLine so another
// algorithm can be swapped in later without changing them. There is no
// per-pixel virtual dispatch.
enum class LineAlgorithm {
    FixedPointDda,
};

// Inclusive major-axis step range of the canonical unclipped line that lands
// inside the framebuffer. first/last are meaningful only when visible is true.
// The drawn loop iterates last-first+1 times, which is bounded by the
// framebuffer width or height.
struct LineVisibleRange {
    bool visible = false;
    std::uint64_t first = 0;
    std::uint64_t last = 0;
    std::uint64_t major = 0;
    unsigned fractionBits = 16;
};

// Draw a line that includes both endpoints, in every octant and either
// direction. A zero-length line writes one pixel. Endpoints may lie outside
// the framebuffer: clipping advances the original accumulator to the first
// visible step and writes only the pixels that fall inside. Writes honour
// pitch and never touch padding. Extreme int32 endpoints are safe.
//
// Precision is 16.16 when the major axis is at most 65,535 pixels and 32.32
// above that length.
//
// Returns true when at least one pixel was written. Returns false when the
// framebuffer is empty or the line misses the buffer completely.
[[nodiscard]] bool drawLine(Framebuffer& dest, LinePoint from, LinePoint to, Color color,
                            LineAlgorithm algorithm = LineAlgorithm::FixedPointDda);

[[nodiscard]] bool drawLine(Framebuffer& dest, std::int32_t x0, std::int32_t y0, std::int32_t x1,
                            std::int32_t y1, Color color,
                            LineAlgorithm algorithm = LineAlgorithm::FixedPointDda);

// Visible step range of the same canonical line drawLine would rasterize.
[[nodiscard]] LineVisibleRange visibleLineRange(const Framebuffer& dest, LinePoint from,
                                                LinePoint to);

} // namespace RasterForge
