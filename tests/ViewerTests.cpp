// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include "ViewerSession.h"

#include "../Graphics/tests/GfxBytes.h"

#include <RasterForge/Framebuffer.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifndef OBSIDIAN_WADVIEW_PATH
#error "OBSIDIAN_WADVIEW_PATH must name the viewer executable"
#endif

namespace {

std::filesystem::path writeSyntheticWad()
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(2);
    columns_[0].push_back(GfxBytes::PostSpec{0, {4, 4, 4, 4}});
    columns_[1].push_back(GfxBytes::PostSpec{1, {9, 9}});

    GfxBytes::TextureSpec texture_;
    texture_.name = "WALL1";
    texture_.width = 2;
    texture_.height = 4;
    texture_.patches.push_back(GfxBytes::TexturePatchSpec{0, 0, 0});

    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::lump("PLAYPAL", GfxBytes::paletteLump(2)),
                                           GfxBytes::lump("COLORMAP", GfxBytes::identityColormap(3)),
                                           GfxBytes::marker("F_START"),
                                           GfxBytes::lump("FLOOR1", GfxBytes::flatLump(1)),
                                           GfxBytes::marker("F_END"),
                                           GfxBytes::marker("P_START"),
                                           GfxBytes::lump("PATCHA", GfxBytes::patchLump(2, 4, 0, 0, columns_)),
                                           GfxBytes::marker("P_END"),
                                           GfxBytes::lump("PNAMES", GfxBytes::pnamesLump({"PATCHA"})),
                                           GfxBytes::lump("TEXTURE1", GfxBytes::textureLump({texture_})),
                                       });
    const auto path_ = WadBytes::uniqueTempPath("obsidian-wadview");
    CHECK(WadBytes::writeFile(path_, wad_));
    return path_;
}

} // namespace

TEST(ViewerLoadsSyntheticWadAndDrawsHeadlessly)
{
    const auto path_ = writeSyntheticWad();
    Obsidian::ViewerConfig config_;
    config_.wadPath = path_;
    config_.category = Obsidian::ViewerCategory::Patches;
    Obsidian::ViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(session_.statusLine().find("PATCHA") != std::string::npos);

    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(640, 400);
    CHECK(framebuffer_.has_value());
    session_.draw(*framebuffer_);
    CHECK(framebuffer_->pixel(16, 28) != (RasterForge::Color{16, 16, 20, 255}));

    session_.handle(Obsidian::ViewerKey::Down);
    CHECK(session_.category() == Obsidian::ViewerCategory::Textures);
    session_.handle(Obsidian::ViewerKey::PaletteNext);
    CHECK_EQ(session_.catalog().palettes()->selectedIndex(), static_cast<std::size_t>(1));
    session_.handle(Obsidian::ViewerKey::LightNext);
    CHECK_EQ(session_.catalog().colormaps()->selectedIndex(), static_cast<std::size_t>(1));
    session_.handle(Obsidian::ViewerKey::ZoomIn);
    CHECK_EQ(session_.zoom(), 3);
    std::filesystem::remove(path_);
}

TEST(ViewerKeepsGoingAfterMalformedResource)
{
    auto badFlat_ = GfxBytes::flatLump(0);
    badFlat_.resize(8);
    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::lump("PLAYPAL", GfxBytes::paletteLump(1)),
                                           GfxBytes::marker("F_START"),
                                           GfxBytes::lump("BADFLAT", std::move(badFlat_)),
                                           GfxBytes::lump("FLOOR1", GfxBytes::flatLump(2)),
                                           GfxBytes::marker("F_END"),
                                       });
    const auto path_ = WadBytes::uniqueTempPath("obsidian-wadview-bad");
    CHECK(WadBytes::writeFile(path_, wad_));
    Obsidian::ViewerConfig config_;
    config_.wadPath = path_;
    Obsidian::ViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK_EQ(session_.catalog().flats().size(), static_cast<std::size_t>(1));
    CHECK(!session_.catalog().diagnostics().empty());
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(320, 200);
    CHECK(framebuffer_.has_value());
    session_.draw(*framebuffer_);
    std::filesystem::remove(path_);
}

