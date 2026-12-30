// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>
#include <RasterForge/Indexed.h>
#include <RasterForge/PixelFormat.h>

#include <cstdint>

namespace RasterForge {

// One horizontal run of a row-major indexed image. indices holds
// width * height texels. Index 0 is a valid colour.
struct TextureSpanView {
    int width = 0;
    int height = 0;
    const std::uint8_t* indices = nullptr;
};

// Horizontal texture-span draw. firstX is inclusive and endX is exclusive;
// both may lie outside the framebuffer. u and v are the texture coordinates
// at the centre of column firstX, and uStep / vStep are the per-column
// increments.
//
// Sampling is nearest-neighbour after wrapping into [0, width) and
// [0, height). Wrapping accepts negative coordinates and any positive
// texture size, including non-power-of-two sizes. Each visible column
// computes u and v from the original coordinates and the column offset
// from firstX, so clipping cannot drift or change texels. Non-finite
// samples write uncovered.
//
// Returns the number of pixels written. Returns 0 when the span is empty,
// the view is invalid, y is outside the buffer, or the span misses the
// buffer.
[[nodiscard]] int drawTextureSpan(Framebuffer& dest, int y, int firstX, int endX,
                                  const TextureSpanView& texture, double u, double v, double uStep,
                                  double vStep, const ColorTable& colors, Color uncovered);

} // namespace RasterForge
