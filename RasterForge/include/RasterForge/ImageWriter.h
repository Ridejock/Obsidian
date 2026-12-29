// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>

#include <string>

namespace RasterForge {

// Writes a binary PPM (P6) of the visible pixels. Alpha is discarded.
[[nodiscard]] bool writePpm(const Framebuffer& framebuffer, const std::string& path);

} // namespace RasterForge
