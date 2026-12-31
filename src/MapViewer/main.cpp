// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "MapViewerSession.h"

#include <Obsidian/Platform.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/ImageWriter.h>
#include <Render/Types.h>

#ifndef OBSIDIAN_VERSION
#error "OBSIDIAN_VERSION must be set from the CMake project version"
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <limits>
#include <string>
#include <vector>

namespace {

void printUsage(std::FILE* out)
{
    std::fprintf(out, "Obsidian map viewer\n");
    std::fprintf(out, "Usage: obsidian-mapview [--wad] <file.wad> [more.wad ...]\n");
    std::fprintf(out, "                       [--map NAME] [--index N] [--width N] [--height N]\n");
    std::fprintf(
        out,
        "                       [--view map|perspective|textured] [--camera X Y Z] [--yaw DEG]\n");
    std::fprintf(out, "                       [--tick N] [--sprites path] [--anims path]\n");
    std::fprintf(out, "                       [--mouse-sensitivity DEG_PER_PIXEL]\n");
    std::fprintf(out, "                       [--synthetic interactive|entities|combat|ai|arsenal] "
                      "[--use-reach N]\n");
    std::fprintf(out, "                       [--headless] [--output path.ppm] [--frames N]\n");
    std::fprintf(out,
                 "                       [--present-bench] [--warmup N] [--version] [--help]\n");
    std::fprintf(out, "Controls: WASD move, Left/Right turn, PageUp/PageDown height, Tab view,\n");
    std::fprintf(
        out, "          G player/spectator, Shift run, E use, Ctrl/mouse fire, H hitscan rays,\n");
    std::fprintf(out, "          J AI debug (sight cones, state, last known target),\n");
    std::fprintf(out, "          1-9 select weapon slot, Q cycle owned weapon,\n");
    std::fprintf(out, "          M mouse capture, mouse yaw,\n");
    std::fprintf(out, "          [/] maps, drag or Shift+arrows pan, wheel/+/- zoom, F fit,\n");
    std::fprintf(out, "          Home map reset, R camera reset, P partitions, B boxes,\n");
    std::fprintf(out, "          T traversal, comma/period step, I statistics, Escape quit.\n");
}

struct HeldKeys {
    bool forward = false;
    bool back = false;
    bool strafeLeft = false;
    bool strafeRight = false;
    bool turnLeft = false;
    bool turnRight = false;
    bool up = false;
    bool down = false;
    bool panLeft = false;
    bool panRight = false;
    bool panUp = false;
    bool panDown = false;
    bool run = false;
    bool use = false;
    bool fireLeftCtrl = false;
    bool fireRightCtrl = false;
    bool fireMouse = false;

    [[nodiscard]] bool fire() const { return fireLeftCtrl || fireRightCtrl || fireMouse; }

    [[nodiscard]] bool moving() const
    {
        return forward || back || strafeLeft || strafeRight || turnLeft || turnRight || up ||
               down || panLeft || panRight || panUp || panDown || use || fire();
    }

