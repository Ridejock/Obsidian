// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <RasterForge/Framebuffer.h>
#include <RasterForge/Indexed.h>
#include <RasterForge/Span.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

constexpr RasterForge::Color kClear{0, 0, 0, 255};
constexpr RasterForge::Color kPad{9, 8, 7, 255};
constexpr RasterForge::Color kUncovered{255, 0, 255, 255};

RasterForge::ColorTable identityColors()
{
    RasterForge::ColorTable table_{};
    for (int i_ = 0; i_ < RasterForge::kIndexedPaletteSize; ++i_) {
        table_[static_cast<std::size_t>(i_)] = RasterForge::Color{
            static_cast<std::uint8_t>(i_), static_cast<std::uint8_t>(255 - i_), 3, 255};
    }
    return table_;
}

} // namespace

TEST(TextureSpanWritesExactTexelsIncludingIndexZero)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(4, 3);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);

    const std::uint8_t texels_[] = {0, 5, 9, 0, 1, 2, 3, 4};
    RasterForge::TextureSpanView view_;
    view_.width = 4;
    view_.height = 2;
    view_.indices = texels_;
    const RasterForge::ColorTable colors_ = identityColors();

    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 1, 0, 4, view_, 0.0, 0.0, 1.0, 0.0, colors_,
                                          kUncovered),
             4);
    CHECK(framebuffer_->pixel(0, 1) == colors_[0]);
    CHECK(framebuffer_->pixel(1, 1) == colors_[5]);
    CHECK(framebuffer_->pixel(2, 1) == colors_[9]);
    CHECK(framebuffer_->pixel(3, 1) == colors_[0]);
    CHECK(framebuffer_->pixel(0, 0) == kClear);
}

TEST(TextureSpanWrapsNegativeCoordinates)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(6, 1);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);

    const std::uint8_t texels_[] = {1, 2, 3};
    RasterForge::TextureSpanView view_;
    view_.width = 3;
    view_.height = 1;
    view_.indices = texels_;
    const RasterForge::ColorTable colors_ = identityColors();

    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 0, 0, 6, view_, -1.0, 0.0, 0.5, 0.0, colors_,
                                          kUncovered),
             6);
    CHECK(framebuffer_->pixel(0, 0) == colors_[3]);
    CHECK(framebuffer_->pixel(1, 0) == colors_[3]);
    CHECK(framebuffer_->pixel(2, 0) == colors_[1]);
    CHECK(framebuffer_->pixel(3, 0) == colors_[1]);
    CHECK(framebuffer_->pixel(4, 0) == colors_[2]);
    CHECK(framebuffer_->pixel(5, 0) == colors_[2]);
}

TEST(TextureSpanClipsWithoutChangingVisibleTexels)
{
    auto unclipped_ = RasterForge::Framebuffer::tryCreate(8, 1);
    auto clipped_ = RasterForge::Framebuffer::tryCreate(8, 1);
    CHECK(unclipped_.has_value());
    CHECK(clipped_.has_value());
    unclipped_->clear(kClear);
    clipped_->clear(kClear);

    const std::uint8_t texels_[] = {4, 5, 6, 7, 8};
    RasterForge::TextureSpanView view_;
    view_.width = 5;
    view_.height = 1;
    view_.indices = texels_;
    const RasterForge::ColorTable colors_ = identityColors();

    (void)RasterForge::drawTextureSpan(*unclipped_, 0, -2, 10, view_, 0.25, 0.0, 0.75, 0.0, colors_,
                                       kUncovered);
    (void)RasterForge::drawTextureSpan(*clipped_, 0, 0, 8, view_, 0.25 + 2.0 * 0.75, 0.0, 0.75, 0.0,
                                       colors_, kUncovered);
    for (int x_ = 0; x_ < 8; ++x_) {
        CHECK(unclipped_->pixel(x_, 0) == clipped_->pixel(x_, 0));
    }
}

TEST(TextureSpanHonoursPitchPaddingAndNonPowerOfTwoSize)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(3, 2, 5);
    CHECK(framebuffer_.has_value());
    framebuffer_->fillRaw(kPad);

    const std::uint8_t texels_[] = {10, 11, 12, 13, 14};
    RasterForge::TextureSpanView view_;
    view_.width = 5;
    view_.height = 1;
    view_.indices = texels_;
    const RasterForge::ColorTable colors_ = identityColors();

    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 1, 0, 3, view_, 1.0, 0.0, 1.0, 0.0, colors_,
                                          kUncovered),
             3);
    CHECK(framebuffer_->pixel(0, 1) == colors_[11]);
    CHECK(framebuffer_->pixel(1, 1) == colors_[12]);
    CHECK(framebuffer_->pixel(2, 1) == colors_[13]);
    CHECK(framebuffer_->pixel(0, 0) == kPad);

    const std::uint8_t* raw_ = framebuffer_->pixels();
    const int pitch_ = framebuffer_->pitchPixels();
    for (int y_ = 0; y_ < 2; ++y_) {
        for (int x_ = 3; x_ < pitch_; ++x_) {
            const std::size_t offset_ =
                (static_cast<std::size_t>(y_) * static_cast<std::size_t>(pitch_) +
                 static_cast<std::size_t>(x_)) *
                4u;
            CHECK(raw_[offset_] == kPad.r);
            CHECK(raw_[offset_ + 1] == kPad.g);
            CHECK(raw_[offset_ + 2] == kPad.b);
        }
    }
}

