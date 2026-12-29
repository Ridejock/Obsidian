// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <RasterForge/Framebuffer.h>
#include <RasterForge/Indexed.h>

#include <array>
#include <cstdint>

namespace {

RasterForge::ColorTable solidTable(RasterForge::Color color)
{
    RasterForge::ColorTable table_{};
    table_.fill(color);
    return table_;
}

} // namespace

TEST(IndexedToColorUsesExactTableEntries)
{
    RasterForge::ColorTable table_{};
    table_[0] = RasterForge::Color{1, 2, 3, 255};
    table_[255] = RasterForge::Color{9, 8, 7, 255};
    CHECK(RasterForge::indexedToColor(0, table_) == (RasterForge::Color{1, 2, 3, 255}));
    CHECK(RasterForge::indexedToColor(255, table_) == (RasterForge::Color{9, 8, 7, 255}));
}

TEST(IndexedRemapAppliesBeforePalette)
{
    RasterForge::ColorTable table_{};
    table_[4] = RasterForge::Color{10, 20, 30, 255};
    table_[7] = RasterForge::Color{40, 50, 60, 255};
    RasterForge::IndexRemap remap_ = RasterForge::identityRemap();
    remap_[4] = 7;
    CHECK(RasterForge::indexedToColor(4, table_, &remap_) == (RasterForge::Color{40, 50, 60, 255}));
}

TEST(OpaqueBlitWritesExactPixels)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(4, 3);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(RasterForge::Color{0, 0, 0, 255});

    const std::uint8_t indices_[] = {1, 2, 3, 4, 5, 6};
    RasterForge::IndexedImageView image_;
    image_.width = 3;
    image_.height = 2;
    image_.indices = indices_;

    RasterForge::ColorTable table_ = solidTable(RasterForge::Color{0, 0, 0, 255});
    table_[1] = RasterForge::Color{11, 0, 0, 255};
    table_[2] = RasterForge::Color{22, 0, 0, 255};
    table_[3] = RasterForge::Color{33, 0, 0, 255};
    table_[4] = RasterForge::Color{44, 0, 0, 255};
    table_[5] = RasterForge::Color{55, 0, 0, 255};
    table_[6] = RasterForge::Color{66, 0, 0, 255};

    CHECK(RasterForge::blitIndexed(*framebuffer_, 1, 1, image_, table_));
    CHECK(framebuffer_->pixel(1, 1) == (RasterForge::Color{11, 0, 0, 255}));
    CHECK(framebuffer_->pixel(2, 1) == (RasterForge::Color{22, 0, 0, 255}));
    CHECK(framebuffer_->pixel(3, 1) == (RasterForge::Color{33, 0, 0, 255}));
    CHECK(framebuffer_->pixel(1, 2) == (RasterForge::Color{44, 0, 0, 255}));
    CHECK(framebuffer_->pixel(0, 0) == (RasterForge::Color{0, 0, 0, 255}));
}

TEST(TransparentBlitPreservesDestination)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(3, 2);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(RasterForge::Color{7, 7, 7, 255});

    const std::uint8_t indices_[] = {1, 2, 3, 4, 5, 6};
    const std::uint8_t coverage_[] = {1, 0, 1, 0, 1, 0};
    RasterForge::IndexedImageView image_;
    image_.width = 3;
    image_.height = 2;
    image_.indices = indices_;
    image_.coverage = coverage_;

    RasterForge::ColorTable table_ = solidTable(RasterForge::Color{9, 9, 9, 255});
    CHECK(RasterForge::blitIndexedTransparent(*framebuffer_, 0, 0, image_, table_));
    CHECK(framebuffer_->pixel(0, 0) == (RasterForge::Color{9, 9, 9, 255}));
    CHECK(framebuffer_->pixel(1, 0) == (RasterForge::Color{7, 7, 7, 255}));
    CHECK(framebuffer_->pixel(2, 0) == (RasterForge::Color{9, 9, 9, 255}));
    CHECK(framebuffer_->pixel(0, 1) == (RasterForge::Color{7, 7, 7, 255}));
    CHECK(framebuffer_->pixel(1, 1) == (RasterForge::Color{9, 9, 9, 255}));
}

