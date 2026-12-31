// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include "CollisionWorld.h"
#include "MapView.h"
#include "MapViewerSession.h"
#include "SpriteLoad.h"

#include "../Map/tests/MapBytes.h"

#include <Graphics/Catalog.h>
#include <Graphics/Patch.h>
#include <RasterForge/Framebuffer.h>
#include <RasterForge/Hash.h>
#include <Resources/ResourceManager.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifndef OBSIDIAN_MAPVIEW_PATH
#error "OBSIDIAN_MAPVIEW_PATH must name the map viewer executable"
#endif
#ifndef OBSIDIAN_SOURCE_DIR
#error "OBSIDIAN_SOURCE_DIR must name the repository root"
#endif

namespace {

struct TempFile {
    std::filesystem::path path;

    explicit TempFile(std::filesystem::path filePath) : path(std::move(filePath)) {}

    ~TempFile()
    {
        std::error_code ec_;
        std::filesystem::remove(path, ec_);
    }

    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;
};

std::string readAll(const std::filesystem::path& path)
{
    std::ifstream in_(path, std::ios::binary);
    std::ostringstream buffer_;
    buffer_ << in_.rdbuf();
    return buffer_.str();
}

int decodeExit(int status)
{
#ifdef _WIN32
    return status;
#else
    if (status < 0) {
        return 1;
    }
    return (status >> 8) & 0xff;
#endif
}

[[nodiscard]] std::string readEnv(const char* name)
{
#ifdef _MSC_VER
    char* value_ = nullptr;
    std::size_t length_ = 0;
    if (_dupenv_s(&value_, &length_, name) != 0 || value_ == nullptr) {
        return {};
    }
    std::string result_(value_);
    std::free(value_);
    return result_;
#else
    const char* value_ = std::getenv(name);
    return value_ == nullptr ? std::string{} : std::string(value_);
#endif
}

} // namespace

TEST(WorldToScreenPutsMapYUp)
{
    Obsidian::MapView view_;
    view_.setViewport(64, 64);
    view_.fit(0.0, 0.0, 32.0, 32.0);
    const Obsidian::ScreenPoint origin_ = view_.worldToScreen(0.0, 0.0);
    const Obsidian::ScreenPoint top_ = view_.worldToScreen(0.0, 32.0);
    CHECK(top_.y < origin_.y);
    const Obsidian::WorldPoint back_ = view_.screenToWorld(origin_.x, origin_.y);
    CHECK(std::abs(back_.x - 0.0) < 1e-9);
    CHECK(std::abs(back_.y - 0.0) < 1e-9);
}

TEST(ZoomAtCursorKeepsWorldPointUnderCursor)
{
    Obsidian::MapView view_;
    view_.setViewport(80, 60);
    view_.fit(-10.0, -10.0, 10.0, 10.0);
    const double sx_ = 20.0;
    const double sy_ = 15.0;
    const Obsidian::WorldPoint before_ = view_.screenToWorld(sx_, sy_);
    view_.zoomAt(sx_, sy_, 2.0);
    const Obsidian::WorldPoint after_ = view_.screenToWorld(sx_, sy_);
    CHECK(std::abs(before_.x - after_.x) < 1e-9);
    CHECK(std::abs(before_.y - after_.y) < 1e-9);
}

TEST(FitUsesViewportAndKeepsMapCentered)
{
    Obsidian::MapView view_;
    view_.setViewport(100, 50);
    view_.fit(0.0, 0.0, 40.0, 10.0);
    const Obsidian::ScreenPoint mid_ = view_.worldToScreen(20.0, 5.0);
    CHECK(std::abs(mid_.x - 50.0) < 1e-9);
    CHECK(std::abs(mid_.y - 25.0) < 1e-9);
    CHECK(view_.scale() > 0.0);
}

bool nearColor(const RasterForge::Framebuffer& framebuffer, int x, int y, RasterForge::Color color);

TEST(HeadlessSyntheticMapDrawsExactLinePixels)
{
    auto wad_ = WadBytes::build("PWAD", MapBytes::squareMap("MAP01", 0, 0, 32));
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-map"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    Obsidian::MapViewerConfig config_;
    config_.wadPath = wadFile_.path;
    config_.framebufferWidth = 64;
    config_.framebufferHeight = 64;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));

    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 64);
    CHECK(framebuffer_.has_value());
    session_.draw(*framebuffer_);

    const Obsidian::ScreenPoint a_ = session_.view().worldToScreen(0.0, 0.0);
    const Obsidian::ScreenPoint b_ = session_.view().worldToScreen(32.0, 0.0);
    const Obsidian::ScreenPoint west_ = session_.view().worldToScreen(0.0, 16.0);
    const int x0_ = static_cast<int>(std::llround(a_.x));
    const int y0_ = static_cast<int>(std::llround(a_.y));
    const int x1_ = static_cast<int>(std::llround(b_.x));
    CHECK(framebuffer_->pixel(x0_, y0_) == (RasterForge::Color{230, 230, 230, 255}));
    CHECK(nearColor(*framebuffer_, x1_, y0_, RasterForge::Color{230, 230, 230, 255}));
    CHECK(framebuffer_->pixel((x0_ + x1_) / 2, y0_) == (RasterForge::Color{230, 230, 230, 255}));
    CHECK(framebuffer_->pixel(static_cast<int>(std::llround(west_.x)),
                              static_cast<int>(std::llround(west_.y))) ==
          (RasterForge::Color{230, 230, 230, 255}));
    CHECK(session_.statusLine().find("MAP01") != std::string::npos);
}

