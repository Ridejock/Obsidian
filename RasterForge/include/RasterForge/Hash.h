// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>

#include <cstdint>

namespace RasterForge {

// FNV-1a 64-bit over visible pixels only, row-major, bytes R, G, B, A.
// Pitch padding is excluded so a wider pitch cannot change the hash.
[[nodiscard]] std::uint64_t hashVisible(const Framebuffer& framebuffer);

} // namespace RasterForge
