// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Player.h>

#include <cmath>

namespace Simulation {

double normalizeYaw(double yaw)
{
    if (!std::isfinite(yaw)) {
        return 0.0;
    }
    yaw = std::fmod(yaw, 360.0);
    if (yaw < 0.0) {
        yaw += 360.0;
    }
    if (!(yaw < 360.0) || yaw == 0.0) {
        return 0.0;
    }
    return yaw;
}

MoveCommand clampCommand(MoveCommand command)
{
    if (!std::isfinite(command.forward)) {
        command.forward = 0.0;
    }
    if (!std::isfinite(command.strafe)) {
        command.strafe = 0.0;
    }
    if (!std::isfinite(command.yawDelta)) {
        command.yawDelta = 0.0;
    }
    if (command.forward > 1.0) {
        command.forward = 1.0;
    } else if (command.forward < -1.0) {
        command.forward = -1.0;
    }
    if (command.strafe > 1.0) {
        command.strafe = 1.0;
    } else if (command.strafe < -1.0) {
        command.strafe = -1.0;
    }
    if (command.weaponSlot < 0 || command.weaponSlot > 9) {
        command.weaponSlot = 0;
    }
    return command;
}

CameraPose cameraFromPlayer(const PlayerState& player, const PlayerConfig& config)
{
    CameraPose pose_;
    pose_.x = player.x;
    pose_.y = player.y;
    pose_.z = player.z + config.eyeHeight + player.eyeOffset;
    pose_.yaw = player.yaw;
    return pose_;
}

CameraPose interpolatePose(const CameraPose& previous, const CameraPose& current, double alpha)
{
    if (!std::isfinite(alpha)) {
        alpha = 1.0;
    }
    if (alpha < 0.0) {
        alpha = 0.0;
    } else if (alpha > 1.0) {
        alpha = 1.0;
    }
    CameraPose pose_;
    pose_.x = previous.x + (current.x - previous.x) * alpha;
    pose_.y = previous.y + (current.y - previous.y) * alpha;
    pose_.z = previous.z + (current.z - previous.z) * alpha;
    double delta_ = current.yaw - previous.yaw;
    if (delta_ > 180.0) {
        delta_ -= 360.0;
    } else if (delta_ < -180.0) {
        delta_ += 360.0;
    }
    pose_.yaw = normalizeYaw(previous.yaw + delta_ * alpha);
    return pose_;
}

bool playerStatesEqual(const PlayerState& a, const PlayerState& b)
{
    return a.id == b.id && a.x == b.x && a.y == b.y && a.z == b.z && a.yaw == b.yaw &&
           a.velocityZ == b.velocityZ && a.grounded == b.grounded && a.sector == b.sector &&
           a.floorHeight == b.floorHeight && a.ceilingHeight == b.ceilingHeight &&
           a.eyeOffset == b.eyeOffset && a.eyeOffsetRate == b.eyeOffsetRate;
}

void CommandLog::clear()
{
    m_commands.clear();
}

void CommandLog::record(const MoveCommand& command)
{
    m_commands.push_back(command);
}

} // namespace Simulation
