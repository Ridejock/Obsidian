// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Map/Level.h>
#include <Simulation/World.h>

namespace Obsidian {

// Classic linedef flag bit 0 is the documented impassable flag. The adapter
// translates it so Simulation only sees a generic blocking property.
inline constexpr std::uint16_t kLinedefBlocking = 0x0001u;

[[nodiscard]] Simulation::World collisionWorldFromLevel(const Map::Level& level);

} // namespace Obsidian
