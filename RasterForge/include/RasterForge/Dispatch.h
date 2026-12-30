// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

namespace RasterForge {

// Raster path selection. Auto picks the fastest path that is compiled in and
// supported by the CPU. Forced paths exist for benchmarking and debugging.
// Public headers never include architecture intrinsic headers.
enum class RasterPath {
    Auto = 0,
    Scalar,
    Fixed16,
    Fixed32,
    Sse2,
    Avx2,
    Neon,
};

struct CpuFeatures {
    bool sse2 = false;
    bool avx2 = false;
    bool neon = false;
};

[[nodiscard]] CpuFeatures detectCpuFeatures();

// Reads OBSIDIAN_FORCE_SCALAR and OBSIDIAN_RASTER_PATH once. CLI code may
// override the result with setRasterPath.
void applyRasterPathFromEnvironment();
void setRasterPath(RasterPath path);
[[nodiscard]] RasterPath requestedRasterPath();
[[nodiscard]] RasterPath activeRasterPath();
[[nodiscard]] const char* rasterPathName(RasterPath path);
[[nodiscard]] bool rasterPathAvailable(RasterPath path);

} // namespace RasterForge
