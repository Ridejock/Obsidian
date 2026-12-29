// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>

namespace RasterForge {

// Deterministic integer-only pattern: colour bars, checkerboard, border, cross.
void renderTestPattern(Framebuffer& framebuffer);

} // namespace RasterForge
