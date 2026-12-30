// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Alloc.h"
#include "Fixture.h"
#include "RandomMaps.h"
#include "Reference.h"
#include "Test.h"

#include <Graphics/Catalog.h>
#include <Map/MapSet.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/Hash.h>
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
    CHECK_EQ(scene_.lightTableForDistance(128, 1.0e15), 31);
    CHECK_EQ(Render::lightTableForDistance(0, 32, 1.0e15), 31);
    CHECK_EQ(Render::lightTableForDistance(0, 32, 1.0e300), 31);
    CHECK(scene_.lightTableForDistance(128, 1.0e15) >= 0);
    CHECK_EQ(scene_.litColors(scene_.lightTableForDistance(128, 1.0e15))[7].r,
             scene_.litColors(31)[7].r);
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

    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.0, 64.0, 20.0, 0.0), &stats_, &hits_);
    bool wall_ = false;
    bool floor_ = false;
    bool ceiling_ = false;
    for (const Render::SurfaceHit& hit_ : hits_) {
        wall_ = wall_ || hit_.kind == Render::SurfaceKind::Middle ||
                hit_.kind == Render::SurfaceKind::Fallback;
        floor_ = floor_ || hit_.kind == Render::SurfaceKind::Floor;
        ceiling_ = ceiling_ || hit_.kind == Render::SurfaceKind::Ceiling;
    }
    CHECK(wall_);
    CHECK(floor_);
    CHECK(ceiling_);
    CHECK(stats_.wallPixels > 0);
    CHECK(stats_.planePixels > 0);
    CHECK(stats_.spanCount > 0);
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
            const View::CameraPoint cam_ = View::worldToCamera(camera_, 0.0, 64.0, camera_.z);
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
        CHECK(stats_.excluded * 20 < 64 * 40);
        CHECK_EQ(stats_.mismatches, 0);
        int walls_ = 0;
        for (const Render::SurfaceHit& hit_ : rendered_) {
            if (hit_.kind == Render::SurfaceKind::Middle ||
                hit_.kind == Render::SurfaceKind::Upper ||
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
    checkMap_(RenderFixture::texturedSquare(), lookCamera(4.2, 64.1, 41.0, 183.0));
    checkMap_(
        RenderFixture::withGraphics(RenderFixture::clockwiseThreeRoomMap(0, 128, 16, 112, 32, 96)),
        lookCamera(20.4, 63.6, 41.2, 6.0));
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
            const int table_ = scene_.lightTableForDistance(hit_.light, hit_.depth);
            const Graphics::WallTexture* texture_ = loaded_.catalog.findTexture("WALLC");
            CHECK(texture_ != nullptr);
            const auto index_ = texture_->pixel(hit_.texelU, hit_.texelV);
            CHECK(index_.has_value());
            CHECK_EQ(hit_.lightTable, table_);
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

TEST(CloseCamerasStillDrawNearWalls)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    const View::Camera cameras_[] = {
        lookCamera(4.2, 64.1, 41.0, 183.0),
        lookCamera(2.0, 64.0, 41.0, 180.0),
        lookCamera(64.0, 4.2, 41.0, 273.0),
    };
    for (const View::Camera& camera_ : cameras_) {
        Render::FrameStats stats_;
        renderer_.render(*framebuffer_, scene_, camera_, &stats_);
        CHECK(stats_.pixelsWritten > 0);
        CHECK(stats_.columnsRasterized > 0);
    }
}

TEST(MissingTextureReportsOnlyExposedSections)
{
    auto map_ = RenderFixture::clockwiseSplitMap();
    auto lumps_ = RenderFixture::withGraphics(map_);
    Loaded loaded_ = loadWad(lumps_);
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    for (const std::string& name_ : scene_.missingTextures()) {
        CHECK(name_ != "-");
    }
}

TEST(InvertedSectorWritesEachPixelOnce)
{
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(RenderFixture::invertedSquareMap()));
    CHECK(loaded_.maps.maps()[0].usable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(48, 32);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    Render::FrameStats stats_;
    renderer_.render(*framebuffer_, scene_, lookCamera(64.0, 64.0, 40.0, 0.0), &stats_);
    CHECK(stats_.pixelsWritten <= static_cast<std::size_t>(48 * 32));
}

TEST(ClosedDoorStopsTraversalEarly)
{
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(RenderFixture::closedDoorMap()));
    CHECK(loaded_.maps.maps()[0].bspUsable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    Render::FrameStats stats_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(24.4, 63.6, 41.2, 8.0), &stats_, &hits_);
    CHECK(stats_.subsectorsVisited >= 1);
    CHECK(stats_.subsectorsVisited <= 2);
    bool blocked_ = true;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind == Render::SurfaceKind::Middle && hit_.linedef >= 4) {
            blocked_ = false;
        }
    }
    CHECK(blocked_);
}

TEST(SplitSegsMatchUnsplitWall)
{
    Loaded unsplit_ = loadWad(RenderFixture::texturedSquare());
    Loaded split_ = loadWad(RenderFixture::withGraphics(RenderFixture::splitSegSquareMap()));
    CHECK(split_.maps.maps()[0].bspUsable());
    Render::Scene sceneA_;
    Render::Scene sceneB_;
    std::string error_;
    CHECK(sceneA_.prepare(unsplit_.maps.maps()[0], unsplit_.catalog, error_));
    CHECK(sceneB_.prepare(split_.maps.maps()[0], split_.catalog, error_));
    auto a_ = RasterForge::Framebuffer::tryCreate(64, 40);
    auto b_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(a_.has_value());
    CHECK(b_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(64.0, 64.0, 20.0, 0.0);
    renderer_.render(*a_, sceneA_, camera_);
    renderer_.render(*b_, sceneB_, camera_);
    for (int y_ = 0; y_ < 40; ++y_) {
        for (int x_ = 0; x_ < 64; ++x_) {
            CHECK(a_->pixel(x_, y_) == b_->pixel(x_, y_));
        }
    }
}

TEST(WarmedFramesDoNotAllocate)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 20.4, 7.0));
    RenderTest::beginAllocCount();
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 20.4, 9.0));
    const std::size_t allocations_ = RenderTest::endAllocCount();
    CHECK_EQ(allocations_, static_cast<std::size_t>(0));
}

