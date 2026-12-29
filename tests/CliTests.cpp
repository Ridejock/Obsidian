// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include "App/Application.h"

#include <RasterForge/Framebuffer.h>

#include <string>
#include <vector>

namespace {

bool parse(std::vector<std::string> args, Obsidian::AppConfig& config, std::string& error)
{
    std::vector<char*> argv_;
    argv_.push_back(const_cast<char*>("obsidian"));
    for (std::string& arg_ : args) {
        argv_.push_back(arg_.data());
    }
    return Obsidian::parseArgs(static_cast<int>(argv_.size()), argv_.data(), config, error);
}

} // namespace

TEST(ParseValidIntegers)
{
    Obsidian::AppConfig config_;
    std::string error_;
    CHECK(parse({"--width", "320", "--height", "200", "--pitch", "333", "--frames", "0"}, config_,
                error_));
    CHECK_EQ(config_.framebufferWidth, 320);
    CHECK_EQ(config_.framebufferHeight, 200);
    CHECK_EQ(config_.framebufferPitch, 333);
    CHECK_EQ(config_.frames, 0);
}

TEST(ParseRejectsEmptyNegativeTrailingAndOverflow)
{
    Obsidian::AppConfig config_;
    std::string error_;
    CHECK(!parse({"--width", ""}, config_, error_));
    CHECK(!parse({"--width", "-1"}, config_, error_));
    CHECK(!parse({"--height", "-8"}, config_, error_));
    CHECK(!parse({"--pitch", "0"}, config_, error_));
    CHECK(!parse({"--width", "12x"}, config_, error_));
    CHECK(!parse({"--width", "12.0"}, config_, error_));
    CHECK(!parse({"--frames", "-1"}, config_, error_));
    CHECK(!parse({"--frames", "1 "}, config_, error_));
    CHECK(!parse({"--width", "99999999999999999999"}, config_, error_));
    CHECK(!parse({"--width"}, config_, error_));
}

TEST(OverflowingWidthPitchProductRejectedByCreate)
{
    Obsidian::AppConfig config_;
    std::string error_;
    CHECK(parse({"--width", "2147483647", "--height", "2", "--pitch", "2147483647"}, config_,
                error_));
    CHECK(!RasterForge::Framebuffer::tryCreate(config_.framebufferWidth, config_.framebufferHeight,
                                               config_.framebufferPitch)
               .has_value());
}