TEST(MapviewPrintsCurrentMapDiagnosticsToTerminal)
{
    auto bad_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    bad_.erase(bad_.begin() + 4);
    auto good_ = MapBytes::squareMap("MAP02", 0, 0, 8);
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.insert(lumps_.end(), bad_.begin(), bad_.end());
    lumps_.insert(lumps_.end(), good_.begin(), good_.end());
    auto wad_ = WadBytes::build("PWAD", lumps_);

    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags"));
    const TempFile errFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags-err"));
    const TempFile outFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags-out"));
    const TempFile ppmFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags-ppm"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    std::string command_ = "\"";
    command_ += OBSIDIAN_MAPVIEW_PATH;
    command_ += "\" --headless --output \"";
    command_ += ppmFile_.path.string();
    command_ += "\" \"";
    command_ += wadFile_.path.string();
    command_ += "\" > \"";
    command_ += outFile_.path.string();
    command_ += "\" 2> \"";
    command_ += errFile_.path.string();
    command_ += "\"";
#ifdef _WIN32
    command_ = "\"" + command_ + "\"";
#endif
    const int exitCode_ = decodeExit(std::system(command_.c_str()));
    CHECK_EQ(exitCode_, 0);

    const std::string err_ = readAll(errFile_.path);
    CHECK(err_.find("MAP01") != std::string::npos);
    CHECK(err_.find("VERTEXES") != std::string::npos);
    CHECK(err_.find("required lump is missing") != std::string::npos);
    CHECK(std::filesystem::exists(ppmFile_.path));
}

int runMapview(const std::string& args, const std::filesystem::path& errPath,
               const std::filesystem::path& outPath)
{
    std::string command_ = "\"";
    command_ += OBSIDIAN_MAPVIEW_PATH;
    command_ += "\" ";
    command_ += args;
    command_ += " > \"";
    command_ += outPath.string();
    command_ += "\" 2> \"";
    command_ += errPath.string();
    command_ += "\"";
#ifdef _WIN32
    command_ = "\"" + command_ + "\"";
#endif
    return decodeExit(std::system(command_.c_str()));
}