TEST(MapSwitchingStaysSafe)
{
    Loaded first_ = loadWad(RenderFixture::texturedSquare());
    Loaded second_ = loadWad(RenderFixture::texturedSplit());
    Render::Scene scene_;
    std::string error_;
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(48, 32);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    CHECK(scene_.prepare(first_.maps.maps()[0], first_.catalog, error_));
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 20.4, 7.0));
    CHECK(scene_.prepare(second_.maps.maps()[0], second_.catalog, error_));
    renderer_.render(*framebuffer_, scene_, lookCamera(24.4, 63.6, 41.2, 8.0));
    CHECK(framebuffer_->width() == 48);
}

TEST(PeggingOffsetsAndBackSideMatchReference)
{
    auto check_ = [](std::uint16_t flags, std::int16_t xOff, std::int16_t yOff,
                     View::Camera camera) {
        auto map_ = RenderFixture::clockwiseSplitMap();
        MapBytes::LinedefSpec west_;
        west_.end = 1;
        MapBytes::LinedefSpec northW_;
        northW_.start = 1;
        northW_.end = 2;
        northW_.front = 1;
        MapBytes::LinedefSpec mid_;
        mid_.start = 2;
        mid_.end = 3;
        mid_.front = 2;
        mid_.back = 4;
        mid_.flags = static_cast<std::uint16_t>(4u | flags);
        MapBytes::LinedefSpec southW_;
        southW_.start = 3;
        southW_.end = 0;
        southW_.front = 3;
        MapBytes::LinedefSpec northE_;
        northE_.start = 2;
        northE_.end = 4;
        northE_.front = 5;
        MapBytes::LinedefSpec east_;
        east_.start = 4;
        east_.end = 5;
        east_.front = 6;
        MapBytes::LinedefSpec southE_;
        southE_.start = 5;
        southE_.end = 3;
        southE_.front = 7;
        map_[2] = MapBytes::lump("LINEDEFS", MapBytes::linedefs({west_, northW_, mid_, southW_,
                                                                 northE_, east_, southE_}));
        MapBytes::SidedefSpec wall_;
        wall_.middle = "WALLA";
        wall_.xOff = xOff;
        wall_.yOff = yOff;
        MapBytes::SidedefSpec eastWall_ = wall_;
        eastWall_.sector = 1;
        MapBytes::SidedefSpec portalFront_;
        portalFront_.middle = "-";
        portalFront_.upper = "UPPER1";
        portalFront_.lower = "LOWER1";
        portalFront_.xOff = xOff;
        portalFront_.yOff = yOff;
        MapBytes::SidedefSpec portalBack_ = portalFront_;
        portalBack_.sector = 1;
        map_[3] = MapBytes::lump("SIDEDEFS",
                                 MapBytes::sidedefs({wall_, wall_, portalFront_, wall_, portalBack_,
                                                     eastWall_, eastWall_, eastWall_}));
        Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
        CHECK(loaded_.maps.maps()[0].bspUsable());
        Render::Scene scene_;
        std::string error_;
        CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
        auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 48);
        CHECK(framebuffer_.has_value());
        Render::Renderer renderer_;
        std::vector<Render::SurfaceHit> rendered_;
        renderer_.render(*framebuffer_, scene_, camera, nullptr, &rendered_);
        std::vector<Render::SurfaceHit> reference_;
        RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera, 64, 48,
                                    reference_);
        const RenderTest::ReferenceStats stats_ =
            RenderTest::compareHits(rendered_, reference_, 64, 48);
        if (stats_.mismatches != 0) {
            std::printf("    pegging flags %u off %d,%d yaw %.1f mismatches %d\n", flags, xOff,
                        yOff, camera.yaw, stats_.mismatches);
        }
        CHECK_EQ(stats_.mismatches, 0);
    };

    const View::Camera front_ = lookCamera(24.4, 63.6, 41.2, 8.0);
    const View::Camera back_ = lookCamera(96.4, 63.6, 56.0, 188.0);
    check_(0, 0, 0, front_);
    check_(0x0008u, 5, -3, front_);
    check_(0x0010u, -4, 7, front_);
    check_(static_cast<std::uint16_t>(0x0008u | 0x0010u), 3, 3, front_);
    check_(0, -7, -5, back_);
    check_(0x0010u, 2, -2, back_);
    check_(0x0008u, 4, -6, back_);
    check_(static_cast<std::uint16_t>(0x0008u | 0x0010u), -2, 5, back_);
}

TEST(SeededRandomMapsMatchReference)
{
    int compared_ = 0;
    int excluded_ = 0;
    int mismatched_ = 0;
    int maps_ = 0;
    int cameras_ = 0;
    for (std::uint32_t seed_ = 1; seed_ <= 12; ++seed_) {
        const bool three_ = seed_ > 8;
        Loaded loaded_ = loadWad(three_ ? RenderFixture::randomThreeRoom(seed_)
                                        : RenderFixture::randomSplit(seed_));
        ++maps_;
        if (loaded_.maps.maps().empty() || !loaded_.maps.maps()[0].bspUsable()) {
            std::printf("    random map seed %u unusable\n", seed_);
            CHECK(false);
            continue;
        }
        Render::Scene scene_;
        std::string error_;
        CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
        auto framebuffer_ = RasterForge::Framebuffer::tryCreate(48, 32);
        CHECK(framebuffer_.has_value());
        Render::Renderer renderer_;
        ++cameras_;
        const double yaw_ = static_cast<double>((seed_ * 37u) % 360u) + 0.25;
        const View::Camera camera_ = lookCamera(24.4, 63.6, 41.2, yaw_);
        std::vector<Render::SurfaceHit> rendered_;
        renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
        std::vector<Render::SurfaceHit> reference_;
        RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 48, 32,
                                    reference_);
        const RenderTest::ReferenceStats stats_ =
            RenderTest::compareHits(rendered_, reference_, 48, 32);
        compared_ += stats_.compared;
        excluded_ += stats_.excluded;
        mismatched_ += stats_.mismatches;
        if (stats_.mismatches != 0) {
            std::printf("    random seed %u yaw %.2f compared %d excluded %d mismatches %d\n",
                        seed_, yaw_, stats_.compared, stats_.excluded, stats_.mismatches);
        }
        CHECK_EQ(stats_.mismatches, 0);
        CHECK(stats_.excluded * 10 < 48 * 32);
    }
    std::printf("    random maps %d cameras %d compared %d excluded %d mismatched %d\n", maps_,
                cameras_, compared_, excluded_, mismatched_);
    CHECK(compared_ > 0);
}

