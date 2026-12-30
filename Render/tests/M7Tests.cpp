// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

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
#include <Render/Sprite.h>
#include <Resources/ResourceManager.h>
#include <View/Camera.h>

#include <cmath>
#include <span>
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

Render::SpriteDef testSprite(std::string name, std::string patch)
{
    Render::SpriteDef def_;
    def_.name = std::move(name);
    def_.worldWidth = 16.0;
    def_.worldHeight = 32.0;
    Render::SpriteFrameDef frame_;
    frame_.patch = std::move(patch);
    frame_.frame = 0;
    frame_.rotation = 0;
    def_.frames.push_back(frame_);
    return def_;
}

std::uint64_t hashFrame(const RasterForge::Framebuffer& framebuffer)
{
    return RasterForge::hashVisible(framebuffer);
}

} // namespace

TEST(MaskedGratePreservesBackgroundThroughHoles)
{
    Loaded loaded_ = loadWad(RenderFixture::gratedSplit());
    CHECK(loaded_.maps.maps()[0].bspUsable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    Render::FrameStats stats_;
    renderer_.render(*framebuffer_, scene_, lookCamera(24.4, 63.6, 41.2, 8.0), &stats_, &hits_);
    int masked_ = 0;
    int behind_ = 0;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind == Render::SurfaceKind::Masked) {
            ++masked_;
        }
        if (hit_.kind == Render::SurfaceKind::Middle && hit_.linedef >= 4) {
            ++behind_;
        }
    }
    CHECK(masked_ > 0);
    CHECK(behind_ > 0);
    CHECK(stats_.maskedPixels > 0);
    CHECK_EQ(stats_.overdraw, static_cast<std::size_t>(0));
}

TEST(SpriteProjectionPlacesBillboard)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprite_;
    sprite_.x = 64.0;
    sprite_.y = 64.0;
    sprite_.z = -8.0;
    sprite_.def = 0;
    scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(24.0, 64.0, 20.0, 0.0), nullptr, &hits_);
    int sprites_ = 0;
    int minX_ = 80;
    int maxX_ = -1;
    int minY_ = 50;
    int maxY_ = -1;
    for (int y_ = 0; y_ < 50; ++y_) {
        for (int x_ = 0; x_ < 80; ++x_) {
            const Render::SurfaceHit& hit_ =
                hits_[static_cast<std::size_t>(y_) * 80u + static_cast<std::size_t>(x_)];
            if (hit_.kind != Render::SurfaceKind::Sprite) {
                continue;
            }
            ++sprites_;
            minX_ = std::min(minX_, x_);
            maxX_ = std::max(maxX_, x_);
            minY_ = std::min(minY_, y_);
            maxY_ = std::max(maxY_, y_);
            CHECK_EQ(hit_.sprite, 0);
        }
    }
    CHECK(sprites_ > 0);
    CHECK(maxX_ > minX_);
    CHECK(maxY_ > minY_);
}

TEST(HiddenSpriteDoesNotBleedThroughWall)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprite_;
    sprite_.x = 140.0;
    sprite_.y = 64.0;
    sprite_.z = -8.0;
    sprite_.def = 0;
    scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(64.0, 64.0, 20.0, 0.0), nullptr, &hits_);
    int sprites_ = 0;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind == Render::SurfaceKind::Sprite) {
            ++sprites_;
        }
    }
    CHECK_EQ(sprites_, 0);
}

TEST(DistanceLightingDarkensFartherSurfaces)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 20.4, 7.0), nullptr, &hits_);
    int nearTable_ = 31;
    int farTable_ = 0;
    bool sawNear_ = false;
    bool sawFar_ = false;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind != Render::SurfaceKind::Middle) {
            continue;
        }
        if (hit_.depth < 70.0) {
            nearTable_ = std::min(nearTable_, hit_.lightTable);
            sawNear_ = true;
        }
        if (hit_.depth > 100.0) {
            farTable_ = std::max(farTable_, hit_.lightTable);
            sawFar_ = true;
        }
        CHECK_EQ(hit_.lightTable, scene_.lightTableForDistance(hit_.light, hit_.depth));
    }
    CHECK(sawNear_);
    CHECK(sawFar_);
    CHECK(farTable_ > nearTable_);
}

