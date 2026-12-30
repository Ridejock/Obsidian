// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Fixture.h"
#include "Reference.h"
#include "Test.h"

#include <Graphics/Catalog.h>
#include <Map/MapSet.h>
#include <RasterForge/Framebuffer.h>
#include <Render/Renderer.h>
#include <Render/Scene.h>
#include <Render/Types.h>
#include <Resources/ResourceManager.h>
#include <View/Camera.h>
#include <View/Projection.h>

#include <cmath>
#include <string>
#include <vector>

namespace {

struct Loaded {
    Resources::ResourceManager resources;
    Graphics::Catalog catalog;
    Map::MapSet maps;
};

Loaded loadWad(const std::vector<WadBytes::LumpSpec>& lumps)
{
    Loaded loaded_;
    Resources::WadError error_;
    CHECK(loaded_.resources.loadMemory(WadBytes::build("PWAD", lumps), error_));
    loaded_.catalog = Graphics::Catalog::load(loaded_.resources);
    loaded_.maps = Map::MapSet::load(loaded_.resources);
    return loaded_;
}

View::Camera lookCamera(double x, double y, double z, double yaw)
{
    View::Camera camera_;
    camera_.x = x;
    camera_.y = y;
    camera_.z = z;
    camera_.yaw = yaw;
    camera_.horizontalFov = 90.0;
    camera_.nearPlane = 1.0;
    return camera_;
}

} // namespace

TEST(FirstCoveredPixelUsesHalfOpenCentres)
{
    CHECK_EQ(Render::firstCoveredPixel(10.0), 10);
    CHECK_EQ(Render::firstCoveredPixel(10.5), 10);
    CHECK_EQ(Render::firstCoveredPixel(10.5000001), 11);
    CHECK_EQ(Render::firstCoveredPixel(20.0), 20);
}

TEST(SceneRequiresPaletteAndColormap)
{
    auto lumps_ = MapBytes::bspSquareMap("MAP01", 0, 0, 64);
    Loaded loaded_ = loadWad(lumps_);
    CHECK(!loaded_.maps.maps().empty());
    Render::Scene scene_;
    std::string error_;
    CHECK(!scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    CHECK(error_.find("PLAYPAL") != std::string::npos);
}

TEST(LightTablesStayWithinSafeRange)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    CHECK_EQ(scene_.lightTableCount(), 32);
    CHECK_EQ(scene_.lightTableFor(255), 0);
    CHECK_EQ(scene_.lightTableFor(0), 31);
    CHECK_EQ(scene_.lightTableFor(300), 0);
    CHECK_EQ(scene_.lightTableFor(-4), 31);
    const RasterForge::Color bright_ = scene_.litColors(0)[7];
    CHECK_EQ(bright_.r, 7);
    const RasterForge::Color dark_ = scene_.litColors(31)[7];
    CHECK_EQ(dark_.r, static_cast<std::uint8_t>((7 + 31) & 255));
}

TEST(MissingTextureIsReportedOnce)
{
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.push_back(GfxBytes::lump("PLAYPAL", RenderFixture::paletteLump()));
    lumps_.push_back(GfxBytes::lump("COLORMAP", RenderFixture::colormapLump()));
    auto map_ = RenderFixture::clockwiseSquareMap("MAP01", 128);
    lumps_.insert(lumps_.end(), map_.begin(), map_.end());
    Loaded loaded_ = loadWad(lumps_);
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    CHECK_EQ(scene_.missingTextures().size(), static_cast<std::size_t>(4));
}

TEST(TexturedSquareDrawsWallsFloorsAndCeilings)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    CHECK(loaded_.maps.maps()[0].bspUsable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    Render::FrameStats stats_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.0, 64.0, 20.0, 0.0), &stats_);
    CHECK(stats_.subsectorsVisited >= 1);
    CHECK(stats_.columnsRasterized > 0);
    CHECK(stats_.pixelsWritten > 0);

    bool wall_ = false;
    bool floor_ = false;
    bool ceiling_ = false;
    const RasterForge::Color floorColor_ = Render::dimColor(RasterForge::Color{48, 92, 48, 255}, 144);
    const RasterForge::Color ceilColor_ = Render::dimColor(RasterForge::Color{48, 64, 110, 255}, 144);
    for (int y_ = 0; y_ < framebuffer_->height(); ++y_) {
        for (int x_ = 0; x_ < framebuffer_->width(); ++x_) {
            const RasterForge::Color pixel_ = framebuffer_->pixel(x_, y_);
            if (pixel_ == floorColor_) {
                floor_ = true;
            } else if (pixel_ == ceilColor_) {
                ceiling_ = true;
            } else if (pixel_ != RasterForge::Color{12, 14, 18, 255}) {
                wall_ = true;
            }
        }
    }
    CHECK(wall_);
    CHECK(floor_);
    CHECK(ceiling_);
}

