// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#pragma once

#include <RasterForge/Framebuffer.h>

#include <string>

namespace RasterForge {

// Writes a binary PPM (P6) of the visible pixels. Alpha is discarded.
[[nodiscard]] bool writePpm(const Framebuffer& framebuffer, const std::string& path);

} // namespace RasterForge