TEST(TextureSpanComputesEachColumnFromTheOriginalCoordinate)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 1);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);
    std::vector<std::uint8_t> texels_(256);
    for (int i_ = 0; i_ < 256; ++i_) {
        texels_[static_cast<std::size_t>(i_)] = static_cast<std::uint8_t>(i_);
    }
    RasterForge::TextureSpanView view_;
    view_.width = 256;
    view_.height = 1;
    view_.indices = texels_.data();
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 0, 0, 64, view_, 0.0, 0.0, 0.1, 0.0, colors_,
                                          kUncovered),
             64);
    for (int x_ = 0; x_ < 64; ++x_) {
        const int texel_ = static_cast<int>(std::floor(static_cast<double>(x_) * 0.1));
        CHECK(framebuffer_->pixel(x_, 0) == colors_[static_cast<std::size_t>(texel_)]);
    }
}

TEST(TextureSpanHandlesExtremeFirstXAndHugeCoordinates)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(4, 1);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);
    const std::uint8_t texels_[] = {1, 2, 3, 4};
    RasterForge::TextureSpanView view_;
    view_.width = 4;
    view_.height = 1;
    view_.indices = texels_;
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 0, std::numeric_limits<int>::min(), 4, view_,
                                          0.0, 0.0, 0.0, 0.0, colors_, kUncovered),
             4);
    CHECK(framebuffer_->pixel(0, 0) == colors_[1]);

    framebuffer_->clear(kClear);
    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 0, 0, 4, view_, 1.0e308, 0.0, 1.0e308, 0.0,
                                          colors_, kUncovered),
             4);
    CHECK(framebuffer_->pixel(0, 0) == colors_[1]);
    CHECK(framebuffer_->pixel(1, 0) == kUncovered);
}

TEST(TextureSpanRejectsInvalidInputs)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(2, 2);
    CHECK(framebuffer_.has_value());
    RasterForge::TextureSpanView view_;
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 0, 0, 2, view_, 0.0, 0.0, 1.0, 0.0, colors_,
                                          kUncovered),
             0);
    const std::uint8_t texels_[] = {1};
    view_.width = 1;
    view_.height = 1;
    view_.indices = texels_;
    CHECK_EQ(RasterForge::drawTextureSpan(*framebuffer_, 4, 0, 2, view_, 0.0, 0.0, 1.0, 0.0, colors_,
                                          kUncovered),
             0);
}

TEST(TextureSpanWrapMatchesM7Reference)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(1, 1);
    CHECK(framebuffer_.has_value());
    std::uint8_t texels_[12 * 10];
    for (int i_ = 0; i_ < 12 * 10; ++i_) {
        texels_[i_] = static_cast<std::uint8_t>(i_);
    }
    RasterForge::TextureSpanView view_;
    view_.width = 12;
    view_.height = 10;
    view_.indices = texels_;
    RasterForge::ColorTable colors_{};
    for (int i_ = 0; i_ < RasterForge::kIndexedPaletteSize; ++i_) {
        colors_[static_cast<std::size_t>(i_)] = RasterForge::Color{
            static_cast<std::uint8_t>(i_), static_cast<std::uint8_t>(255 - i_), 3, 255};
    }
    auto wrap_ = [](double value, int size) {
        if (!std::isfinite(value) || size <= 0) {
            return 0;
        }
        const double sizeD_ = static_cast<double>(size);
        double wrapped_ = std::fmod(value, sizeD_);
        if (!std::isfinite(wrapped_)) {
            return 0;
        }
        if (wrapped_ < 0.0) {
            wrapped_ += sizeD_;
        }
        if (wrapped_ >= sizeD_) {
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
    };
    const double samples_[] = {0.0, -0.25, 11.5, -12.0, 64.2, -80.3, 1.0e12, -1.0e20, 1.0e308};
    for (double u_ : samples_) {
        for (double v_ : samples_) {
            framebuffer_->clear(RasterForge::Color{0, 0, 0, 255});
            (void)RasterForge::drawTextureSpan(*framebuffer_, 0, 0, 1, view_, u_, v_, 0.0, 0.0,
                                               colors_, RasterForge::Color{255, 0, 255, 255});
            const int tx_ = wrap_(u_, 12);
            const int ty_ = wrap_(v_, 10);
            const std::uint8_t index_ = texels_[ty_ * 12 + tx_];
            CHECK(framebuffer_->pixel(0, 0) == colors_[index_]);
        }
    }
}
