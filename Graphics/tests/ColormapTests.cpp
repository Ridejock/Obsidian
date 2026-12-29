// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "GfxBytes.h"

#include <Graphics/Colormap.h>

TEST(ColormapIdentityAndCustomRemap)
{
    auto data_ = GfxBytes::identityColormap(34);
    data_[256 + 10] = std::byte{99};
    Graphics::GraphicsError error_;
    auto set_ = Graphics::ColormapSet::decode(data_, error_);
    CHECK(set_.has_value());
    CHECK_EQ(set_->count(), static_cast<std::size_t>(34));
    CHECK_EQ(*set_->map(0, 10), 10);
    CHECK_EQ(*set_->map(1, 10), 99);
    CHECK_EQ(*set_->map(33, 255), 255);
    CHECK(set_->select(1));
    CHECK_EQ(set_->selected()[10], 99);
}

TEST(ColormapBoundsChecking)
{
    Graphics::GraphicsError error_;
    auto set_ = Graphics::ColormapSet::decode(GfxBytes::identityColormap(2), error_);
    CHECK(set_.has_value());
    CHECK(!set_->map(2, 0).has_value());
    CHECK(!set_->select(2));
    CHECK(!set_->table(2));
}

TEST(ColormapRejectsMalformedLengths)
{
    Graphics::GraphicsError error_;
    CHECK(!Graphics::ColormapSet::decode({}, error_));
    auto truncated_ = GfxBytes::identityColormap(1);
    truncated_.resize(255);
    CHECK(!Graphics::ColormapSet::decode(truncated_, error_));
    auto extra_ = GfxBytes::identityColormap(1);
    extra_.push_back(std::byte{0});
    CHECK(!Graphics::ColormapSet::decode(extra_, error_));

    Graphics::GraphicsLimits limits_;
    limits_.maxColormaps = 2;
    CHECK(!Graphics::ColormapSet::decode(GfxBytes::identityColormap(3), error_, limits_));
    CHECK(error_.code == Graphics::GraphicsErrorCode::LimitExceeded);
}
