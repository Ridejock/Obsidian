// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Kernels.h"
#include "Sample.h"

#include <cmath>
#include <cstdint>
#include <emmintrin.h>

namespace RasterForge {
namespace detail {

int drawTextureSpanSse2(Framebuffer& dest, int y, int firstX, int endX,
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
    int x0_ = firstX < 0 ? 0 : firstX;
    int x1_ = endX > dest.width() ? dest.width() : endX;
    if (x0_ >= x1_) {
        return 0;
    }
    const std::int64_t first64_ = firstX;
    std::uint8_t* pixel_ =
        dest.pixels() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(dest.pitchPixels()) +
                         static_cast<std::size_t>(x0_)) *
                            4u;
    int written_ = 0;
    int x_ = x0_;
    alignas(16) std::uint8_t chunk_[16];
    for (; x_ + 4 <= x1_; x_ += 4) {
        for (int i_ = 0; i_ < 4; ++i_) {
            const double offset_ =
                static_cast<double>(static_cast<std::int64_t>(x_ + i_) - first64_);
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
            chunk_[i_ * 4 + 0] = color_.r;
            chunk_[i_ * 4 + 1] = color_.g;
            chunk_[i_ * 4 + 2] = color_.b;
            chunk_[i_ * 4 + 3] = color_.a;
        }
        const __m128i packed_ = _mm_loadu_si128(reinterpret_cast<const __m128i*>(chunk_));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(pixel_), packed_);
        pixel_ += 16;
        written_ += 4;
    }
    for (; x_ < x1_; ++x_) {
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
            pixel_ += 4;
        }
    }
    return written_;
}

} // namespace detail
} // namespace RasterForge