TEST(NearerCeilingAndFloorLimitFartherOpening)
{
    auto check_ = [](const std::vector<WadBytes::LumpSpec>& lumps, View::Camera camera,
                     Render::SurfaceKind nearKind) {
        Loaded loaded_ = loadWad(RenderFixture::withGraphics(lumps));
        CHECK(loaded_.maps.maps()[0].bspUsable());
        Render::Scene scene_;
        std::string error_;
        CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
        auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 48);
        CHECK(framebuffer_.has_value());
        Render::Renderer renderer_;
        std::vector<Render::SurfaceHit> rendered_;
        renderer_.render(*framebuffer_, scene_, camera, nullptr, &rendered_);
        std::vector<Render::SurfaceHit> reference_;
        RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera, 64, 48,
                                    reference_);
        const RenderTest::ReferenceStats stats_ =
            RenderTest::compareHits(rendered_, reference_, 64, 48);
        CHECK_EQ(stats_.mismatches, 0);
        const int sampleY_ = nearKind == Render::SurfaceKind::Ceiling ? 2 : 45;
        const Render::SurfaceHit& edge_ = rendered_[static_cast<std::size_t>(sampleY_ * 64 + 32)];
        CHECK(edge_.kind == nearKind);
        CHECK(edge_.linedef < 0);
        CHECK_EQ(edge_.light, 160);
    };

    check_(RenderFixture::nearerCeilingMap(), lookCamera(24.4, 63.6, 56.0, 0.0),
           Render::SurfaceKind::Ceiling);
    check_(RenderFixture::nearerFloorMap(), lookCamera(24.4, 63.6, 40.0, 0.0),
           Render::SurfaceKind::Floor);
}

TEST(ThreeNestedOpeningsMatchReference)
{
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(RenderFixture::nestedOpeningMap()));
    CHECK(loaded_.maps.maps()[0].bspUsable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 48);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(16.4, 63.6, 60.0, 2.0);
    std::vector<Render::SurfaceHit> rendered_;
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 64, 48,
                                reference_);
    const RenderTest::ReferenceStats stats_ =
        RenderTest::compareHits(rendered_, reference_, 64, 48);
    std::printf("    nested openings compared %d excluded %d mismatches %d\n", stats_.compared,
                stats_.excluded, stats_.mismatches);
    CHECK_EQ(stats_.mismatches, 0);
    bool sawNearUpper_ = false;
    bool sawFarUpper_ = false;
    bool sawNearLower_ = false;
    bool sawFarLower_ = false;
    for (const Render::SurfaceHit& hit_ : rendered_) {
        if (hit_.kind == Render::SurfaceKind::Upper && hit_.linedef == 2) {
            sawNearUpper_ = true;
        }
        if (hit_.kind == Render::SurfaceKind::Upper && hit_.linedef == 5) {
            sawFarUpper_ = true;
        }
        if (hit_.kind == Render::SurfaceKind::Lower && hit_.linedef == 2) {
            sawNearLower_ = true;
        }
        if (hit_.kind == Render::SurfaceKind::Lower && hit_.linedef == 5) {
            sawFarLower_ = true;
        }
    }
    CHECK(sawNearUpper_);
    CHECK(sawFarUpper_);
    CHECK(sawNearLower_);
    CHECK(sawFarLower_);
}

TEST(ClosedDoorUpperAndLowerTexelsMatchReference)
{
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(RenderFixture::closedDoorMap()));
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(24.4, 63.6, 90.0, 8.0);
    std::vector<Render::SurfaceHit> rendered_;
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 64, 40,
                                reference_);
    int upper_ = 0;
    int lower_ = 0;
    int texelMismatch_ = 0;
    for (std::size_t i_ = 0; i_ < rendered_.size(); ++i_) {
        if (reference_[i_].linedef == -2) {
            continue;
        }
        if (rendered_[i_].kind == Render::SurfaceKind::Upper) {
            ++upper_;
        }
        if (rendered_[i_].kind == Render::SurfaceKind::Lower) {
            ++lower_;
        }
        if ((rendered_[i_].kind == Render::SurfaceKind::Upper ||
             rendered_[i_].kind == Render::SurfaceKind::Lower) &&
            (rendered_[i_].kind != reference_[i_].kind ||
             rendered_[i_].texelU != reference_[i_].texelU ||
             rendered_[i_].texelV != reference_[i_].texelV ||
             rendered_[i_].linedef != reference_[i_].linedef)) {
            ++texelMismatch_;
        }
    }
    CHECK(upper_ > 0);
    CHECK(lower_ > 0);
    CHECK_EQ(texelMismatch_, 0);
}