TEST(ClippedWallMatchesUnclippedVisibleTexels)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    const View::Camera camera_ = lookCamera(8.0, 64.0, 41.0, 180.0);
    // West wall of the clockwise square runs from (0,0) to (0,128).
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &hits_);

    const Map::Level& level_ = loaded_.maps.maps()[0];
    const double focal_ = View::focalLength(80, camera_.horizontalFov);
    int compared_ = 0;
    for (int y_ = 0; y_ < 50; ++y_) {
        for (int x_ = 0; x_ < 80; ++x_) {
            const Render::SurfaceHit& hit_ =
                hits_[static_cast<std::size_t>(y_) * 80u + static_cast<std::size_t>(x_)];
            if (hit_.kind != Render::SurfaceKind::Middle &&
                hit_.kind != Render::SurfaceKind::Fallback) {
                continue;
            }
            const View::CameraPoint cam_ =
                View::worldToCamera(camera_, 0.0, 64.0, camera_.z);
            (void)cam_;
            const double sampleX_ = static_cast<double>(x_) + 0.5;
            const double camRight_ = (sampleX_ - 40.0) / focal_;
            const double yaw_ = camera_.yaw * 0.017453292519943295;
            const double dirX_ = std::cos(yaw_) + camRight_ * std::sin(yaw_);
            const double dirY_ = std::sin(yaw_) - camRight_ * std::cos(yaw_);
            if (std::abs(dirX_) < 1.0e-9) {
                continue;
            }
            const double t_ = (0.0 - camera_.x) / dirX_;
            if (t_ <= 0.0) {
                continue;
            }
            const double worldY_ = camera_.y + t_ * dirY_;
            const double u_ = worldY_ + 3.0;
            int texelU_ = static_cast<int>(std::floor(std::fmod(u_ + 1600.0, 16.0)));
            const double depth_ = t_ * (dirX_ * std::cos(yaw_) + dirY_ * std::sin(yaw_));
            const double worldZ_ =
                camera_.z + (25.0 - (static_cast<double>(y_) + 0.5)) * depth_ / focal_;
            const double v_ = 72.0 - worldZ_ - 2.0;
            int texelV_ = static_cast<int>(std::floor(std::fmod(v_ + 1600.0, 16.0)));
            if (std::abs(u_ - std::round(u_)) < 0.03 || std::abs(v_ - std::round(v_)) < 0.03) {
                continue;
            }
            ++compared_;
            CHECK_EQ(hit_.texelU, texelU_);
            CHECK_EQ(hit_.texelV, texelV_);
            (void)level_;
        }
    }
    CHECK(compared_ > 0);
}

TEST(ScratchStorageIsReusable)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    renderer_.render(*framebuffer_, scene_, lookCamera(64.0, 64.0, 41.0, 0.0));
    const std::size_t clipCap_ = renderer_.clipCapacity();
    const std::size_t walkCap_ = renderer_.walkCapacity();
    renderer_.render(*framebuffer_, scene_, lookCamera(64.0, 64.0, 41.0, 10.0));
    CHECK_EQ(renderer_.clipCapacity(), clipCap_);
    CHECK_EQ(renderer_.walkCapacity(), walkCap_);
}

TEST(CameraOutsideMapDoesNotCrash)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(48, 32, 56);
    CHECK(framebuffer_.has_value());
    framebuffer_->fillRaw(RasterForge::Color{1, 2, 3, 255});
    Render::Renderer renderer_;
    renderer_.render(*framebuffer_, scene_, lookCamera(-40.0, -40.0, 200.0, 45.0));
    renderer_.render(*framebuffer_, scene_, lookCamera(64.0, 64.0, -20.0, 0.0));
    renderer_.render(*framebuffer_, scene_, lookCamera(64.0, 64.0, 400.0, 90.0));
    CHECK(framebuffer_->width() == 48);
}