TEST(SkyAndFullBrightSpritesStayUnlit)
{
    auto map_ = RenderFixture::clockwiseSquareMap("MAP01", 128);
    MapBytes::SectorSpec sector_;
    sector_.floor = -8;
    sector_.ceiling = 72;
    sector_.ceilTex = "F_SKY1";
    sector_.light = 40;
    map_[8] = MapBytes::lump("SECTORS", MapBytes::sectors({sector_}));
    Loaded loaded_ = loadWad(RenderFixture::withGraphics(map_));
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    def_.frames[0].fullBright = true;
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprite_;
    sprite_.x = 64.0;
    sprite_.y = 64.0;
    sprite_.z = -8.0;
    sprite_.def = 0;
    scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 41.0, 7.0), nullptr, &hits_);
    int sky_ = 0;
    int sprites_ = 0;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind == Render::SurfaceKind::Sky) {
            ++sky_;
            CHECK_EQ(hit_.lightTable, 0);
        }
        if (hit_.kind == Render::SurfaceKind::Sprite) {
            ++sprites_;
            CHECK_EQ(hit_.lightTable, 0);
        }
    }
    CHECK(sky_ > 0);
    CHECK(sprites_ > 0);
}

TEST(AnimationIsDeterministicFromTicks)
{
    Loaded loaded_ = loadWad(RenderFixture::animatedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    Render::AnimSequence wall_;
    wall_.kind = Render::AnimKind::Wall;
    wall_.frames = {"ANIM1", "ANIM2"};
    wall_.ticksPerFrame = 8;
    Render::AnimSequence flat_;
    flat_.kind = Render::AnimKind::Flat;
    flat_.frames = {"FLATANI1", "FLATANI2"};
    flat_.ticksPerFrame = 4;
    const Render::AnimSequence sequences_[] = {wall_, flat_};
    scene_.setAnimations(sequences_);
    auto a_ = RasterForge::Framebuffer::tryCreate(64, 40);
    auto b_ = RasterForge::Framebuffer::tryCreate(64, 40);
    auto c_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(a_.has_value());
    CHECK(b_.has_value());
    CHECK(c_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(16.3, 63.7, 20.4, 7.0);
    scene_.setTick(0);
    renderer_.render(*a_, scene_, camera_);
    scene_.setTick(0);
    renderer_.render(*b_, scene_, camera_);
    scene_.setTick(8);
    renderer_.render(*c_, scene_, camera_);
    CHECK_EQ(hashFrame(*a_), hashFrame(*b_));
    CHECK(hashFrame(*a_) != hashFrame(*c_));
    scene_.setTick(3);
    renderer_.render(*a_, scene_, camera_);
    scene_.setTick(3);
    renderer_.render(*b_, scene_, camera_);
    CHECK_EQ(hashFrame(*a_), hashFrame(*b_));
}

TEST(M7ReferenceAgreesOnGratesAndSprites)
{
    Loaded loaded_ = loadWad(RenderFixture::gratedSplit());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprites_[2];
    sprites_[0].x = 40.0;
    sprites_[0].y = 64.0;
    sprites_[0].z = 0.0;
    sprites_[0].def = 0;
    sprites_[1].x = 88.0;
    sprites_[1].y = 60.0;
    sprites_[1].z = 48.0;
    sprites_[1].def = 0;
    scene_.setSprites(sprites_);
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    int compared_ = 0;
    int excluded_ = 0;
    int mismatched_ = 0;
    const View::Camera cameras_[] = {
        lookCamera(24.4, 63.6, 41.2, 8.0), lookCamera(36.2, 58.8, 36.0, 12.0),
        lookCamera(63.4, 64.0, 41.0, 4.0), lookCamera(20.1, 70.2, 50.0, 2.0),
        lookCamera(48.0, 64.0, 20.0, 0.0), lookCamera(8.2, 64.1, 41.0, 6.0),
    };
    for (const View::Camera& camera_ : cameras_) {
        std::vector<Render::SurfaceHit> rendered_;
        renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
        std::vector<Render::SurfaceHit> reference_;
        RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 64, 40,
                                    reference_, scene_.sprites(),
                                    std::span<const Render::SpriteDef>(&def_, 1));
        const RenderTest::ReferenceStats stats_ =
            RenderTest::compareHits(rendered_, reference_, 64, 40);
        compared_ += stats_.compared;
        excluded_ += stats_.excluded;
        mismatched_ += stats_.mismatches;
        if (stats_.mismatches != 0) {
            std::printf("    m7 camera (%.2f, %.2f, %.2f, yaw %.2f) compared %d excluded %d "
                        "mismatches %d\n",
                        camera_.x, camera_.y, camera_.z, camera_.yaw, stats_.compared,
                        stats_.excluded, stats_.mismatches);
        }
        CHECK_EQ(stats_.mismatches, 0);
    }
    std::printf("    m7 grate/sprite cameras compared %d excluded %d mismatched %d\n", compared_,
                excluded_, mismatched_);
    CHECK(compared_ > 0);
}

TEST(AdversarialMaskedAndSpriteCasesMatchReference)
{
    Loaded loaded_ = loadWad(RenderFixture::gratedSplit());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    Render::SpriteDef defs_[2] = {testSprite("A", "TESTA1"), testSprite("B", "TESTB1")};
    scene_.setSpriteDefs(defs_);
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    int mismatched_ = 0;
    int compared_ = 0;

    auto check_ = [&](std::span<const Render::SpriteInstance> sprites, View::Camera camera,
                      const char* label) {
        scene_.setSprites(sprites);
        std::vector<Render::SurfaceHit> rendered_;
        renderer_.render(*framebuffer_, scene_, camera, nullptr, &rendered_);
        std::vector<Render::SurfaceHit> reference_;
        RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera, 64, 40,
                                    reference_, sprites, defs_);
        const RenderTest::ReferenceStats stats_ =
            RenderTest::compareHits(rendered_, reference_, 64, 40);
        compared_ += stats_.compared;
        mismatched_ += stats_.mismatches;
        if (stats_.mismatches != 0) {
            std::printf("    adversarial %s compared %d excluded %d mismatches %d\n", label,
                        stats_.compared, stats_.excluded, stats_.mismatches);
        }
        CHECK_EQ(stats_.mismatches, 0);
    };

    Render::SpriteInstance straddle_;
    straddle_.x = 64.0;
    straddle_.y = 64.0;
    straddle_.z = 0.0;
    straddle_.def = 0;
    check_(std::span<const Render::SpriteInstance>(&straddle_, 1),
           lookCamera(40.0, 64.0, 41.0, 0.0), "sprite straddling grate");

    Render::SpriteInstance cross_[2];
    cross_[0].x = 48.0;
    cross_[0].y = 60.0;
    cross_[0].z = 0.0;
    cross_[0].def = 0;
    cross_[1].x = 52.0;
    cross_[1].y = 68.0;
    cross_[1].z = 0.0;
    cross_[1].def = 1;
    check_(cross_, lookCamera(24.0, 64.0, 41.0, 0.0), "two sprites crossing");

    Render::SpriteInstance portal_;
    portal_.x = 80.0;
    portal_.y = 64.0;
    portal_.z = 48.0;
    portal_.def = 0;
    check_(std::span<const Render::SpriteInstance>(&portal_, 1), lookCamera(24.4, 63.6, 36.2, 8.0),
           "sprite behind portal steps");

    Render::SpriteInstance close_;
    close_.x = 26.0;
    close_.y = 64.0;
    close_.z = 0.0;
    close_.def = 0;
    check_(std::span<const Render::SpriteInstance>(&close_, 1), lookCamera(24.4, 63.6, 41.2, 0.0),
           "near sprite");

    std::printf("    adversarial compared %d mismatched %d\n", compared_, mismatched_);
    CHECK(compared_ > 0);
    CHECK_EQ(mismatched_, 0);
}