TEST(MapviewOmitsOtherMapsDiagnostics)
{
    auto bad_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    bad_.erase(bad_.begin() + 4);
    auto good_ = MapBytes::squareMap("MAP02", 0, 0, 8);
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.insert(lumps_.end(), bad_.begin(), bad_.end());
    lumps_.insert(lumps_.end(), good_.begin(), good_.end());
    auto wad_ = WadBytes::build("PWAD", lumps_);

    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags-other"));
    const TempFile errFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags-other-err"));
    const TempFile outFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags-other-out"));
    const TempFile ppmFile_(WadBytes::uniqueTempPath("obsidian-mapview-diags-other-ppm"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    const std::string otherMap_ = "--headless --map MAP02 --output \"" + ppmFile_.path.string() +
                                  "\" \"" + wadFile_.path.string() + "\"";
    CHECK_EQ(runMapview(otherMap_, errFile_.path, outFile_.path), 0);
    const std::string otherErr_ = readAll(errFile_.path);
    CHECK(otherErr_.find("MAP01") == std::string::npos);
    CHECK(otherErr_.find("required lump is missing") == std::string::npos);
}

TEST(MapviewRejectsUnknownMapAndOutOfRangeIndex)
{
    auto first_ = MapBytes::squareMap("MAP01", 0, 0, 8);
    auto second_ = MapBytes::squareMap("E1M1", 16, 0, 8);
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.insert(lumps_.end(), first_.begin(), first_.end());
    lumps_.insert(lumps_.end(), second_.begin(), second_.end());
    auto wad_ = WadBytes::build("PWAD", lumps_);
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-select"));
    const TempFile errFile_(WadBytes::uniqueTempPath("obsidian-mapview-select-err"));
    const TempFile outFile_(WadBytes::uniqueTempPath("obsidian-mapview-select-out"));
    const TempFile ppmFile_(WadBytes::uniqueTempPath("obsidian-mapview-select-ppm"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    const std::string unknown_ = "--headless --map NOSUCH --output \"" + ppmFile_.path.string() +
                                 "\" \"" + wadFile_.path.string() + "\"";
    CHECK(runMapview(unknown_, errFile_.path, outFile_.path) != 0);
    const std::string unknownErr_ = readAll(errFile_.path);
    CHECK(unknownErr_.find("unknown map") != std::string::npos);

    const std::string badIndex_ = "--headless --index 9 --output \"" + ppmFile_.path.string() +
                                  "\" \"" + wadFile_.path.string() + "\"";
    CHECK(runMapview(badIndex_, errFile_.path, outFile_.path) != 0);
    CHECK(readAll(errFile_.path).find("out of range") != std::string::npos);

    const std::string caseName_ = "--headless --map e1m1 --output \"" + ppmFile_.path.string() +
                                  "\" \"" + wadFile_.path.string() + "\"";
    CHECK_EQ(runMapview(caseName_, errFile_.path, outFile_.path), 0);
    CHECK(readAll(outFile_.path).find("E1M1") != std::string::npos);
}

TEST(MapviewPrintsUsageToStderrOnCliError)
{
    const TempFile errFile_(WadBytes::uniqueTempPath("obsidian-mapview-cli-err"));
    const TempFile outFile_(WadBytes::uniqueTempPath("obsidian-mapview-cli-out"));
    CHECK(runMapview("--bogus", errFile_.path, outFile_.path) != 0);
    const std::string err_ = readAll(errFile_.path);
    CHECK(err_.find("unknown argument") != std::string::npos);
    CHECK(err_.find("Usage:") != std::string::npos);
    CHECK(err_.find("WASD move") != std::string::npos);
    CHECK(readAll(outFile_.path).empty());
}

TEST(MalformedBspKeepsTopDownViewerUsable)
{
    auto lumps_ = MapBytes::squareMap("MAP01", 0, 0, 32);
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-nobsp"));
    auto wad_ = WadBytes::build("PWAD", lumps_);
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    Obsidian::MapViewerConfig config_;
    config_.wadPath = wadFile_.path;
    config_.framebufferWidth = 64;
    config_.framebufferHeight = 64;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(session_.maps().maps()[0].usable());
    CHECK(!session_.maps().maps()[0].bspUsable());

    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 64);
    CHECK(framebuffer_.has_value());
    session_.draw(*framebuffer_);
    const Obsidian::ScreenPoint a_ = session_.view().worldToScreen(0.0, 0.0);
    CHECK(framebuffer_->pixel(static_cast<int>(std::llround(a_.x)),
                              static_cast<int>(std::llround(a_.y))) ==
          (RasterForge::Color{230, 230, 230, 255}));

    session_.handle(Obsidian::MapViewerKey::ToggleView);
    session_.draw(*framebuffer_);
    CHECK(session_.mode() == Obsidian::ViewerMode::Perspective);
}

TEST(PerspectiveWireframeIsDeterministicAndHonoursPitch)
{
    auto wad_ = WadBytes::build("PWAD", MapBytes::bspSquareMap("MAP01", 0, 0, 64));
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-wire"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    Obsidian::MapViewerConfig config_;
    config_.wadPath = wadFile_.path;
    config_.framebufferWidth = 80;
    config_.framebufferHeight = 50;
    config_.mode = Obsidian::ViewerMode::Perspective;
    config_.overrideCamera = true;
    config_.cameraX = 32.0;
    config_.cameraY = 32.0;
    config_.cameraZ = 41.0;
    config_.overrideYaw = true;
    config_.yaw = 0.0;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(session_.maps().maps()[0].bspUsable());

    auto tight_ = RasterForge::Framebuffer::tryCreate(80, 50);
    auto padded_ = RasterForge::Framebuffer::tryCreate(80, 50, 96);
    CHECK(tight_.has_value());
    CHECK(padded_.has_value());
    padded_->fillRaw(RasterForge::Color{9, 8, 7, 255});
    session_.draw(*tight_);
    session_.draw(*padded_);
    CHECK_EQ(RasterForge::hashVisible(*tight_), RasterForge::hashVisible(*padded_));

    bool drew_ = false;
    for (int y_ = 0; y_ < tight_->height() && !drew_; ++y_) {
        for (int x_ = 0; x_ < tight_->width(); ++x_) {
            const RasterForge::Color pixel_ = tight_->pixel(x_, y_);
            if (pixel_.r == 230 && pixel_.g == 230 && pixel_.b == 230) {
                drew_ = true;
                break;
            }
        }
    }
    CHECK(drew_);
}

bool nearColor(const RasterForge::Framebuffer& framebuffer, int x, int y, RasterForge::Color color)
{
    for (int dy_ = -1; dy_ <= 1; ++dy_) {
        for (int dx_ = -1; dx_ <= 1; ++dx_) {
            const int px_ = x + dx_;
            const int py_ = y + dy_;
            if (px_ < 0 || py_ < 0 || px_ >= framebuffer.width() || py_ >= framebuffer.height()) {
                continue;
            }
            if (framebuffer.pixel(px_, py_) == color) {
                return true;
            }
        }
    }
    return false;
}

TEST(CameraMarkerStaysReadableAtLowAndHighZoom)
{
    auto wad_ = WadBytes::build("PWAD", MapBytes::bspSquareMap("MAP01", 0, 0, 256));
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-marker"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    const double yaws_[] = {0.0, 90.0, 180.0};
    for (double yaw_ : yaws_) {
        Obsidian::MapViewerConfig config_;
        config_.wadPath = wadFile_.path;
        config_.framebufferWidth = 160;
        config_.framebufferHeight = 120;
        config_.overrideCamera = true;
        config_.cameraX = 128.0;
        config_.cameraY = 128.0;
        config_.cameraZ = 41.0;
        config_.overrideYaw = true;
        config_.yaw = yaw_;
        Obsidian::MapViewerSession session_;
        std::string error_;
        CHECK(session_.load(config_, error_));

        auto framebuffer_ = RasterForge::Framebuffer::tryCreate(160, 120);
        CHECK(framebuffer_.has_value());
        session_.fitCurrent();
        session_.draw(*framebuffer_);

        const Obsidian::ScreenPoint origin_ =
            session_.view().worldToScreen(session_.camera().x, session_.camera().y);
        const double yawRad_ = yaw_ * 0.017453292519943295;
        const int headingX_ = static_cast<int>(std::llround(origin_.x + std::cos(yawRad_) * 16.0));
        const int headingY_ = static_cast<int>(std::llround(origin_.y - std::sin(yawRad_) * 16.0));
        const int backX_ = static_cast<int>(std::llround(origin_.x - std::cos(yawRad_) * 16.0));
        const int backY_ = static_cast<int>(std::llround(origin_.y + std::sin(yawRad_) * 16.0));
        CHECK(nearColor(*framebuffer_, static_cast<int>(std::llround(origin_.x)),
                        static_cast<int>(std::llround(origin_.y)),
                        RasterForge::Color{240, 200, 70, 255}));
        CHECK(
            nearColor(*framebuffer_, headingX_, headingY_, RasterForge::Color{240, 200, 70, 255}));
        CHECK(!nearColor(*framebuffer_, backX_, backY_, RasterForge::Color{240, 200, 70, 255}));

        const int fovX_ = static_cast<int>(
            std::llround(origin_.x + std::cos(yawRad_ + 0.7853981633974483) * 36.0));
        const int fovY_ = static_cast<int>(
            std::llround(origin_.y - std::sin(yawRad_ + 0.7853981633974483) * 36.0));
        CHECK(nearColor(*framebuffer_, fovX_, fovY_, RasterForge::Color{180, 140, 50, 255}));

        session_.zoomAt(origin_.x, origin_.y, 4.0);
        session_.draw(*framebuffer_);
        const Obsidian::ScreenPoint zoomed_ =
            session_.view().worldToScreen(session_.camera().x, session_.camera().y);
        const int zoomHeadingX_ =
            static_cast<int>(std::llround(zoomed_.x + std::cos(yawRad_) * 16.0));
        const int zoomHeadingY_ =
            static_cast<int>(std::llround(zoomed_.y - std::sin(yawRad_) * 16.0));
        CHECK(nearColor(*framebuffer_, zoomHeadingX_, zoomHeadingY_,
                        RasterForge::Color{240, 200, 70, 255}));
    }
}

TEST(HeadlessTexturedViewIsDeterministic)
{
    std::vector<WadBytes::LumpSpec> lumps_;
    lumps_.push_back(WadBytes::LumpSpec{});
    auto pal_ = std::vector<std::byte>(768, std::byte{80});
    WadBytes::LumpSpec palSpec_;
    palSpec_.name = "PLAYPAL";
    palSpec_.payload = pal_;
    palSpec_.size = 768;
    auto cmap_ = std::vector<std::byte>(256 * 34, std::byte{0});
    for (int i_ = 0; i_ < 256; ++i_) {
        cmap_[static_cast<std::size_t>(i_)] = static_cast<std::byte>(i_);
    }
    WadBytes::LumpSpec cmapSpec_;
    cmapSpec_.name = "COLORMAP";
    cmapSpec_.payload = cmap_;
    cmapSpec_.size = static_cast<std::int32_t>(cmap_.size());
    lumps_.clear();
    lumps_.push_back(palSpec_);
    lumps_.push_back(cmapSpec_);
    auto map_ = MapBytes::bspSquareMap("MAP01", 0, 0, 64);
    lumps_.insert(lumps_.end(), map_.begin(), map_.end());
    auto wad_ = WadBytes::build("PWAD", lumps_);
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-tex"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    Obsidian::MapViewerConfig config_;
    config_.wadPath = wadFile_.path;
    config_.framebufferWidth = 80;
    config_.framebufferHeight = 50;
    config_.mode = Obsidian::ViewerMode::Textured;
    config_.overrideCamera = true;
    config_.cameraX = 32.0;
    config_.cameraY = 32.0;
    config_.cameraZ = 41.0;
    config_.overrideYaw = true;
    config_.yaw = 0.0;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));

    auto first_ = RasterForge::Framebuffer::tryCreate(80, 50);
    auto second_ = RasterForge::Framebuffer::tryCreate(80, 50, 96);
    CHECK(first_.has_value());
    CHECK(second_.has_value());
    second_->fillRaw(RasterForge::Color{9, 8, 7, 255});
    session_.draw(*first_);
    session_.draw(*second_);
    CHECK_EQ(RasterForge::hashVisible(*first_), RasterForge::hashVisible(*second_));
    CHECK(session_.statusLine().find("tex") != std::string::npos);
}

TEST(OverrideYawIsNormalized)
{
    auto wad_ = WadBytes::build("PWAD", MapBytes::bspSquareMap("MAP01", 0, 0, 32));
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-yaw"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));
    Obsidian::MapViewerConfig config_;
    config_.wadPath = wadFile_.path;
    config_.overrideYaw = true;
    config_.yaw = 450.0;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(std::abs(session_.camera().yaw - 90.0) < 1e-9);
}

TEST(OverlappingAnimationSequencesAreReportedOnce)
{
    const TempFile anims_(std::filesystem::temp_directory_path() / "obsidian-overlap-anims.txt");
    {
        std::ofstream out_(anims_.path);
        out_ << "wall 8 FIRELAV3 FIRELAVA\n";
        out_ << "wall 8 FIRELAV2 FIRELAV3\n";
        out_ << "wall 8 FIRELAV2 FIRELAVA\n";
    }
    Obsidian::ViewerSpriteData data_;
    std::string error_;
    CHECK(Obsidian::loadViewerSpriteData({}, anims_.path, data_, error_));
    CHECK_EQ(data_.animations.size(), static_cast<std::size_t>(3));
    CHECK_EQ(data_.notes.size(), static_cast<std::size_t>(3));
    CHECK(data_.notes[0].find("wall FIRELAV3..FIRELAVA") != std::string::npos);
    CHECK(data_.notes[0].find("wall FIRELAV2..FIRELAV3") != std::string::npos);
    CHECK(data_.notes[1].find("wall FIRELAV3..FIRELAVA") != std::string::npos);
    CHECK(data_.notes[1].find("wall FIRELAV2..FIRELAVA") != std::string::npos);
    CHECK(data_.notes[2].find("wall FIRELAV2..FIRELAV3") != std::string::npos);
    CHECK(data_.notes[2].find("wall FIRELAV2..FIRELAVA") != std::string::npos);
}

TEST(CollisionAdapterTranslatesBlockingAndSpawnsPlayer)
{
    auto lumps_ = MapBytes::bspSquareMap("MAP01", 0, 0, 256);
    auto wad_ = WadBytes::build("PWAD", lumps_);
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-player"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    Obsidian::MapViewerConfig config_;
    config_.wadPath = wadFile_.path;
    config_.framebufferWidth = 64;
    config_.framebufferHeight = 64;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(!session_.playerMode());

    const Simulation::World world_ = Obsidian::collisionWorldFromLevel(session_.maps().maps()[0]);
    CHECK(Simulation::worldValid(world_));
    CHECK(!world_.segments.empty());
    for (const Simulation::Segment& segment_ : world_.segments) {
        CHECK(segment_.blocking);
        CHECK(segment_.backSector < 0);
    }

    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    CHECK(session_.statusLine().find("player") != std::string::npos);
    const double startX_ = session_.player().x;
    for (int i_ = 0; i_ < 30; ++i_) {
        session_.tickPlayer(1.0 / 60.0, true, false, false, false, false, false, false, false);
    }
    CHECK(session_.player().x > startX_);
    CHECK(session_.player().x < 256.0 - 16.0 + 0.5);
    session_.handle(Obsidian::MapViewerKey::ToggleStats);
    session_.setPlayerMode(false);
    CHECK(!session_.playerMode());
}

TEST(PlayerModeFallsBackWhenCameraIsOutsideTheMap)
{
    auto lumps_ = MapBytes::bspSquareMap("MAP01", 0, 0, 256);
    auto wad_ = WadBytes::build("PWAD", lumps_);
    const TempFile wadFile_(WadBytes::uniqueTempPath("obsidian-mapview-player-outside"));
    CHECK(WadBytes::writeFile(wadFile_.path, wad_));

    Obsidian::MapViewerConfig config_;
    config_.wadPath = wadFile_.path;
    config_.framebufferWidth = 64;
    config_.framebufferHeight = 64;
    config_.overrideCamera = true;
    config_.cameraX = -80.0;
    config_.cameraY = 128.0;
    config_.cameraZ = 41.0;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    CHECK(session_.playerModeNote().find("map start") != std::string::npos);
    CHECK(session_.player().x > 0.0);
    CHECK(session_.player().x < 256.0);
    CHECK(session_.statusLine().find("map start") != std::string::npos);
}

TEST(MouseSensitivityCliAndDefault)
{
    Obsidian::MapViewerConfig config_;
    std::string error_;
    char arg0_[] = "obsidian-mapview";
    char wad_[] = "dummy.wad";
    char flag_[] = "--mouse-sensitivity";
    char value_[] = "0.25";
    char* argv_[] = {arg0_, wad_, flag_, value_};
    CHECK(Obsidian::parseMapViewerArgs(4, argv_, config_, error_));
    CHECK(std::abs(config_.mouseSensitivity - 0.25) < 1e-12);

    Obsidian::MapViewerConfig defaults_;
    char* argvDefault_[] = {arg0_, wad_};
    CHECK(Obsidian::parseMapViewerArgs(2, argvDefault_, defaults_, error_));
    CHECK(std::abs(defaults_.mouseSensitivity - 0.15) < 1e-12);
}

TEST(LinedefSpecialTableMatchesDoomTypes)
{
    struct Row {
        std::uint16_t special;
        bool matched;
        Simulation::TriggerKind kind;
        Simulation::ActionKind action;
        bool stayOpen;
    };
    const Row rows_[] = {
        {1, true, Simulation::TriggerKind::Use, Simulation::ActionKind::DoorOpenWaitClose, false},
        {31, true, Simulation::TriggerKind::Use, Simulation::ActionKind::DoorOpenStay, true},
        {86, true, Simulation::TriggerKind::WalkOver, Simulation::ActionKind::DoorOpenStay, true},
        {90, true, Simulation::TriggerKind::WalkOver, Simulation::ActionKind::DoorOpenWaitClose,
         false},
        {4, true, Simulation::TriggerKind::WalkOver, Simulation::ActionKind::DoorOpenWaitClose,
         false},
        {2, true, Simulation::TriggerKind::WalkOver, Simulation::ActionKind::DoorOpenStay, true},
        {46, false, Simulation::TriggerKind::Use, Simulation::ActionKind::None, false},
        {26, false, Simulation::TriggerKind::Use, Simulation::ActionKind::None, false},
        {62, true, Simulation::TriggerKind::Use, Simulation::ActionKind::LiftLowerWaitRaise, false},
        {88, true, Simulation::TriggerKind::WalkOver, Simulation::ActionKind::LiftLowerWaitRaise,
         false},
        {10, true, Simulation::TriggerKind::WalkOver, Simulation::ActionKind::LiftLowerWaitRaise,
         false},
        {120, true, Simulation::TriggerKind::WalkOver, Simulation::ActionKind::LiftLowerWaitRaise,
         false},
    };
    for (const Row& row_ : rows_) {
        const Obsidian::LinedefSpecialMap mapped_ = Obsidian::mapLinedefSpecial(row_.special);
        CHECK_EQ(mapped_.matched, row_.matched);
        if (!row_.matched) {
            continue;
        }
        CHECK(mapped_.kind == row_.kind);
        CHECK(mapped_.action == row_.action);
        CHECK_EQ(mapped_.stayOpen, row_.stayOpen);
    }
}

TEST(PlayerModeToggleKeepsEntityAndSpriteCounts)
{
    Obsidian::MapViewerConfig config_;
    config_.syntheticEntities = true;
    config_.framebufferWidth = 320;
    config_.framebufferHeight = 200;
    config_.mode = Obsidian::ViewerMode::Textured;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(320, 200);
    CHECK(framebuffer_.has_value());
    session_.draw(*framebuffer_);
    const std::size_t entities_ = session_.liveEntityCount();
    const std::size_t sprites_ = session_.spriteInstanceCount();
    const std::size_t pixels_ = session_.stats().spritePixels;
    const Simulation::EntityId player_ = session_.playerId();
    const std::vector<Simulation::EntityId> ids_ = session_.liveEntityIds();
    CHECK(entities_ > 1);
    CHECK(sprites_ > 0);
    CHECK(pixels_ > 0);
    CHECK(player_.valid());
    for (int i_ = 0; i_ < 4; ++i_) {
        session_.setPlayerMode(false);
        session_.setPlayerMode(true);
        session_.draw(*framebuffer_);
        CHECK_EQ(session_.liveEntityCount(), entities_);
        CHECK_EQ(session_.spriteInstanceCount(), sprites_);
        CHECK_EQ(session_.stats().spritePixels, pixels_);
        CHECK(session_.playerId() == player_);
        const std::vector<Simulation::EntityId> now_ = session_.liveEntityIds();
        CHECK_EQ(now_.size(), ids_.size());
        for (std::size_t j_ = 0; j_ < ids_.size() && j_ < now_.size(); ++j_) {
            CHECK(now_[j_] == ids_[j_]);
        }
    }
}

TEST(SpriteRotationFromViewMatchesDoomOctants)
{
    CHECK_EQ(Obsidian::spriteRotationFromView(0.0, 0.0), 1);
    CHECK_EQ(Obsidian::spriteRotationFromView(45.0, 0.0), 2);
    CHECK_EQ(Obsidian::spriteRotationFromView(90.0, 0.0), 3);
    CHECK_EQ(Obsidian::spriteRotationFromView(180.0, 0.0), 5);
    CHECK_EQ(Obsidian::spriteRotationFromView(0.0, 90.0), 7);
    CHECK_EQ(Obsidian::spriteRotationFromView(22.4, 0.0), 1);
    CHECK_EQ(Obsidian::spriteRotationFromView(22.6, 0.0), 2);
}

TEST(SpectatorKeepsSimulatedSectorHeights)
{
    Obsidian::MapViewerConfig config_;
    config_.synthetic = true;
    config_.framebufferWidth = 64;
    config_.framebufferHeight = 64;
    config_.mode = Obsidian::ViewerMode::Textured;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    const double rest_ = session_.sceneFloorHeight(2);
    for (int i_ = 0; i_ < 90; ++i_) {
        session_.tickPlayer(1.0 / 60.0, true, false, false, false, false, false, true, false);
    }
    session_.tickPlayer(1.0 / 60.0, false, false, false, false, false, false, false, true);
    for (int i_ = 0; i_ < 220; ++i_) {
        session_.tickPlayer(1.0 / 60.0, true, false, false, false, false, false, true, false);
    }
    session_.setPlayerMode(false);
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 64);
    CHECK(framebuffer_.has_value());
    session_.draw(*framebuffer_);
    CHECK(session_.sceneFloorHeight(2) < rest_ - 1.0);
    const double kept_ = session_.sceneFloorHeight(2);
    session_.draw(*framebuffer_);
    CHECK(std::abs(session_.sceneFloorHeight(2) - kept_) < 1.0e-9);
}