TEST(ReferenceRendererAgreesOnSquareAndSplitMaps)
{
    auto checkMap_ = [](const std::vector<WadBytes::LumpSpec>& lumps, View::Camera camera) {
        Loaded loaded_ = loadWad(lumps);
        Render::Scene scene_;
        std::string error_;
        CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
        auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
        CHECK(framebuffer_.has_value());
        Render::Renderer renderer_;
        std::vector<Render::SurfaceHit> rendered_;
        renderer_.render(*framebuffer_, scene_, camera, nullptr, &rendered_);
        std::vector<Render::SurfaceHit> reference_;
        RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera, 64, 40,
                                    reference_);
        const RenderTest::ReferenceStats stats_ =
            RenderTest::compareHits(rendered_, reference_, 64, 40);
        std::printf("    reference compared %d mismatches %d excluded %d\n", stats_.compared,
                    stats_.mismatches, stats_.excluded);
        CHECK(stats_.compared > 0);
        CHECK(stats_.excluded * 10 < 64 * 40);
        CHECK(stats_.mismatches * 20 <= stats_.compared);
        int walls_ = 0;
        for (const Render::SurfaceHit& hit_ : rendered_) {
            if (hit_.kind == Render::SurfaceKind::Middle || hit_.kind == Render::SurfaceKind::Upper ||
                hit_.kind == Render::SurfaceKind::Lower ||
                hit_.kind == Render::SurfaceKind::Fallback) {
                ++walls_;
            }
        }
        CHECK(walls_ > 0);
    };

    checkMap_(RenderFixture::texturedSquare(), lookCamera(16.3, 63.7, 20.4, 7.0));
    checkMap_(RenderFixture::texturedSquare(), lookCamera(61.2, 58.8, 39.6, 93.0));
    checkMap_(RenderFixture::texturedSplit(), lookCamera(24.4, 63.6, 41.2, 8.0));
    checkMap_(RenderFixture::texturedSquare(), lookCamera(10.2, 64.1, 41.0, 183.0));
}

TEST(NearPlaneWallStillRenders)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    Render::FrameStats stats_;
    renderer_.render(*framebuffer_, scene_, lookCamera(2.0, 64.0, 41.0, 180.0), &stats_);
    CHECK(stats_.pixelsWritten > 0);
}

TEST(PortalSplitDrawsUpperAndLower)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSplit());
    CHECK(loaded_.maps.maps()[0].bspUsable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 80);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(24.4, 63.6, 36.2, 8.0), nullptr, &hits_);
    bool upper_ = false;
    bool lower_ = false;
    bool middle_ = false;
    for (const Render::SurfaceHit& hit_ : hits_) {
        upper_ = upper_ || hit_.kind == Render::SurfaceKind::Upper;
        lower_ = lower_ || hit_.kind == Render::SurfaceKind::Lower;
        middle_ = middle_ || hit_.kind == Render::SurfaceKind::Middle;
    }
    CHECK(upper_);
    CHECK(lower_);
    CHECK(middle_);
}

TEST(LightingChangesWallColour)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto bright_ = RasterForge::Framebuffer::tryCreate(48, 32);
    CHECK(bright_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*bright_, scene_, lookCamera(16.3, 63.7, 20.4, 7.0), nullptr, &hits_);
    bool saw_ = false;
    for (int y_ = 0; y_ < 32 && !saw_; ++y_) {
        for (int x_ = 0; x_ < 48; ++x_) {
            const Render::SurfaceHit& hit_ =
                hits_[static_cast<std::size_t>(y_) * 48u + static_cast<std::size_t>(x_)];
            if (hit_.kind != Render::SurfaceKind::Middle) {
                continue;
            }
            const int table_ = scene_.lightTableFor(hit_.light);
            const Graphics::WallTexture* texture_ = loaded_.catalog.findTexture("WALLC");
            CHECK(texture_ != nullptr);
            const auto index_ = texture_->pixel(hit_.texelU, hit_.texelV);
            CHECK(index_.has_value());
            CHECK(bright_->pixel(x_, y_) == scene_.litColors(table_)[*index_]);
            saw_ = true;
            break;
        }
    }
    CHECK(saw_);
}

TEST(SharedRoundingIsStable)
{
    CHECK_EQ(Render::firstCoveredPixel(0.5), 0);
    CHECK_EQ(Render::firstCoveredPixel(0.499), 0);
}
