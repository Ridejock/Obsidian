// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "GfxBytes.h"

#include <Graphics/Palette.h>

TEST(PaletteDecodesMultiplePalettesAndExactRgb)
{
    const auto data_ = GfxBytes::paletteLump(3);
    Graphics::GraphicsError error_;
    auto set_ = Graphics::PaletteSet::decode(data_, error_);
    CHECK(set_.has_value());
    CHECK_EQ(set_->count(), static_cast<std::size_t>(3));
    CHECK_EQ(set_->selectedIndex(), static_cast<std::size_t>(0));
    CHECK(set_->color(0) == (Graphics::RGB8{1, 0, 255}));
    CHECK(set_->color(7) == (Graphics::RGB8{1, 7, 248}));
    CHECK(set_->select(2));
    CHECK(set_->color(0) == (Graphics::RGB8{3, 0, 255}));
    CHECK(set_->color(255) == (Graphics::RGB8{3, 255, 0}));
    CHECK(!set_->select(3));
    CHECK_EQ(set_->selectedIndex(), static_cast<std::size_t>(2));
    set_->selectNext();
    CHECK_EQ(set_->selectedIndex(), static_cast<std::size_t>(0));
    set_->selectPrevious();
    CHECK_EQ(set_->selectedIndex(), static_cast<std::size_t>(2));
}

TEST(PaletteRejectsMalformedLengths)
{
    Graphics::GraphicsError error_;
    CHECK(!Graphics::PaletteSet::decode({}, error_));
    auto truncated_ = GfxBytes::paletteLump(1);
    truncated_.resize(767);
    CHECK(!Graphics::PaletteSet::decode(truncated_, error_));
    CHECK(error_.code == Graphics::GraphicsErrorCode::Truncated);

    auto extra_ = GfxBytes::paletteLump(1);
    extra_.push_back(std::byte{1});
    CHECK(!Graphics::PaletteSet::decode(extra_, error_));
    CHECK(error_.code == Graphics::GraphicsErrorCode::Malformed);

    Graphics::GraphicsLimits limits_;
    limits_.maxPalettes = 1;
    CHECK(!Graphics::PaletteSet::decode(GfxBytes::paletteLump(2), error_, limits_));
    CHECK(error_.code == Graphics::GraphicsErrorCode::LimitExceeded);
}
