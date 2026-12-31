// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <RasterForge/Framebuffer.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Obsidian {

// Owns video lifetime. Constructed only for windowed presentation.
// Headless mode never creates a Platform and never initialises a video driver.
// Non-movable: video lifetime is process-wide and must stay paired.
class Platform {
public:
    Platform();
    ~Platform();
    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;
    Platform(Platform&&) = delete;
    Platform& operator=(Platform&&) = delete;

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

enum class Key {
    Unknown,
    Left,
    Right,
    Up,
    Down,
    P,
    L,
    T,
    Minus,
    Equals,
    Plus,
    W,
    A,
    S,
    D,
    R,
    F,
    Home,
    PageUp,
    PageDown,
    LeftBracket,
    RightBracket,
    Tab,
    B,
    Comma,
    Period,
    I,
    G,
    M,
    E,
    LeftShift,
    RightShift,
    LeftCtrl,
    RightCtrl,
    H,
    J,
    Q,
    Digit1,
    Digit2,
    Digit3,
    Digit4,
    Digit5,
    Digit6,
    Digit7,
    Digit8,
    Digit9,
};

enum class PointerKind {
    Motion,
    ButtonDown,
    ButtonUp,
    Wheel,
};

struct PointerEvent {
    PointerKind kind = PointerKind::Motion;
    int x = 0;
    int y = 0;
    int button = 0;
    float wheelY = 0.0f;
    float xrel = 0.0f;
    float yrel = 0.0f;
};

struct KeyEvent {
    Key key = Key::Unknown;
    bool pressed = false;
    bool shift = false;
};

// Window + streaming texture presenter. Public API has no third-party types.
class Window {
public:
    explicit Window(const WindowConfig& config);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    void pollEvents();
    // Block up to timeoutMs for an event, then drain the queue. Used while minimized.
    void waitEvents(int timeoutMs);
    // Key-down and key-up events collected since the last call. Escape still
    // requests close and is not reported here.
    [[nodiscard]] std::vector<KeyEvent> takeKeyEvents();
    [[nodiscard]] std::vector<PointerEvent> takePointerEvents();
    // True when the window was resized, exposed, or restored since the last call.
    [[nodiscard]] bool takeRedrawRequest();
    // True when the window lost keyboard focus since the last call.
    [[nodiscard]] bool takeFocusLost();
    // True when the window lost or regained keyboard focus since the last call.
    [[nodiscard]] bool takeFocusChanged();
    // Convert window coordinates to the last presented framebuffer. Returns
    // false when the point falls in the letterbox.
    [[nodiscard]] bool mapToFramebuffer(int windowX, int windowY, int& framebufferX,
                                        int& framebufferY) const;
    [[nodiscard]] bool shouldClose() const;
    [[nodiscard]] bool isMinimized() const;
    [[nodiscard]] int windowWidth() const;
    [[nodiscard]] int windowHeight() const;
    [[nodiscard]] int pixelWidth() const;
    [[nodiscard]] int pixelHeight() const;

    void setRelativeMouseMode(bool enabled);
    [[nodiscard]] bool relativeMouseMode() const;

    void setSize(int width, int height);
    // Best-effort. Some platforms cannot minimize.
    void minimize();
    void restore();

    // Upload and draw the framebuffer. Does not present. No-op when minimized
    // or the output size is zero. Returns true if a frame was drawn.
    bool draw(const RasterForge::Framebuffer& framebuffer);

    // Present the last drawn frame. Call after draw and after any readback.
    void swap();

    // Draw then present. Readback must happen after draw and before swap.
    void present(const RasterForge::Framebuffer& framebuffer);

    // SDL renderer name, video driver, and a best-effort GPU adapter string.
    // Empty when the backend does not report a value.
    [[nodiscard]] std::string rendererName() const;
    [[nodiscard]] std::string videoDriver() const;
    [[nodiscard]] std::string gpuName() const;

    struct PresentTiming {
        double uploadMs = 0.0;
        double compositeMs = 0.0;
        double presentMs = 0.0;
        double totalMs = 0.0;
    };
    // Upload, composite, and present with separate timings. Returns false when
    // the window is minimized or the output size is zero.
    bool presentTimed(const RasterForge::Framebuffer& framebuffer, PresentTiming& timing);

    // Reads the current backbuffer as tightly packed RGBA8888 bytes.
    // Must be called after draw and before swap.
    [[nodiscard]] bool readOutputRgba(std::vector<std::uint8_t>& out, int& width, int& height);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Obsidian