TEST(BlitClipsAgainstFramebufferBounds)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(3, 3, 5);
    CHECK(framebuffer_.has_value());
    framebuffer_->fillRaw(RasterForge::Color{1, 1, 1, 255});
    framebuffer_->clear(RasterForge::Color{2, 2, 2, 255});

    const std::uint8_t indices_[] = {1, 2, 3, 4};
    RasterForge::IndexedImageView image_;
    image_.width = 2;
    image_.height = 2;
    image_.indices = indices_;
    RasterForge::ColorTable table_ = solidTable(RasterForge::Color{8, 8, 8, 255});

    CHECK(RasterForge::blitIndexed(*framebuffer_, -1, -1, image_, table_));
    CHECK(framebuffer_->pixel(0, 0) == (RasterForge::Color{8, 8, 8, 255}));
    CHECK(framebuffer_->pixel(1, 0) == (RasterForge::Color{2, 2, 2, 255}));
    CHECK(framebuffer_->pixel(0, 1) == (RasterForge::Color{2, 2, 2, 255}));

    CHECK(RasterForge::blitIndexed(*framebuffer_, 2, 2, image_, table_));
    CHECK(framebuffer_->pixel(2, 2) == (RasterForge::Color{8, 8, 8, 255}));

    const std::uint8_t* raw_ = framebuffer_->pixels();
    const int pitch_ = framebuffer_->pitchPixels();
    const std::size_t pad_ = (static_cast<std::size_t>(0) * static_cast<std::size_t>(pitch_) + 3u) * 4u;
    CHECK_EQ(raw_[pad_], 1);
}

TEST(ColumnMajorSamplingAndBlit)
{
    const std::uint8_t indices_[] = {1, 2, 3, 4, 5, 6}; // columns: (1,2), (3,4), (5,6)
    RasterForge::IndexedImageView image_;
    image_.width = 3;
    image_.height = 2;
    image_.indices = indices_;
    image_.layout = RasterForge::IndexLayout::ColumnMajor;

    CHECK_EQ(*RasterForge::sampleIndex(image_, 0, 0), 1);
    CHECK_EQ(*RasterForge::sampleIndex(image_, 0, 1), 2);
    CHECK_EQ(*RasterForge::sampleIndex(image_, 1, 0), 3);
    CHECK_EQ(*RasterForge::sampleIndex(image_, 2, 1), 6);
    CHECK(!RasterForge::sampleIndex(image_, 3, 0).has_value());

    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(3, 2);
    CHECK(framebuffer_.has_value());
    RasterForge::ColorTable table_ = solidTable(RasterForge::Color{0, 0, 0, 255});
    table_[5] = RasterForge::Color{1, 2, 3, 255};
    CHECK(RasterForge::blitIndexed(*framebuffer_, 0, 0, image_, table_));
    CHECK(framebuffer_->pixel(2, 0) == (RasterForge::Color{1, 2, 3, 255}));
}

TEST(ScaledBlitUsesNearestNeighbour)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(4, 4);
    CHECK(framebuffer_.has_value());
    framebuffer_->clear(RasterForge::Color{0, 0, 0, 255});
    const std::uint8_t indices_[] = {3};
    RasterForge::IndexedImageView image_;
    image_.width = 1;
    image_.height = 1;
    image_.indices = indices_;
    RasterForge::ColorTable table_ = solidTable(RasterForge::Color{0, 0, 0, 255});
    table_[3] = RasterForge::Color{4, 5, 6, 255};
    CHECK(RasterForge::blitIndexedScaled(*framebuffer_, 1, 1, image_, table_, 2, false));
    CHECK(framebuffer_->pixel(1, 1) == (RasterForge::Color{4, 5, 6, 255}));
    CHECK(framebuffer_->pixel(2, 2) == (RasterForge::Color{4, 5, 6, 255}));
    CHECK(framebuffer_->pixel(0, 0) == (RasterForge::Color{0, 0, 0, 255}));
    CHECK(framebuffer_->pixel(3, 3) == (RasterForge::Color{0, 0, 0, 255}));
}

TEST(RejectInvalidIndexedViews)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(2, 2);
    CHECK(framebuffer_.has_value());
    RasterForge::IndexedImageView image_;
    RasterForge::ColorTable table_{};
    CHECK(!RasterForge::blitIndexed(*framebuffer_, 0, 0, image_, table_));
    CHECK(!RasterForge::blitIndexedScaled(*framebuffer_, 0, 0, image_, table_, 0, false));
}
