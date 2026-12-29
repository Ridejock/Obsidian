// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#include <RasterForge/TestPattern.h>

namespace RasterForge {
namespace {

constexpr Color kBars[8] = {
    Color{255, 255, 255, 255},
    Color{255, 255, 0, 255},
    Color{0, 255, 255, 255},
    Color{0, 255, 0, 255},
    Color{255, 0, 255, 255},
    Color{255, 0, 0, 255},
    Color{0, 0, 255, 255},
    Color{16, 16, 16, 255},
};

constexpr int kCheckerShift = 3; // 8x8 tiles

} // namespace

void renderTestPattern(Framebuffer& framebuffer)
{
    const int width_ = framebuffer.width();
    const int height_ = framebuffer.height();

    for (int y_ = 0; y_ < height_; ++y_) {
        for (int x_ = 0; x_ < width_; ++x_) {
            const int bar_ = (x_ * 8) / width_;
            Color color_ = kBars[bar_];

            if (y_ >= height_ / 2) {
                const int tile_ = (x_ >> kCheckerShift) + (y_ >> kCheckerShift);
                if ((tile_ & 1) != 0) {
                    color_.r = static_cast<std::uint8_t>(static_cast<unsigned>(color_.r) / 2u);
                    color_.g = static_cast<std::uint8_t>(static_cast<unsigned>(color_.g) / 2u);
                    color_.b = static_cast<std::uint8_t>(static_cast<unsigned>(color_.b) / 2u);
                }
            }

            if (x_ == 0 || y_ == 0 || x_ == width_ - 1 || y_ == height_ - 1) {
                color_ = Color{255, 255, 255, 255};
            }
            if (x_ == width_ / 2 || y_ == height_ / 2) {
                color_ = Color{255, 220, 0, 255};
            }

            framebuffer.setPixel(x_, y_, color_);
        }
    }
}

} // namespace RasterForge
