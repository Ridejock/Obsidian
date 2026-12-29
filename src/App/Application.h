// Obsidian — software-rendered 2.5D game engine
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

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
