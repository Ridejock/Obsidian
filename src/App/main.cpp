// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Application.h"

#include <cstdio>
#include <exception>
#include <string>

#ifndef OBSIDIAN_VERSION
#error "OBSIDIAN_VERSION must be set from the CMake project version"
#endif

namespace {

void printUsage()
{
    std::puts("Obsidian M0 — software framebuffer present");
    std::puts("Usage: obsidian [--headless] [--width N] [--height N] [--pitch N]");
    std::puts("                [--window-width N] [--window-height N] [--frames N]");
    std::puts("                [--output path.ppm] [--present-bench] [--warmup N]");
    std::puts("                [--version] [--help]");
    std::puts("Headless mode does not initialise SDL video.");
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
        std::printf("obsidian %s\n", OBSIDIAN_VERSION);
        return 0;
    }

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
