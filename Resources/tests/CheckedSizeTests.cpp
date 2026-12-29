// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include "CheckedSize.h"

#include <cstddef>
#include <limits>

TEST(CheckedSizeAddAndMulAtLimits)
{
    const std::size_t max_ = std::numeric_limits<std::size_t>::max();
    CHECK(!Resources::addWouldOverflow(0, 0));
    CHECK(!Resources::addWouldOverflow(max_, 0));
    CHECK(!Resources::addWouldOverflow(max_ - 1, 1));
    CHECK(Resources::addWouldOverflow(max_, 1));
    CHECK(Resources::addWouldOverflow(max_ - 3, 4));

    CHECK(!Resources::mulWouldOverflow(0, max_));
    CHECK(!Resources::mulWouldOverflow(max_, 0));
    CHECK(!Resources::mulWouldOverflow(max_, 1));
    CHECK(!Resources::mulWouldOverflow(max_ / 2, 2));
    CHECK(Resources::mulWouldOverflow(max_, 2));
    CHECK(Resources::mulWouldOverflow((max_ / 2) + 1, 2));
}
