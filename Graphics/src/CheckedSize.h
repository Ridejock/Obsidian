// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <limits>

namespace Graphics {

[[nodiscard]] inline bool addWouldOverflow(std::size_t a, std::size_t b)
{
    return a > (std::numeric_limits<std::size_t>::max() - b);
}

[[nodiscard]] inline bool mulWouldOverflow(std::size_t a, std::size_t b)
{
    return b != 0 && a > (std::numeric_limits<std::size_t>::max() / b);
}

} // namespace Graphics