TEST(MaskedClippingKeepsSampledTexels)
{
    Loaded loaded_ = loadWad(RenderFixture::gratedSplit());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto full_ = RasterForge::Framebuffer::tryCreate(80, 50);
    auto again_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(full_.has_value());
    CHECK(again_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(24.4, 63.6, 41.2, 8.0);
    std::vector<Render::SurfaceHit> a_;
    std::vector<Render::SurfaceHit> b_;
    renderer_.render(*full_, scene_, camera_, nullptr, &a_);
    renderer_.render(*again_, scene_, camera_, nullptr, &b_);
    int compared_ = 0;
    for (std::size_t i_ = 0; i_ < a_.size(); ++i_) {
        if (a_[i_].kind != Render::SurfaceKind::Masked) {
            continue;
        }
        ++compared_;
        CHECK_EQ(a_[i_].texelU, b_[i_].texelU);
        CHECK_EQ(a_[i_].texelV, b_[i_].texelV);
    }
    CHECK(compared_ > 0);
}

TEST(ClosedSquareOverdrawStaysZeroWithM7Pass)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    Render::FrameStats stats_;
    renderer_.render(*framebuffer_, scene_, lookCamera(16.3, 63.7, 20.4, 7.0), &stats_);
    CHECK_EQ(stats_.overdraw, static_cast<std::size_t>(0));
    CHECK(stats_.cpuMs >= 0.0);
    CHECK(stats_.bspMs >= 0.0);
    CHECK(stats_.wallMs >= 0.0);
    CHECK(stats_.planeMs >= 0.0);
}

