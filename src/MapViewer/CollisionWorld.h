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

// Translate a documented subset of classic linedef specials into generic
// Simulation actions. Unsupported specials are ignored. Keyed doors stay inert.
void attachMapActions(const Map::Level& level, Simulation::World& world);

struct LinedefSpecialMap {
    bool matched = false;
    Simulation::TriggerKind kind = Simulation::TriggerKind::Use;
    Simulation::RepeatMode repeat = Simulation::RepeatMode::Repeatable;
    Simulation::ActionKind action = Simulation::ActionKind::None;
    bool stayOpen = false;
    bool manual = false;
    double speed = 0.0;
};

// Returns matched=false for unsupported specials, including GR 46 and keyed doors.
[[nodiscard]] LinedefSpecialMap mapLinedefSpecial(std::uint16_t special);

} // namespace Obsidian
