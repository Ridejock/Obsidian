// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <RasterForge/Framebuffer.h>
#include <RasterForge/Hash.h>
#include <RasterForge/ImageWriter.h>
#include <RasterForge/TestPattern.h>

#include <climits>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <utility>

namespace {

struct HashCase {
    int width;
    int height;
    int pitch;
    std::uint64_t expected;
};

// Fixed FNV-1a hashes of the integer test pattern. Independent of pitch padding
// and of host endianness. Recompute only if the pattern or hash definition changes.
constexpr HashCase kHashCases[] = {
    {1, 1, 0, 0xa58b2ea406831296ull},
    {1, 1, 4, 0xa58b2ea406831296ull},
    {3, 5, 0, 0x53cf587d6871acccull},
    {7, 3, 11, 0x84ad19593e885cf2ull},
    {320, 200, 0, 0x2bffa6f4d9e4b283ull},
    {321, 201, 333, 0x4ae09f8089bc5b3full},
};

} // namespace

TEST(RejectInvalidDimensions)
{
    CHECK(!RasterForge::Framebuffer::tryCreate(0, 16));
    CHECK(!RasterForge::Framebuffer::tryCreate(16, 0));
    CHECK(!RasterForge::Framebuffer::tryCreate(-1, 16));
    CHECK(!RasterForge::Framebuffer::tryCreate(16, -8));
    CHECK(!RasterForge::Framebuffer::tryCreate(16, 16, 8));
}

TEST(RejectOverflowingDimensions)
{
    CHECK(!RasterForge::Framebuffer::tryCreate(INT_MAX, INT_MAX));
    CHECK(!RasterForge::Framebuffer::tryCreate(INT_MAX, 2, INT_MAX));
    CHECK(!RasterForge::Framebuffer::tryCreate(1, INT_MAX, INT_MAX));
}

TEST(CreateAndClear)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(4, 3);
    CHECK(framebuffer_.has_value());
    CHECK_EQ(framebuffer_->width(), 4);
    CHECK_EQ(framebuffer_->height(), 3);
    CHECK_EQ(framebuffer_->pitchPixels(), 4);
    CHECK_EQ(framebuffer_->pitchBytes(), 16);
    CHECK(framebuffer_->format() == RasterForge::PixelFormat::Rgba8888);
    framebuffer_->setPixel(1, 1, RasterForge::Color{9, 8, 7, 6});
    CHECK(framebuffer_->pixel(1, 1) == (RasterForge::Color{9, 8, 7, 6}));
    framebuffer_->clear(RasterForge::Color{1, 2, 3, 4});
    CHECK(framebuffer_->pixel(0, 0) == (RasterForge::Color{1, 2, 3, 4}));
    CHECK(framebuffer_->pixel(3, 2) == (RasterForge::Color{1, 2, 3, 4}));
}

TEST(PitchPaddingIsIndependent)
{
    auto tight_ = RasterForge::Framebuffer::tryCreate(5, 4, 5);
    auto wide_ = RasterForge::Framebuffer::tryCreate(5, 4, 9);
    CHECK(tight_.has_value());
    CHECK(wide_.has_value());
    wide_->fillRaw(RasterForge::Color{1, 2, 3, 4});
    RasterForge::renderTestPattern(*tight_);
    RasterForge::renderTestPattern(*wide_);
    CHECK_EQ(RasterForge::hashVisible(*tight_), RasterForge::hashVisible(*wide_));

    // Padding bytes must stay at the sentinel written before the pattern.
    const int pitch_ = wide_->pitchPixels();
    for (int y_ = 0; y_ < wide_->height(); ++y_) {
        for (int x_ = wide_->width(); x_ < pitch_; ++x_) {
            const std::size_t index_ =
                (static_cast<std::size_t>(y_) * static_cast<std::size_t>(pitch_) +
                 static_cast<std::size_t>(x_)) *
                4u;
            const std::uint8_t* p_ = wide_->pixels() + index_;
            CHECK(p_[0] == 1 && p_[1] == 2 && p_[2] == 3 && p_[3] == 4);
        }
    }
}

