// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/PixelFormat.h>

#include <cmath>
#include <cstdint>
#include <cstring>

// Internal helpers for the scalar column and span kernels. The anonymous
// namespace gives each translation unit its own copy, so these functions
// never become shared COMDAT symbols.
namespace RasterForge {
namespace {

#if defined(_MSC_VER)
#define RASTERFORGE_INLINE __forceinline
#else
#define RASTERFORGE_INLINE inline __attribute__((always_inline))
#endif

static_assert(sizeof(Color) == 4);

inline constexpr double kSafeWrapAbs = 1.0e15;

RASTERFORGE_INLINE void writePixel(std::uint8_t* dest, Color color)
{
    std::memcpy(dest, &color, sizeof(Color));
}

// Bit-identical to the M7 wrap: nearest-neighbour after fmod into [0, size).
// The in-range and bounded trunc paths exist only where they produce the same
// texel as fmod + floor. Huge magnitudes keep the original fmod reduction.
[[nodiscard]] RASTERFORGE_INLINE int wrapTexelReference(double v, int height)
{
    if (!std::isfinite(v) || height <= 0) {
        return 0;
    }
    const double size_ = static_cast<double>(height);
    double wrapped_ = std::fmod(v, size_);
    if (!std::isfinite(wrapped_)) {
        return 0;
    }
    if (wrapped_ < 0.0) {
        wrapped_ += size_;
    }
    if (wrapped_ >= size_) {
        wrapped_ = 0.0;
    }
    int texel_ = static_cast<int>(std::floor(wrapped_));
    if (texel_ < 0) {
        texel_ = 0;
    }
    if (texel_ >= height) {
        texel_ = height - 1;
    }
    return texel_;
}

[[nodiscard]] RASTERFORGE_INLINE int wrapTexel(double v, int height)
{
    if (!std::isfinite(v) || height <= 0) {
        return 0;
    }
    const double size_ = static_cast<double>(height);
    if (v >= 0.0 && v < size_) {
        int texel_ = static_cast<int>(v);
        if (texel_ >= height) {
            texel_ = height - 1;
        }
        return texel_;
    }
    if (v > -kSafeWrapAbs && v < kSafeWrapAbs) {
        double wrapped_ = v - size_ * std::trunc(v / size_);
        if (wrapped_ < 0.0) {
            wrapped_ += size_;
        }
        if (wrapped_ >= size_) {
            wrapped_ = 0.0;
        }
        int texel_ = static_cast<int>(wrapped_);
        if (texel_ < 0) {
            texel_ = 0;
        }
        if (texel_ >= height) {
            texel_ = height - 1;
        }
        return texel_;
    }
    return wrapTexelReference(v, height);
}

[[nodiscard]] RASTERFORGE_INLINE bool cheapFiniteStep(double origin, double step)
{
    return std::fabs(origin) < kSafeWrapAbs && std::fabs(step) < kSafeWrapAbs;
}

} // namespace
} // namespace RasterForge
