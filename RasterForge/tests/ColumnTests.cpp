// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <RasterForge/Column.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/Indexed.h>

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

TEST(TextureColumnWritesExactTexelsIncludingIndexZero)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(3, 4);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);

    const std::uint8_t column_[] = {0, 5, 9, 0};
    RasterForge::TextureColumnView view_;
    view_.height = 4;
    view_.indices = column_;
    const RasterForge::ColorTable colors_ = identityColors();

    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 1, 0, 4, view_, 0.0, 1.0, colors_,
                                            kUncovered),
             4);
    CHECK(framebuffer_->pixel(1, 0) == colors_[0]);
    CHECK(framebuffer_->pixel(1, 1) == colors_[5]);
    CHECK(framebuffer_->pixel(1, 2) == colors_[9]);
    CHECK(framebuffer_->pixel(1, 3) == colors_[0]);
    CHECK(framebuffer_->pixel(0, 0) == kClear);
}

TEST(TextureColumnScalesAndWrapsNegativeCoordinates)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(1, 6);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);

    const std::uint8_t column_[] = {1, 2, 3};
    RasterForge::TextureColumnView view_;
    view_.height = 3;
    view_.indices = column_;
    const RasterForge::ColorTable colors_ = identityColors();

    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 0, 0, 6, view_, -1.0, 0.5, colors_,
                                            kUncovered),
             6);
    CHECK(framebuffer_->pixel(0, 0) == colors_[3]);
    CHECK(framebuffer_->pixel(0, 1) == colors_[3]);
    CHECK(framebuffer_->pixel(0, 2) == colors_[1]);
    CHECK(framebuffer_->pixel(0, 3) == colors_[1]);
    CHECK(framebuffer_->pixel(0, 4) == colors_[2]);
    CHECK(framebuffer_->pixel(0, 5) == colors_[2]);
}

TEST(TextureColumnClipsWithoutChangingVisibleTexels)
{
    auto unclipped_ = RasterForge::Framebuffer::tryCreate(1, 8);
    auto clipped_ = RasterForge::Framebuffer::tryCreate(1, 8);
    CHECK(unclipped_.has_value());
    CHECK(clipped_.has_value());
    unclipped_->clear(kClear);
    clipped_->clear(kClear);

    const std::uint8_t column_[] = {4, 5, 6, 7, 8};
    RasterForge::TextureColumnView view_;
    view_.height = 5;
    view_.indices = column_;
    const RasterForge::ColorTable colors_ = identityColors();

    (void)RasterForge::drawTextureColumn(*unclipped_, 0, -2, 10, view_, 0.25, 0.75, colors_,
                                         kUncovered);
    (void)RasterForge::drawTextureColumn(*clipped_, 0, 0, 8, view_, 0.25 + 2.0 * 0.75, 0.75,
                                         colors_, kUncovered);
    for (int y_ = 0; y_ < 8; ++y_) {
        CHECK(unclipped_->pixel(0, y_) == clipped_->pixel(0, y_));
    }
}

TEST(TextureColumnHonoursPitchPaddingAndNonPowerOfTwoHeight)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(2, 3, 5);
    CHECK(framebuffer_.has_value());
    framebuffer_->fillRaw(kPad);

    const std::uint8_t column_[] = {10, 11, 12, 13, 14};
    RasterForge::TextureColumnView view_;
    view_.height = 5;
    view_.indices = column_;
    const RasterForge::ColorTable colors_ = identityColors();

    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 1, 0, 3, view_, 1.0, 1.0, colors_,
                                            kUncovered),
             3);
    CHECK(framebuffer_->pixel(1, 0) == colors_[11]);
    CHECK(framebuffer_->pixel(1, 1) == colors_[12]);
    CHECK(framebuffer_->pixel(1, 2) == colors_[13]);
    CHECK(framebuffer_->pixel(0, 0) == kPad);

    const std::uint8_t* raw_ = framebuffer_->pixels();
    const int pitch_ = framebuffer_->pitchPixels();
    for (int y_ = 0; y_ < 3; ++y_) {
        for (int x_ = 2; x_ < pitch_; ++x_) {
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

TEST(TextureColumnDrawsUncoveredTexelsDeterministically)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(1, 3);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);

    const std::uint8_t column_[] = {0, 7, 2};
    const std::uint8_t coverage_[] = {1, 0, 1};
    RasterForge::TextureColumnView view_;
    view_.height = 3;
    view_.indices = column_;
    view_.coverage = coverage_;
    const RasterForge::ColorTable colors_ = identityColors();

    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 0, 0, 3, view_, 0.0, 1.0, colors_,
                                            kUncovered),
             3);
    CHECK(framebuffer_->pixel(0, 0) == colors_[0]);
    CHECK(framebuffer_->pixel(0, 1) == kUncovered);
    CHECK(framebuffer_->pixel(0, 2) == colors_[2]);
}

