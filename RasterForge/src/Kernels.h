// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Column.h>
#include <RasterForge/Span.h>

namespace RasterForge {
namespace detail {

int drawTextureColumnScalar(Framebuffer& dest, int x, int firstY, int endY,
                            const TextureColumnView& column, double v, double vStep,
                            const ColorTable& colors, Color uncovered);
int drawMaskedTextureColumnScalar(Framebuffer& dest, int x, int firstY, int endY,
                                  const TextureColumnView& column, double v, double vStep,
                                  const ColorTable& colors, MaskedPixelFn onPixel, void* context);
int drawTextureSpanScalar(Framebuffer& dest, int y, int firstX, int endX,
                          const TextureSpanView& texture, double u, double v, double uStep,
                          double vStep, const ColorTable& colors, Color uncovered);

int drawTextureColumnFixed(Framebuffer& dest, int x, int firstY, int endY,
                           const TextureColumnView& column, double v, double vStep,
                           const ColorTable& colors, Color uncovered, int fracBits);
int drawMaskedTextureColumnFixed(Framebuffer& dest, int x, int firstY, int endY,
                                 const TextureColumnView& column, double v, double vStep,
                                 const ColorTable& colors, MaskedPixelFn onPixel, void* context,
                                 int fracBits);
int drawTextureSpanFixed(Framebuffer& dest, int y, int firstX, int endX,
                         const TextureSpanView& texture, double u, double v, double uStep,
                         double vStep, const ColorTable& colors, Color uncovered, int fracBits);

#if defined(RASTERFORGE_HAS_SSE2)
int drawTextureSpanSse2(Framebuffer& dest, int y, int firstX, int endX,
                        const TextureSpanView& texture, double u, double v, double uStep,
                        double vStep, const ColorTable& colors, Color uncovered);
#endif
#if defined(RASTERFORGE_HAS_AVX2)
int drawTextureSpanAvx2(Framebuffer& dest, int y, int firstX, int endX,
                        const TextureSpanView& texture, double u, double v, double uStep,
                        double vStep, const ColorTable& colors, Color uncovered);
#endif
#if defined(RASTERFORGE_HAS_NEON)
int drawTextureSpanNeon(Framebuffer& dest, int y, int firstX, int endX,
                        const TextureSpanView& texture, double u, double v, double uStep,
                        double vStep, const ColorTable& colors, Color uncovered);
#endif

} // namespace detail
} // namespace RasterForge