TEST(AbsentTextureNameIsNotReportedMissing)
{
    const TempFile errFile_(WadBytes::uniqueTempPath("obsidian-mapview-absent-tex-err"));
    const TempFile outFile_(WadBytes::uniqueTempPath("obsidian-mapview-absent-tex-out"));
    const TempFile ppmFile_(WadBytes::uniqueTempPath("obsidian-mapview-absent-tex-ppm"));
    const std::string args_ = "--synthetic interactive --view textured --headless --output \"" +
                              ppmFile_.path.string() + "\"";
    CHECK_EQ(runMapview(args_, errFile_.path, outFile_.path), 0);
    CHECK(readAll(errFile_.path).find("missing texture -") == std::string::npos);
}

TEST(MappedDoomThingSpritesMatchKnownPrefixes)
{
    const std::filesystem::path things_ =
        std::filesystem::path(OBSIDIAN_SOURCE_DIR) / "data" / "doom-things.txt";
    Obsidian::ViewerSpriteData data_;
    std::string error_;
    CHECK(Obsidian::loadViewerSpriteData(things_, {}, data_, error_));
    CHECK(data_.things[45] == "TGRN");
    CHECK(data_.things[57] == "SMRT");
    CHECK(data_.things[70] == "FCAN");
}

TEST(MappedSpritePrefixesExistInDoom2Wad)
{
    std::filesystem::path wad_;
    const std::string env_ = readEnv("DOOM2_WAD");
    if (!env_.empty()) {
        wad_ = env_;
    }
    if (wad_.empty() || !std::filesystem::exists(wad_)) {
        const std::filesystem::path candidates_[] = {
            std::filesystem::path(OBSIDIAN_SOURCE_DIR) / "assets" / "DOOM2.WAD",
            std::filesystem::path("assets") / "DOOM2.WAD",
            std::filesystem::path("DOOM2.WAD"),
        };
        wad_.clear();
        for (const std::filesystem::path& candidate_ : candidates_) {
            if (std::filesystem::exists(candidate_)) {
                wad_ = candidate_;
                break;
            }
        }
    }
    if (wad_.empty() || !std::filesystem::exists(wad_)) {
        std::printf("    skip: DOOM2.WAD is absent\n");
        return;
    }

    Resources::ResourceManager resources_;
    Resources::WadError wadError_;
    CHECK(resources_.loadFile(wad_, wadError_));
    const Graphics::Catalog catalog_ = Graphics::Catalog::load(resources_);

    const std::filesystem::path things_ =
        std::filesystem::path(OBSIDIAN_SOURCE_DIR) / "data" / "doom-things.txt";
    Obsidian::ViewerSpriteData data_;
    std::string error_;
    CHECK(Obsidian::loadViewerSpriteData(things_, {}, data_, error_));
    CHECK(!data_.things.empty());

    auto hasPrefix_ = [&](std::string_view prefix) {
        for (const Graphics::Patch& sprite_ : catalog_.sprites()) {
            const std::string& name_ = sprite_.name();
            if (name_.size() >= prefix.size() && name_.compare(0, prefix.size(), prefix) == 0) {
                return true;
            }
        }
        return false;
    };
    for (const auto& entry_ : data_.things) {
        CHECK(hasPrefix_(entry_.second));
    }
}

