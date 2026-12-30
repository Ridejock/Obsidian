// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/PixelFormat.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Render {

inline constexpr std::uint16_t kLinedefUpperUnpegged = 0x0008u;
inline constexpr std::uint16_t kLinedefLowerUnpegged = 0x0010u;
inline constexpr int kMaxLightTables = 32;
inline constexpr int kFlatSize = 64;
inline constexpr int kSkyRepeat = 4;
// View-space depth darkens a surface by one colormap table per this many
// world units, after the sector-light table is chosen.
inline constexpr double kLightDepthStep = 16.0;
inline constexpr double kCoverageNear = 1.0e-4;

// Remaining open vertical interval of one screen column. top is inclusive and
// bottom is exclusive. The column is closed when top >= bottom.
struct ColumnClip {
    int top = 0;
    int bottom = 0;
};

struct FrameStats {
    std::size_t subsectorsVisited = 0;
    std::size_t segmentsConsidered = 0;
    std::size_t columnsRasterized = 0;
    std::size_t pixelsWritten = 0;
    std::size_t occludedColumnsSkipped = 0;
    std::size_t wallPixels = 0;
    std::size_t planePixels = 0;
    std::size_t skyPixels = 0;
    std::size_t spanCount = 0;
    std::size_t overdraw = 0;
    std::size_t maskedPixels = 0;
    std::size_t spritePixels = 0;
    std::size_t maskedOverdraw = 0;
    std::size_t spriteOverdraw = 0;
    double bspMs = 0.0;
    double wallMs = 0.0;
    double planeMs = 0.0;
    double maskedMs = 0.0;
    double spriteMs = 0.0;
    double cpuMs = 0.0;
};

enum class SurfaceKind : std::uint8_t {
    None = 0,
    Floor,
    Ceiling,
    Sky,
    Middle,
    Upper,
    Lower,
    Fallback,
    Uncovered,
    Masked,
    Sprite,
};

struct SurfaceHit {
    SurfaceKind kind = SurfaceKind::None;
    int linedef = -1;
    int side = -1;
    int sector = -1;
    int texelU = 0;
    int texelV = 0;
    int light = 0;
    int lightTable = 0;
    int sprite = -1;
    double depth = 0.0;
};

// Pixel i is covered when i + 0.5 lies in [edge0, edge1). firstCovered(edge)
// is the first integer i whose centre is at least edge. The covered half-open
// range for [x0, x1) is [firstCovered(x0), firstCovered(x1)).
[[nodiscard]] int firstCoveredPixel(double edge);

[[nodiscard]] RasterForge::Color dimColor(RasterForge::Color color, int light);

// Sector table plus one step of darkness per kLightDepthStep of view depth.
[[nodiscard]] int lightTableForDistance(int sectorTable, int tableCount, double depth);

} // namespace Render
