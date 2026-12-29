// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Framebuffer.h>

#include <limits>
#include <new>

namespace RasterForge {
namespace {

[[nodiscard]] bool mulWouldOverflow(std::size_t a, std::size_t b)
{
    return b != 0 && a > (std::numeric_limits<std::size_t>::max() / b);
}

void writePixel(std::uint8_t* dest, Color color)
{
    dest[0] = color.r;
    dest[1] = color.g;
    dest[2] = color.b;
    dest[3] = color.a;
}

} // namespace

Framebuffer::Framebuffer(int width, int height, int pitchPixels, std::size_t byteCount,
                         std::unique_ptr<std::uint8_t[]> pixels)
    : m_width(width)
    , m_height(height)
    , m_pitchPixels(pitchPixels)
    , m_byteCount(byteCount)
    , m_pixels(std::move(pixels))
{
}

Framebuffer::Framebuffer(Framebuffer&& other) noexcept
    : m_width(other.m_width)
    , m_height(other.m_height)
    , m_pitchPixels(other.m_pitchPixels)
    , m_byteCount(other.m_byteCount)
    , m_pixels(std::move(other.m_pixels))
{
    other.resetEmpty();
}

Framebuffer& Framebuffer::operator=(Framebuffer&& other) noexcept
{
    if (this != &other) {
        m_width = other.m_width;
        m_height = other.m_height;
        m_pitchPixels = other.m_pitchPixels;
        m_byteCount = other.m_byteCount;
        m_pixels = std::move(other.m_pixels);
        other.resetEmpty();
    }
    return *this;
}

void Framebuffer::resetEmpty() noexcept
{
    m_width = 0;
    m_height = 0;
    m_pitchPixels = 0;
    m_byteCount = 0;
    m_pixels.reset();
}

std::optional<Framebuffer> Framebuffer::tryCreate(int width, int height, int pitchPixels)
{
    if (width <= 0 || height <= 0) {
        return std::nullopt;
    }
    if (pitchPixels == 0) {
        pitchPixels = width;
    }
    if (pitchPixels < width) {
        return std::nullopt;
    }

    const auto width_ = static_cast<std::size_t>(width);
    const auto height_ = static_cast<std::size_t>(height);
    const auto pitch_ = static_cast<std::size_t>(pitchPixels);
    (void)width_;

    if (mulWouldOverflow(pitch_, height_)) {
        return std::nullopt;
    }
    const std::size_t pixelCount_ = pitch_ * height_;
    if (mulWouldOverflow(pixelCount_, static_cast<std::size_t>(kBytesPerPixel))) {
        return std::nullopt;
    }
    const std::size_t byteCount_ = pixelCount_ * static_cast<std::size_t>(kBytesPerPixel);
    // Keep allocations inside a range that operator new and ASan can reject
    // cleanly. 1 GiB still covers 16384x16384 RGBA.
    constexpr std::size_t kMaxFramebufferBytes = 1ull << 30;
    if (byteCount_ > kMaxFramebufferBytes) {
        return std::nullopt;
    }

    std::unique_ptr<std::uint8_t[]> pixels_;
    try {
        pixels_ = std::make_unique<std::uint8_t[]>(byteCount_);
    } catch (const std::bad_alloc&) {
        return std::nullopt;
    }

    Framebuffer framebuffer_(width, height, pitchPixels, byteCount_, std::move(pixels_));
    framebuffer_.clear(Color{0, 0, 0, 255});
    return framebuffer_;
}

void Framebuffer::clear(Color color)
{
    for (int y_ = 0; y_ < m_height; ++y_) {
        for (int x_ = 0; x_ < m_width; ++x_) {
            setPixel(x_, y_, color);
        }
    }
}

void Framebuffer::fillRaw(Color color)
{
    for (std::size_t i_ = 0; i_ < m_byteCount; i_ += static_cast<std::size_t>(kBytesPerPixel)) {
        writePixel(m_pixels.get() + i_, color);
    }
}

void Framebuffer::setPixel(int x, int y, Color color)
{
    if (x < 0 || y < 0 || x >= m_width || y >= m_height) {
        return;
    }
    const std::size_t index_ =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(m_pitchPixels) +
         static_cast<std::size_t>(x)) *
        static_cast<std::size_t>(kBytesPerPixel);
    writePixel(m_pixels.get() + index_, color);
}

Color Framebuffer::pixel(int x, int y) const
{
    if (x < 0 || y < 0 || x >= m_width || y >= m_height) {
        return Color{0, 0, 0, 0};
    }
    const std::size_t index_ =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(m_pitchPixels) +
         static_cast<std::size_t>(x)) *
        static_cast<std::size_t>(kBytesPerPixel);
    const std::uint8_t* src_ = m_pixels.get() + index_;
    return Color{src_[0], src_[1], src_[2], src_[3]};
}

} // namespace RasterForge
