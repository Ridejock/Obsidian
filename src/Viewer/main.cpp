// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "ViewerSession.h"

#include <Obsidian/Platform.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/ImageWriter.h>

#include <cstdio>
#include <exception>
#include <limits>
#include <string>

#ifndef OBSIDIAN_VERSION
#error "OBSIDIAN_VERSION must be set from the CMake project version"
#endif

namespace {

void printUsage()
{
    std::puts("Obsidian WAD graphics viewer");
    std::puts("Usage: obsidian-wadview [--wad] <file.wad> [more.wad ...]");
    std::puts("                       [--category palette|flat|patch|texture] [--index N]");
    std::puts("                       [--headless] [--output path.ppm] [--frames N]");
    std::puts("                       [--version] [--help]");
    std::puts("Controls: Left/Right browse, Up/Down category, P/Shift+P palette,");
    std::puts("          L/Shift+L lighting, +/- zoom, T checkerboard, Escape quit.");
}

Obsidian::ViewerKey mapKey(Obsidian::Key key)
{
    switch (key) {
    case Obsidian::Key::Left:
        return Obsidian::ViewerKey::Left;
    case Obsidian::Key::Right:
        return Obsidian::ViewerKey::Right;
    case Obsidian::Key::Up:
        return Obsidian::ViewerKey::Up;
    case Obsidian::Key::Down:
        return Obsidian::ViewerKey::Down;
    case Obsidian::Key::P:
        return Obsidian::ViewerKey::PaletteNext;
    case Obsidian::Key::L:
        return Obsidian::ViewerKey::LightNext;
    case Obsidian::Key::Equals:
    case Obsidian::Key::Plus:
        return Obsidian::ViewerKey::ZoomIn;
    case Obsidian::Key::Minus:
        return Obsidian::ViewerKey::ZoomOut;
    case Obsidian::Key::T:
        return Obsidian::ViewerKey::ToggleChecker;
    default:
        return Obsidian::ViewerKey::Right;
    }
}

[[nodiscard]] bool wantsVersion(int argc, char** argv)
{
    for (int i_ = 1; i_ < argc; ++i_) {
        if (argv[i_] != nullptr && std::string(argv[i_]) == "--version") {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char** argv)
{
    if (wantsVersion(argc, argv)) {
        std::printf("obsidian-wadview %s\n", OBSIDIAN_VERSION);
        return 0;
    }

    Obsidian::ViewerConfig config_;
    std::string error_;
    if (!Obsidian::parseViewerArgs(argc, argv, config_, error_)) {
        if (error_ == "help") {
            printUsage();
            return 0;
        }
        std::fprintf(stderr, "%s\n", error_.c_str());
        printUsage();
        return 1;
    }

    try {
        Obsidian::ViewerSession session_;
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
            const std::string path_ =
                config_.outputPath.empty() ? std::string("obsidian-wadview.ppm") : config_.outputPath;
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
        windowConfig_.title = "Obsidian WAD viewer";
        windowConfig_.width = config_.framebufferWidth * 2;
        windowConfig_.height = config_.framebufferHeight * 2;
        Obsidian::Window window_(windowConfig_);

        std::uint64_t ticks_ = 0;
        const std::uint64_t frameLimit_ =
            config_.frames > 0 ? static_cast<std::uint64_t>(config_.frames) : 0;
        while (!window_.shouldClose()) {
            if (window_.isMinimized()) {
                window_.waitEvents(16);
            } else {
                window_.pollEvents();
                for (const Obsidian::KeyEvent& event_ : window_.takeKeyEvents()) {
                    if (!event_.pressed) {
                        continue;
                    }
                    if (event_.key == Obsidian::Key::P && event_.shift) {
                        session_.handle(Obsidian::ViewerKey::PalettePrev);
                    } else if (event_.key == Obsidian::Key::L && event_.shift) {
                        session_.handle(Obsidian::ViewerKey::LightPrev);
                    } else if (event_.key == Obsidian::Key::Left || event_.key == Obsidian::Key::Right ||
                               event_.key == Obsidian::Key::Up || event_.key == Obsidian::Key::Down ||
                               event_.key == Obsidian::Key::P || event_.key == Obsidian::Key::L ||
                               event_.key == Obsidian::Key::Equals || event_.key == Obsidian::Key::Plus ||
                               event_.key == Obsidian::Key::Minus || event_.key == Obsidian::Key::T) {
                        session_.handle(mapKey(event_.key));
                    }
                }
                session_.draw(*framebuffer_);
                window_.present(*framebuffer_);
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