    void clear() { *this = HeldKeys{}; }
};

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
        std::printf("obsidian-mapview %s\n", OBSIDIAN_VERSION);
        return 0;
    }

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
            const std::string path_ = config_.outputPath.empty()
                                          ? std::string("obsidian-mapview.ppm")
                                          : config_.outputPath;
            if (!RasterForge::writePpm(*framebuffer_, path_)) {
                std::fprintf(stderr, "failed to write %s\n", path_.c_str());
                return 1;
            }
            std::printf("%s\n", session_.statusLine().c_str());
            if (session_.mode() == Obsidian::ViewerMode::Textured) {
                const Render::FrameStats& stats_ = session_.stats();
                std::printf("ss %zu segs %zu cols %zu px %zu skip %zu wall %zu plane %zu sky %zu "
                            "spans %zu over %zu masked %zu sprite %zu mover %zu sover %zu\n",
                            stats_.subsectorsVisited, stats_.segmentsConsidered,
                            stats_.columnsRasterized, stats_.pixelsWritten,
                            stats_.occludedColumnsSkipped, stats_.wallPixels, stats_.planePixels,
                            stats_.skyPixels, stats_.spanCount, stats_.overdraw,
                            stats_.maskedPixels, stats_.spritePixels, stats_.maskedOverdraw,
                            stats_.spriteOverdraw);
            }
            std::printf("wrote %s\n", path_.c_str());
            return 0;
        }

        Obsidian::Platform platform_;
        Obsidian::WindowConfig windowConfig_;
        windowConfig_.title = "Obsidian map viewer";
        windowConfig_.width = config_.framebufferWidth * 2;
        windowConfig_.height = config_.framebufferHeight * 2;
        Obsidian::Window window_(windowConfig_);
        std::printf("video %s renderer %s gpu %s\n", window_.videoDriver().c_str(),
                    window_.rendererName().c_str(), window_.gpuName().c_str());

        if (config_.presentBench) {
            const int frames_ = config_.frames > 0 ? config_.frames : 120;
            std::vector<double> cpu_;
            std::vector<double> upload_;
            std::vector<double> composite_;
            std::vector<double> present_;
            std::vector<double> total_;
            cpu_.reserve(static_cast<std::size_t>(frames_));
            for (int i_ = 0; i_ < config_.warmup + frames_; ++i_) {
                window_.pollEvents();
                const auto cpuStart_ = std::chrono::steady_clock::now();
                session_.draw(*framebuffer_);
                const double cpuMs_ = std::chrono::duration<double, std::milli>(
                                          std::chrono::steady_clock::now() - cpuStart_)
                                          .count();
                Obsidian::Window::PresentTiming timing_;
                if (!window_.presentTimed(*framebuffer_, timing_)) {
                    continue;
                }
                if (i_ < config_.warmup) {
                    continue;
                }
                cpu_.push_back(cpuMs_);
                upload_.push_back(timing_.uploadMs);
                composite_.push_back(timing_.compositeMs);
                present_.push_back(timing_.presentMs);
                total_.push_back(cpuMs_ + timing_.totalMs);
            }
            auto median_ = [](std::vector<double> values) {
                if (values.empty()) {
                    return 0.0;
                }
                std::sort(values.begin(), values.end());
                return values[values.size() / 2];
            };
            auto p95_ = [](std::vector<double> values) {
                if (values.empty()) {
                    return 0.0;
                }
                std::sort(values.begin(), values.end());
                const std::size_t index_ = std::min(
                    values.size() - 1,
                    static_cast<std::size_t>(0.95 * static_cast<double>(values.size() - 1)));
                return values[index_];
            };
            std::printf("present-bench frames %d warmup %d size %dx%d\n", frames_, config_.warmup,
                        config_.framebufferWidth, config_.framebufferHeight);
            std::printf("cpu_ms median %.3f p95 %.3f\n", median_(cpu_), p95_(cpu_));
            std::printf("upload_ms median %.3f p95 %.3f\n", median_(upload_), p95_(upload_));
            std::printf("composite_ms median %.3f p95 %.3f\n", median_(composite_),
                        p95_(composite_));
            std::printf("present_ms median %.3f p95 %.3f\n", median_(present_), p95_(present_));
            std::printf("total_ms median %.3f p95 %.3f\n", median_(total_), p95_(total_));
            return 0;
        }

        bool dirty_ = true;
        bool dragging_ = false;
        int lastX_ = 0;
        int lastY_ = 0;
        HeldKeys held_;
        auto lastTick_ = std::chrono::steady_clock::now();
        std::uint64_t ticks_ = 0;
        const std::uint64_t frameLimit_ =
            config_.frames > 0 ? static_cast<std::uint64_t>(config_.frames) : 0;
        while (!window_.shouldClose()) {
            if (window_.isMinimized()) {
                window_.waitEvents(50);
            } else if (!dirty_ && !held_.moving() && !session_.playerMode()) {
                window_.waitEvents(50);
            } else if (held_.moving() || session_.playerMode()) {
                window_.waitEvents(16);
            } else {
                window_.pollEvents();
            }

            if (window_.takeRedrawRequest()) {
                dirty_ = true;
            }
            if (window_.takeFocusChanged()) {
                held_.clear();
                dragging_ = false;
            }
            if (window_.takeFocusLost()) {
                window_.setRelativeMouseMode(false);
            }

            for (const Obsidian::KeyEvent& event_ : window_.takeKeyEvents()) {
                dirty_ = true;
                const bool down_ = event_.pressed;
                switch (event_.key) {
                case Obsidian::Key::W:
                    held_.forward = down_;
                    break;
                case Obsidian::Key::S:
                    held_.back = down_;
                    break;
                case Obsidian::Key::A:
                    held_.strafeLeft = down_;
                    break;
                case Obsidian::Key::D:
                    held_.strafeRight = down_;
                    break;
                case Obsidian::Key::Left:
                    if (!down_) {
                        held_.panLeft = false;
                        held_.turnLeft = false;
                    } else if (event_.shift) {
                        held_.panLeft = true;
                    } else {
                        held_.turnLeft = true;
                    }
                    break;
                case Obsidian::Key::Right:
                    if (!down_) {
                        held_.panRight = false;
                        held_.turnRight = false;
                    } else if (event_.shift) {
                        held_.panRight = true;
                    } else {
                        held_.turnRight = true;
                    }
                    break;
                case Obsidian::Key::Up:
                    if (!down_) {
                        held_.panUp = false;
                    } else if (event_.shift) {
                        held_.panUp = true;
                    }
                    break;
                case Obsidian::Key::Down:
                    if (!down_) {
                        held_.panDown = false;
                    } else if (event_.shift) {
                        held_.panDown = true;
                    }
                    break;
                case Obsidian::Key::PageUp:
                    held_.up = down_;
                    break;
                case Obsidian::Key::PageDown:
                    held_.down = down_;
                    break;
                case Obsidian::Key::LeftShift:
                case Obsidian::Key::RightShift:
                    held_.run = down_;
                    break;
                default:
                    break;
                }

                if (!down_) {
                    continue;
                }
                switch (event_.key) {
                case Obsidian::Key::LeftBracket:
                    session_.handle(Obsidian::MapViewerKey::PrevMap);
                    break;
                case Obsidian::Key::RightBracket:
                    session_.handle(Obsidian::MapViewerKey::NextMap);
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
                case Obsidian::Key::Home:
                    session_.handle(Obsidian::MapViewerKey::ResetMap);
                    break;
                case Obsidian::Key::R:
                    session_.handle(Obsidian::MapViewerKey::ResetCamera);
                    break;
                case Obsidian::Key::Tab:
                    session_.handle(Obsidian::MapViewerKey::ToggleView);
                    break;
                case Obsidian::Key::P:
                    session_.handle(Obsidian::MapViewerKey::TogglePartitions);
                    break;
                case Obsidian::Key::B:
                    session_.handle(Obsidian::MapViewerKey::ToggleBoxes);
                    break;
                case Obsidian::Key::T:
                    session_.handle(Obsidian::MapViewerKey::ToggleTraversal);
                    break;
                case Obsidian::Key::Comma:
                    session_.handle(Obsidian::MapViewerKey::StepTraversalPrev);
                    break;
                case Obsidian::Key::Period:
                    session_.handle(Obsidian::MapViewerKey::StepTraversalNext);
                    break;
                case Obsidian::Key::I:
                    session_.handle(Obsidian::MapViewerKey::ToggleStats);
                    break;
                case Obsidian::Key::G:
                    held_.clear();
                    dragging_ = false;
                    session_.handle(Obsidian::MapViewerKey::TogglePlayer);
                    if (session_.playerMode()) {
                        window_.setRelativeMouseMode(true);
                    } else {
                        window_.setRelativeMouseMode(false);
                    }
                    break;
                case Obsidian::Key::E:
                    held_.use = down_;
                    break;
                case Obsidian::Key::LeftCtrl:
                    held_.fireLeftCtrl = down_;
                    break;
                case Obsidian::Key::RightCtrl:
                    held_.fireRightCtrl = down_;
                    break;
                case Obsidian::Key::H:
                    session_.handle(Obsidian::MapViewerKey::ToggleHitscanRays);
                    break;
                case Obsidian::Key::J:
                    session_.handle(Obsidian::MapViewerKey::ToggleAiDebug);
                    break;
                case Obsidian::Key::Q:
                    session_.handle(Obsidian::MapViewerKey::CycleWeapon);
                    break;
                case Obsidian::Key::Digit1:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon1);
                    break;
                case Obsidian::Key::Digit2:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon2);
                    break;
                case Obsidian::Key::Digit3:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon3);
                    break;
                case Obsidian::Key::Digit4:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon4);
                    break;
                case Obsidian::Key::Digit5:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon5);
                    break;
                case Obsidian::Key::Digit6:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon6);
                    break;
                case Obsidian::Key::Digit7:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon7);
                    break;
                case Obsidian::Key::Digit8:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon8);
                    break;
                case Obsidian::Key::Digit9:
                    session_.handle(Obsidian::MapViewerKey::SelectWeapon9);
                    break;
                case Obsidian::Key::M:
                    if (session_.playerMode()) {
                        window_.setRelativeMouseMode(!window_.relativeMouseMode());
                    }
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
                if (event_.kind == Obsidian::PointerKind::ButtonDown && event_.button == 1 &&
                    session_.playerMode()) {
                    held_.fireMouse = true;
                } else if (event_.kind == Obsidian::PointerKind::ButtonUp && event_.button == 1 &&
                           session_.playerMode()) {
                    held_.fireMouse = false;
                } else if (event_.kind == Obsidian::PointerKind::ButtonDown && event_.button == 1) {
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
                } else if (event_.kind == Obsidian::PointerKind::Motion && session_.playerMode() &&
                           window_.relativeMouseMode()) {
                    session_.addLookDelta(static_cast<double>(event_.xrel));
                } else if (event_.kind == Obsidian::PointerKind::Wheel && event_.wheelY != 0.0f) {
                    const double factor_ = event_.wheelY > 0.0f ? 1.25 : 0.8;
                    session_.zoomAt(static_cast<double>(fbX_), static_cast<double>(fbY_), factor_);
                }
            }

            const auto now_ = std::chrono::steady_clock::now();
            const double dt_ = std::chrono::duration<double>(now_ - lastTick_).count();
            lastTick_ = now_;
            if (session_.advanceAnimation(dt_)) {
                dirty_ = true;
            }
            if (session_.playerMode()) {
                session_.tickPlayer(dt_, held_.forward, held_.back, held_.strafeLeft,
                                    held_.strafeRight, held_.turnLeft, held_.turnRight, held_.run,
                                    held_.use, held_.fire());
                dirty_ = true;
            } else if (held_.moving()) {
                session_.tick(dt_, held_.forward, held_.back, held_.strafeLeft, held_.strafeRight,
                              held_.turnLeft, held_.turnRight, held_.up, held_.down);
                constexpr double kPan = 180.0;
                if (held_.panLeft) {
                    session_.panPixels(-kPan * dt_, 0.0);
                }
                if (held_.panRight) {
                    session_.panPixels(kPan * dt_, 0.0);
                }
                if (held_.panUp) {
                    session_.panPixels(0.0, -kPan * dt_);
                }
                if (held_.panDown) {
                    session_.panPixels(0.0, kPan * dt_);
                }
                dirty_ = true;
            }

            if (!window_.isMinimized() && dirty_) {
                session_.draw(*framebuffer_, true);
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