TEST(SyntheticMapSkipsMissingAnimationsQuietly)
{
    const TempFile animsFile_(WadBytes::uniqueTempPath("obsidian-mapview-anims"));
    const TempFile errFile_(WadBytes::uniqueTempPath("obsidian-mapview-anims-err"));
    const TempFile outFile_(WadBytes::uniqueTempPath("obsidian-mapview-anims-out"));
    const TempFile ppmFile_(WadBytes::uniqueTempPath("obsidian-mapview-anims-ppm"));
    {
        std::ofstream anims_(animsFile_.path);
        CHECK(static_cast<bool>(anims_));
        anims_ << "flat 8 NUKAGE1 NUKAGE2 NUKAGE3\n";
        anims_ << "wall 8 BLODGR1 BLODGR2 BLODGR3 BLODGR4\n";
    }

    const std::string args_ = "--synthetic interactive --view textured --headless --anims \"" +
                              animsFile_.path.string() + "\" --output \"" + ppmFile_.path.string() +
                              "\"";
    CHECK_EQ(runMapview(args_, errFile_.path, outFile_.path), 0);
    const std::string err_ = readAll(errFile_.path);
    CHECK(err_.find("unknown animation") == std::string::npos);
    CHECK(err_.find("NUKAGE1") == std::string::npos);
    CHECK(err_.find("BLODGR1") == std::string::npos);
    CHECK(err_.find("missing sky SKY1, using procedural sky") != std::string::npos);
}

