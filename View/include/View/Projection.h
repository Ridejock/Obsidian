// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <View/Camera.h>

namespace View {

// Camera space: x is right, depth is forward, z is up relative to the eye.
struct CameraPoint {
    double x = 0.0;
    double depth = 0.0;
    double z = 0.0;
};

struct ScreenPoint {
    double x = 0.0;
    double y = 0.0;
};

struct ClippedSegment {
    bool visible = false;
    CameraPoint a;
    CameraPoint b;
    bool clippedA = false;
    bool clippedB = false;
};

// f = (width / 2) / tan(horizontalFov / 2). Square pixels; the same f is
// used for both axes. Classic 4:3 pixel stretch is not applied.
[[nodiscard]] double focalLength(int width, double horizontalFov);

[[nodiscard]] CameraPoint worldToCamera(const Camera& camera, double worldX, double worldY,
                                        double worldZ);

// Projects a camera-space point. Fails when the point is not in front of the
// near plane, a coordinate is not finite, or the result is outside int32.
[[nodiscard]] bool projectPoint(const Camera& camera, const CameraPoint& point, int width,
                                int height, ScreenPoint& out);

// Clip a camera-space segment to depth >= nearPlane. A clipped end is marked
// so callers can skip drawing a vertical edge where no wall corner exists.
[[nodiscard]] ClippedSegment clipToNearPlane(const CameraPoint& a, const CameraPoint& b,
                                             double nearPlane);

} // namespace View
