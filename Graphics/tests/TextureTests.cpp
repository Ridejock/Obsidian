// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "GfxBytes.h"

#include <Graphics/Catalog.h>
#include <Resources/ResourceManager.h>

#include <string>

namespace {

std::vector<std::byte> composeWad()
{
    std::vector<std::vector<GfxBytes::PostSpec>> left_(2);
    left_[0].push_back(GfxBytes::PostSpec{0, {1, 1, 1, 1}});
    left_[1].push_back(GfxBytes::PostSpec{0, {2, 2, 2, 2}});

    std::vector<std::vector<GfxBytes::PostSpec>> right_(2);
    right_[0].push_back(GfxBytes::PostSpec{1, {9, 9}});
    right_[1].push_back(GfxBytes::PostSpec{0, {8, 8, 8, 8}});

    GfxBytes::TextureSpec texture_;
    texture_.name = "WALL1";
    texture_.width = 3;
    texture_.height = 4;
    texture_.patches.push_back(GfxBytes::TexturePatchSpec{0, 0, 0});
    texture_.patches.push_back(GfxBytes::TexturePatchSpec{-1, 0, 1});

    return WadBytes::build("PWAD", {
                                       GfxBytes::lump("PLAYPAL", GfxBytes::paletteLump(1)),
                                       GfxBytes::lump("COLORMAP", GfxBytes::identityColormap(2)),
                                       GfxBytes::marker("P_START"),
                                       GfxBytes::lump("PATCHA", GfxBytes::patchLump(2, 4, 0, 0, left_)),
                                       GfxBytes::lump("PATCHB", GfxBytes::patchLump(2, 4, 0, 0, right_)),
                                       GfxBytes::marker("P_END"),
                                       GfxBytes::lump("PNAMES", GfxBytes::pnamesLump({"PATCHA", "PATCHB"})),
                                       GfxBytes::lump("TEXTURE1", GfxBytes::textureLump({texture_})),
                                   });
}

} // namespace

TEST(CompositionOverlapNegativeOffsetsAndClipping)
{
    Resources::ResourceManager manager_;
    Resources::WadError wadError_;
    CHECK(manager_.loadMemory(composeWad(), wadError_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    const Graphics::WallTexture* texture_ = catalog_.findTexture("WALL1");
    CHECK(texture_ != nullptr);
    CHECK_EQ(texture_->width(), 3);
    CHECK_EQ(texture_->height(), 4);

    // PATCHA covers x=0,1 fully with 1 and 2.
    // PATCHB is placed at x=-1, so its column 0 is clipped and column 1 lands on x=0.
    // Opaque overlap writes 8 over the first column. Transparent post pixels keep 1
    // where PATCHB has no coverage? PATCHB column 1 is fully opaque with 8.
    CHECK(texture_->covered(0, 0));
    CHECK_EQ(*texture_->pixel(0, 0), 8);
    CHECK_EQ(*texture_->pixel(1, 0), 2);
    CHECK(!texture_->covered(2, 0));
    CHECK_EQ(*texture_->pixel(0, 1), 8);
}

TEST(CompositionPreservesUnderlyingTransparentPixels)
{
    std::vector<std::vector<GfxBytes::PostSpec>> base_(1);
    base_[0].push_back(GfxBytes::PostSpec{0, {3, 3, 3}});
    std::vector<std::vector<GfxBytes::PostSpec>> overlay_(1);
    overlay_[0].push_back(GfxBytes::PostSpec{1, {7}});

    GfxBytes::TextureSpec texture_;
    texture_.name = "WALL2";
    texture_.width = 1;
    texture_.height = 3;
    texture_.patches.push_back(GfxBytes::TexturePatchSpec{0, 0, 0});
    texture_.patches.push_back(GfxBytes::TexturePatchSpec{0, 0, 1});

    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::marker("P_START"),
                                           GfxBytes::lump("BASE", GfxBytes::patchLump(1, 3, 0, 0, base_)),
                                           GfxBytes::lump("OVER", GfxBytes::patchLump(1, 3, 0, 0, overlay_)),
                                           GfxBytes::marker("P_END"),
                                           GfxBytes::lump("PNAMES", GfxBytes::pnamesLump({"BASE", "OVER"})),
                                           GfxBytes::lump("TEXTURE1", GfxBytes::textureLump({texture_})),
                                       });
    Resources::ResourceManager manager_;
    Resources::WadError wadError_;
    CHECK(manager_.loadMemory(std::move(wad_), wadError_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    const Graphics::WallTexture* wall_ = catalog_.findTexture("wall2");
    CHECK(wall_ != nullptr);
    CHECK_EQ(*wall_->pixel(0, 0), 3);
    CHECK_EQ(*wall_->pixel(0, 1), 7);
    CHECK_EQ(*wall_->pixel(0, 2), 3);
}

TEST(MissingPatchIsDiagnosedWithoutDroppingTexture)
{
    GfxBytes::TextureSpec texture_;
    texture_.name = "WALL3";
    texture_.width = 2;
    texture_.height = 2;
    texture_.patches.push_back(GfxBytes::TexturePatchSpec{0, 0, 0});
    auto wad_ = WadBytes::build("PWAD", {
                                           GfxBytes::lump("PNAMES", GfxBytes::pnamesLump({"NOPATCH"})),
                                           GfxBytes::lump("TEXTURE1", GfxBytes::textureLump({texture_})),
                                       });
    Resources::ResourceManager manager_;
    Resources::WadError wadError_;
    CHECK(manager_.loadMemory(std::move(wad_), wadError_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(manager_);
    CHECK(catalog_.findTexture("WALL3") != nullptr);
    bool found_ = false;
    for (const Graphics::Diagnostic& diagnostic_ : catalog_.diagnostics()) {
        if (diagnostic_.reason.find("missing or malformed patch") != std::string::npos) {
            found_ = true;
        }
    }
    CHECK(found_);
}