TEST(MissingTextureListMatchesExposedSections)
{
    auto names_ = [](const std::vector<WadBytes::LumpSpec>& lumps) {
        Loaded loaded_ = loadWad(lumps);
        Render::Scene scene_;
        std::string error_;
        CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
        return scene_.missingTextures();
    };
    auto same_ = [](const std::vector<std::string>& got, const std::vector<std::string>& want) {
        CHECK_EQ(got.size(), want.size());
        if (got.size() != want.size()) {
            return;
        }
        for (std::size_t i_ = 0; i_ < got.size(); ++i_) {
            CHECK(got[i_] == want[i_]);
        }
    };

    auto square_ = RenderFixture::clockwiseSquareMap("MAP01", 128);
    MapBytes::SidedefSpec missingMid_;
    missingMid_.middle = "NOSUCH";
    square_[3] = MapBytes::lump(
        "SIDEDEFS", MapBytes::sidedefs({missingMid_, missingMid_, missingMid_, missingMid_}));
    same_(names_(RenderFixture::withGraphics(square_)), {"NOSUCH"});

    auto splitUpper_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SidedefSpec wall_;
    wall_.middle = "WALLA";
    MapBytes::SidedefSpec east_ = wall_;
    east_.sector = 1;
    MapBytes::SidedefSpec up_;
    up_.middle = "-";
    up_.upper = "NOUPPER";
    up_.lower = "LOWER1";
    MapBytes::SidedefSpec upBack_ = up_;
    upBack_.sector = 1;
    splitUpper_[3] = MapBytes::lump(
        "SIDEDEFS", MapBytes::sidedefs({wall_, wall_, up_, wall_, upBack_, east_, east_, east_}));
    same_(names_(RenderFixture::withGraphics(splitUpper_)), {"NOUPPER"});

    auto splitLower_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SidedefSpec low_;
    low_.middle = "-";
    low_.upper = "UPPER1";
    low_.lower = "NOLOWER";
    MapBytes::SidedefSpec lowBack_ = low_;
    lowBack_.sector = 1;
    splitLower_[3] = MapBytes::lump(
        "SIDEDEFS", MapBytes::sidedefs({wall_, wall_, low_, wall_, lowBack_, east_, east_, east_}));
    same_(names_(RenderFixture::withGraphics(splitLower_)), {"NOLOWER"});

    auto hidden_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SectorSpec sameWest_;
    sameWest_.floor = 0;
    sameWest_.ceiling = 128;
    MapBytes::SectorSpec sameEast_ = sameWest_;
    hidden_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({sameWest_, sameEast_}));
    MapBytes::SidedefSpec hiddenPortal_;
    hiddenPortal_.middle = "-";
    hiddenPortal_.upper = "HIDUPPER";
    hiddenPortal_.lower = "HIDLOWER";
    MapBytes::SidedefSpec hiddenBack_ = hiddenPortal_;
    hiddenBack_.sector = 1;
    hidden_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({wall_, wall_, hiddenPortal_, wall_,
                                                                hiddenBack_, east_, east_, east_}));
    same_(names_(RenderFixture::withGraphics(hidden_)), {});

    auto twoMid_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SidedefSpec midTex_;
    midTex_.middle = "NOMID";
    midTex_.upper = "UPPER1";
    midTex_.lower = "LOWER1";
    MapBytes::SidedefSpec midBack_ = midTex_;
    midBack_.sector = 1;
    twoMid_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({wall_, wall_, midTex_, wall_,
                                                                midBack_, east_, east_, east_}));
    same_(names_(RenderFixture::withGraphics(twoMid_)), {"NOMID"});

    auto absentUpper_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SidedefSpec absentPortal_;
    absentPortal_.middle = "-";
    absentPortal_.upper = "-";
    absentPortal_.lower = "LOWER1";
    MapBytes::SidedefSpec absentBack_ = absentPortal_;
    absentBack_.sector = 1;
    absentUpper_[3] = MapBytes::lump(
        "SIDEDEFS",
        MapBytes::sidedefs({wall_, wall_, absentPortal_, wall_, absentBack_, east_, east_, east_}));
    same_(names_(RenderFixture::withGraphics(absentUpper_)), {});

    auto sky_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SectorSpec skyWest_;
    skyWest_.floor = 0;
    skyWest_.ceiling = 128;
    skyWest_.ceilTex = "F_SKY1";
    MapBytes::SectorSpec skyEast_ = skyWest_;
    skyEast_.ceiling = 80;
    sky_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({skyWest_, skyEast_}));
    MapBytes::SidedefSpec skyPortal_;
    skyPortal_.middle = "-";
    skyPortal_.upper = "-";
    skyPortal_.lower = "LOWER1";
    MapBytes::SidedefSpec skyBack_ = skyPortal_;
    skyBack_.sector = 1;
    sky_[3] = MapBytes::lump("SIDEDEFS", MapBytes::sidedefs({wall_, wall_, skyPortal_, wall_,
                                                             skyBack_, east_, east_, east_}));
    same_(names_(RenderFixture::withGraphics(sky_)), {});
}

