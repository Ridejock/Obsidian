// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstdint>

namespace Obsidian {

// Original 8x8 bitmap font covering ASCII 32..126. Created for Obsidian and
// licensed GPL-2.0-or-later with the rest of the project. Each glyph is eight
// rows; bit 7 is the leftmost pixel.
inline constexpr int kFontWidth = 8;
inline constexpr int kFontHeight = 8;
inline constexpr int kFontFirst = 32;
inline constexpr int kFontLast = 126;

extern const std::uint8_t kFontGlyphs[95][8];

} // namespace Obsidian
