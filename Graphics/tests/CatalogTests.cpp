// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "GfxBytes.h"

#include <Graphics/Catalog.h>
#include <Resources/ResourceManager.h>

TEST(DuplicateTextureFirstDeclarationWins)
{
    GfxBytes::TextureSpec first_;
    first_.name = "SAME";
    first_.width = 1;
    first_.height = 1;
    GfxBytes::TextureSpec second_ = first_;
    second_.width = 2;
    GfxBytes::TextureSpec third_ = first_;
    third_.width = 3;

    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::lump("TEXTURE1", GfxBytes::textureLump({first_, second_})),
                                           GfxBytes::lump("TEXTURE2", GfxBytes::textureLump({third_})),
                                       });
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    const Graphics::WallTexture* texture_ = catalog_.findTexture("SAME");
    CHECK(texture_ != nullptr);
    CHECK_EQ(texture_->width(), 1);
    CHECK_EQ(catalog_.textures().size(), static_cast<std::size_t>(1));
}

TEST(FlatAndPatchOverridesAcrossArchives)
{
    auto base_ = WadBytes::build("IWAD", {
                                            GfxBytes::marker("F_START"),
                                            GfxBytes::lump("FLOOR1", GfxBytes::flatLump(1)),
                                            GfxBytes::marker("F_END"),
                                            GfxBytes::marker("P_START"),
                                            GfxBytes::lump("PATCHA", GfxBytes::patchLump(
                                                                         1, 1, 0, 0,
                                                                         {{{GfxBytes::PostSpec{0, {1}}}}})),
                                            GfxBytes::marker("P_END"),
                                        });
    auto overlay_ = WadBytes::build("PWAD", {
                                               GfxBytes::marker("FF_START"),
                                               GfxBytes::lump("FLOOR1", GfxBytes::flatLump(9)),
                                               GfxBytes::marker("FF_END"),
                                               GfxBytes::marker("PP_START"),
                                               GfxBytes::lump("PATCHA", GfxBytes::patchLump(
                                                                            1, 1, 0, 0,
                                                                            {{{GfxBytes::PostSpec{0, {8}}}}})),
                                               GfxBytes::marker("PP_END"),
                                           });
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(base_), error_));
    CHECK(manager_.loadMemory(std::move(overlay_), error_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    CHECK(catalog_.findFlat("FLOOR1") != nullptr);
    CHECK_EQ(*catalog_.findFlat("FLOOR1")->pixel(0, 0), 9);
    CHECK(catalog_.findPatch("PATCHA") != nullptr);
    CHECK_EQ(*catalog_.findPatch("PATCHA")->pixel(0, 0), 8);
}

TEST(NestedFlatMarkersAndSameNamePatchDoNotCollide)
{
    auto wad_ = WadBytes::build(
        "PWAD", {
                    GfxBytes::marker("F_START"),
                    GfxBytes::lump("SHARED", GfxBytes::flatLump(4)),
                    GfxBytes::marker("F1_START"),
                    GfxBytes::lump("FLOOR2", GfxBytes::flatLump(5)),
                    GfxBytes::marker("F1_END"),
                    GfxBytes::marker("F_END"),
                    GfxBytes::marker("P_START"),
                    GfxBytes::lump("SHARED", GfxBytes::patchLump(1, 1, 0, 0,
                                                                {{{GfxBytes::PostSpec{0, {11}}}}})),
                    GfxBytes::marker("P_END"),
                });
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    CHECK(catalog_.findFlat("SHARED") != nullptr);
    CHECK_EQ(*catalog_.findFlat("SHARED")->pixel(0, 0), 4);
    CHECK(catalog_.findFlat("FLOOR2") != nullptr);
    CHECK(catalog_.findPatch("SHARED") != nullptr);
    CHECK_EQ(*catalog_.findPatch("SHARED")->pixel(0, 0), 11);
}

TEST(MalformedResourcesBecomeDiagnostics)
{
    auto badFlat_ = GfxBytes::flatLump(0);
    badFlat_.resize(10);
    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::lump("PLAYPAL", std::vector<std::byte>(10, std::byte{1})),
                                           GfxBytes::marker("F_START"),
                                           GfxBytes::lump("BADFLAT", std::move(badFlat_)),
                                           GfxBytes::marker("F_END"),
                                       });
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    CHECK(!catalog_.hasPalettes());
    CHECK(catalog_.flats().empty());
    CHECK(catalog_.diagnostics().size() >= 2);
}

TEST(PnamesFallbackDecodesMarkerlessPatch)
{
    std::vector<std::vector<GfxBytes::PostSpec>> columns_(1);
    columns_[0].push_back(GfxBytes::PostSpec{0, {6}});
    GfxBytes::TextureSpec texture_;
    texture_.name = "WALL4";
    texture_.width = 1;
    texture_.height = 1;
    texture_.patches.push_back(GfxBytes::TexturePatchSpec{0, 0, 0});
    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::lump("LOOSE", GfxBytes::patchLump(1, 1, 0, 0, columns_)),
                                           GfxBytes::lump("PNAMES", GfxBytes::pnamesLump({"LOOSE"})),
                                           GfxBytes::lump("TEXTURE1", GfxBytes::textureLump({texture_})),
                                       });
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(std::move(wad_), error_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    const Graphics::WallTexture* wall_ = catalog_.findTexture("WALL4");
    CHECK(wall_ != nullptr);
    CHECK_EQ(*wall_->pixel(0, 0), 6);
}
