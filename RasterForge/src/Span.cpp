// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Dispatch.h>
#include <RasterForge/Span.h>

#include "Kernels.h"
#include "Sample.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace RasterForge {
namespace detail {

int drawTextureSpanScalar(Framebuffer& dest, int y, int firstX, int endX,
                          const TextureSpanView& texture, double u, double v, double uStep,
                          double vStep, const ColorTable& colors, Color uncovered)
{
    if (dest.width() <= 0 || dest.height() <= 0 || dest.pixels() == nullptr) {
        return 0;
    }
    if (texture.width <= 0 || texture.height <= 0 || texture.indices == nullptr) {
        return 0;
    }
    if (y < 0 || y >= dest.height() || firstX >= endX) {
        return 0;
    }
    if (!std::isfinite(u) || !std::isfinite(v) || !std::isfinite(uStep) || !std::isfinite(vStep)) {
        return 0;
    }

    int x0_ = firstX;
    int x1_ = endX;
    if (x0_ < 0) {
        x0_ = 0;
    }
    if (x1_ > dest.width()) {
        x1_ = dest.width();
    }
    if (x0_ >= x1_) {
        return 0;
    }

    const std::int64_t first64_ = firstX;
    const int width_ = texture.width;
    const int height_ = texture.height;
    const std::uint8_t* indices_ = texture.indices;
    const bool cheap_ = cheapFiniteStep(u, uStep) && cheapFiniteStep(v, vStep);
    std::uint8_t* pixel_ =
        dest.pixels() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(dest.pitchPixels()) +
                         static_cast<std::size_t>(x0_)) *
                            static_cast<std::size_t>(kBytesPerPixel);
    int written_ = 0;
    for (int x_ = x0_; x_ < x1_; ++x_) {
        const double offset_ = static_cast<double>(static_cast<std::int64_t>(x_) - first64_);
        const double sampleU_ = u + offset_ * uStep;
        const double sampleV_ = v + offset_ * vStep;
        Color color_ = uncovered;
        if (cheap_ || (std::isfinite(sampleU_) && std::isfinite(sampleV_))) {
            const int texelX_ = wrapTexel(sampleU_, width_);
            const int texelY_ = wrapTexel(sampleV_, height_);
            const std::size_t index_ = static_cast<std::size_t>(texelY_) *
                                           static_cast<std::size_t>(width_) +
                                       static_cast<std::size_t>(texelX_);
            color_ = colors[indices_[index_]];
        }
        writePixel(pixel_, color_);
        ++written_;
        if (x_ + 1 < x1_) {
            pixel_ += kBytesPerPixel;
        }
    }
    return written_;
}

} // namespace detail

int drawTextureSpan(Framebuffer& dest, int y, int firstX, int endX, const TextureSpanView& texture,
                    double u, double v, double uStep, double vStep, const ColorTable& colors,
                    Color uncovered)
{
    const RasterPath path_ = activeRasterPath();
    if (path_ == RasterPath::Fixed16) {
        return detail::drawTextureSpanFixed(dest, y, firstX, endX, texture, u, v, uStep, vStep,
                                            colors, uncovered, 16);
    }
    if (path_ == RasterPath::Fixed32) {
        return detail::drawTextureSpanFixed(dest, y, firstX, endX, texture, u, v, uStep, vStep,
                                            colors, uncovered, 32);
    }
#if defined(RASTERFORGE_HAS_AVX2)
    if (path_ == RasterPath::Avx2) {
        return detail::drawTextureSpanAvx2(dest, y, firstX, endX, texture, u, v, uStep, vStep,
                                           colors, uncovered);
    }
#endif
#if defined(RASTERFORGE_HAS_SSE2)
    if (path_ == RasterPath::Sse2) {
        return detail::drawTextureSpanSse2(dest, y, firstX, endX, texture, u, v, uStep, vStep,
                                           colors, uncovered);
    }
#endif
#if defined(RASTERFORGE_HAS_NEON)
    if (path_ == RasterPath::Neon) {
        return detail::drawTextureSpanNeon(dest, y, firstX, endX, texture, u, v, uStep, vStep,
                                           colors, uncovered);
    }
#endif
    return detail::drawTextureSpanScalar(dest, y, firstX, endX, texture, u, v, uStep, vStep, colors,
                                         uncovered);
}

} // namespace RasterForge
