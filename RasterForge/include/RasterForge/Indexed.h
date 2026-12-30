// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>
#include <RasterForge/PixelFormat.h>

#include <array>
#include <cstdint>
#include <optional>

namespace RasterForge {

inline constexpr int kIndexedPaletteSize = 256;

using ColorTable = std::array<Color, kIndexedPaletteSize>;
using IndexRemap = std::array<std::uint8_t, kIndexedPaletteSize>;

enum class IndexLayout {
    RowMajor,
    ColumnMajor,
};

// Non-owning view of an indexed image. coverage is optional: a null pointer
// means every pixel is opaque. A coverage byte of 0 marks a transparent pixel.
// Index 0 remains a valid colour; transparency is never encoded as a reserved
// palette index.
struct IndexedImageView {
    int width = 0;
    int height = 0;
    const std::uint8_t* indices = nullptr;
    const std::uint8_t* coverage = nullptr;
    IndexLayout layout = IndexLayout::RowMajor;
};

[[nodiscard]] IndexRemap identityRemap();

[[nodiscard]] std::optional<std::uint8_t> sampleIndex(const IndexedImageView& image, int x, int y);
[[nodiscard]] bool sampleCovered(const IndexedImageView& image, int x, int y);

// Convert one indexed pixel through an optional remap table and a colour table.
[[nodiscard]] Color indexedToColor(std::uint8_t index, const ColorTable& colors,
                                   const IndexRemap* remap = nullptr);

// Write converted pixels into dest, clipped to the framebuffer. destX/destY may
// be negative. Opaque blit writes every in-bounds source pixel. Transparent
// blit skips uncovered source pixels and leaves the destination unchanged.
// Returns false when the view is empty or has a null index pointer.
bool blitIndexed(Framebuffer& dest, int destX, int destY, const IndexedImageView& src,
                 const ColorTable& colors, const IndexRemap* remap = nullptr);
bool blitIndexedTransparent(Framebuffer& dest, int destX, int destY, const IndexedImageView& src,
                            const ColorTable& colors, const IndexRemap* remap = nullptr);

// Nearest-neighbour zoomed blit. scale must be positive. Transparent pixels
// are skipped when transparent is true.
bool blitIndexedScaled(Framebuffer& dest, int destX, int destY, const IndexedImageView& src,
                       const ColorTable& colors, int scale, bool transparent,
                       const IndexRemap* remap = nullptr);

} // namespace RasterForge
