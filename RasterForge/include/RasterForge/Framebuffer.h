// RasterForge — CPU rasterization library for Obsidian
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#pragma once

#include <RasterForge/PixelFormat.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace RasterForge {

// CPU colour buffer. Pitch is measured in pixels and may be wider than width.
// Padding pixels are allocated but are not part of the visible image.
class Framebuffer {
public:
    // Returns nullopt for non-positive sizes, pitch < width, or overflow.
    [[nodiscard]] static std::optional<Framebuffer> tryCreate(int width, int height,
                                                              int pitchPixels = 0);

    Framebuffer(Framebuffer&&) noexcept = default;
    Framebuffer& operator=(Framebuffer&&) noexcept = default;
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;
    ~Framebuffer() = default;

    [[nodiscard]] int width() const { return m_width; }
    [[nodiscard]] int height() const { return m_height; }
    [[nodiscard]] int pitchPixels() const { return m_pitchPixels; }
    [[nodiscard]] int pitchBytes() const { return m_pitchPixels * kBytesPerPixel; }
    [[nodiscard]] PixelFormat format() const { return PixelFormat::Rgba8888; }

    [[nodiscard]] std::uint8_t* pixels() { return m_pixels.get(); }
    [[nodiscard]] const std::uint8_t* pixels() const { return m_pixels.get(); }
    [[nodiscard]] std::size_t byteCount() const { return m_byteCount; }

    void clear(Color color);
    void setPixel(int x, int y, Color color);
    [[nodiscard]] Color pixel(int x, int y) const;

    // Fill every allocated pixel, including pitch padding, with a sentinel.
    void fillRaw(Color color);

private:
    Framebuffer(int width, int height, int pitchPixels, std::size_t byteCount,
                std::unique_ptr<std::uint8_t[]> pixels);

    int m_width = 0;
    int m_height = 0;
    int m_pitchPixels = 0;
    std::size_t m_byteCount = 0;
    std::unique_ptr<std::uint8_t[]> m_pixels;
};

} // namespace RasterForge
