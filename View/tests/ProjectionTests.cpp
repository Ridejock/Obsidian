// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <View/Projection.h>

#include <cmath>
#include <limits>

TEST(WorldToCameraPutsRightSideOnPositiveX)
{
    View::Camera camera_;
    camera_.yaw = 0.0;
    const View::CameraPoint ahead_ = View::worldToCamera(camera_, 10.0, 0.0, 0.0);
    CHECK(std::abs(ahead_.depth - 10.0) < 1e-9);
    CHECK(std::abs(ahead_.x - 0.0) < 1e-9);
    const View::CameraPoint right_ = View::worldToCamera(camera_, 0.0, -4.0, 2.0);
    CHECK(std::abs(right_.x - 4.0) < 1e-9);
    CHECK(std::abs(right_.z - 2.0) < 1e-9);
}

TEST(ProjectionKnownCoordinatesAndFov)
{
    View::Camera camera_;
    camera_.horizontalFov = 90.0;
    const double f_ = View::focalLength(320, 90.0);
    CHECK(std::abs(f_ - 160.0) < 1e-9);
    View::CameraPoint point_;
    point_.x = 0.0;
    point_.depth = 10.0;
    point_.z = 0.0;
    View::ScreenPoint screen_;
    CHECK(View::projectPoint(camera_, point_, 320, 200, screen_));
    CHECK(std::abs(screen_.x - 160.0) < 1e-9);
    CHECK(std::abs(screen_.y - 100.0) < 1e-9);

    point_.x = 10.0;
    CHECK(View::projectPoint(camera_, point_, 320, 200, screen_));
    CHECK(std::abs(screen_.x - 320.0) < 1e-9);

    camera_.horizontalFov = 60.0;
    const double f60_ = View::focalLength(320, 60.0);
    CHECK(f60_ > f_);
}

TEST(ProjectionScalesWithDepth)
{
    View::Camera camera_;
    View::CameraPoint near_;
    near_.x = 4.0;
    near_.depth = 8.0;
    View::CameraPoint far_ = near_;
    far_.depth = 16.0;
    View::ScreenPoint a_;
    View::ScreenPoint b_;
    CHECK(View::projectPoint(camera_, near_, 320, 200, a_));
    CHECK(View::projectPoint(camera_, far_, 320, 200, b_));
    CHECK(std::abs((a_.x - 160.0) - 2.0 * (b_.x - 160.0)) < 1e-9);
}

TEST(ClipBehindCameraAndNearPlane)
{
    View::CameraPoint behindA_{-2.0, -4.0, 0.0};
    View::CameraPoint behindB_{2.0, -1.0, 0.0};
    CHECK(!View::clipToNearPlane(behindA_, behindB_, 1.0).visible);

    View::CameraPoint front_{0.0, 5.0, 3.0};
    View::CameraPoint back_{0.0, -3.0, 3.0};
    const View::ClippedSegment clipped_ = View::clipToNearPlane(front_, back_, 1.0);
    CHECK(clipped_.visible);
    CHECK(!clipped_.clippedA);
    CHECK(clipped_.clippedB);
    CHECK(std::abs(clipped_.b.depth - 1.0) < 1e-9);
    CHECK(std::abs(clipped_.b.x - 0.0) < 1e-9);
}

TEST(ClipAndProjectRejectExtremeCoordinates)
{
    View::Camera camera_;
    View::CameraPoint bad_;
    bad_.x = std::numeric_limits<double>::infinity();
    bad_.depth = 4.0;
    View::ScreenPoint screen_;
    CHECK(!View::projectPoint(camera_, bad_, 320, 200, screen_));

    View::CameraPoint huge_;
    huge_.x = 1.0e300;
    huge_.depth = 1.0;
    CHECK(!View::projectPoint(camera_, huge_, 320, 200, screen_));

    View::CameraPoint a_{0.0, 2.0, 0.0};
    View::CameraPoint b_{std::numeric_limits<double>::quiet_NaN(), 2.0, 0.0};
    CHECK(!View::clipToNearPlane(a_, b_, 1.0).visible);
}
