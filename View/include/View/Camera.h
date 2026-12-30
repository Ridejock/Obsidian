// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

namespace View {

// Free-moving debug camera. Independent of SDL and WAD parsing.
// Map Y is north. Yaw is degrees, 0 east, counter-clockwise positive.
struct Camera {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yaw = 0.0;

    double horizontalFov = 90.0;
    double nearPlane = 1.0;
};

inline constexpr double kDefaultMoveSpeed = 128.0;
inline constexpr double kDefaultTurnSpeed = 90.0;
inline constexpr double kDefaultHeightSpeed = 64.0;

[[nodiscard]] bool cameraParamsValid(const Camera& camera);
[[nodiscard]] double normalizeYaw(double yaw);

void moveForward(Camera& camera, double distance);
void strafeRight(Camera& camera, double distance);
void rotateYaw(Camera& camera, double deltaDegrees);
void adjustHeight(Camera& camera, double delta);
void resetCamera(Camera& camera, const Camera& spawn);

} // namespace View
