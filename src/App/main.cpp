// Obsidian — software-rendered 2.5D game engine
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#include "Application.h"

#include <cstdio>
#include <exception>

namespace {

void printUsage()
{
    std::puts("Obsidian M0 — software framebuffer present");
    std::puts("Usage: obsidian [--headless] [--width N] [--height N] [--pitch N]");
    std::puts("                [--window-width N] [--window-height N] [--frames N]");
    std::puts("                [--output path.ppm]");
    std::puts("Headless mode does not initialise SDL video.");
}

} // namespace

int main(int argc, char** argv)
{
    Obsidian::AppConfig config_;
    std::string error_;
    if (!Obsidian::parseArgs(argc, argv, config_, error_)) {
        if (error_ == "help") {
            printUsage();
            return 0;
        }
        std::fprintf(stderr, "%s\n", error_.c_str());
        printUsage();
        return 1;
    }

    try {
        Obsidian::Application app_(std::move(config_));
        return app_.run();
    } catch (const std::exception& ex_) {
        std::fprintf(stderr, "error: %s\n", ex_.what());
        return 1;
    }
}