TEST(TextureColumnComputesEachRowFromTheOriginalCoordinate)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(1, 64);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);
    std::vector<std::uint8_t> column_(256);
    for (int i_ = 0; i_ < 256; ++i_) {
        column_[static_cast<std::size_t>(i_)] = static_cast<std::uint8_t>(i_);
    }
    RasterForge::TextureColumnView view_;
    view_.height = 256;
    view_.indices = column_.data();
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 0, 0, 64, view_, 0.0, 0.1, colors_,
                                            kUncovered),
             64);
    for (int y_ = 0; y_ < 64; ++y_) {
        const int texel_ = static_cast<int>(std::floor(static_cast<double>(y_) * 0.1));
        CHECK(framebuffer_->pixel(0, y_) == colors_[static_cast<std::size_t>(texel_)]);
    }
}

TEST(TextureColumnHandlesExtremeFirstYAndHugeCoordinates)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(1, 4);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);
    const std::uint8_t column_[] = {1, 2, 3, 4};
    RasterForge::TextureColumnView view_;
    view_.height = 4;
    view_.indices = column_;
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 0, std::numeric_limits<int>::min(), 4,
                                            view_, 0.0, 0.0, colors_, kUncovered),
             4);
    CHECK(framebuffer_->pixel(0, 0) == colors_[1]);

    framebuffer_->clear(kClear);
    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 0, 0, 4, view_, 1.0e308, 1.0e308,
                                            colors_, kUncovered),
             4);
    CHECK(framebuffer_->pixel(0, 0) == colors_[1]);
    CHECK(framebuffer_->pixel(0, 1) == kUncovered);
}

TEST(TextureColumnRejectsInvalidInputs)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(2, 2);
    CHECK(framebuffer_.has_value());
    RasterForge::TextureColumnView view_;
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 0, 0, 2, view_, 0.0, 1.0, colors_,
                                            kUncovered),
             0);
    const std::uint8_t column_[] = {1};
    view_.height = 1;
    view_.indices = column_;
    CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 4, 0, 2, view_, 0.0, 1.0, colors_,
                                            kUncovered),
             0);
}

TEST(MaskedTextureColumnPreservesBackgroundThroughGaps)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(3, 4);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);
    const std::uint8_t column_[] = {4, 0, 8, 1};
    const std::uint8_t coverage_[] = {1, 0, 1, 0};
    RasterForge::TextureColumnView view_;
    view_.height = 4;
    view_.indices = column_;
    view_.coverage = coverage_;
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawMaskedTextureColumn(*framebuffer_, 1, 0, 4, view_, 0.0, 1.0, colors_),
             2);
    CHECK(framebuffer_->pixel(1, 0) == colors_[4]);
    CHECK(framebuffer_->pixel(1, 1) == kClear);
    CHECK(framebuffer_->pixel(1, 2) == colors_[8]);
    CHECK(framebuffer_->pixel(1, 3) == kClear);
}