TEST(SyntheticArsenalMapLoads)
{
    Obsidian::MapViewerConfig config_;
    config_.syntheticArsenal = true;
    config_.framebufferWidth = 320;
    config_.framebufferHeight = 200;
    config_.mode = Obsidian::ViewerMode::Textured;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(session_.maps().find("ARSENAL") != nullptr);
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    CHECK(session_.liveEntityCount() > 1);
}

TEST(InvalidCombatReloadKeepsPreviousState)
{
    const std::filesystem::path source_ = std::filesystem::path(OBSIDIAN_SOURCE_DIR) / "data";
    const std::filesystem::path temp_ =
        std::filesystem::temp_directory_path() / "obsidian-m14-reload";
    std::filesystem::remove_all(temp_);
    std::filesystem::copy(source_, temp_, std::filesystem::copy_options::recursive);

    Obsidian::MapViewerConfig config_;
    config_.syntheticArsenal = true;
    config_.framebufferWidth = 320;
    config_.framebufferHeight = 200;
    config_.mode = Obsidian::ViewerMode::Textured;
    config_.dataDir = temp_;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    CHECK(session_.liveEntityCount() > 0);
    session_.tickPlayer(1.0 / 120.0, false, false, false, false, false, false, false, false, false);
    CHECK(session_.combatSnapshot().ammo > 0);
    const std::size_t liveBefore_ = session_.liveEntityCount();
    const int ammoBefore_ = session_.combatSnapshot().ammo;
    std::vector<std::string> weaponIds_;
    for (const Simulation::WeaponDefinition& weapon_ : session_.weapons().weapons()) {
        weaponIds_.push_back(weapon_.id);
    }
    std::vector<std::string> ammoIds_;
    for (const Simulation::AmmoTypeDefinition& type_ : session_.ammoTypes().types()) {
        ammoIds_.push_back(type_.id);
    }
    std::vector<std::string> pickupIds_;
    for (const Simulation::EntityDefinition& definition_ : session_.definitions().definitions()) {
        if (definition_.pickup) {
            pickupIds_.push_back(definition_.id);
        }
    }
    CHECK(weaponIds_.size() > 0);
    CHECK(ammoIds_.size() > 0);
    CHECK(pickupIds_.size() > 0);

    {
        std::ofstream out_(temp_ / "weapons" / "arsenal_pistol.json");
        out_ << R"({
            "schema_version": 1,
            "id": "arsenal_pistol",
            "damage": 12.0,
            "range": 1024.0,
            "cooldown_ticks": 30,
            "starting_ammo": 40,
            "damage_type": "bullet",
            "ammo_type": "missing_type",
            "impact_effect": "impact_spark"
        })";
    }
    std::string reloadError_;
    CHECK(!session_.load(config_, reloadError_));
    CHECK(!reloadError_.empty());
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    CHECK_EQ(session_.liveEntityCount(), liveBefore_);
    session_.tickPlayer(1.0 / 120.0, false, false, false, false, false, false, false, false, false);
    CHECK_EQ(session_.combatSnapshot().ammo, ammoBefore_);
    CHECK_EQ(session_.weapons().size(), weaponIds_.size());
    for (const std::string& id_ : weaponIds_) {
        CHECK(session_.weapons().findId(id_).has_value());
    }
    CHECK_EQ(session_.ammoTypes().size(), ammoIds_.size());
    for (const std::string& id_ : ammoIds_) {
        CHECK(session_.ammoTypes().findId(id_).has_value());
    }
    std::size_t pickupCount_ = 0;
    for (const Simulation::EntityDefinition& definition_ : session_.definitions().definitions()) {
        if (definition_.pickup) {
            ++pickupCount_;
            CHECK(std::find(pickupIds_.begin(), pickupIds_.end(), definition_.id) !=
                  pickupIds_.end());
        }
    }
    CHECK_EQ(pickupCount_, pickupIds_.size());
    std::filesystem::remove_all(temp_);
}