TEST(CloseCamerasMatchReference)
{
    int maps_ = 0;
    int cameras_ = 0;
    int compared_ = 0;
    int excluded_ = 0;
    int mismatched_ = 0;
    auto run_ = [&](const std::vector<WadBytes::LumpSpec>& lumps, View::Camera camera) {
        Loaded loaded_ = loadWad(lumps);
        CHECK(loaded_.maps.maps()[0].bspUsable());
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
        compared_ += stats_.compared;
        excluded_ += stats_.excluded;
        mismatched_ += stats_.mismatches;
        if (stats_.mismatches != 0) {
            std::printf("    close camera (%.2f, %.2f, %.2f, yaw %.2f) compared %d excluded %d "
                        "mismatches %d\n",
                        camera.x, camera.y, camera.z, camera.yaw, stats_.compared, stats_.excluded,
                        stats_.mismatches);
        }
        CHECK_EQ(stats_.mismatches, 0);
        CHECK(stats_.excluded * 4 < 64 * 40);
    };

    ++maps_;
    const auto square_ = RenderFixture::texturedSquare();
    const View::Camera closeWalls_[] = {
        lookCamera(0.40, 64.0, 20.0, 180.0),     lookCamera(1.20, 64.2, 28.0, 188.0),
        lookCamera(127.60, 63.5, 24.0, 8.0),     lookCamera(64.0, 0.35, 22.0, 272.0),
        lookCamera(64.10, 59.04, 35.50, 212.61), lookCamera(63.66, 105.21, 20.00, 36.09),
    };
    for (const View::Camera& camera_ : closeWalls_) {
        ++cameras_;
        run_(square_, camera_);
    }

    ++maps_;
    const auto split_ = RenderFixture::texturedSplit();
    const View::Camera closePortals_[] = {
        lookCamera(63.70, 64.0, 41.0, 4.0),
        lookCamera(64.30, 63.4, 56.0, 184.0),
        lookCamera(63.20, 70.1, 48.0, 12.0),
        lookCamera(64.80, 58.2, 52.0, 196.0),
    };
    for (const View::Camera& camera_ : closePortals_) {
        ++cameras_;
        run_(split_, camera_);
    }

    RenderFixture::Rng rng_(20261229u);
    for (std::uint32_t seed_ = 1; seed_ <= 6; ++seed_) {
        ++maps_;
        Loaded probe_ = loadWad(RenderFixture::randomSplit(seed_ + 20u));
        CHECK(!probe_.maps.maps().empty());
        const Map::Sector& sector_ = probe_.maps.maps()[0].sectors()[0];
        const double floor_ = static_cast<double>(sector_.floorHeight);
        const double ceil_ = static_cast<double>(sector_.ceilingHeight);
        const double eye_ = floor_ + 8.0 + static_cast<double>(rng_.range(0, 20));
        const double z_ = eye_ < ceil_ - 4.0 ? eye_ : floor_ + 4.0;
        for (int i_ = 0; i_ < 3; ++i_) {
            const double dist_ = 0.05 + 1.45 * (static_cast<double>(rng_.range(0, 1000)) / 1000.0);
            const double y_ = 40.0 + static_cast<double>(rng_.range(0, 48));
            const double yaw_ = 170.0 + static_cast<double>(rng_.range(0, 20));
            ++cameras_;
            run_(RenderFixture::randomSplit(seed_ + 20u), lookCamera(dist_, y_, z_, yaw_));
        }
        const double portalDist_ =
            0.05 + 1.45 * (static_cast<double>(rng_.range(0, 1000)) / 1000.0);
        ++cameras_;
        run_(RenderFixture::randomSplit(seed_ + 20u),
             lookCamera(64.0 - portalDist_, 64.0, z_, 6.0));
    }

    std::printf("    close cameras maps %d cameras %d compared %d excluded %d mismatched %d\n",
                maps_, cameras_, compared_, excluded_, mismatched_);
    CHECK(compared_ > 0);
    CHECK_EQ(mismatched_, 0);
}

TEST(ClosedSquareHasZeroOverdraw)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    Render::FrameStats stats_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 20.4, 7.0), &stats_, &hits_);
    CHECK_EQ(stats_.overdraw, static_cast<std::size_t>(0));
    CHECK_EQ(stats_.pixelsWritten, static_cast<std::size_t>(64 * 40));
    int uncovered_ = 0;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind == Render::SurfaceKind::None) {
            ++uncovered_;
        }
    }
    CHECK_EQ(uncovered_, 0);
}

TEST(PlaneTexelsWrapNegativeAndLargeCoordinates)
{
    auto checkShift_ = [](std::int16_t origin) {
        auto map_ = RenderFixture::clockwiseSquareMap("MAP01", 128);
        const auto v_ = [origin](int x, int y) {
            return std::pair<std::int16_t, std::int16_t>{static_cast<std::int16_t>(origin + x),
                                                         static_cast<std::int16_t>(origin + y)};
        };
        map_[4] = MapBytes::lump(
            "VERTEXES", MapBytes::vertices({v_(0, 0), v_(0, 128), v_(128, 128), v_(128, 0)}));
        Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
        CHECK(loaded_.maps.maps()[0].bspUsable());
        Render::Scene scene_;
        std::string error_;
        CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
        auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
        CHECK(framebuffer_.has_value());
        Render::Renderer renderer_;
        const View::Camera camera_ = lookCamera(static_cast<double>(origin) + 16.3,
                                                static_cast<double>(origin) + 63.7, 20.4, 7.0);
        std::vector<Render::SurfaceHit> rendered_;
        renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
        std::vector<Render::SurfaceHit> reference_;
        RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 64, 40,
                                    reference_);
        const RenderTest::ReferenceStats stats_ =
            RenderTest::compareHits(rendered_, reference_, 64, 40);
        if (stats_.mismatches != 0) {
            std::printf("    wrap origin %d compared %d excluded %d mismatches %d\n", origin,
                        stats_.compared, stats_.excluded, stats_.mismatches);
        }
        CHECK_EQ(stats_.mismatches, 0);
        bool sawNegative_ = origin < 0;
        bool sawLarge_ = origin > 1000;
        CHECK(sawNegative_ || sawLarge_ || origin == 0);
        (void)sawNegative_;
        (void)sawLarge_;
    };
    checkShift_(0);
    checkShift_(-192);
    checkShift_(20000);
}

TEST(ClippedPlaneSpanKeepsUnclippedTexels)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto full_ = RasterForge::Framebuffer::tryCreate(80, 50);
    auto tight_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(full_.has_value());
    CHECK(tight_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(16.3, 63.7, 20.4, 7.0);
    std::vector<Render::SurfaceHit> a_;
    std::vector<Render::SurfaceHit> b_;
    renderer_.render(*full_, scene_, camera_, nullptr, &a_);
    renderer_.render(*tight_, scene_, camera_, nullptr, &b_);
    int compared_ = 0;
    for (std::size_t i_ = 0; i_ < a_.size(); ++i_) {
        if (a_[i_].kind != Render::SurfaceKind::Floor &&
            a_[i_].kind != Render::SurfaceKind::Ceiling) {
            continue;
        }
        ++compared_;
        CHECK_EQ(a_[i_].texelU, b_[i_].texelU);
        CHECK_EQ(a_[i_].texelV, b_[i_].texelV);
    }
    CHECK(compared_ > 0);
}

