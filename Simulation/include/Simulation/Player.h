// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Config.h>
#include <Simulation/Entity.h>
#include <Simulation/World.h>

#include <cstdint>
#include <vector>

namespace Simulation {

// One simulation tick of player intent. Axes are in [-1, 1] after the caller
// builds them; the simulator still clamps and renormalizes diagonals.
struct MoveCommand {
    double forward = 0.0;
    double strafe = 0.0;
    double yawDelta = 0.0;
    bool run = false;
    bool use = false;
    bool fire = false;
    // 1-9 selects that weapon slot. 0 means no slot request this tick.
    int weaponSlot = 0;
    bool cycleWeapon = false;
};

struct PlayerState {
    // Published snapshot of the registry Transform. The registry is the only
    // authoritative store. Tests and the camera read these fields; simulation
    // writes them back to the player entity after every mutation.
    EntityId id;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yaw = 0.0;
    double velocityZ = 0.0;
    bool grounded = true;
    int sector = -1;
    double floorHeight = 0.0;
    double ceilingHeight = 0.0;
    // Camera offset from z + eyeHeight. Negative after a step-up. Body z is
    // unchanged by this field. eyeOffsetRate is the recovery speed in units
    // per second, applied only on simulation ticks.
    double eyeOffset = 0.0;
    double eyeOffsetRate = 0.0;
};

struct CameraPose {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double yaw = 0.0;
};

[[nodiscard]] double normalizeYaw(double yaw);
[[nodiscard]] MoveCommand clampCommand(MoveCommand command);
[[nodiscard]] CameraPose cameraFromPlayer(const PlayerState& player, const PlayerConfig& config);
[[nodiscard]] CameraPose interpolatePose(const CameraPose& previous, const CameraPose& current,
                                         double alpha);
[[nodiscard]] bool playerStatesEqual(const PlayerState& a, const PlayerState& b);

// Records the command stream so a later run can replay the same ticks.
class CommandLog {
public:
    void clear();
    void record(const MoveCommand& command);
    [[nodiscard]] const std::vector<MoveCommand>& commands() const { return m_commands; }
    [[nodiscard]] std::size_t size() const { return m_commands.size(); }

private:
    std::vector<MoveCommand> m_commands;
};

} // namespace Simulation