TEST(UnknownDoomEntityMappingFailsLoad)
{
    const std::filesystem::path source_ = std::filesystem::path(OBSIDIAN_SOURCE_DIR) / "data";
    const std::filesystem::path temp_ =
        std::filesystem::temp_directory_path() / "obsidian-m14-doom-map";
    std::filesystem::remove_all(temp_);
    std::filesystem::copy(source_, temp_, std::filesystem::copy_options::recursive);
    {
        std::ofstream out_(temp_ / "doom-entity-things.txt", std::ios::app);
        out_ << "\n9999 missing_definition\n";
    }

    Obsidian::MapViewerConfig config_;
    config_.syntheticArsenal = true;
    config_.framebufferWidth = 320;
    config_.framebufferHeight = 200;
    config_.mode = Obsidian::ViewerMode::Textured;
    config_.dataDir = temp_;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(!session_.load(config_, error_));
    CHECK(!error_.empty());
    std::filesystem::remove_all(temp_);
}

TEST(SyntheticAiMapLoads)
{
    Obsidian::MapViewerConfig config_;
    config_.syntheticAi = true;
    config_.framebufferWidth = 320;
    config_.framebufferHeight = 200;
    config_.mode = Obsidian::ViewerMode::Textured;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(session_.maps().find("AI") != nullptr);
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    CHECK(session_.liveEntityCount() > 1);
}

