// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Column.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/Hash.h>
#include <RasterForge/Indexed.h>
#include <RasterForge/Line.h>
#include <RasterForge/Version.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>

int main()
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(32, 24);
    if (!framebuffer_) {
        std::fprintf(stderr, "failed to create framebuffer\n");
        return 1;
    }

    framebuffer_->clear(RasterForge::Color{8, 8, 12, 255});
    if (!RasterForge::drawLine(*framebuffer_, 2, 2, 29, 20, RasterForge::Color{220, 220, 80, 255})) {
        std::fprintf(stderr, "drawLine wrote no pixels\n");
        return 1;
    }

    const std::uint8_t column_[] = {1, 2, 3, 4, 5, 6, 7, 8};
    RasterForge::TextureColumnView view_;
    view_.height = 8;
    view_.indices = column_;

    RasterForge::ColorTable colors_{};
    for (int i_ = 0; i_ < RasterForge::kIndexedPaletteSize; ++i_) {
        colors_[static_cast<std::size_t>(i_)] = RasterForge::Color{
            static_cast<std::uint8_t>(i_ * 8), 40, 180, 255};
    }

    const int written_ = RasterForge::drawTextureColumn(
        *framebuffer_, 16, 2, 22, view_, 0.0, 0.5, colors_, RasterForge::Color{255, 0, 255, 255});
    if (written_ <= 0) {
        std::fprintf(stderr, "drawTextureColumn wrote no pixels\n");
        return 1;
    }

    std::printf("RasterForge %s hash %016llx\n", RasterForge::kVersionString,
                static_cast<unsigned long long>(RasterForge::hashVisible(*framebuffer_)));
    return 0;
}
