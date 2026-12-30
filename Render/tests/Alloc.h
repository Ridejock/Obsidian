// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>

namespace RenderTest {

void beginAllocCount();
[[nodiscard]] std::size_t endAllocCount();

} // namespace RenderTest
