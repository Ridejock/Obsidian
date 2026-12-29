// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#pragma once

#include <RasterForge/Framebuffer.h>

namespace RasterForge {

// Deterministic integer-only pattern: colour bars, checkerboard, border, cross.
void renderTestPattern(Framebuffer& framebuffer);

} // namespace RasterForge
