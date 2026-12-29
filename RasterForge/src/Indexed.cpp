// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Indexed.h>

namespace RasterForge {
namespace {

[[nodiscard]] bool viewValid(const IndexedImageView& image)
{
    return image.width > 0 && image.height > 0 && image.indices != nullptr;
}

[[nodiscard]] std::size_t pixelOffset(const IndexedImageView& image, int x, int y)
{
    if (image.layout == IndexLayout::ColumnMajor) {
        return static_cast<std::size_t>(x) * static_cast<std::size_t>(image.height) +
               static_cast<std::size_t>(y);
    }
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) +
           static_cast<std::size_t>(x);
}

bool blitIndexedImpl(Framebuffer& dest, int destX, int destY, const IndexedImageView& src,
                     const ColorTable& colors, int scale, bool transparent, const IndexRemap* remap)
{
    if (!viewValid(src) || scale <= 0) {
        return false;
    }

    for (int y_ = 0; y_ < src.height; ++y_) {
        for (int x_ = 0; x_ < src.width; ++x_) {
            if (transparent && !sampleCovered(src, x_, y_)) {
                continue;
            }
            const std::optional<std::uint8_t> index_ = sampleIndex(src, x_, y_);
            if (!index_) {
                continue;
            }
            const Color color_ = indexedToColor(*index_, colors, remap);
            const int originX_ = destX + x_ * scale;
            const int originY_ = destY + y_ * scale;
            for (int sy_ = 0; sy_ < scale; ++sy_) {
                for (int sx_ = 0; sx_ < scale; ++sx_) {
                    dest.setPixel(originX_ + sx_, originY_ + sy_, color_);
                }
            }
        }
    }
    return true;
}

} // namespace

IndexRemap identityRemap()
{
    IndexRemap remap_{};
    for (int i_ = 0; i_ < kIndexedPaletteSize; ++i_) {
        remap_[static_cast<std::size_t>(i_)] = static_cast<std::uint8_t>(i_);
    }
    return remap_;
}

std::optional<std::uint8_t> sampleIndex(const IndexedImageView& image, int x, int y)
{
    if (!viewValid(image) || x < 0 || y < 0 || x >= image.width || y >= image.height) {
        return std::nullopt;
    }
    return image.indices[pixelOffset(image, x, y)];
}

bool sampleCovered(const IndexedImageView& image, int x, int y)
{
    if (!viewValid(image) || x < 0 || y < 0 || x >= image.width || y >= image.height) {
        return false;
    }
    if (image.coverage == nullptr) {
        return true;
    }
    return image.coverage[pixelOffset(image, x, y)] != 0;
}

Color indexedToColor(std::uint8_t index, const ColorTable& colors, const IndexRemap* remap)
{
    const std::uint8_t mapped_ = remap != nullptr ? (*remap)[index] : index;
    return colors[mapped_];
}

bool blitIndexed(Framebuffer& dest, int destX, int destY, const IndexedImageView& src,
                 const ColorTable& colors, const IndexRemap* remap)
{
    return blitIndexedImpl(dest, destX, destY, src, colors, 1, false, remap);
}

bool blitIndexedTransparent(Framebuffer& dest, int destX, int destY, const IndexedImageView& src,
                            const ColorTable& colors, const IndexRemap* remap)
{
    return blitIndexedImpl(dest, destX, destY, src, colors, 1, true, remap);
}

bool blitIndexedScaled(Framebuffer& dest, int destX, int destY, const IndexedImageView& src,
                       const ColorTable& colors, int scale, bool transparent, const IndexRemap* remap)
{
    return blitIndexedImpl(dest, destX, destY, src, colors, scale, transparent, remap);
}

} // namespace RasterForge
