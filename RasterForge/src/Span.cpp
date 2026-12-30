// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Span.h>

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

[[nodiscard]] int wrapTexel(double value, int size)
{
    if (!std::isfinite(value) || size <= 0) {
        return 0;
    }
    const double size_ = static_cast<double>(size);
    double wrapped_ = std::fmod(value, size_);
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
    if (texel_ >= size) {
        texel_ = size - 1;
    }
    return texel_;
}

} // namespace

int drawTextureSpan(Framebuffer& dest, int y, int firstX, int endX, const TextureSpanView& texture,
                    double u, double v, double uStep, double vStep, const ColorTable& colors,
                    Color uncovered)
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
        if (std::isfinite(sampleU_) && std::isfinite(sampleV_)) {
            const int texelX_ = wrapTexel(sampleU_, texture.width);
            const int texelY_ = wrapTexel(sampleV_, texture.height);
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

} // namespace RasterForge