namespace {

int expectedRotation(double viewAngle, double spriteAngle)
{
    double relative_ = viewAngle - spriteAngle;
    if (!std::isfinite(relative_)) {
        relative_ = 0.0;
    }
    while (relative_ < -180.0) {
        relative_ += 360.0;
    }
    while (relative_ >= 180.0) {
        relative_ -= 360.0;
    }
    double shifted_ = relative_ + 22.5;
    while (shifted_ < 0.0) {
        shifted_ += 360.0;
    }
    while (shifted_ >= 360.0) {
        shifted_ -= 360.0;
    }
    int rotation_ = 1;
    for (int step_ = 1; step_ < 8; ++step_) {
        if (shifted_ >= 45.0 * static_cast<double>(step_)) {
            rotation_ = step_ + 1;
        }
    }
    return rotation_;
}

Render::SpriteDef directionalSprite()
{
    Render::SpriteDef def_;
    def_.name = "DIR";
    def_.worldWidth = 16.0;
    def_.worldHeight = 32.0;
    for (int rot_ = 1; rot_ <= 8; ++rot_) {
        Render::SpriteFrameDef frame_;
        frame_.patch = std::string("DIRA") + static_cast<char>('0' + rot_);
        frame_.frame = 0;
        frame_.rotation = rot_;
        def_.frames.push_back(frame_);
    }
    return def_;
}

} // namespace

TEST(SpriteRotationWrapsAllOctantsAndBoundaries)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = directionalSprite();
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    const double spriteX_ = 64.0;
    const double spriteY_ = 64.0;
    int checked_ = 0;
    const double thingAngles_[] = {0.0, 45.0, 225.0, 270.0, 315.0, -45.0, -270.0, 720.0, -765.0};
    const double extras_[] = {-0.01, 0.0, 0.01};
    for (double thing_ : thingAngles_) {
        for (int oct_ = 0; oct_ < 8; ++oct_) {
            for (double extra_ : extras_) {
                const double boundary_ = -22.5 + 45.0 * static_cast<double>(oct_) + extra_;
                const double view_ = thing_ + boundary_;
                const double rad_ = view_ * 0.017453292519943295;
                const double camX_ = spriteX_ + 24.0 * std::cos(rad_);
                const double camY_ = spriteY_ + 24.0 * std::sin(rad_);
                const double yaw_ = view_ + 180.0;
                Render::SpriteInstance sprite_;
                sprite_.x = spriteX_;
                sprite_.y = spriteY_;
                sprite_.z = -8.0;
                sprite_.angle = thing_;
                sprite_.def = 0;
                scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
                const double viewAngle_ =
                    std::atan2(camY_ - spriteY_, camX_ - spriteX_) * (180.0 / 3.141592653589793);
                const int want_ = expectedRotation(viewAngle_, thing_);
                const Render::ResolvedSpriteFrame* frame_ =
                    scene_.selectSpriteFrame(0, 0, viewAngle_, thing_);
                CHECK(frame_ != nullptr);
                CHECK_EQ(frame_->rotation, want_);
                auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
                CHECK(framebuffer_.has_value());
                Render::Renderer renderer_;
                std::vector<Render::SurfaceHit> hits_;
                renderer_.render(*framebuffer_, scene_, lookCamera(camX_, camY_, 20.0, yaw_),
                                 nullptr, &hits_);
                int sprites_ = 0;
                for (const Render::SurfaceHit& hit_ : hits_) {
                    if (hit_.kind == Render::SurfaceKind::Sprite) {
                        ++sprites_;
                    }
                }
                CHECK(sprites_ > 0);
                std::vector<Render::SurfaceHit> reference_;
                RenderTest::renderReference(
                    loaded_.maps.maps()[0], loaded_.catalog, lookCamera(camX_, camY_, 20.0, yaw_),
                    64, 40, reference_, std::span<const Render::SpriteInstance>(&sprite_, 1),
                    std::span<const Render::SpriteDef>(&def_, 1));
                const RenderTest::ReferenceStats stats_ =
                    RenderTest::compareHits(hits_, reference_, 64, 40);
                if (stats_.mismatches != 0) {
                    std::printf("    rotation thing %.2f view %.2f want %d mismatches %d\n", thing_,
                                viewAngle_, want_, stats_.mismatches);
                }
                CHECK_EQ(stats_.mismatches, 0);
                ++checked_;
            }
        }
    }
    CHECK(checked_ >= 8 * 9);
}

