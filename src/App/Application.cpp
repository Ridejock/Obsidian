// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Application.h"

#include <Obsidian/Platform.h>

#include <RasterForge/Framebuffer.h>
#include <RasterForge/Hash.h>
#include <RasterForge/ImageWriter.h>
#include <RasterForge/TestPattern.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace Obsidian {
namespace {

bool parseInt(const char* text, int& value)
{
    if (text == nullptr) {
        return false;
    }
    const std::string_view view_(text);
    if (view_.empty()) {
        return false;
    }
    int parsed_ = 0;
    const char* const begin_ = view_.data();
    const char* const end_ = begin_ + view_.size();
    const std::from_chars_result result_ = std::from_chars(begin_, end_, parsed_);
    if (result_.ec != std::errc() || result_.ptr != end_) {
        return false;
    }
    value = parsed_;
    return true;
}

bool parsePositive(const char* text, int& value)
{
    return parseInt(text, value) && value > 0;
}

} // namespace

bool parseArgs(int argc, char** argv, AppConfig& config, std::string& error)
{
    for (int i_ = 1; i_ < argc; ++i_) {
        const std::string arg_ = argv[i_];
        auto needValue = [&](const char* name) -> const char* {
            if (i_ + 1 >= argc) {
                error = std::format("missing value for {}", name);
                return nullptr;
            }
            return argv[++i_];
        };

        if (arg_ == "--headless") {
            config.headless = true;
        } else if (arg_ == "--width") {
            const char* value_ = needValue("--width");
            if (value_ == nullptr || !parsePositive(value_, config.framebufferWidth)) {
                error = "invalid --width";
                return false;
            }
        } else if (arg_ == "--height") {
            const char* value_ = needValue("--height");
            if (value_ == nullptr || !parsePositive(value_, config.framebufferHeight)) {
                error = "invalid --height";
                return false;
            }
        } else if (arg_ == "--pitch") {
            const char* value_ = needValue("--pitch");
            if (value_ == nullptr || !parsePositive(value_, config.framebufferPitch)) {
                error = "invalid --pitch";
                return false;
            }
        } else if (arg_ == "--window-width") {
            const char* value_ = needValue("--window-width");
            if (value_ == nullptr || !parsePositive(value_, config.windowWidth)) {
                error = "invalid --window-width";
                return false;
            }
        } else if (arg_ == "--window-height") {
            const char* value_ = needValue("--window-height");
            if (value_ == nullptr || !parsePositive(value_, config.windowHeight)) {
                error = "invalid --window-height";
                return false;
            }
        } else if (arg_ == "--frames") {
            const char* value_ = needValue("--frames");
            if (value_ == nullptr || !parseInt(value_, config.frames) || config.frames < 0) {
                error = "invalid --frames";
                return false;
            }
        } else if (arg_ == "--output") {
            const char* value_ = needValue("--output");
            if (value_ == nullptr) {
                return false;
            }
            config.outputPath = value_;
        } else if (arg_ == "--present-bench") {
            config.presentBench = true;
        } else if (arg_ == "--warmup") {
            const char* value_ = needValue("--warmup");
            if (value_ == nullptr || !parseInt(value_, config.warmup) || config.warmup < 0) {
                error = "invalid --warmup";
                return false;
            }
        } else if (arg_ == "--help") {
            error = "help";
            return false;
        } else {
            error = std::format("unknown argument: {}", arg_);
            return false;
        }
    }
    return true;
}

Application::Application(AppConfig config)
    : m_config(std::move(config))
{
}

int Application::run()
{
    if (m_config.headless) {
        return runHeadless();
    }
    return runWindowed();
}

int Application::runHeadless()
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(
        m_config.framebufferWidth, m_config.framebufferHeight, m_config.framebufferPitch);
    if (!framebuffer_) {
        std::fprintf(stderr, "invalid framebuffer dimensions\n");
        return 1;
    }
    RasterForge::renderTestPattern(*framebuffer_);
    const std::uint64_t hash_ = RasterForge::hashVisible(*framebuffer_);
    std::printf("framebuffer %dx%d pitch %d hash %016llx\n", framebuffer_->width(),
                framebuffer_->height(), framebuffer_->pitchPixels(),
                static_cast<unsigned long long>(hash_));

    const std::string path_ =
        m_config.outputPath.empty() ? std::string("obsidian-frame.ppm") : m_config.outputPath;
    if (!RasterForge::writePpm(*framebuffer_, path_)) {
        std::fprintf(stderr, "failed to write %s\n", path_.c_str());
        return 1;
    }
    std::printf("wrote %s\n", path_.c_str());
    return 0;
}

int Application::runWindowed()
{
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(
        m_config.framebufferWidth, m_config.framebufferHeight, m_config.framebufferPitch);
    if (!framebuffer_) {
        std::fprintf(stderr, "invalid framebuffer dimensions\n");
        return 1;
    }
    RasterForge::renderTestPattern(*framebuffer_);

    Platform platform_;
    WindowConfig windowConfig_;
    windowConfig_.width = m_config.windowWidth;
    windowConfig_.height = m_config.windowHeight;
    Window window_(windowConfig_);
    std::printf("video %s renderer %s gpu %s\n", window_.videoDriver().c_str(),
                window_.rendererName().c_str(), window_.gpuName().c_str());

    if (m_config.presentBench) {
        const int frames_ = m_config.frames > 0 ? m_config.frames : 120;
        std::vector<double> upload_;
        std::vector<double> composite_;
        std::vector<double> present_;
        std::vector<double> total_;
        for (int i_ = 0; i_ < m_config.warmup + frames_; ++i_) {
            window_.pollEvents();
            Window::PresentTiming timing_;
            if (!window_.presentTimed(*framebuffer_, timing_)) {
                continue;
            }
            if (i_ < m_config.warmup) {
                continue;
            }
            upload_.push_back(timing_.uploadMs);
            composite_.push_back(timing_.compositeMs);
            present_.push_back(timing_.presentMs);
            total_.push_back(timing_.totalMs);
        }
        auto median_ = [](std::vector<double> values) {
            if (values.empty()) {
                return 0.0;
            }
            std::sort(values.begin(), values.end());
            return values[values.size() / 2];
        };
        std::printf("present-bench frames %d warmup %d size %dx%d\n", frames_, m_config.warmup,
                    framebuffer_->width(), framebuffer_->height());
        std::printf("upload_ms median %.3f\n", median_(upload_));
        std::printf("composite_ms median %.3f\n", median_(composite_));
        std::printf("present_ms median %.3f\n", median_(present_));
        std::printf("total_ms median %.3f\n", median_(total_));
        return 0;
    }

    std::uint64_t ticks_ = 0;
    const std::uint64_t frameLimit_ =
        m_config.frames > 0 ? static_cast<std::uint64_t>(m_config.frames) : 0;
    while (!window_.shouldClose()) {
        if (window_.isMinimized()) {
            window_.waitEvents(16);
        } else {
            window_.pollEvents();
            window_.present(*framebuffer_);
        }
        if (ticks_ < std::numeric_limits<std::uint64_t>::max()) {
            ++ticks_;
        }
        if (frameLimit_ > 0 && ticks_ >= frameLimit_) {
            break;
        }
    }

    if (!m_config.outputPath.empty()) {
        if (!RasterForge::writePpm(*framebuffer_, m_config.outputPath)) {
            std::fprintf(stderr, "failed to write %s\n", m_config.outputPath.c_str());
            return 1;
        }
    }
    return 0;
}

} // namespace Obsidian
