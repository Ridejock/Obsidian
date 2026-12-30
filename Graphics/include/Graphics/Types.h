// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Graphics {

struct RGB8 {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

[[nodiscard]] constexpr bool operator==(RGB8 lhs, RGB8 rhs)
{
    return lhs.r == rhs.r && lhs.g == rhs.g && lhs.b == rhs.b;
}

using Palette = std::array<RGB8, 256>;
using ColormapTable = std::array<std::uint8_t, 256>;

inline constexpr int kFlatSize = 64;
inline constexpr std::size_t kFlatBytes = 64u * 64u;
inline constexpr std::size_t kPaletteBytes = 768;
inline constexpr std::size_t kColormapBytes = 256;

struct GraphicsLimits {
    std::size_t maxPalettes = 64;
    std::size_t maxColormaps = 256;
    int maxPatchWidth = 4096;
    int maxPatchHeight = 4096;
    int maxTextureWidth = 4096;
    int maxTextureHeight = 4096;
    std::size_t maxPatchBytes = 16ull * 1024ull * 1024ull;
    std::size_t maxTexturePixels = 16ull * 1024ull * 1024ull;
    std::size_t maxPnames = 65536;
    std::size_t maxTextures = 65536;
    std::size_t maxPatchesPerTexture = 1024;
    std::size_t maxCatalogEntries = 100000;
    // Aggregate decoded patch storage, including copies of shared columns.
    std::size_t maxDecodedPatchBytes = 512ull * 1024ull * 1024ull;
    // Aggregate composed-texture storage: one index byte and one coverage byte
    // per pixel.
    std::size_t maxComposedTextureBytes = 512ull * 1024ull * 1024ull;
};

enum class GraphicsErrorCode {
    None,
    Truncated,
    Malformed,
    Overflow,
    LimitExceeded,
    Unsupported,
};

struct GraphicsError {
    GraphicsErrorCode code = GraphicsErrorCode::None;
    std::size_t offset = 0;
    std::string reason;
};

struct Diagnostic {
    std::string resource;
    std::string reason;
};

[[nodiscard]] const char* graphicsErrorCodeName(GraphicsErrorCode code);

} // namespace Graphics
