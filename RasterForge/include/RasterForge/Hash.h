// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#pragma once

#include <RasterForge/Framebuffer.h>

#include <cstdint>

namespace RasterForge {

// FNV-1a 64-bit over visible pixels only, row-major, bytes R, G, B, A.
// Pitch padding is excluded so a wider pitch cannot change the hash.
[[nodiscard]] std::uint64_t hashVisible(const Framebuffer& framebuffer);

} // namespace RasterForge
