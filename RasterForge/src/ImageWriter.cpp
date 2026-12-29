// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#include <RasterForge/ImageWriter.h>

#include <fstream>
#include <vector>

namespace RasterForge {

bool writePpm(const Framebuffer& framebuffer, const std::string& path)
{
    std::ofstream out_(path, std::ios::binary);
    if (!out_) {
        return false;
    }

    out_ << "P6\n" << framebuffer.width() << " " << framebuffer.height() << "\n255\n";
    std::vector<char> row_(static_cast<std::size_t>(framebuffer.width()) * 3u);
    for (int y_ = 0; y_ < framebuffer.height(); ++y_) {
        for (int x_ = 0; x_ < framebuffer.width(); ++x_) {
            const Color color_ = framebuffer.pixel(x_, y_);
            const std::size_t i_ = static_cast<std::size_t>(x_) * 3u;
            row_[i_] = static_cast<char>(color_.r);
            row_[i_ + 1] = static_cast<char>(color_.g);
            row_[i_ + 2] = static_cast<char>(color_.b);
        }
        out_.write(row_.data(), static_cast<std::streamsize>(row_.size()));
    }
    return static_cast<bool>(out_);
}

} // namespace RasterForge
