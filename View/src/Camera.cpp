// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <View/Camera.h>

#include <cmath>
#include <numbers>

namespace View {
namespace {

[[nodiscard]] double yawRadians(double yaw)
{
    return yaw * (std::numbers::pi / 180.0);
}

void wrapYaw(Camera& camera)
{
    camera.yaw = normalizeYaw(camera.yaw);
}

} // namespace

double normalizeYaw(double yaw)
{
    if (!std::isfinite(yaw)) {
        return 0.0;
    }
    yaw = std::fmod(yaw, 360.0);
    if (yaw < 0.0) {
        yaw += 360.0;
    }
    // Tiny negative inputs can round to exactly 360 after the add. Keep the
    // half-open range [0, 360) and never return a negative zero.
    if (!(yaw < 360.0) || yaw == 0.0) {
        return 0.0;
    }
    return yaw;
}

bool cameraParamsValid(const Camera& camera)
{
    return std::isfinite(camera.x) && std::isfinite(camera.y) && std::isfinite(camera.z) &&
           std::isfinite(camera.yaw) && std::isfinite(camera.horizontalFov) &&
           std::isfinite(camera.nearPlane) && camera.horizontalFov > 1.0 &&
           camera.horizontalFov < 179.0 && camera.nearPlane > 0.0;
}

void moveForward(Camera& camera, double distance)
{
    if (!std::isfinite(distance)) {
        return;
    }
    const double rad_ = yawRadians(camera.yaw);
    camera.x += std::cos(rad_) * distance;
    camera.y += std::sin(rad_) * distance;
}

void strafeRight(Camera& camera, double distance)
{
    if (!std::isfinite(distance)) {
        return;
    }
    const double rad_ = yawRadians(camera.yaw);
    camera.x += std::sin(rad_) * distance;
    camera.y -= std::cos(rad_) * distance;
}

void rotateYaw(Camera& camera, double deltaDegrees)
{
    if (!std::isfinite(deltaDegrees)) {
        return;
    }
    camera.yaw += deltaDegrees;
    wrapYaw(camera);
}

void adjustHeight(Camera& camera, double delta)
{
    if (!std::isfinite(delta)) {
        return;
    }
    camera.z += delta;
}

void resetCamera(Camera& camera, const Camera& spawn)
{
    camera = spawn;
    wrapYaw(camera);
}

} // namespace View