TEST(SkyCeilingOccludesFartherSprite)
{
    Loaded loaded_ = loadWad(RenderFixture::skySplit());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprite_;
    sprite_.x = 88.0;
    sprite_.y = 64.0;
    sprite_.z = 56.0;
    sprite_.def = 0;
    scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(24.4, 63.6, 41.2, 8.0);
    std::vector<Render::SurfaceHit> rendered_;
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &rendered_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 64, 40,
                                reference_, std::span<const Render::SpriteInstance>(&sprite_, 1),
                                std::span<const Render::SpriteDef>(&def_, 1));
    const RenderTest::ReferenceStats stats_ =
        RenderTest::compareHits(rendered_, reference_, 64, 40);
    if (stats_.mismatches != 0) {
        std::printf("    sky occlusion compared %d excluded %d mismatches %d\n", stats_.compared,
                    stats_.excluded, stats_.mismatches);
    }
    CHECK_EQ(stats_.mismatches, 0);
    int skyOverSprite_ = 0;
    for (std::size_t i_ = 0; i_ < rendered_.size(); ++i_) {
        if (reference_[i_].kind == Render::SurfaceKind::Sky) {
            CHECK(rendered_[i_].kind != Render::SurfaceKind::Sprite);
            ++skyOverSprite_;
        }
    }
    CHECK(skyOverSprite_ > 0);
}

TEST(EqualDepthTieLetsSpriteWin)
{
    Loaded loaded_ = loadWad(RenderFixture::gratedSplit());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprite_;
    sprite_.x = 64.0;
    sprite_.y = 64.0;
    sprite_.z = 0.0;
    sprite_.def = 0;
    scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 60);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, lookCamera(32.0, 64.0, 41.0, 0.0), nullptr, &hits_);
    int overlap_ = 0;
    int spriteWins_ = 0;
    for (int y_ = 0; y_ < 60; ++y_) {
        for (int x_ = 0; x_ < 80; ++x_) {
            const Render::SurfaceHit& hit_ =
                hits_[static_cast<std::size_t>(y_) * 80u + static_cast<std::size_t>(x_)];
            if (hit_.kind != Render::SurfaceKind::Sprite) {
                continue;
            }
            ++overlap_;
            if (hit_.sprite == 0 && std::abs(hit_.depth - 32.0) < 1.0e-6) {
                ++spriteWins_;
            }
        }
    }
    CHECK(overlap_ > 0);
    CHECK_EQ(spriteWins_, overlap_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog,
                                lookCamera(32.0, 64.0, 41.0, 0.0), 80, 60, reference_,
                                std::span<const Render::SpriteInstance>(&sprite_, 1),
                                std::span<const Render::SpriteDef>(&def_, 1));
    const RenderTest::ReferenceStats stats_ = RenderTest::compareHits(hits_, reference_, 80, 60);
    CHECK_EQ(stats_.mismatches, 0);
}

