// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "GfxBytes.h"

#include <Graphics/Flat.h>

TEST(FlatOrientationAndDimensions)
{
    Graphics::GraphicsError error_;
    auto flat_ = Graphics::Flat::decode(GfxBytes::flatLump(0), error_, "FLOOR1");
    CHECK(flat_.has_value());
    CHECK_EQ(flat_->width(), 64);
    CHECK_EQ(flat_->height(), 64);
    CHECK_EQ(*flat_->pixel(0, 0), 0);
    CHECK_EQ(*flat_->pixel(1, 0), 1);
    CHECK_EQ(*flat_->pixel(0, 1), 64);
    CHECK_EQ(*flat_->pixel(63, 63), static_cast<std::uint8_t>(63 + 63 * 64));
    CHECK_EQ(flat_->row(1).size(), static_cast<std::size_t>(64));
    CHECK_EQ(flat_->row(1)[0], 64);
    CHECK(!flat_->pixel(-1, 0).has_value());
    CHECK(flat_->row(64).empty());
}

TEST(FlatRejectsWrongSize)
{
    Graphics::GraphicsError error_;
    auto short_ = GfxBytes::flatLump(0);
    short_.resize(4095);
    CHECK(!Graphics::Flat::decode(short_, error_));
    auto extra_ = GfxBytes::flatLump(0);
    extra_.push_back(std::byte{0});
    CHECK(!Graphics::Flat::decode(extra_, error_));
}
