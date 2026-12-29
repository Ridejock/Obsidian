// Obsidian tests
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#include "Test.h"

#include <Obsidian/Platform.h>

#include <RasterForge/Framebuffer.h>
#include <RasterForge/TestPattern.h>

#include <cstdint>
#include <cstdlib>
#include <vector>

namespace {

void forceDummySoftware()
{
#ifdef _WIN32
    _putenv_s("SDL_VIDEODRIVER", "dummy");
    _putenv_s("SDL_RENDER_DRIVER", "software");
#else
    setenv("SDL_VIDEODRIVER", "dummy", 1);
    setenv("SDL_RENDER_DRIVER", "software", 1);
#endif
}

} // namespace

TEST(PresentPatternAndResize)
{
    forceDummySoftware();
    Obsidian::Platform platform_;

    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40, 72);
    CHECK(framebuffer_.has_value());
    RasterForge::renderTestPattern(*framebuffer_);

    Obsidian::WindowConfig config_;
    config_.width = 320;
    config_.height = 200;
    config_.highPixelDensity = true;
    Obsidian::Window window_(config_);

    window_.present(*framebuffer_);
    CHECK(window_.pixelWidth() > 0);
    CHECK(window_.pixelHeight() > 0);

    std::vector<std::uint8_t> pixels_;
    int width_ = 0;
    int height_ = 0;
    CHECK(window_.readOutputRgba(pixels_, width_, height_));
    CHECK(width_ > 0);
    CHECK(height_ > 0);
    CHECK_EQ(pixels_.size(), static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4u);

    window_.setSize(400, 180);
    window_.pollEvents();
    window_.present(*framebuffer_);
    CHECK(window_.readOutputRgba(pixels_, width_, height_));
    CHECK(width_ > 0);
    CHECK(height_ > 0);

    window_.minimize();
    window_.present(*framebuffer_);
}

TEST(HeadlessDoesNotNeedWindow)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(8, 8);
    CHECK(framebuffer_.has_value());
    RasterForge::renderTestPattern(*framebuffer_);
    CHECK(framebuffer_->pixel(0, 0).a == 255);
}
