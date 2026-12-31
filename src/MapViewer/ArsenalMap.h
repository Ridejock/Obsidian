// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <vector>

namespace Obsidian {

// Original synthetic PWAD used by --synthetic arsenal. No commercial
// assets. The map is named ARSENAL. Placeholder sprites are generated.
[[nodiscard]] std::vector<std::byte> buildArsenalWad();

} // namespace Obsidian