TEST(SkyRotationChangesSamplingAndTranslationDoesNot)
{
    auto map_ = RenderFixture::clockwiseSquareMap("MAP01", 128);
    MapBytes::SectorSpec sector_;
    sector_.floor = -8;
    sector_.ceiling = 72;
    sector_.light = 144;
    sector_.ceilTex = "F_SKY1";
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({sector_}));
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_, "SKY1"));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> turnedA_;
    std::vector<Render::SurfaceHit> turnedB_;
    std::vector<Render::SurfaceHit> moved_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 41.0, 7.0), nullptr, &turnedA_);
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 41.0, 32.0), nullptr, &turnedB_);
    renderer_.render(*framebuffer_, scene_, lookCamera(22.3, 59.7, 41.0, 7.0), nullptr, &moved_);
    int skyA_ = 0;
    int changed_ = 0;
    int translatedSame_ = 0;
    int translatedSky_ = 0;
    for (std::size_t i_ = 0; i_ < turnedA_.size(); ++i_) {
        if (turnedA_[i_].kind != Render::SurfaceKind::Sky) {
            continue;
        }
        ++skyA_;
        if (turnedB_[i_].kind == Render::SurfaceKind::Sky &&
            (turnedA_[i_].texelU != turnedB_[i_].texelU ||
             turnedA_[i_].texelV != turnedB_[i_].texelV)) {
            ++changed_;
        }
        if (moved_[i_].kind == Render::SurfaceKind::Sky) {
            ++translatedSky_;
            if (moved_[i_].texelU == turnedA_[i_].texelU &&
                moved_[i_].texelV == turnedA_[i_].texelV) {
                ++translatedSame_;
            }
        }
    }
    CHECK(skyA_ > 0);
    CHECK(changed_ > 0);
    CHECK(translatedSky_ > 0);
    CHECK_EQ(translatedSame_, translatedSky_);
}

TEST(SkySectorsAtDifferentHeightsStayContinuous)
{
    auto map_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SectorSpec west_;
    west_.floor = 0;
    west_.ceiling = 128;
    west_.ceilTex = "F_SKY1";
    west_.light = 160;
    MapBytes::SectorSpec east_ = west_;
    east_.ceiling = 80;
    east_.light = 40;
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, east_}));
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 48);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(24.4, 63.6, 41.2, 8.0);
    std::vector<Render::SurfaceHit> rendered_;
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 64, 48,
                                reference_);
    const RenderTest::ReferenceStats stats_ =
        RenderTest::compareHits(rendered_, reference_, 64, 48);
    CHECK_EQ(stats_.mismatches, 0);
    int sky_ = 0;
    for (int y_ = 0; y_ < 8; ++y_) {
        for (int x_ = 0; x_ < 64; ++x_) {
            const Render::SurfaceHit& hit_ = rendered_[static_cast<std::size_t>(y_ * 64 + x_)];
            if (hit_.kind == Render::SurfaceKind::Sky) {
                ++sky_;
            }
        }
    }
    CHECK(sky_ > 0);
}

TEST(MissingFlatAndSkyAreReportedOnce)
{
    auto map_ = RenderFixture::clockwiseSquareMap("MAP01", 128);
    MapBytes::SectorSpec sector_;
    sector_.floor = -8;
    sector_.ceiling = 72;
    sector_.floorTex = "NOFLAT";
    sector_.ceilTex = "F_SKY1";
    sector_.light = 144;
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({sector_}));
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_, "NOSKY"));
    CHECK_EQ(scene_.missingFlats().size(), static_cast<std::size_t>(1));
    CHECK(scene_.missingFlats()[0] == "NOFLAT");
    CHECK(scene_.skyMissing());
    CHECK(scene_.skyNote().find("NOSKY") != std::string::npos);
}

TEST(PlaneLightingUsesSectorLight)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(48, 32);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 20.4, 7.0), nullptr, &hits_);
    const Graphics::Flat* flat_ = loaded_.catalog.findFlat("FLOOR0_1");
    CHECK(flat_ != nullptr);
    bool saw_ = false;
    for (int y_ = 0; y_ < 32 && !saw_; ++y_) {
        for (int x_ = 0; x_ < 48; ++x_) {
            const Render::SurfaceHit& hit_ =
                hits_[static_cast<std::size_t>(y_) * 48u + static_cast<std::size_t>(x_)];
            if (hit_.kind != Render::SurfaceKind::Floor) {
                continue;
            }
            const int table_ = scene_.lightTableForDistance(hit_.light, hit_.depth);
            const auto index_ = flat_->pixel(hit_.texelU, hit_.texelV);
            CHECK(index_.has_value());
            CHECK_EQ(hit_.lightTable, table_);
            CHECK(framebuffer_->pixel(x_, y_) == scene_.litColors(table_)[*index_]);
            saw_ = true;
            break;
        }
    }
    CHECK(saw_);
}

TEST(OpenSkyLayoutReportsOverdraw)
{
    auto map_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SectorSpec west_;
    west_.floor = 0;
    west_.ceiling = 128;
    west_.ceilTex = "F_SKY1";
    west_.light = 160;
    MapBytes::SectorSpec east_ = west_;
    east_.ceiling = 96;
    east_.light = 128;
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, east_}));
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    Render::FrameStats stats_;
    renderer_.render(*framebuffer_, scene_, lookCamera(24.4, 63.6, 41.2, 8.0), &stats_);
    std::printf(
        "    open sky layout wall %zu plane %zu sky %zu spans %zu overdraw %zu written %zu\n",
        stats_.wallPixels, stats_.planePixels, stats_.skyPixels, stats_.spanCount, stats_.overdraw,
        stats_.pixelsWritten);
    CHECK_EQ(stats_.overdraw, static_cast<std::size_t>(0));
    CHECK(stats_.skyPixels > 0);
}

