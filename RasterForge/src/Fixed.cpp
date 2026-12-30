// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Kernels.h"
#include "Sample.h"

#include <cmath>
#include <cstdint>

namespace RasterForge {
namespace detail {
namespace {

[[nodiscard]] bool toFixed(double value, int fracBits, std::int64_t& out)
{
    if (!std::isfinite(value) || fracBits <= 0 || fracBits > 32) {
        return false;
    }
    const double scale_ = static_cast<double>(std::int64_t{1} << fracBits);
    const double scaled_ = value * scale_;
    if (!std::isfinite(scaled_) || scaled_ > 9.0e18 || scaled_ < -9.0e18) {
        return false;
    }
    out = static_cast<std::int64_t>(std::llround(scaled_));
    return true;
}

[[nodiscard]] int wrapFixed(std::int64_t sample, int size, int fracBits)
{
    if (size <= 0) {
        return 0;
    }
    const std::int64_t mask_ = (std::int64_t{1} << fracBits) - 1;
    std::int64_t texel_ = sample >> fracBits;
    if (sample < 0 && (sample & mask_) != 0) {
        texel_ -= 1;
    }
    std::int64_t wrapped_ = texel_ % static_cast<std::int64_t>(size);
    if (wrapped_ < 0) {
        wrapped_ += size;
    }
    return static_cast<int>(wrapped_);
}

} // namespace

int drawTextureColumnFixed(Framebuffer& dest, int x, int firstY, int endY,
                           const TextureColumnView& column, double v, double vStep,
                           const ColorTable& colors, Color uncovered, int fracBits)
{
    std::int64_t vFixed_ = 0;
    std::int64_t stepFixed_ = 0;
    if (!toFixed(v, fracBits, vFixed_) || !toFixed(vStep, fracBits, stepFixed_)) {
        return drawTextureColumnScalar(dest, x, firstY, endY, column, v, vStep, colors, uncovered);
    }
    if (dest.width() <= 0 || dest.height() <= 0 || dest.pixels() == nullptr || column.height <= 0 ||
        column.indices == nullptr || x < 0 || x >= dest.width() || firstY >= endY ||
        !std::isfinite(v) || !std::isfinite(vStep)) {
        return 0;
    }
    int y0_ = firstY < 0 ? 0 : firstY;
    int y1_ = endY > dest.height() ? dest.height() : endY;
    if (y0_ >= y1_) {
        return 0;
    }
    const std::int64_t first64_ = firstY;
    const int pitchBytes_ = dest.pitchBytes();
    std::uint8_t* row_ = dest.pixels() + (static_cast<std::size_t>(y0_) *
                                              static_cast<std::size_t>(dest.pitchPixels()) +
                                          static_cast<std::size_t>(x)) *
                                             static_cast<std::size_t>(kBytesPerPixel);
    int written_ = 0;
    for (int y_ = y0_; y_ < y1_; ++y_) {
        const double sample_ =
            v + static_cast<double>(static_cast<std::int64_t>(y_) - first64_) * vStep;
        Color color_ = uncovered;
        if (std::isfinite(sample_)) {
            const int scalarTexel_ = wrapTexel(sample_, column.height);
            const std::int64_t fixed_ =
                vFixed_ + (static_cast<std::int64_t>(y_) - first64_) * stepFixed_;
            const int fixedTexel_ = wrapFixed(fixed_, column.height, fracBits);
            const int texel_ = scalarTexel_ == fixedTexel_ ? fixedTexel_ : scalarTexel_;
            const bool covered_ = column.coverage == nullptr ||
                                  column.coverage[static_cast<std::size_t>(texel_)] != 0;
            if (covered_) {
                color_ = colors[column.indices[static_cast<std::size_t>(texel_)]];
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

int drawMaskedTextureColumnFixed(Framebuffer& dest, int x, int firstY, int endY,
                                 const TextureColumnView& column, double v, double vStep,
                                 const ColorTable& colors, MaskedPixelFn onPixel, void* context,
                                 int fracBits)
{
    std::int64_t vFixed_ = 0;
    std::int64_t stepFixed_ = 0;
    if (!toFixed(v, fracBits, vFixed_) || !toFixed(vStep, fracBits, stepFixed_) ||
        column.coverage == nullptr) {
        return drawMaskedTextureColumnScalar(dest, x, firstY, endY, column, v, vStep, colors,
                                             onPixel, context);
    }
    if (dest.width() <= 0 || dest.height() <= 0 || dest.pixels() == nullptr || column.height <= 0 ||
        column.indices == nullptr || x < 0 || x >= dest.width() || firstY >= endY ||
        !std::isfinite(v) || !std::isfinite(vStep)) {
        return 0;
    }
    int y0_ = firstY < 0 ? 0 : firstY;
    int y1_ = endY > dest.height() ? dest.height() : endY;
    if (y0_ >= y1_) {
        return 0;
    }
    const std::int64_t first64_ = firstY;
    const int pitchBytes_ = dest.pitchBytes();
    std::uint8_t* row_ = dest.pixels() + (static_cast<std::size_t>(y0_) *
                                              static_cast<std::size_t>(dest.pitchPixels()) +
                                          static_cast<std::size_t>(x)) *
                                             static_cast<std::size_t>(kBytesPerPixel);
    int written_ = 0;
    for (int y_ = y0_; y_ < y1_; ++y_) {
        const double sample_ =
            v + static_cast<double>(static_cast<std::int64_t>(y_) - first64_) * vStep;
        if (std::isfinite(sample_)) {
            const int scalarTexel_ = wrapTexel(sample_, column.height);
            const std::int64_t fixed_ =
                vFixed_ + (static_cast<std::int64_t>(y_) - first64_) * stepFixed_;
            const int fixedTexel_ = wrapFixed(fixed_, column.height, fracBits);
            const int texel_ = scalarTexel_ == fixedTexel_ ? fixedTexel_ : scalarTexel_;
            if (column.coverage[static_cast<std::size_t>(texel_)] != 0) {
                writePixel(row_, colors[column.indices[static_cast<std::size_t>(texel_)]]);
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

int drawTextureSpanFixed(Framebuffer& dest, int y, int firstX, int endX,
                         const TextureSpanView& texture, double u, double v, double uStep,
                         double vStep, const ColorTable& colors, Color uncovered, int fracBits)
{
    std::int64_t uFixed_ = 0;
    std::int64_t vFixed_ = 0;
    std::int64_t uStepFixed_ = 0;
    std::int64_t vStepFixed_ = 0;
    if (!toFixed(u, fracBits, uFixed_) || !toFixed(v, fracBits, vFixed_) ||
        !toFixed(uStep, fracBits, uStepFixed_) || !toFixed(vStep, fracBits, vStepFixed_)) {
        return drawTextureSpanScalar(dest, y, firstX, endX, texture, u, v, uStep, vStep, colors,
                                     uncovered);
    }
    if (dest.width() <= 0 || dest.height() <= 0 || dest.pixels() == nullptr || texture.width <= 0 ||
        texture.height <= 0 || texture.indices == nullptr || y < 0 || y >= dest.height() ||
        firstX >= endX || !std::isfinite(u) || !std::isfinite(v) || !std::isfinite(uStep) ||
        !std::isfinite(vStep)) {
        return 0;
    }
    int x0_ = firstX < 0 ? 0 : firstX;
    int x1_ = endX > dest.width() ? dest.width() : endX;
    if (x0_ >= x1_) {
        return 0;
    }
    const std::int64_t first64_ = firstX;
    std::uint8_t* pixel_ =
        dest.pixels() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(dest.pitchPixels()) +
                         static_cast<std::size_t>(x0_)) *
                            static_cast<std::size_t>(kBytesPerPixel);
    int written_ = 0;
    for (int x_ = x0_; x_ < x1_; ++x_) {
        const double offset_ = static_cast<double>(static_cast<std::int64_t>(x_) - first64_);
        const std::int64_t step_ = static_cast<std::int64_t>(x_) - first64_;
        Color color_ = uncovered;
        const double sampleU_ = u + offset_ * uStep;
        const double sampleV_ = v + offset_ * vStep;
        if (std::isfinite(sampleU_) && std::isfinite(sampleV_)) {
            const int scalarU_ = wrapTexel(sampleU_, texture.width);
            const int scalarV_ = wrapTexel(sampleV_, texture.height);
            const int fixedU_ = wrapFixed(uFixed_ + step_ * uStepFixed_, texture.width, fracBits);
            const int fixedV_ = wrapFixed(vFixed_ + step_ * vStepFixed_, texture.height, fracBits);
            const int texelX_ = scalarU_ == fixedU_ ? fixedU_ : scalarU_;
            const int texelY_ = scalarV_ == fixedV_ ? fixedV_ : scalarV_;
            const std::size_t index_ = static_cast<std::size_t>(texelY_) *
                                           static_cast<std::size_t>(texture.width) +
                                       static_cast<std::size_t>(texelX_);
            color_ = colors[texture.indices[index_]];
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
} // namespace RasterForge
