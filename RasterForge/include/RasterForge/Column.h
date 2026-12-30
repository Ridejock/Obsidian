// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>
#include <RasterForge/Indexed.h>
#include <RasterForge/PixelFormat.h>

#include <cstdint>

namespace RasterForge {

// One vertical run of an indexed texture. indices holds `height` texels in
// column-major order for a single source column. coverage is optional: a null
// pointer means every texel is covered. Index 0 is a valid colour.
struct TextureColumnView {
    int height = 0;
    const std::uint8_t* indices = nullptr;
    const std::uint8_t* coverage = nullptr;
};

// Vertical texture-column draw. firstY is inclusive and endY is exclusive;
// both may lie outside the framebuffer. v is the texture coordinate at the
// centre of row firstY, and vStep is added once per destination row.
//
// Sampling is nearest-neighbour after wrapping v into [0, height). Wrapping
// accepts negative coordinates and any positive texture height, including
// non-power-of-two sizes. Uncovered texels write uncovered. Clipping never
// changes which texel a remaining row receives: v is advanced to the first
// visible row from the original firstY.
//
// Returns the number of pixels written. Returns 0 when the column is empty,
// the view is invalid, x is outside the buffer, or the span misses the buffer.
[[nodiscard]] int drawTextureColumn(Framebuffer& dest, int x, int firstY, int endY,
                                    const TextureColumnView& column, double v, double vStep,
                                    const ColorTable& colors, Color uncovered);

} // namespace RasterForge