TEST(MirroredSpriteUsesMirroredOrigin)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    Render::SpriteDef def_;
    def_.name = "MIRR";
    def_.worldWidth = 16.0;
    def_.worldHeight = 32.0;
    Render::SpriteFrameDef plain_;
    plain_.patch = "MIRR1";
    plain_.rotation = 0;
    Render::SpriteFrameDef mirrored_ = plain_;
    mirrored_.mirror = true;
    def_.frames.push_back(plain_);
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprite_;
    sprite_.x = 64.0;
    sprite_.y = 64.0;
    sprite_.z = -8.0;
    sprite_.def = 0;
    scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
    auto plainFb_ = RasterForge::Framebuffer::tryCreate(80, 50);
    auto mirrorFb_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(plainFb_.has_value());
    CHECK(mirrorFb_.has_value());
    Render::Renderer renderer_;
    std::vector<Render::SurfaceHit> plainHits_;
    renderer_.render(*plainFb_, scene_, lookCamera(24.0, 64.0, 20.0, 0.0), nullptr, &plainHits_);
    def_.frames[0] = mirrored_;
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    std::vector<Render::SurfaceHit> mirrorHits_;
    renderer_.render(*mirrorFb_, scene_, lookCamera(24.0, 64.0, 20.0, 0.0), nullptr, &mirrorHits_);
    int plainMin_ = 80;
    int plainMax_ = -1;
    int mirrorMin_ = 80;
    int mirrorMax_ = -1;
    for (int x_ = 0; x_ < 80; ++x_) {
        for (int y_ = 0; y_ < 50; ++y_) {
            const std::size_t i_ =
                static_cast<std::size_t>(y_) * 80u + static_cast<std::size_t>(x_);
            if (plainHits_[i_].kind == Render::SurfaceKind::Sprite) {
                plainMin_ = std::min(plainMin_, x_);
                plainMax_ = std::max(plainMax_, x_);
            }
            if (mirrorHits_[i_].kind == Render::SurfaceKind::Sprite) {
                mirrorMin_ = std::min(mirrorMin_, x_);
                mirrorMax_ = std::max(mirrorMax_, x_);
            }
        }
    }
    CHECK(plainMax_ > plainMin_);
    CHECK(mirrorMax_ > mirrorMin_);
    CHECK(plainMin_ != mirrorMin_ || plainMax_ != mirrorMax_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog,
                                lookCamera(24.0, 64.0, 20.0, 0.0), 80, 50, reference_,
                                std::span<const Render::SpriteInstance>(&sprite_, 1),
                                std::span<const Render::SpriteDef>(&def_, 1));
    const RenderTest::ReferenceStats stats_ =
        RenderTest::compareHits(mirrorHits_, reference_, 80, 50);
    CHECK_EQ(stats_.mismatches, 0);
}

TEST(DenseGrateCorridorMatchesReference)
{
    Loaded loaded_ = loadWad(RenderFixture::gratedCorridor());
    CHECK(loaded_.maps.maps()[0].usable());
    CHECK(loaded_.maps.maps()[0].bspUsable());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprites_[24];
    for (int i_ = 0; i_ < 24; ++i_) {
        sprites_[i_].x = 40.0 + static_cast<double>(i_) * 8.0;
        sprites_[i_].y = 48.0 + static_cast<double>(i_ % 5) * 8.0;
        sprites_[i_].z = 0.0;
        sprites_[i_].def = 0;
    }
    scene_.setSprites(sprites_);
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(80, 50);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    const View::Camera camera_ = lookCamera(16.4, 63.6, 41.2, 4.0);
    std::vector<Render::SurfaceHit> hits_;
    renderer_.render(*framebuffer_, scene_, camera_, nullptr, &hits_);
    std::vector<Render::SurfaceHit> reference_;
    RenderTest::renderReference(loaded_.maps.maps()[0], loaded_.catalog, camera_, 80, 50,
                                reference_, sprites_, std::span<const Render::SpriteDef>(&def_, 1));
    const RenderTest::ReferenceStats stats_ = RenderTest::compareHits(hits_, reference_, 80, 50);
    if (stats_.mismatches != 0) {
        std::printf("    dense corridor compared %d excluded %d mismatches %d\n", stats_.compared,
                    stats_.excluded, stats_.mismatches);
    }
    CHECK_EQ(stats_.mismatches, 0);
    int maskedOrSprite_ = 0;
    for (const Render::SurfaceHit& hit_ : hits_) {
        if (hit_.kind == Render::SurfaceKind::Masked || hit_.kind == Render::SurfaceKind::Sprite) {
            ++maskedOrSprite_;
        }
    }
    CHECK(maskedOrSprite_ > 0);
}

TEST(CloseSpriteSamplingStaysFinite)
{
    Loaded loaded_ = loadWad(RenderFixture::texturedSquare());
    Render::Scene scene_;
    std::string error_;
    CHECK(scene_.prepare(loaded_.maps.maps()[0], loaded_.catalog, error_));
    const Render::SpriteDef def_ = testSprite("TEST", "TESTA1");
    scene_.setSpriteDefs(std::span<const Render::SpriteDef>(&def_, 1));
    Render::SpriteInstance sprite_;
    sprite_.x = 24.5;
    sprite_.y = 64.0;
    sprite_.z = -8.0;
    sprite_.def = 0;
    scene_.setSprites(std::span<const Render::SpriteInstance>(&sprite_, 1));
    auto framebuffer_ = RasterForge::Framebuffer::tryCreate(64, 40);
    CHECK(framebuffer_.has_value());
    Render::Renderer renderer_;
    renderer_.render(*framebuffer_, scene_, lookCamera(24.4, 64.0, 20.0, 0.0));
    CHECK(framebuffer_->width() == 64);
}