TEST(ViewerPaletteBrowseUpdatesLabelAndPixels)
{
    const auto path_ = writeSyntheticWad();
    Obsidian::ViewerConfig config_;
    config_.wadPath = path_;
    config_.category = Obsidian::ViewerCategory::Palettes;
    Obsidian::ViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));

    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(640, 400);
    CHECK(framebuffer_.has_value());
    session_.draw(*framebuffer_);
    CHECK(session_.statusLine().find("PLAYPAL 0") != std::string::npos);
    CHECK(framebuffer_->pixel(16, 28) == (RasterForge::Color{1, 0, 255, 255}));

    session_.handle(Obsidian::ViewerKey::Right);
    session_.draw(*framebuffer_);
    CHECK(session_.statusLine().find("PLAYPAL 1") != std::string::npos);
    CHECK(framebuffer_->pixel(16, 28) == (RasterForge::Color{2, 0, 255, 255}));

    session_.handle(Obsidian::ViewerKey::Left);
    session_.draw(*framebuffer_);
    CHECK(session_.statusLine().find("PLAYPAL 0") != std::string::npos);
    CHECK(framebuffer_->pixel(16, 28) == (RasterForge::Color{1, 0, 255, 255}));
    std::filesystem::remove(path_);
}

TEST(WadviewPrintsEveryDiagnosticToTerminal)
{
    auto bad1_ = GfxBytes::flatLump(0);
    auto bad2_ = GfxBytes::flatLump(0);
    auto bad3_ = GfxBytes::flatLump(0);
    auto bad4_ = GfxBytes::flatLump(0);
    auto bad5_ = GfxBytes::flatLump(0);
    bad1_.resize(8);
    bad2_.resize(9);
    bad3_.resize(10);
    bad4_.resize(11);
    bad5_.resize(12);
    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::lump("PLAYPAL", GfxBytes::paletteLump(1)),
                                           GfxBytes::marker("F_START"),
                                           GfxBytes::lump("BAD1", std::move(bad1_)),
                                           GfxBytes::lump("BAD2", std::move(bad2_)),
                                           GfxBytes::lump("BAD3", std::move(bad3_)),
                                           GfxBytes::lump("BAD4", std::move(bad4_)),
                                           GfxBytes::lump("BAD5", std::move(bad5_)),
                                           GfxBytes::marker("F_END"),
                                       });
    const auto wadPath_ = WadBytes::uniqueTempPath("obsidian-wadview-diags");
    const auto errPath_ = WadBytes::uniqueTempPath("obsidian-wadview-diags-err");
    const auto outPath_ = WadBytes::uniqueTempPath("obsidian-wadview-diags-out");
    CHECK(WadBytes::writeFile(wadPath_, wad_));

    std::string command_ = "\"";
    command_ += OBSIDIAN_WADVIEW_PATH;
    command_ += "\" --headless --output \"";
    command_ += WadBytes::uniqueTempPath("obsidian-wadview-diags-ppm").string();
    command_ += "\" \"";
    command_ += wadPath_.string();
    command_ += "\" > \"";
    command_ += outPath_.string();
    command_ += "\" 2> \"";
    command_ += errPath_.string();
    command_ += "\"";
#ifdef _WIN32
    command_ = "\"" + command_ + "\"";
#endif
    const int status_ = std::system(command_.c_str());
#ifdef _WIN32
    const int exitCode_ = status_;
#else
    const int exitCode_ = status_ < 0 ? 1 : ((status_ >> 8) & 0xff);
#endif
    CHECK_EQ(exitCode_, 0);

    std::ifstream errFile_(errPath_, std::ios::binary);
    std::ostringstream errBuf_;
    errBuf_ << errFile_.rdbuf();
    const std::string err_ = errBuf_.str();
    CHECK(err_.find("BAD1: flat size 8 is not exactly 4096") != std::string::npos);
    CHECK(err_.find("BAD2: flat size 9 is not exactly 4096") != std::string::npos);
    CHECK(err_.find("BAD3: flat size 10 is not exactly 4096") != std::string::npos);
    CHECK(err_.find("BAD4: flat size 11 is not exactly 4096") != std::string::npos);
    CHECK(err_.find("BAD5: flat size 12 is not exactly 4096") != std::string::npos);
    CHECK(err_.find("COLORMAP: lump not found") != std::string::npos);
    CHECK(err_.find("PNAMES: lump not found") != std::string::npos);
    CHECK(err_.find("TEXTURE1: lump not found") != std::string::npos);

    std::filesystem::remove(wadPath_);
    std::filesystem::remove(errPath_);
    std::filesystem::remove(outPath_);
}

TEST(ViewerCliRequiresWad)
{
    Obsidian::ViewerConfig config_;
    std::string error_;
    char arg0_[] = "obsidian-wadview";
    char* argv_[] = {arg0_};
    CHECK(!Obsidian::parseViewerArgs(1, argv_, config_, error_));
}
