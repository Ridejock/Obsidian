// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <View/Camera.h>

#include <cmath>
#include <limits>

TEST(CameraMovesForwardAndStrafes)
{
    View::Camera camera_;
    camera_.yaw = 0.0;
    View::moveForward(camera_, 10.0);
    CHECK(std::abs(camera_.x - 10.0) < 1e-9);
    CHECK(std::abs(camera_.y - 0.0) < 1e-9);
    View::strafeRight(camera_, 4.0);
    CHECK(std::abs(camera_.x - 10.0) < 1e-9);
    CHECK(std::abs(camera_.y + 4.0) < 1e-9);
}

TEST(CameraRotatesAndResets)
{
    View::Camera spawn_;
    spawn_.x = 3.0;
    spawn_.y = 5.0;
    spawn_.z = 41.0;
    spawn_.yaw = 90.0;
    View::Camera camera_ = spawn_;
    View::rotateYaw(camera_, 90.0);
    CHECK(std::abs(camera_.yaw - 180.0) < 1e-9);
    View::moveForward(camera_, 8.0);
    CHECK(std::abs(camera_.x + 5.0) < 1e-9);
    View::adjustHeight(camera_, 7.0);
    CHECK(std::abs(camera_.z - 48.0) < 1e-9);
    View::resetCamera(camera_, spawn_);
    CHECK(std::abs(camera_.x - 3.0) < 1e-9);
    CHECK(std::abs(camera_.y - 5.0) < 1e-9);
    CHECK(std::abs(camera_.z - 41.0) < 1e-9);
    CHECK(std::abs(camera_.yaw - 90.0) < 1e-9);
}

TEST(NormalizeYawWrapsIntoRange)
{
    CHECK(std::abs(View::normalizeYaw(0.0) - 0.0) < 1e-9);
    CHECK(std::abs(View::normalizeYaw(450.0) - 90.0) < 1e-9);
    CHECK(std::abs(View::normalizeYaw(-90.0) - 270.0) < 1e-9);
    CHECK(std::abs(View::normalizeYaw(360.0) - 0.0) < 1e-9);
}

TEST(NormalizeYawKeepsHalfOpenRangeWithoutNegativeZero)
{
    const double tinyNegative_ = -1.0e-16;
    const double wrapped_ = View::normalizeYaw(tinyNegative_);
    CHECK(wrapped_ >= 0.0);
    CHECK(wrapped_ < 360.0);
    CHECK(wrapped_ == 0.0);
    CHECK(!std::signbit(wrapped_));

    const double negativeZero_ = View::normalizeYaw(-0.0);
    CHECK(negativeZero_ == 0.0);
    CHECK(!std::signbit(negativeZero_));

    const double nearFullTurn_ = View::normalizeYaw(-1.0e-12);
    CHECK(nearFullTurn_ >= 0.0);
    CHECK(nearFullTurn_ < 360.0);
    CHECK(!std::signbit(nearFullTurn_));
}

TEST(CameraRejectsInvalidFovAndNearPlane)
{
    View::Camera camera_;
    CHECK(View::cameraParamsValid(camera_));
    camera_.horizontalFov = 0.0;
    CHECK(!View::cameraParamsValid(camera_));
    camera_.horizontalFov = 90.0;
    camera_.nearPlane = 0.0;
    CHECK(!View::cameraParamsValid(camera_));
    camera_.nearPlane = 1.0;
    camera_.horizontalFov = 180.0;
    CHECK(!View::cameraParamsValid(camera_));
}