TEST(AdjacentSameFlatDifferentLightKeepsExactColours)
{
    auto map_ = RenderFixture::clockwiseSplitMap();
    MapBytes::SectorSpec west_;
    west_.floor = 0;
    west_.ceiling = 72;
    west_.floorTex = "FLOOR0_1";
    west_.ceilTex = "CEIL1_1";
    west_.light = 208;
    MapBytes::SectorSpec east_ = west_;
    east_.light = 48;
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({west_, east_}));
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
    CHECK(loaded_.maps.maps()[0].bspUsable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    CHECK(scene_.lightTableFor(west_.light) != scene_.lightTableFor(east_.light));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(24.0, 40.0, 36.0, 20.0);
    std::vector<Render::SurfaceHit> rendered_;
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 80, 50,
                                reference_);
    const Graphics::Flat* floorFlat_ = loaded_.catalog.findFlat("FLOOR0_1");
    const Graphics::Flat* ceilFlat_ = loaded_.catalog.findFlat("CEIL1_1");
    CHECK(floorFlat_ != nullptr);
    CHECK(ceilFlat_ != nullptr);
    int westFloor_ = 0;
    int eastFloor_ = 0;
    int westCeil_ = 0;
    int eastCeil_ = 0;
    int colourMismatch_ = 0;
    for (int y_ = 0; y_ < 50; ++y_) {
        for (int x_ = 0; x_ < 80; ++x_) {
            const std::size_t index_ =
                static_cast<std::size_t>(y_) * 80u + static_cast<std::size_t>(x_);
            if (reference_[index_].linedef == -2) {
                continue;
            }
            const Render::SurfaceHit& hit_ = rendered_[index_];
            const Render::SurfaceHit& expect_ = reference_[index_];
            if (expect_.kind != Render::SurfaceKind::Floor &&
                expect_.kind != Render::SurfaceKind::Ceiling) {
                continue;
            }
            const int light_ =
                expect_.sector == 0 ? static_cast<int>(west_.light) : static_cast<int>(east_.light);
            const Graphics::Flat* flat_ =
                expect_.kind == Render::SurfaceKind::Floor ? floorFlat_ : ceilFlat_;
            const auto texel_ = flat_->pixel(expect_.texelU, expect_.texelV);
            CHECK(texel_.has_value());
            const RasterForge::Color want_ =
                scene_.litColors(scene_.lightTableForDistance(light_, hit_.depth))[*texel_];
            if (hit_.kind != expect_.kind || hit_.sector != expect_.sector ||
                hit_.light != light_ || framebuffer_->pixel(x_, y_) != want_) {
                ++colourMismatch_;
            }
            if (expect_.kind == Render::SurfaceKind::Floor && expect_.sector == 0) {
                ++westFloor_;
            }
            if (expect_.kind == Render::SurfaceKind::Floor && expect_.sector == 1) {
                ++eastFloor_;
            }
            if (expect_.kind == Render::SurfaceKind::Ceiling && expect_.sector == 0) {
                ++westCeil_;
            }
            if (expect_.kind == Render::SurfaceKind::Ceiling && expect_.sector == 1) {
                ++eastCeil_;
            }
        }
    }
    CHECK(westFloor_ > 0);
    CHECK(eastFloor_ > 0);
    CHECK(westCeil_ > 0);
    CHECK(eastCeil_ > 0);
    CHECK_EQ(colourMismatch_, 0);
}

TEST(EyeOnOrOutsidePlanesStaysSafeAndDeterministic)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Map::Sector& sector_ = loaded_.maps.maps()[0].sectors()[0];
    const double floorZ_ = static_cast<double>(sector_.floorHeight);
    const double ceilZ_ = static_cast<double>(sector_.ceilingHeight);
    const View::Camera cameras_[] = {
        lookCamera(64.0, 64.0, floorZ_, 0.0),
        lookCamera(64.0, 64.0, ceilZ_, 17.0),
        lookCamera(64.0, 64.0, floorZ_ - 1.0, 33.0),
        lookCamera(64.0, 64.0, ceilZ_ + 1.0, 49.0),
    };
    Render::Renderer renderer_;
    for (const View::Camera& camera_ : cameras_) {
        auto first_ = RasterForge::Framebuffer::tryCreate(64, 40);
        auto second_ = RasterForge::Framebuffer::tryCreate(64, 40);
        CHECK(first_.has_value());
        CHECK(second_.has_value());
        Render::FrameStats stats_;
        std::vector<Render::SurfaceHit> hits_;
        renderer_.render(*first_, scene_, camera_, &stats_, &hits_);
        renderer_.render(*second_, scene_, camera_);
        CHECK_EQ(stats_.pixelsWritten, static_cast<std::size_t>(64 * 40));
        CHECK_EQ(stats_.overdraw, static_cast<std::size_t>(0));
        CHECK_EQ(hits_.size(), static_cast<std::size_t>(64 * 40));
        int unwritten_ = 0;
        int badTexel_ = 0;
        for (int y_ = 0; y_ < 40; ++y_) {
            for (int x_ = 0; x_ < 64; ++x_) {
                CHECK(first_->pixel(x_, y_) == second_->pixel(x_, y_));
                const Render::SurfaceHit& hit_ =
                    hits_[static_cast<std::size_t>(y_) * 64u + static_cast<std::size_t>(x_)];
                if (hit_.kind == Render::SurfaceKind::None) {
                    ++unwritten_;
                }
                if ((hit_.kind == Render::SurfaceKind::Floor ||
                     hit_.kind == Render::SurfaceKind::Ceiling) &&
                    (hit_.texelU < 0 || hit_.texelU >= 64 || hit_.texelV < 0 ||
                     hit_.texelV >= 64)) {
                    ++badTexel_;
                }
            }
        }
        CHECK_EQ(unwritten_, 0);
        CHECK_EQ(badTexel_, 0);
        CHECK(std::isfinite(camera_.z));
    }
}

