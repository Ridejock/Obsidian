// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "MapViewerSession.h"

#include <Obsidian/Platform.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/ImageWriter.h>

#include <cstdio>
#include <exception>
#include <limits>
#include <string>

namespace {

void printUsage(std::FILE* out)
{
    std::fprintf(out, "Obsidian map viewer\n");
    std::fprintf(out, "Usage: obsidian-mapview [--wad] <file.wad> [more.wad ...]\n");
    std::fprintf(out, "                       [--map NAME] [--index N] [--width N] [--height N]\n");
    std::fprintf(out, "                       [--headless] [--output path.ppm] [--frames N]\n");
    std::fprintf(out, "Controls: Left/Right or [/] cycle maps, Up/Down and WASD pan, drag to pan,\n");
    std::fprintf(out, "          wheel/+/- zoom toward the cursor, F fit, R/Home reset, Escape quit.\n");
}

} // namespace

int main(int argc, char** argv)
{
    Obsidian::MapViewerConfig config_;
    std::string error_;
    if (!Obsidian::parseMapViewerArgs(argc, argv, config_, error_)) {
        if (error_ == "help") {
            printUsage(stdout);
            return 0;
        }
        std::fprintf(stderr, "%s\n", error_.c_str());
        printUsage(stderr);
        return 1;
    }

    try {
        Obsidian::MapViewerSession session_;
        if (!session_.load(config_, error_)) {
            std::fprintf(stderr, "%s\n", error_.c_str());
            return 1;
        }
        session_.writeDiagnostics();

        auto framebuffer_ = RasterForge::Framebuffer::tryCreate(config_.framebufferWidth,
                                                                config_.framebufferHeight);
        if (!framebuffer_) {
            std::fprintf(stderr, "invalid framebuffer dimensions\n");
            return 1;
        }

        if (config_.headless) {
            session_.draw(*framebuffer_);
            const std::string path_ = config_.outputPath.empty() ? std::string("obsidian-mapview.ppm")
                                                                 : config_.outputPath;
            if (!RasterForge::writePpm(*framebuffer_, path_)) {
                std::fprintf(stderr, "failed to write %s\n", path_.c_str());
                return 1;
            }
            std::printf("%s\n", session_.statusLine().c_str());
            std::printf("wrote %s\n", path_.c_str());
            return 0;
        }

        Obsidian::Platform platform_;
        Obsidian::WindowConfig windowConfig_;
        windowConfig_.title = "Obsidian map viewer";
        windowConfig_.width = config_.framebufferWidth * 2;
        windowConfig_.height = config_.framebufferHeight * 2;
        Obsidian::Window window_(windowConfig_);

        bool dirty_ = true;
        bool dragging_ = false;
        int lastX_ = 0;
        int lastY_ = 0;
        std::uint64_t ticks_ = 0;
        const std::uint64_t frameLimit_ =
            config_.frames > 0 ? static_cast<std::uint64_t>(config_.frames) : 0;
        while (!window_.shouldClose()) {
            if (window_.isMinimized()) {
                window_.waitEvents(50);
            } else if (!dirty_) {
                window_.waitEvents(50);
            } else {
                window_.pollEvents();
            }

            if (window_.takeRedrawRequest()) {
                dirty_ = true;
            }

            for (const Obsidian::KeyEvent& event_ : window_.takeKeyEvents()) {
                if (!event_.pressed) {
                    continue;
                }
                dirty_ = true;
                switch (event_.key) {
                case Obsidian::Key::Left:
                case Obsidian::Key::LeftBracket:
                case Obsidian::Key::PageUp:
                    session_.handle(Obsidian::MapViewerKey::PrevMap);
                    break;
                case Obsidian::Key::Right:
                case Obsidian::Key::RightBracket:
                case Obsidian::Key::PageDown:
                    session_.handle(Obsidian::MapViewerKey::NextMap);
                    break;
                case Obsidian::Key::A:
                    session_.handle(Obsidian::MapViewerKey::PanLeft);
                    break;
                case Obsidian::Key::D:
                    session_.handle(Obsidian::MapViewerKey::PanRight);
                    break;
                case Obsidian::Key::W:
                    session_.handle(Obsidian::MapViewerKey::PanUp);
                    break;
                case Obsidian::Key::S:
                    session_.handle(Obsidian::MapViewerKey::PanDown);
                    break;
                case Obsidian::Key::Up:
                    session_.handle(Obsidian::MapViewerKey::PanUp);
                    break;
                case Obsidian::Key::Down:
                    session_.handle(Obsidian::MapViewerKey::PanDown);
                    break;
                case Obsidian::Key::Equals:
                case Obsidian::Key::Plus:
                    session_.handle(Obsidian::MapViewerKey::ZoomIn);
                    break;
                case Obsidian::Key::Minus:
                    session_.handle(Obsidian::MapViewerKey::ZoomOut);
                    break;
                case Obsidian::Key::F:
                    session_.handle(Obsidian::MapViewerKey::Fit);
                    break;
                case Obsidian::Key::R:
                case Obsidian::Key::Home:
                    session_.handle(Obsidian::MapViewerKey::Reset);
                    break;
                default:
                    break;
                }
            }

            for (const Obsidian::PointerEvent& event_ : window_.takePointerEvents()) {
                int fbX_ = event_.x;
                int fbY_ = event_.y;
                (void)window_.mapToFramebuffer(event_.x, event_.y, fbX_, fbY_);
                dirty_ = true;
                if (event_.kind == Obsidian::PointerKind::ButtonDown && event_.button == 1) {
                    dragging_ = true;
                    lastX_ = fbX_;
                    lastY_ = fbY_;
                } else if (event_.kind == Obsidian::PointerKind::ButtonUp && event_.button == 1) {
                    dragging_ = false;
                } else if (event_.kind == Obsidian::PointerKind::Motion && dragging_) {
                    session_.panPixels(static_cast<double>(fbX_ - lastX_),
                                       static_cast<double>(fbY_ - lastY_));
                    lastX_ = fbX_;
                    lastY_ = fbY_;
                } else if (event_.kind == Obsidian::PointerKind::Wheel && event_.wheelY != 0.0f) {
                    const double factor_ = event_.wheelY > 0.0f ? 1.25 : 0.8;
                    session_.zoomAt(static_cast<double>(fbX_), static_cast<double>(fbY_), factor_);
                }
            }

            if (!window_.isMinimized() && dirty_) {
                session_.draw(*framebuffer_);
                window_.present(*framebuffer_);
                dirty_ = false;
            }

            if (ticks_ < std::numeric_limits<std::uint64_t>::max()) {
                ++ticks_;
            }
            if (frameLimit_ > 0 && ticks_ >= frameLimit_) {
                break;
            }
        }

        if (!config_.outputPath.empty()) {
            session_.draw(*framebuffer_);
            if (!RasterForge::writePpm(*framebuffer_, config_.outputPath)) {
                std::fprintf(stderr, "failed to write %s\n", config_.outputPath.c_str());
                return 1;
            }
        }
        return 0;
    } catch (const std::exception& ex_) {
        std::fprintf(stderr, "error: %s\n", ex_.what());
        return 1;
    }
}
