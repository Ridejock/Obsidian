// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "GfxBytes.h"

#include <Graphics/Patch.h>

#include <vector>

TEST(PatchEmptyColumnsAndTransparency)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(2);
    columns_[1].push_back(GfxBytes::PostSpec{1, {7, 8}});
    Graphics::GraphicsError error_;
    auto patch_ = Graphics::Patch::decode(GfxBytes::patchLump(2, 4, -3, 5, columns_), error_);
    CHECK(patch_.has_value());
    CHECK_EQ(patch_->width(), 2);
    CHECK_EQ(patch_->height(), 4);
    CHECK_EQ(patch_->leftOffset(), static_cast<std::int16_t>(-3));
    CHECK_EQ(patch_->topOffset(), static_cast<std::int16_t>(5));
    CHECK(patch_->column(0)->posts.empty());
    CHECK(!patch_->pixel(0, 0).has_value());
    CHECK(!patch_->pixel(1, 0).has_value());
    CHECK_EQ(*patch_->pixel(1, 1), 7);
    CHECK_EQ(*patch_->pixel(1, 2), 8);
    CHECK(!patch_->pixel(1, 3).has_value());
}

TEST(PatchMultiplePosts)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(1);
    columns_[0].push_back(GfxBytes::PostSpec{0, {1, 2}});
    columns_[0].push_back(GfxBytes::PostSpec{3, {9}});
    Graphics::GraphicsError error_;
    auto patch_ = Graphics::Patch::decode(GfxBytes::patchLump(1, 5, 0, 0, columns_), error_);
    CHECK(patch_.has_value());
    CHECK_EQ(patch_->column(0)->posts.size(), static_cast<std::size_t>(2));
    CHECK_EQ(*patch_->pixel(0, 0), 1);
    CHECK_EQ(*patch_->pixel(0, 1), 2);
    CHECK(!patch_->pixel(0, 2).has_value());
    CHECK_EQ(*patch_->pixel(0, 3), 9);
}

TEST(PatchSharedColumnOffsets)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(2);
    columns_[0].push_back(GfxBytes::PostSpec{0, {4}});
    Graphics::GraphicsError error_;
    auto patch_ =
        Graphics::Patch::decode(GfxBytes::patchLump(2, 2, 0, 0, columns_, true), error_);
    CHECK(patch_.has_value());
    CHECK_EQ(*patch_->pixel(0, 0), 4);
    CHECK_EQ(*patch_->pixel(1, 0), 4);
}

TEST(PatchRejectsInvalidOffsetsAndTruncation)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(1);
    columns_[0].push_back(GfxBytes::PostSpec{0, {1}});
    auto data_ = GfxBytes::patchLump(1, 2, 0, 0, columns_);
    data_[8] = std::byte{0};
    data_[9] = std::byte{0};
    data_[10] = std::byte{0};
    data_[11] = std::byte{0};
    Graphics::GraphicsError error_;
    CHECK(!Graphics::Patch::decode(data_, error_));

    data_ = GfxBytes::patchLump(1, 2, 0, 0, columns_);
    data_.back() = std::byte{1};
    CHECK(!Graphics::Patch::decode(data_, error_));

    data_ = GfxBytes::patchLump(1, 2, 0, 0, columns_);
    data_.resize(10);
    CHECK(!Graphics::Patch::decode(data_, error_));
}

TEST(PatchRejectsPostPastHeightAndLimits)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(1);
    columns_[0].push_back(GfxBytes::PostSpec{1, {1, 2}});
    Graphics::GraphicsError error_;
    CHECK(!Graphics::Patch::decode(GfxBytes::patchLump(1, 2, 0, 0, columns_), error_));

    Graphics::GraphicsLimits limits_;
    limits_.maxPatchWidth = 1;
    columns_[0] = {GfxBytes::PostSpec{0, {1}}};
    CHECK(Graphics::Patch::decode(GfxBytes::patchLump(1, 1, 0, 0, columns_), error_, limits_));
    CHECK(!Graphics::Patch::decode(GfxBytes::patchLump(2, 1, 0, 0,
                                                       {columns_[0], columns_[0]}),
                                   error_, limits_));
}