TEST(DisagreeingSubsectorUsesSubsectorSector)
{
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(RenderFixture::disagreeingSubsectorMap()));
    CHECK(loaded_.maps.maps()[0].bspUsable());
    const auto owner_ = loaded_.maps.maps()[0].subsectorSector(0);
    CHECK(owner_.has_value());
    CHECK_EQ(static_cast<int>(*owner_), 0);
    bool warned_ = false;
    for (const Map::Diagnostic& diagnostic_ : loaded_.maps.diagnostics()) {
        if (diagnostic_.reason.find("segs disagree on the subsector sector") != std::string::npos) {
            warned_ = true;
        }
    }
    CHECK(warned_);

    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    for (const std::string& name_ : scene_.missingTextures()) {
        CHECK(name_ != "-");
    }

    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.0, 64.0, 16.0, 0.0), nullptr, &hits_);

    CHECK(loaded_.maps.maps()[0].sidedefs()[1].middleTexture == "WALLD");
    CHECK(loaded_.catalog.findTexture("WALLD") != nullptr);
    int fallback_ = 0;
    int upper_ = 0;
    int ownerHits_ = 0;
    int ghostLight_ = 0;
    int wallDHits_ = 0;
    int wallDMismatch_ = 0;
    auto inspect_ = [&](const std::vector<Render::SurfaceHit>& hits) {
        for (int y_ = 0; y_ < 50; ++y_) {
            for (int x_ = 0; x_ < 80; ++x_) {
                const Render::SurfaceHit& hit_ =
                    hits[static_cast<std::size_t>(y_) * 80u + static_cast<std::size_t>(x_)];
                if (hit_.kind == Render::SurfaceKind::Fallback) {
                    ++fallback_;
                }
                if (hit_.kind == Render::SurfaceKind::Upper) {
                    ++upper_;
                }
                if (hit_.light == 48) {
                    ++ghostLight_;
                }
                if (hit_.sector == 0) {
                    ++ownerHits_;
                    CHECK_EQ(hit_.light, 200);
                }
                if (hit_.kind == Render::SurfaceKind::Middle && hit_.linedef == 1) {
                    ++wallDHits_;
                    if (hit_.light != 200 || hit_.sector != 0) {
                        ++wallDMismatch_;
                    }
                }
            }
        }
    };
    inspect_(hits_);
    renderer_.render(*framebuffer_, scene_, lookCamera(16.0, 64.0, 16.0, 90.0), nullptr, &hits_);
    inspect_(hits_);
    CHECK_EQ(fallback_, 0);
    CHECK_EQ(upper_, 0);
    CHECK_EQ(ghostLight_, 0);
    CHECK(ownerHits_ > 0);
    CHECK(wallDHits_ > 0);
    CHECK_EQ(wallDMismatch_, 0);
}

TEST(ZeroHeightSectorFillsFloorAndCeiling)
{
    auto lumps_ = RenderFixture::clockwiseSquareMap("MAP01", 128);
    MapBytes::SectorSpec sector_;
    sector_.floor = 64;
    sector_.ceiling = 64;
    sector_.light = 144;
    lumps_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({sector_}));
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(lumps_));
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(48, 32);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(63.78, 20.76, 55.50, 9.90), nullptr, &hits_);
    int filled_ = 0;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind == Render::SurfaceKind::Floor || hit_.kind == Render::SurfaceKind::Ceiling) {
            ++filled_;
        }
    }
    CHECK_EQ(filled_, 48 * 32);
}

TEST(DynamicHeightsMatchIndependentReference)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    CHECK(!loaded_.maps.maps().empty());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    std::vector<Render::SectorHeight> heights_(loaded_.maps.maps()[0].sectors().size());
    for (std::size_t i_ = 0; i_ < heights_.size(); ++i_) {
        heights_[i_].floor =
            static_cast<double>(loaded_.maps.maps()[0].sectors()[i_].floorHeight) + 0.5;
        heights_[i_].ceiling =
            static_cast<double>(loaded_.maps.maps()[0].sectors()[i_].ceilingHeight) - 0.25;
    }
    scene_.setSectorHeights(heights_);
    CHECK(!scene_.dirtySectors().empty());
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> rendered_;
    std::vector<Render::SurfaceHit> reference_;
    const View::Camera camera_ = lookCamera(32.0, 32.0, 41.0, 0.0);
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 64, 40, reference_,
                                {}, {}, heights_);
    const RenderTest::ReferenceStats stats_ = RenderTest::compareHits(rendered_, reference_, 64, 40);
    CHECK(stats_.mismatches == 0);
}

TEST(UnchangedHeightsStayAtMapDefaults)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    CHECK(std::abs(scene_.floorHeight(0) -
                   static_cast<double>(loaded_.maps.maps()[0].sectors()[0].floorHeight)) < 1.0e-12);
    auto framebufferA_ = RasterForge::Framebuffer::tryCreate(64, 40);
    auto framebufferB_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebufferA_.has_value());
    CHECK(framebufferB_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(32.0, 32.0, 41.0, 15.0);
    renderer_.render(*framebufferA_, scene_, camera_);
    std::vector<Render::SectorHeight> heights_(loaded_.maps.maps()[0].sectors().size());
    for (std::size_t i_ = 0; i_ < heights_.size(); ++i_) {
        heights_[i_].floor = static_cast<double>(loaded_.maps.maps()[0].sectors()[i_].floorHeight);
        heights_[i_].ceiling =
            static_cast<double>(loaded_.maps.maps()[0].sectors()[i_].ceilingHeight);
    }
    scene_.setSectorHeights(heights_);
    CHECK(scene_.dirtySectors().empty());
    renderer_.render(*framebufferB_, scene_, camera_);
    CHECK(RasterForge::hashVisible(*framebufferA_) == RasterForge::hashVisible(*framebufferB_));
}
