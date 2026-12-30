// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Column.h>
#include <RasterForge/Dispatch.h>

#include "Kernels.h"
#include "Sample.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace RasterForge {
namespace detail {

int drawTextureColumnScalar(Framebuffer& dest, int x, int firstY, int endY,
                            const TextureColumnView& column, double v, double vStep,
                            const ColorTable& colors, Color uncovered)
{
    if (dest.width() <= 0 || dest.height() <= 0 || dest.pixels() == nullptr) {
        return 0;
    }
    if (column.height <= 0 || column.indices == nullptr) {
        return 0;
    }
    if (x < 0 || x >= dest.width() || firstY >= endY) {
        return 0;
    }
    if (!std::isfinite(v) || !std::isfinite(vStep)) {
        return 0;
    }

    int y0_ = firstY;
    int y1_ = endY;
    if (y0_ < 0) {
        y0_ = 0;
    }
    if (y1_ > dest.height()) {
        y1_ = dest.height();
    }
    if (y0_ >= y1_) {
        return 0;
    }

    const std::int64_t first64_ = firstY;
    const int pitchBytes_ = dest.pitchBytes();
    const int height_ = column.height;
    const std::uint8_t* indices_ = column.indices;
    const std::uint8_t* coverage_ = column.coverage;
    const bool cheap_ = cheapFiniteStep(v, vStep);
    std::uint8_t* row_ = dest.pixels() + (static_cast<std::size_t>(y0_) *
                                              static_cast<std::size_t>(dest.pitchPixels()) +
                                          static_cast<std::size_t>(x)) *
                                             static_cast<std::size_t>(kBytesPerPixel);
    int written_ = 0;
    for (int y_ = y0_; y_ < y1_; ++y_) {
        const double sample_ =
            v + static_cast<double>(static_cast<std::int64_t>(y_) - first64_) * vStep;
        Color color_ = uncovered;
        if (cheap_ || std::isfinite(sample_)) {
            const int texel_ = wrapTexel(sample_, height_);
            const bool covered_ =
                coverage_ == nullptr || coverage_[static_cast<std::size_t>(texel_)] != 0;
            if (covered_) {
                color_ = colors[indices_[static_cast<std::size_t>(texel_)]];
            }
        }
        writePixel(row_, color_);
        ++written_;
        if (y_ + 1 < y1_) {
            row_ += pitchBytes_;
        }
    }
    return written_;
}

int drawMaskedTextureColumnScalar(Framebuffer& dest, int x, int firstY, int endY,
                                  const TextureColumnView& column, double v, double vStep,
                                  const ColorTable& colors, MaskedPixelFn onPixel, void* context)
{
    if (dest.width() <= 0 || dest.height() <= 0 || dest.pixels() == nullptr) {
        return 0;
    }
    if (column.height <= 0 || column.indices == nullptr || column.coverage == nullptr) {
        return 0;
    }
    if (x < 0 || x >= dest.width() || firstY >= endY) {
        return 0;
    }
    if (!std::isfinite(v) || !std::isfinite(vStep)) {
        return 0;
    }

    int y0_ = firstY;
    int y1_ = endY;
    if (y0_ < 0) {
        y0_ = 0;
    }
    if (y1_ > dest.height()) {
        y1_ = dest.height();
    }
    if (y0_ >= y1_) {
        return 0;
    }

    const std::int64_t first64_ = firstY;
    const int pitchBytes_ = dest.pitchBytes();
    const int height_ = column.height;
    const std::uint8_t* indices_ = column.indices;
    const std::uint8_t* coverage_ = column.coverage;
    const bool cheap_ = cheapFiniteStep(v, vStep);
    std::uint8_t* row_ = dest.pixels() + (static_cast<std::size_t>(y0_) *
                                              static_cast<std::size_t>(dest.pitchPixels()) +
                                          static_cast<std::size_t>(x)) *
                                             static_cast<std::size_t>(kBytesPerPixel);
    int written_ = 0;
    for (int y_ = y0_; y_ < y1_; ++y_) {
        const double sample_ =
            v + static_cast<double>(static_cast<std::int64_t>(y_) - first64_) * vStep;
        if (cheap_ || std::isfinite(sample_)) {
            const int texel_ = wrapTexel(sample_, height_);
            if (coverage_[static_cast<std::size_t>(texel_)] != 0) {
                writePixel(row_, colors[indices_[static_cast<std::size_t>(texel_)]]);
                ++written_;
                if (onPixel != nullptr) {
                    onPixel(context, y_, texel_);
                }
            }
        }
        if (y_ + 1 < y1_) {
            row_ += pitchBytes_;
        }
    }
    return written_;
}

} // namespace detail

int drawTextureColumn(Framebuffer& dest, int x, int firstY, int endY,
                      const TextureColumnView& column, double v, double vStep,
                      const ColorTable& colors, Color uncovered)
{
    const RasterPath path_ = activeRasterPath();
    if (path_ == RasterPath::Fixed16) {
        return detail::drawTextureColumnFixed(dest, x, firstY, endY, column, v, vStep, colors,
                                              uncovered, 16);
    }
    if (path_ == RasterPath::Fixed32) {
        return detail::drawTextureColumnFixed(dest, x, firstY, endY, column, v, vStep, colors,
                                              uncovered, 32);
    }
    return detail::drawTextureColumnScalar(dest, x, firstY, endY, column, v, vStep, colors,
                                           uncovered);
}

int drawMaskedTextureColumn(Framebuffer& dest, int x, int firstY, int endY,
                            const TextureColumnView& column, double v, double vStep,
                            const ColorTable& colors, MaskedPixelFn onPixel, void* context)
{
    const RasterPath path_ = activeRasterPath();
    if (path_ == RasterPath::Fixed16) {
        return detail::drawMaskedTextureColumnFixed(dest, x, firstY, endY, column, v, vStep, colors,
                                                    onPixel, context, 16);
    }
    if (path_ == RasterPath::Fixed32) {
        return detail::drawMaskedTextureColumnFixed(dest, x, firstY, endY, column, v, vStep, colors,
                                                    onPixel, context, 32);
    }
    return detail::drawMaskedTextureColumnScalar(dest, x, firstY, endY, column, v, vStep, colors,
                                                 onPixel, context);
}

} // namespace RasterForge
