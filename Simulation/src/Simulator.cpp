// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Simulator.h>

#include <cmath>
#include <numbers>
#include <utility>

namespace Simulation {
namespace {

[[nodiscard]] double yawRadians(double yaw)
{
    return yaw * (std::numbers::pi / 180.0);
}

void applySupportFloor(PlayerState& player, const Support& support, const PlayerConfig& config)
{
    if (!support.valid) {
        return;
    }
    player.sector = support.sector;
    player.floorHeight = support.floorHeight;
    player.ceilingHeight = support.ceilingHeight;

    const double stepLimit_ = player.z + config.maxStepHeight;
    if (player.grounded) {
        if (support.floorHeight > player.z + 1.0e-6 && support.floorHeight <= stepLimit_ + 1.0e-6) {
            player.z = support.floorHeight;
            player.velocityZ = 0.0;
        } else if (support.floorHeight + 1.0e-6 < player.z) {
            player.grounded = false;
        } else if (support.floorHeight <= stepLimit_ + 1.0e-6) {
            player.z = support.floorHeight;
            player.velocityZ = 0.0;
            player.grounded = true;
        }
    }
}

} // namespace

Simulator::Simulator(SimulationConfig config) : m_config(config), m_clock(config)
{
}

void Simulator::setConfig(const SimulationConfig& config)
{
    m_config = config;
    m_clock.setConfig(config);
}

void Simulator::setWorld(World world)
{
    m_world = std::move(world);
}

bool Simulator::spawn(double x, double y, double yaw)
{
    if (!simulationConfigValid(m_config) || !worldValid(m_world) || !std::isfinite(x) ||
        !std::isfinite(y) || !std::isfinite(yaw)) {
        return false;
    }
    m_player = PlayerState{};
    m_player.x = x;
    m_player.y = y;
    m_player.yaw = normalizeYaw(yaw);
    depenetrate(m_world, m_player, m_config);
    refreshSupport();
    if (m_player.floorHeight != 0.0 || m_player.sector >= 0) {
        m_player.z = m_player.floorHeight;
    }
    m_player.velocityZ = 0.0;
    m_player.grounded = true;
    refreshSupport();
    m_previous = m_player;
    m_clock.reset();
    if (m_player.sector < 0 || !pointInsideWorld(m_world, m_player.x, m_player.y)) {
        return false;
    }
    for (const Segment& segment_ : m_world.segments) {
        if (!segmentBlocksPlayer(m_world, segment_, m_player, m_config.player)) {
            continue;
        }
        if (distancePointSegment({m_player.x, m_player.y}, segment_) <
            m_config.player.radius - 1.0e-4) {
            return false;
        }
    }
    return true;
}

void Simulator::setPlayer(const PlayerState& player)
{
    m_player = player;
    m_player.yaw = normalizeYaw(m_player.yaw);
    m_previous = m_player;
}

void Simulator::refreshSupport()
{
    const Support support_ = querySupport(m_world, m_player.x, m_player.y, m_config.player.radius);
    if (!support_.valid) {
        return;
    }
    m_player.sector = support_.sector;
    m_player.floorHeight = support_.floorHeight;
    m_player.ceilingHeight = support_.ceilingHeight;
}

void Simulator::applyVertical(double dt)
{
    refreshSupport();
    applySupportFloor(m_player,
                      querySupport(m_world, m_player.x, m_player.y, m_config.player.radius),
                      m_config.player);

    if (!m_player.grounded) {
        m_player.velocityZ -= m_config.player.gravity * dt;
        m_player.z += m_player.velocityZ * dt;
        refreshSupport();
        if (m_player.z <= m_player.floorHeight) {
            m_player.z = m_player.floorHeight;
            m_player.velocityZ = 0.0;
            m_player.grounded = true;
        }
    }

    if (m_player.z + m_config.player.height > m_player.ceilingHeight) {
        m_player.z = m_player.ceilingHeight - m_config.player.height;
        if (m_player.velocityZ > 0.0) {
            m_player.velocityZ = 0.0;
        }
        if (m_player.z < m_player.floorHeight) {
            m_player.z = m_player.floorHeight;
        }
    }
}

void Simulator::tick(const MoveCommand& command)
{
    m_previous = m_player;
    if (!simulationConfigValid(m_config) || !worldValid(m_world)) {
        return;
    }

    const MoveCommand clamped_ = clampCommand(command);
    m_player.yaw = normalizeYaw(m_player.yaw + clamped_.yawDelta);

    double forward_ = clamped_.forward;
    double strafe_ = clamped_.strafe;
    const double mag_ = std::sqrt(forward_ * forward_ + strafe_ * strafe_);
    if (mag_ > 1.0) {
        forward_ /= mag_;
        strafe_ /= mag_;
    }

    const double speed_ = clamped_.run ? m_config.player.runSpeed : m_config.player.walkSpeed;
    const double dt_ = tickDuration(m_config);
    const double rad_ = yawRadians(m_player.yaw);
    const double cos_ = std::cos(rad_);
    const double sin_ = std::sin(rad_);
    const Vec2 delta_{(cos_ * forward_ + sin_ * strafe_) * speed_ * dt_,
                      (sin_ * forward_ - cos_ * strafe_) * speed_ * dt_};

    depenetrate(m_world, m_player, m_config);
    const SlideResult slide_ = slideMove(m_world, m_player, delta_, m_config);
    m_player.x = slide_.position.x;
    m_player.y = slide_.position.y;
    depenetrate(m_world, m_player, m_config);
    applyVertical(dt_);
}

void Simulator::tick(const MoveCommand& command, CommandLog& log)
{
    log.record(command);
    tick(command);
}

void Simulator::replay(const CommandLog& log)
{
    for (const MoveCommand& command_ : log.commands()) {
        tick(command_);
    }
}

CameraPose Simulator::cameraPose() const
{
    return cameraFromPlayer(m_player, m_config.player);
}

CameraPose Simulator::interpolatedCamera(double alpha) const
{
    return interpolatePose(cameraFromPlayer(m_previous, m_config.player),
                           cameraFromPlayer(m_player, m_config.player), alpha);
}

} // namespace Simulation