TEST(SyntheticCombatMapLoads)
{
    Obsidian::MapViewerConfig config_;
    config_.syntheticCombat = true;
    config_.framebufferWidth = 320;
    config_.framebufferHeight = 200;
    config_.mode = Obsidian::ViewerMode::Textured;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    CHECK(session_.maps().find("COMBAT") != nullptr);
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    CHECK(session_.liveEntityCount() > 1);
}

TEST(PlayerModeIdleDoesNotFire)
{
    Obsidian::MapViewerConfig config_;
    config_.syntheticCombat = true;
    config_.framebufferWidth = 320;
    config_.framebufferHeight = 200;
    config_.mode = Obsidian::ViewerMode::Textured;
    Obsidian::MapViewerSession session_;
    std::string error_;
    CHECK(session_.load(config_, error_));
    session_.setPlayerMode(true);
    CHECK(session_.playerMode());
    session_.tickPlayer(1.0 / 60.0, false, false, false, false, false, false, false, false, false);
    const int ammo_ = session_.combatSnapshot().ammo;
    CHECK(ammo_ > 0);
    for (int i_ = 0; i_ < 30; ++i_) {
        session_.tickPlayer(1.0 / 60.0, false, false, false, false, false, false, false, false,
                            false);
    }
    const Simulation::CombatSnapshot& combat_ = session_.combatSnapshot();
    int fired_ = 0;
    for (const Simulation::CombatEvent& event_ : combat_.recentEvents) {
        if (event_.kind == Simulation::CombatEventKind::Fired) {
            ++fired_;
        }
    }
    CHECK_EQ(fired_, 0);
    CHECK_EQ(combat_.ammo, ammo_);
    CHECK(combat_.weaponAnim == Simulation::WeaponAnim::Idle);
}

TEST(MapViewerCliRequiresWad)
{
    Obsidian::MapViewerConfig config_;
    std::string error_;
    char arg0_[] = "obsidian-mapview";
    char* argv_[] = {arg0_};
    CHECK(!Obsidian::parseMapViewerArgs(1, argv_, config_, error_));
}
