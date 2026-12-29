// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <Obsidian/Platform.h>

#include <RasterForge/Framebuffer.h>

#include <cmath>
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

struct Rgba {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

constexpr Rgba kRed{255, 0, 0, 255};
constexpr Rgba kGreen{0, 255, 0, 255};
constexpr Rgba kBlue{0, 0, 255, 255};
constexpr Rgba kYellow{255, 255, 0, 255};
constexpr Rgba kBlack{0, 0, 0, 255};
constexpr Rgba kPad{255, 0, 255, 255};

Rgba pixelAt(const std::vector<std::uint8_t>& pixels, int width, int x, int y)
{
    const std::size_t i_ =
        (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) *
        4u;
    return Rgba{pixels[i_], pixels[i_ + 1], pixels[i_ + 2], pixels[i_ + 3]};
}

bool same(Rgba a, Rgba b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

struct DestRect {
    float x;
    float y;
    float w;
    float h;
};

// Matches SDL3 UpdateLogicalPresentation for LETTERBOX.
DestRect letterboxRect(int outputW, int outputH, int logicalW, int logicalH)
{
    const float outputW_ = static_cast<float>(outputW);
    const float outputH_ = static_cast<float>(outputH);
    const float logicalW_ = static_cast<float>(logicalW);
    const float logicalH_ = static_cast<float>(logicalH);
    const float wantAspect_ = logicalW_ / logicalH_;
    const float realAspect_ = outputW_ / outputH_;
    DestRect rect_{0.0f, 0.0f, outputW_, outputH_};
    if (std::fabs(wantAspect_ - realAspect_) < 0.0001f) {
        return rect_;
    }
    if (wantAspect_ > realAspect_) {
        const float scale_ = outputW_ / logicalW_;
        rect_.x = 0.0f;
        rect_.w = outputW_;
        rect_.h = std::floor(logicalH_ * scale_);
        rect_.y = (outputH_ - rect_.h) / 2.0f;
    } else {
        const float scale_ = outputH_ / logicalH_;
        rect_.y = 0.0f;
        rect_.h = outputH_;
        rect_.w = std::floor(logicalW_ * scale_);
        rect_.x = (outputW_ - rect_.w) / 2.0f;
    }
    return rect_;
}

RasterForge::Framebuffer makeQuadrants()
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(4, 4, 6);
    framebuffer_->fillRaw(RasterForge::Color{kPad.r, kPad.g, kPad.b, kPad.a});
    for (int y_ = 0; y_ < 4; ++y_) {
        for (int x_ = 0; x_ < 4; ++x_) {
            const Rgba color_ = (y_ < 2) ? ((x_ < 2) ? kRed : kGreen) : ((x_ < 2) ? kBlue : kYellow);
            framebuffer_->setPixel(x_, y_, RasterForge::Color{color_.r, color_.g, color_.b, color_.a});
        }
    }
    return std::move(*framebuffer_);
}

void checkPresented(Obsidian::Window& window, const RasterForge::Framebuffer& framebuffer)
{
    // Read the backbuffer after drawing and before present.
    CHECK(window.draw(framebuffer));
    std::vector<std::uint8_t> pixels_;
    int width_ = 0;
    int height_ = 0;
    CHECK(window.readOutputRgba(pixels_, width_, height_));
    CHECK(width_ > 0);
    CHECK(height_ > 0);
    CHECK_EQ(pixels_.size(),
             static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4u);

    const DestRect dest_ = letterboxRect(width_, height_, framebuffer.width(), framebuffer.height());
    const int destX_ = static_cast<int>(dest_.x);
    const int destY_ = static_cast<int>(dest_.y);
    const int destW_ = static_cast<int>(dest_.w);
    const int destH_ = static_cast<int>(dest_.h);
    CHECK(destW_ > 0);
    CHECK(destH_ > 0);

    bool sawPad_ = false;
    bool sawContent_ = false;
    for (int y_ = 0; y_ < height_; ++y_) {
        for (int x_ = 0; x_ < width_; ++x_) {
            const Rgba got_ = pixelAt(pixels_, width_, x_, y_);
            if (same(got_, kPad)) {
                sawPad_ = true;
            }
            const bool inDest_ =
                x_ >= destX_ && y_ >= destY_ && x_ < destX_ + destW_ && y_ < destY_ + destH_;
            if (!inDest_) {
                CHECK(same(got_, kBlack));
                continue;
            }
            // Nearest-neighbour: source index is the output offset scaled by
            // logical size / destination size, truncated toward zero.
            const int srcX_ = (x_ - destX_) * framebuffer.width() / destW_;
            const int srcY_ = (y_ - destY_) * framebuffer.height() / destH_;
            const RasterForge::Color src_ = framebuffer.pixel(srcX_, srcY_);
            CHECK(same(got_, Rgba{src_.r, src_.g, src_.b, src_.a}));
            sawContent_ = true;
        }
    }
    CHECK(sawContent_);
    CHECK(!sawPad_);
    window.swap();
}

} // namespace

TEST(PresentExactColorsLetterboxAndPitch)
{
    forceDummySoftware();
    Obsidian::Platform platform_;
    RasterForge::Framebuffer framebuffer_ = makeQuadrants();

    Obsidian::WindowConfig config_;
    config_.width = 8;
    config_.height = 8;
    config_.highPixelDensity = false;
    Obsidian::Window window_(config_);

    // Integer scale when the output size is a multiple of the framebuffer.
    checkPresented(window_, framebuffer_);

    // Pillarbox: wider than the framebuffer aspect.
    window_.setSize(16, 8);
    window_.pollEvents();
    checkPresented(window_, framebuffer_);

    // Letterbox: taller than the framebuffer aspect.
    window_.setSize(8, 16);
    window_.pollEvents();
    checkPresented(window_, framebuffer_);

    // Non-integer scales, including after resize.
    window_.setSize(10, 10);
    window_.pollEvents();
    checkPresented(window_, framebuffer_);

    window_.setSize(13, 7);
    window_.pollEvents();
    checkPresented(window_, framebuffer_);
}

TEST(WaitEventsReturnsPromptly)
{
    forceDummySoftware();
    Obsidian::Platform platform_;
    Obsidian::WindowConfig config_;
    config_.width = 64;
    config_.height = 48;
    Obsidian::Window window_(config_);
    window_.waitEvents(16);
    CHECK(!window_.shouldClose());
}

TEST(HeadlessDoesNotNeedWindow)
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(8, 8);
    CHECK(framebuffer_.has_value());
    CHECK(framebuffer_->pixel(0, 0).a == 255);
}
