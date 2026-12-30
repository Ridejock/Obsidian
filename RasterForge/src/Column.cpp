// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Column.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace RasterForge {
namespace {

void writePixel(std::uint8_t* dest, Color color)
{
    dest[0] = color.r;
    dest[1] = color.g;
    dest[2] = color.b;
    dest[3] = color.a;
}

[[nodiscard]] int wrapTexel(double v, int height)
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

} // namespace

int drawTextureColumn(Framebuffer& dest, int x, int firstY, int endY,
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
            const int texel_ = wrapTexel(sample_, column.height);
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

int drawMaskedTextureColumn(Framebuffer& dest, int x, int firstY, int endY,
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
    std::uint8_t* row_ = dest.pixels() + (static_cast<std::size_t>(y0_) *
                                              static_cast<std::size_t>(dest.pitchPixels()) +
                                          static_cast<std::size_t>(x)) *
                                             static_cast<std::size_t>(kBytesPerPixel);
    int written_ = 0;
    for (int y_ = y0_; y_ < y1_; ++y_) {
        const double sample_ =
            v + static_cast<double>(static_cast<std::int64_t>(y_) - first64_) * vStep;
        if (std::isfinite(sample_)) {
            const int texel_ = wrapTexel(sample_, column.height);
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

} // namespace RasterForge
