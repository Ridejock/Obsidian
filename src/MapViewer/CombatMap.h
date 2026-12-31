// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <vector>

namespace Obsidian {

// Original synthetic PWAD used by --synthetic combat. No commercial
// assets. The map is named COMBAT. Placeholder sprites are generated.
[[nodiscard]] std::vector<std::byte> buildCombatWad();

} // namespace Obsidian
