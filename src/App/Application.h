// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <string>

namespace Obsidian {

struct AppConfig {
    bool headless = false;
    int framebufferWidth = 320;
    int framebufferHeight = 200;
    int framebufferPitch = 0;
    int windowWidth = 960;
    int windowHeight = 600;
    int frames = 0; // 0 = run until quit
    std::string outputPath;
    bool presentBench = false;
    int warmup = 8;
};

class Application {
public:
    explicit Application(AppConfig config);
    int run();

private:
    int runHeadless();
    int runWindowed();

    AppConfig m_config;
};

[[nodiscard]] bool parseArgs(int argc, char** argv, AppConfig& config, std::string& error);

} // namespace Obsidian
