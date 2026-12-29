// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Graphics/Texture.h>

#include <cstddef>
#include <utility>

namespace Graphics {

std::optional<std::uint8_t> WallTexture::pixel(int x, int y) const
{
    if (!covered(x, y)) {
        return std::nullopt;
    }
    const std::size_t offset_ =
        static_cast<std::size_t>(x) * static_cast<std::size_t>(m_height) + static_cast<std::size_t>(y);
    return m_pixels[offset_];
}

bool WallTexture::covered(int x, int y) const
{
    if (x < 0 || y < 0 || x >= m_width || y >= m_height) {
        return false;
    }
    const std::size_t offset_ =
        static_cast<std::size_t>(x) * static_cast<std::size_t>(m_height) + static_cast<std::size_t>(y);
    return m_coverage[offset_] != 0;
}

WallTexture WallTexture::create(std::string name, int width, int height)
{
    WallTexture texture_;
    texture_.m_name = std::move(name);
    texture_.m_width = width;
    texture_.m_height = height;
    if (width > 0 && height > 0) {
        const std::size_t count_ =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
        texture_.m_pixels.assign(count_, 0);
        texture_.m_coverage.assign(count_, 0);
    }
    return texture_;
}

void WallTexture::setCoveredPixel(int x, int y, std::uint8_t index)
{
    if (x < 0 || y < 0 || x >= m_width || y >= m_height) {
        return;
    }
    const std::size_t offset_ =
        static_cast<std::size_t>(x) * static_cast<std::size_t>(m_height) + static_cast<std::size_t>(y);
    m_pixels[offset_] = index;
    m_coverage[offset_] = 1;
}

void WallTexture::addDiagnostic(std::string reason)
{
    m_diagnostics.push_back(std::move(reason));
}

void WallTexture::rasterizeRowMajor(std::vector<std::uint8_t>& indices,
                                    std::vector<std::uint8_t>& coverage) const
{
    const std::size_t count_ =
        static_cast<std::size_t>(m_width) * static_cast<std::size_t>(m_height);
    indices.assign(count_, 0);
    coverage.assign(count_, 0);
    for (int y_ = 0; y_ < m_height; ++y_) {
        for (int x_ = 0; x_ < m_width; ++x_) {
            const std::size_t src_ = static_cast<std::size_t>(x_) * static_cast<std::size_t>(m_height) +
                                     static_cast<std::size_t>(y_);
            const std::size_t dst_ = static_cast<std::size_t>(y_) * static_cast<std::size_t>(m_width) +
                                     static_cast<std::size_t>(x_);
            indices[dst_] = m_pixels[src_];
            coverage[dst_] = m_coverage[src_];
        }
    }
}

} // namespace Graphics