TEST(DeterministicPatternHashes)
{
    for (const HashCase& hashCase_ : kHashCases) {
        auto framebuffer_ =
            RasterForge::Framebuffer::tryCreate(hashCase_.width, hashCase_.height, hashCase_.pitch);
        CHECK(framebuffer_.has_value());
        RasterForge::renderTestPattern(*framebuffer_);
        const std::uint64_t actual_ = RasterForge::hashVisible(*framebuffer_);
        if (actual_ != hashCase_.expected) {
            std::printf("    expected %s actual %s for %dx%d\n",
                        Test::toString(hashCase_.expected).c_str(), Test::toString(actual_).c_str(),
                        hashCase_.width, hashCase_.height);
            CHECK(actual_ == hashCase_.expected);
        }
    }
}

void checkEmpty(RasterForge::Framebuffer& framebuffer)
{
    CHECK_EQ(framebuffer.width(), 0);
    CHECK_EQ(framebuffer.height(), 0);
    CHECK_EQ(framebuffer.pitchPixels(), 0);
    CHECK_EQ(framebuffer.pitchBytes(), 0);
    CHECK_EQ(framebuffer.byteCount(), static_cast<std::size_t>(0));
    CHECK(framebuffer.pixels() == nullptr);
    framebuffer.setPixel(0, 0, RasterForge::Color{1, 2, 3, 4});
    CHECK(framebuffer.pixel(0, 0) == (RasterForge::Color{0, 0, 0, 0}));
    framebuffer.clear(RasterForge::Color{1, 2, 3, 4});
    framebuffer.fillRaw(RasterForge::Color{1, 2, 3, 4});
}

TEST(MoveConstructionLeavesEmptySource)
{
    auto created_ = RasterForge::Framebuffer::tryCreate(3, 2, 5);
    CHECK(created_.has_value());
    created_->setPixel(1, 1, RasterForge::Color{9, 8, 7, 6});
    RasterForge::Framebuffer moved_(std::move(*created_));
    CHECK_EQ(moved_.width(), 3);
    CHECK_EQ(moved_.height(), 2);
    CHECK_EQ(moved_.pitchPixels(), 5);
    CHECK(moved_.pixels() != nullptr);
    CHECK(moved_.pixel(1, 1) == (RasterForge::Color{9, 8, 7, 6}));
    checkEmpty(*created_);
}

TEST(MoveAssignmentOverNonEmptyAndSelfMove)
{
    auto source_ = RasterForge::Framebuffer::tryCreate(2, 2, 4);
    auto target_ = RasterForge::Framebuffer::tryCreate(8, 8);
    CHECK(source_.has_value());
    CHECK(target_.has_value());
    source_->setPixel(0, 1, RasterForge::Color{4, 5, 6, 7});
    *target_ = std::move(*source_);
    CHECK_EQ(target_->width(), 2);
    CHECK_EQ(target_->height(), 2);
    CHECK_EQ(target_->pitchPixels(), 4);
    CHECK(target_->pixel(0, 1) == (RasterForge::Color{4, 5, 6, 7}));
    checkEmpty(*source_);

    RasterForge::Framebuffer& alias_ = *target_;
    alias_ = std::move(*target_);
    CHECK_EQ(target_->width(), 2);
    CHECK_EQ(target_->height(), 2);
    CHECK(target_->pixel(0, 1) == (RasterForge::Color{4, 5, 6, 7}));
}

TEST(WritePpm)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(2, 2);
    CHECK(framebuffer_.has_value());
    RasterForge::renderTestPattern(*framebuffer_);
    const std::string path_ = "rasterforge-test.ppm";
    CHECK(RasterForge::writePpm(*framebuffer_, path_));
    std::ifstream file_(path_, std::ios::binary);
    CHECK(static_cast<bool>(file_));
    if (file_) {
        char magic_[2] = {};
        file_.read(magic_, 2);
        CHECK(file_.gcount() == 2);
        CHECK(magic_[0] == 'P' && magic_[1] == '6');
        file_.close();
        std::remove(path_.c_str());
    }
    CHECK(!RasterForge::writePpm(*framebuffer_, "/no/such/obsidian-dir/frame.ppm"));
}
