// Obsidian — software-rendered 2.5D game engine
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#pragma once

#include <RasterForge/Framebuffer.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Obsidian {

// Owns video lifetime. Constructed only for windowed presentation.
// Headless mode never creates a Platform and never initialises a video driver.
class Platform {
public:
    Platform();
    ~Platform();
    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;
    Platform(Platform&&) noexcept;
    Platform& operator=(Platform&&) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

struct WindowConfig {
    std::string title = "Obsidian";
    int width = 960;
    int height = 600;
    bool resizable = true;
    bool highPixelDensity = true;
};

// Window + streaming texture presenter. Public API has no third-party types.
class Window {
public:
    explicit Window(const WindowConfig& config);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) noexcept;
    Window& operator=(Window&&) noexcept;

    void pollEvents();
    [[nodiscard]] bool shouldClose() const;
    [[nodiscard]] bool isMinimized() const;
    [[nodiscard]] int windowWidth() const;
    [[nodiscard]] int windowHeight() const;
    [[nodiscard]] int pixelWidth() const;
    [[nodiscard]] int pixelHeight() const;

    void setSize(int width, int height);
    // Best-effort. Some platforms cannot minimize.
    void minimize();

    // Nearest-neighbour letterboxed present of the CPU framebuffer.
    // No-op when the window is minimized or the output size is zero.
    void present(const RasterForge::Framebuffer& framebuffer);

    // Reads the last presented output as tightly packed RGBA8888 bytes.
    [[nodiscard]] bool readOutputRgba(std::vector<std::uint8_t>& out, int& width, int& height);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Obsidian