TEST(MaskedTextureColumnClippingKeepsUnclippedTexels)
{
    auto full_ = RasterForge::Framebuffer::tryCreate(2, 6);
    auto clipped_ = RasterForge::Framebuffer::tryCreate(2, 6);
    CHECK(full_.has_value());
    CHECK(clipped_.has_value());
    full_->clear(kClear);
    clipped_->clear(kClear);
    const std::uint8_t column_[] = {1, 2, 3, 4, 5, 6};
    const std::uint8_t coverage_[] = {1, 1, 0, 1, 1, 1};
    RasterForge::TextureColumnView view_;
    view_.height = 6;
    view_.indices = column_;
    view_.coverage = coverage_;
    const RasterForge::ColorTable colors_ = identityColors();
    CHECK_EQ(RasterForge::drawMaskedTextureColumn(*full_, 0, 0, 6, view_, 0.0, 1.0, colors_), 5);
    CHECK_EQ(RasterForge::drawMaskedTextureColumn(*clipped_, 0, 2, 5, view_, 2.0, 1.0, colors_), 2);
    CHECK(clipped_->pixel(0, 2) == full_->pixel(0, 2));
    CHECK(clipped_->pixel(0, 3) == full_->pixel(0, 3));
    CHECK(clipped_->pixel(0, 4) == full_->pixel(0, 4));
    CHECK(clipped_->pixel(0, 1) == kClear);
}

TEST(MaskedTextureColumnReportsCoveredTexelsOnce)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(2, 4);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(kClear);
    const std::uint8_t column_[] = {4, 0, 8, 1};
    const std::uint8_t coverage_[] = {1, 0, 1, 0};
    RasterForge::TextureColumnView view_;
    view_.height = 4;
    view_.indices = column_;
    view_.coverage = coverage_;
    const RasterForge::ColorTable colors_ = identityColors();
    struct Seen {
        int count = 0;
        int y[4]{};
        int texel[4]{};
    } seen_;
    auto record_ = [](void* context, int y, int texel) {
        auto& recorded_ = *static_cast<Seen*>(context);
        if (recorded_.count < 4) {
            recorded_.y[recorded_.count] = y;
            recorded_.texel[recorded_.count] = texel;
            ++recorded_.count;
        }
    };
    CHECK_EQ(RasterForge::drawMaskedTextureColumn(*framebuffer_, 1, 0, 4, view_, 0.0, 1.0, colors_,
                                                  record_, &seen_),
             2);
    CHECK_EQ(seen_.count, 2);
    CHECK_EQ(seen_.y[0], 0);
    CHECK_EQ(seen_.texel[0], 0);
    CHECK_EQ(seen_.y[1], 2);
    CHECK_EQ(seen_.texel[1], 2);
}

namespace {

int wrapM7(double v, int height)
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

TEST(TextureColumnWrapMatchesM7ReferenceAcrossSizes)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(1, 1);
    CHECK(framebuffer_.has_value());
    const RasterForge::ColorTable colors_ = identityColors();
    const int heights_[] = {1, 3, 10, 12, 16, 64, 128, 256};
    const double samples_[] = {0.0,
                               -0.0,
                               0.25,
                               -0.25,
                               1.0,
                               -1.0,
                               12.0,
                               -12.0,
                               63.999,
                               -63.999,
                               1.0e6,
                               -1.0e6,
                               1.0e12,
                               -1.0e12,
                               1.0e15,
                               -1.0e15,
                               1.0e20,
                               -1.0e20,
                               1.0e308,
                               -1.0e308};
    for (int height_ : heights_) {
        std::vector<std::uint8_t> column_(static_cast<std::size_t>(height_));
        for (int i_ = 0; i_ < height_; ++i_) {
            column_[static_cast<std::size_t>(i_)] = static_cast<std::uint8_t>(i_ & 255);
        }
        RasterForge::TextureColumnView view_;
        view_.height = height_;
        view_.indices = column_.data();
        for (double sample_ : samples_) {
            framebuffer_->clear(kClear);
            CHECK_EQ(RasterForge::drawTextureColumn(*framebuffer_, 0, 0, 1, view_, sample_, 0.0,
                                                    colors_, kUncovered),
                     1);
            const int texel_ = wrapM7(sample_, height_);
            CHECK(framebuffer_->pixel(0, 0) == colors_[static_cast<std::size_t>(texel_)]);
        }
        for (int i_ = -400; i_ <= 400; ++i_) {
            const double sample_ = static_cast<double>(i_) * 0.37 - 9.1;
            framebuffer_->clear(kClear);
            (void)RasterForge::drawTextureColumn(*framebuffer_, 0, 0, 1, view_, sample_, 0.0,
                                                 colors_, kUncovered);
            const int texel_ = wrapM7(sample_, height_);
            CHECK(framebuffer_->pixel(0, 0) == colors_[static_cast<std::size_t>(texel_)]);
        }
    }
}
