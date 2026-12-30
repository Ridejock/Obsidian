// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <View/Projection.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

namespace View {
namespace {

[[nodiscard]] double yawRadians(double yaw)
{
    return yaw * (std::numbers::pi / 180.0);
}

[[nodiscard]] bool finitePoint(const CameraPoint& point)
{
    return std::isfinite(point.x) && std::isfinite(point.depth) && std::isfinite(point.z);
}

[[nodiscard]] CameraPoint lerp(const CameraPoint& a, const CameraPoint& b, double t)
{
    CameraPoint out_;
    out_.x = a.x + (b.x - a.x) * t;
    out_.depth = a.depth + (b.depth - a.depth) * t;
    out_.z = a.z + (b.z - a.z) * t;
    return out_;
}

} // namespace

double focalLength(int width, double horizontalFov)
{
    if (width <= 0 || !std::isfinite(horizontalFov) || horizontalFov <= 1.0 ||
        horizontalFov >= 179.0) {
        return 0.0;
    }
    const double half_ = (horizontalFov * 0.5) * (std::numbers::pi / 180.0);
    const double tanHalf_ = std::tan(half_);
    if (!std::isfinite(tanHalf_) || tanHalf_ <= 0.0) {
        return 0.0;
    }
    return (static_cast<double>(width) * 0.5) / tanHalf_;
}

CameraPoint worldToCamera(const Camera& camera, double worldX, double worldY, double worldZ)
{
    CameraPoint out_;
    const double dx_ = worldX - camera.x;
    const double dy_ = worldY - camera.y;
    const double rad_ = yawRadians(camera.yaw);
    const double c_ = std::cos(rad_);
    const double s_ = std::sin(rad_);
    out_.depth = dx_ * c_ + dy_ * s_;
    out_.x = dx_ * s_ - dy_ * c_;
    out_.z = worldZ - camera.z;
    return out_;
}

bool projectPoint(const Camera& camera, const CameraPoint& point, int width, int height,
                  ScreenPoint& out)
{
    if (width <= 0 || height <= 0 || !cameraParamsValid(camera) || !finitePoint(point)) {
        return false;
    }
    if (point.depth < camera.nearPlane) {
        return false;
    }
    const double f_ = focalLength(width, camera.horizontalFov);
    if (f_ <= 0.0) {
        return false;
    }
    const double screenX_ =
        static_cast<double>(width) * 0.5 + (point.x / point.depth) * f_;
    const double screenY_ =
        static_cast<double>(height) * 0.5 - (point.z / point.depth) * f_;
    if (!std::isfinite(screenX_) || !std::isfinite(screenY_)) {
        return false;
    }
    const double min_ = static_cast<double>(std::numeric_limits<std::int32_t>::min());
    const double max_ = static_cast<double>(std::numeric_limits<std::int32_t>::max());
    if (screenX_ < min_ || screenX_ > max_ || screenY_ < min_ || screenY_ > max_) {
        return false;
    }
    out.x = screenX_;
    out.y = screenY_;
    return true;
}

ClippedSegment clipToNearPlane(const CameraPoint& a, const CameraPoint& b, double nearPlane)
{
    ClippedSegment result_;
    if (!finitePoint(a) || !finitePoint(b) || !std::isfinite(nearPlane) || nearPlane <= 0.0) {
        return result_;
    }
    const bool aFront_ = a.depth >= nearPlane;
    const bool bFront_ = b.depth >= nearPlane;
    if (!aFront_ && !bFront_) {
        return result_;
    }
    result_.visible = true;
    result_.a = a;
    result_.b = b;
    if (aFront_ && bFront_) {
        return result_;
    }
    const double denom_ = b.depth - a.depth;
    if (denom_ == 0.0) {
        result_.visible = false;
        return result_;
    }
    const double t_ = (nearPlane - a.depth) / denom_;
    if (!std::isfinite(t_)) {
        result_.visible = false;
        return result_;
    }
    CameraPoint hit_ = lerp(a, b, t_);
    if (!finitePoint(hit_)) {
        result_.visible = false;
        return result_;
    }
    // Interpolation can land a few ulps below the plane. Snap so later
    // near-plane tests keep the clipped wall.
    hit_.depth = nearPlane;
    if (!aFront_) {
        result_.a = hit_;
        result_.clippedA = true;
    } else {
        result_.b = hit_;
        result_.clippedB = true;
    }
    return result_;
}

} // namespace View
