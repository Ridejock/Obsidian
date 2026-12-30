// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Simulator.h>

#include <Simulation/Systems.h>

#include <cassert>
#include <cmath>
#include <numbers>
#include <utility>

namespace Simulation {
namespace {

[[nodiscard]] double yawRadians(double yaw)
{
    return yaw * (std::numbers::pi / 180.0);
}

void clampEye(PlayerState& player, const PlayerConfig& config)
{
    const double minEye_ = player.z + config.minEyeHeight;
    const double headRoom_ = config.height - config.eyeHeight;
    const double maxEye_ = player.ceilingHeight - (headRoom_ > 0.0 ? headRoom_ : 0.0);
    double eye_ = player.z + config.eyeHeight + player.eyeOffset;
    if (eye_ < minEye_) {
        eye_ = minEye_;
    }
    if (std::isfinite(maxEye_) && eye_ > maxEye_) {
        eye_ = maxEye_;
    }
    // A ceiling limit below the feet must never push the eye under the floor.
    if (eye_ < minEye_) {
        eye_ = minEye_;
    }
    assert(eye_ + 1.0e-12 >= minEye_);
    player.eyeOffset = eye_ - player.z - config.eyeHeight;
    if (std::abs(player.eyeOffset) <= 1.0e-12) {
        player.eyeOffset = 0.0;
        player.eyeOffsetRate = 0.0;
    }
}

void beginStepSmooth(PlayerState& player, double rise, const SimulationConfig& config)
{
    if (!(rise > 1.0e-6) || config.player.viewHeightSmoothTime <= 0.0) {
        player.eyeOffset = 0.0;
        player.eyeOffsetRate = 0.0;
        return;
    }
    player.eyeOffset -= rise;
    // Linear recovery in units per second. The tick then applies rate * dt,
    // so the configured duration stays the same when the tick rate changes.
    player.eyeOffsetRate = -player.eyeOffset / config.player.viewHeightSmoothTime;
    clampEye(player, config.player);
}

void recoverEye(PlayerState& player, const SimulationConfig& config, double dt)
{
    if (player.eyeOffset < 0.0 && player.eyeOffsetRate > 0.0) {
        player.eyeOffset += player.eyeOffsetRate * dt;
        if (player.eyeOffset >= 0.0) {
            player.eyeOffset = 0.0;
            player.eyeOffsetRate = 0.0;
        }
    } else if (player.eyeOffset > 0.0 && player.eyeOffsetRate < 0.0) {
        player.eyeOffset += player.eyeOffsetRate * dt;
        if (player.eyeOffset <= 0.0) {
            player.eyeOffset = 0.0;
            player.eyeOffsetRate = 0.0;
        }
    } else if (player.eyeOffset != 0.0 && config.player.viewHeightSmoothTime <= 0.0) {
        player.eyeOffset = 0.0;
        player.eyeOffsetRate = 0.0;
    }
    clampEye(player, config.player);
}

bool applySupportFloor(PlayerState& player, const Support& support, const SimulationConfig& config)
{
    if (!support.valid) {
        return false;
    }
    player.sector = support.sector;
    player.floorHeight = support.floorHeight;
    player.ceilingHeight = support.ceilingHeight;

    const double stepLimit_ = player.z + config.player.maxStepHeight;
    if (player.grounded) {
        if (support.floorHeight > player.z + 1.0e-6 && support.floorHeight <= stepLimit_ + 1.0e-6) {
            const double rise_ = support.floorHeight - player.z;
            player.z = support.floorHeight;
            player.velocityZ = 0.0;
            beginStepSmooth(player, rise_, config);
            return true;
        } else if (support.floorHeight + 1.0e-6 < player.z) {
            // Small drops keep the current gravity fall. Doom falls too, and
            // snapping a grounded drop would change body z and landing time.
            player.grounded = false;
        } else if (support.floorHeight <= stepLimit_ + 1.0e-6) {
            player.z = support.floorHeight;
            player.velocityZ = 0.0;
            player.grounded = true;
        }
    }
    return false;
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
    if (m_world.restSectors.size() != m_world.sectors.size()) {
        captureRestHeights(m_world);
    }
    m_world.pendingCrossings.clear();
    publishHeightSnapshot(m_world);
    m_registry.reset();
    m_entitySnapshot = {};
    m_effects.clear();
    m_player = {};
    m_previous = {};
}

void Simulator::setDefinitions(DefinitionTable definitions)
{
    m_definitions = std::move(definitions);
}

EntityId Simulator::spawnEntity(const SpawnRequest& request)
{
    return m_registry.create(request);
}

EntityId Simulator::spawnDefinition(std::string_view contentId, Transform transform)
{
    const auto id_ = m_definitions.findId(contentId);
    if (!id_) {
        return {};
    }
    const EntityDefinition* definition_ = m_definitions.find(*id_);
    if (definition_ == nullptr) {
        return {};
    }
    return m_registry.create(spawnFromDefinition(*definition_, *id_, transform));
}

void Simulator::queueSpawn(SpawnRequest request)
{
    m_registry.queueCreate(std::move(request));
}

void Simulator::queueDestroy(EntityId id)
{
    m_registry.queueDestroy(id);
}

void Simulator::queueEffect(std::string_view contentId, Transform transform, int periodTicks)
{
    PeriodicEffect effect_;
    effect_.contentId = std::string(contentId);
    effect_.transform = transform;
    effect_.periodTicks = periodTicks > 0 ? periodTicks : 1;
    effect_.remaining = 0;
    m_effects.push_back(std::move(effect_));
}

void Simulator::pullPlayerFromRegistry()
{
    const EntityId id_ = m_registry.player();
    m_player.id = id_;
    if (const Transform* transform_ = m_registry.transform(id_)) {
        m_player.x = transform_->x;
        m_player.y = transform_->y;
        m_player.z = transform_->z;
        m_player.yaw = transform_->yaw;
    }
}

void Simulator::pushPlayerToRegistry()
{
    const EntityId id_ = m_registry.player();
    m_player.id = id_;
    if (Transform* transform_ = m_registry.transform(id_)) {
        transform_->x = m_player.x;
        transform_->y = m_player.y;
        transform_->z = m_player.z;
        transform_->yaw = m_player.yaw;
    }
}

void Simulator::publishEntities()
{
    m_registry.publishSnapshot(m_entitySnapshot);
}

void Simulator::spawnPeriodicEffects()
{
    for (PeriodicEffect& effect_ : m_effects) {
        if (effect_.remaining > 0) {
            --effect_.remaining;
            continue;
        }
        const auto id_ = m_definitions.findId(effect_.contentId);
        if (!id_) {
            effect_.remaining = effect_.periodTicks;
            continue;
        }
        const EntityDefinition* definition_ = m_definitions.find(*id_);
        if (definition_ != nullptr) {
            m_registry.queueCreate(spawnFromDefinition(*definition_, *id_, effect_.transform));
        }
        effect_.remaining = effect_.periodTicks;
    }
}

const PlayerState& Simulator::player() const
{
    m_playerView = m_player;
    const EntityId id_ = m_registry.player();
    m_playerView.id = id_;
    if (const Transform* transform_ = m_registry.transform(id_)) {
        m_playerView.x = transform_->x;
        m_playerView.y = transform_->y;
        m_playerView.z = transform_->z;
        m_playerView.yaw = transform_->yaw;
    }
    return m_playerView;
}

bool Simulator::spawn(double x, double y, double yaw)
{
    if (!simulationConfigValid(m_config) || !worldValid(m_world) || !std::isfinite(x) ||
        !std::isfinite(y) || !std::isfinite(yaw)) {
        return false;
    }
    if (m_registry.alive(m_registry.player())) {
        m_registry.queueDestroy(m_registry.player());
        m_registry.processDestroys();
    }
    m_player = PlayerState{};
    m_player.x = x;
    m_player.y = y;
    m_player.yaw = normalizeYaw(yaw);
    SpawnRequest playerSpawn_;
    playerSpawn_.player = true;
    playerSpawn_.transform = Transform{m_player.x, m_player.y, m_player.z, m_player.yaw};
    playerSpawn_.collider = Collider{m_config.player.radius, m_config.player.height, true, false};
    playerSpawn_.motion = Motion{};
    const EntityId playerId_ = m_registry.create(playerSpawn_);
    m_player.id = playerId_;
    depenetrate(m_world, m_player, m_config, &m_registry, playerId_);
    pushPlayerToRegistry();
    refreshSupport();
    if (m_player.floorHeight != 0.0 || m_player.sector >= 0) {
        m_player.z = m_player.floorHeight;
    }
    m_player.velocityZ = 0.0;
    m_player.grounded = true;
    m_player.eyeOffset = 0.0;
    m_player.eyeOffsetRate = 0.0;
    pushPlayerToRegistry();
    refreshSupport();
    m_previous = m_player;
    m_useHeld = false;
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
    m_registry.publishSnapshot(m_entitySnapshot);
    return true;
}

void Simulator::setPlayer(const PlayerState& player)
{
    m_player = player;
    m_player.yaw = normalizeYaw(m_player.yaw);
    if (!m_registry.alive(m_registry.player())) {
        SpawnRequest playerSpawn_;
        playerSpawn_.player = true;
        playerSpawn_.transform = Transform{m_player.x, m_player.y, m_player.z, m_player.yaw};
        playerSpawn_.collider = Collider{m_config.player.radius, m_config.player.height, true, false};
        (void)m_registry.create(playerSpawn_);
    }
    pushPlayerToRegistry();
    pullPlayerFromRegistry();
    m_previous = m_player;
    m_useHeld = false;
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
    const bool stepped_ = applySupportFloor(
        m_player, querySupport(m_world, m_player.x, m_player.y, m_config.player.radius), m_config);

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

    // Hold the full step offset on the step tick, then recover on later ticks
    // so the eye reaches eyeHeight after viewHeightSmoothTime seconds.
    if (!stepped_) {
        recoverEye(m_player, m_config, dt);
    } else {
        clampEye(m_player, m_config.player);
    }
}

void Simulator::applyHorizontal(const MoveCommand& command, double dt)
{
    double forward_ = command.forward;
    double strafe_ = command.strafe;
    const double mag_ = std::sqrt(forward_ * forward_ + strafe_ * strafe_);
    if (mag_ > 1.0) {
        forward_ /= mag_;
        strafe_ /= mag_;
    }

    const double speed_ = command.run ? m_config.player.runSpeed : m_config.player.walkSpeed;
    const double rad_ = yawRadians(m_player.yaw);
    const double cos_ = std::cos(rad_);
    const double sin_ = std::sin(rad_);
    const Vec2 delta_{(cos_ * forward_ + sin_ * strafe_) * speed_ * dt,
                      (sin_ * forward_ - cos_ * strafe_) * speed_ * dt};

    pullPlayerFromRegistry();
    depenetrate(m_world, m_player, m_config, &m_registry, m_registry.player());
    const SlideResult slide_ =
        slideMove(m_world, m_player, delta_, m_config, &m_registry, m_registry.player());
    m_player.x = slide_.position.x;
    m_player.y = slide_.position.y;
    depenetrate(m_world, m_player, m_config, &m_registry, m_registry.player());
    pushPlayerToRegistry();
}

void Simulator::tick(const MoveCommand& command)
{
    pullPlayerFromRegistry();
    m_previous = m_player;
    if (!simulationConfigValid(m_config) || !worldValid(m_world)) {
        return;
    }

    // Merged M10/M11 tick order:
    // 1. Process queued creation requests, including periodic effects.
    spawnPeriodicEffects();
    m_registry.processCreates();

    // 2. Consume player commands.
    const MoveCommand clamped_ = clampCommand(command);
    m_player.yaw = normalizeYaw(m_player.yaw + clamped_.yawDelta);
    pushPlayerToRegistry();
    const double dt_ = tickDuration(m_config);

    // 3. Resolve M10 interaction requests. Walk-over events recorded last
    // tick run here, ordered by segment index.
    clearDoorActivations(m_world);
    tickDoorCooldowns(m_world, dt_);
    resolvePendingCrossings(m_world, m_player, m_config);
    const bool usePress_ = clamped_.use && !m_useHeld;
    m_useHeld = clamped_.use;
    if (usePress_) {
        resolveUse(m_world, m_player, m_config);
    }

    // 4. Update active sector movers. Each proposal is validated before the
    // authoritative heights change.
    m_previousFloors.resize(m_world.sectors.size());
    m_previousCeilings.resize(m_world.sectors.size());
    for (std::size_t i_ = 0; i_ < m_world.sectors.size(); ++i_) {
        m_previousFloors[i_] = m_world.sectors[i_].floorHeight;
        m_previousCeilings[i_] = m_world.sectors[i_].ceilingHeight;
    }
    updateMovers(m_world, m_player, m_config, dt_, &m_registry);

    // 5. Resolve support, carry, and obstruction after the movers have moved.
    carryPlayer(m_world, m_player, m_config, m_previousFloors);
    pushPlayerToRegistry();
    carryEntities(m_world, m_registry, m_config, m_previousFloors);

    // 6. Process player movement and gravity, then other entity motion.
    applyHorizontal(clamped_, dt_);
    applyVertical(dt_);
    pushPlayerToRegistry();
    updateEntityMotion(m_world, m_registry, m_config, dt_);
    pullPlayerFromRegistry();
    // Walking into a closing door can overlap after the mover step. Reverse
    // before the snapshot so the ceiling never commits below the player.
    resolveClosingObstruction(m_world, m_player, m_config, m_previousCeilings, &m_registry);
    pushPlayerToRegistry();

    // 7. Record M10 crossing-trigger events for the next tick.
    recordCrossings(m_world, {m_previous.x, m_previous.y}, {m_player.x, m_player.y});

    // 8. Detect overlap events from trigger volumes.
    detectOverlapEvents(m_registry);

    // 9. Update animation and lifetime counters.
    updateAnimationAndLifetime(m_registry);

    // 10. Process destruction requests.
    m_registry.processDestroys();

    // 11. Publish the completed snapshots. One writer, one copy.
    publishHeightSnapshot(m_world);
    m_registry.publishSnapshot(m_entitySnapshot);
    pullPlayerFromRegistry();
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
    return cameraFromPlayer(player(), m_config.player);
}

CameraPose Simulator::interpolatedCamera(double alpha) const
{
    CameraPose pose_ = interpolatePose(cameraFromPlayer(m_previous, m_config.player),
                                       cameraFromPlayer(player(), m_config.player), alpha);
    // The current tick may already have clamped the eye under a lower ceiling.
    // Blending from the previous eye can otherwise sit above that limit on an
    // in-between frame, so the displayed eye uses the current ceiling clamp.
    const double headRoom_ = m_config.player.height - m_config.player.eyeHeight;
    const double maxEye_ = m_player.ceilingHeight - (headRoom_ > 0.0 ? headRoom_ : 0.0);
    if (std::isfinite(maxEye_) && pose_.z > maxEye_) {
        pose_.z = maxEye_;
    }
    return pose_;
}

} // namespace Simulation
