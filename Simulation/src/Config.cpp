// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Config.h>

#include <cmath>

namespace Simulation {

bool playerConfigValid(const PlayerConfig& config)
{
    return std::isfinite(config.radius) && config.radius > 0.0 && std::isfinite(config.height) &&
           config.height > 0.0 && std::isfinite(config.eyeHeight) && config.eyeHeight > 0.0 &&
           config.eyeHeight <= config.height && std::isfinite(config.minEyeHeight) &&
           config.minEyeHeight > 0.0 && config.minEyeHeight <= config.eyeHeight &&
           std::isfinite(config.viewHeightSmoothTime) && config.viewHeightSmoothTime >= 0.0 &&
           std::isfinite(config.maxStepHeight) && config.maxStepHeight >= 0.0 &&
           std::isfinite(config.walkSpeed) && config.walkSpeed >= 0.0 &&
           std::isfinite(config.runSpeed) && config.runSpeed >= 0.0 &&
           std::isfinite(config.gravity) && config.gravity >= 0.0;
}

bool simulationConfigValid(const SimulationConfig& config)
{
    return std::isfinite(config.tickHz) && config.tickHz > 0.0 && config.maxTicksPerFrame > 0 &&
           config.maxSlideIterations > 0 && config.maxDepenetrateIterations > 0 &&
           config.maxContactPlanes > 0 && std::isfinite(config.contactTolerance) &&
           config.contactTolerance >= 0.0 && config.contactTolerance <= 0.01 &&
           std::isfinite(config.useReach) && config.useReach > 0.0 &&
           std::isfinite(config.useConeDegrees) && config.useConeDegrees >= 0.0 &&
           config.useConeDegrees <= 180.0 && std::isfinite(config.retriggerCooldown) &&
           config.retriggerCooldown >= 0.0 && std::isfinite(config.playerMaxHealth) &&
           config.playerMaxHealth > 0.0 && config.damageFlashTicks >= 0 &&
           config.combatEventCapacity > 0 && playerConfigValid(config.player);
}

double tickDuration(const SimulationConfig& config)
{
    if (!std::isfinite(config.tickHz) || config.tickHz <= 0.0) {
        return 1.0 / 120.0;
    }
    return 1.0 / config.tickHz;
}

} // namespace Simulation
