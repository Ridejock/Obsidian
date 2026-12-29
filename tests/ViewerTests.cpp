// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include "ViewerSession.h"

#include "../Graphics/tests/GfxBytes.h"

#include <RasterForge/Framebuffer.h>

#include <filesystem>
#include <string>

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

TEST(ViewerCliRequiresWad)
{
    Obsidian::ViewerConfig config_;
    std::string error_;
    char arg0_[] = "obsidian-wadview";
    char* argv_[] = {arg0_};
    CHECK(!Obsidian::parseViewerArgs(1, argv_, config_, error_));
}
