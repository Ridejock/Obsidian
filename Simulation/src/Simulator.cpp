// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Simulator.h>

#include <Simulation/Ai.h>
#include <Simulation/Hitscan.h>
#include <Simulation/Systems.h>

#include <algorithm>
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
    m_combatSnapshot = {};
    m_aiSnapshot = {};
    m_aiView = {};
    m_pendingDamage.clear();
    m_damageSequence.clear();
    m_combatEvents.clear();
    m_lastRay = {};
    m_damageFlashTicks = 0;
    m_ignoredDeadDamage = 0;
    m_rejectedInvalidDamage = 0;
    m_simTick = 0;
    m_effects.clear();
    m_player = {};
    m_previous = {};
}

void Simulator::setDefinitions(DefinitionTable definitions)
{
    m_definitions = std::move(definitions);
}

void Simulator::setWeapons(WeaponTable weapons)
{
    m_weapons = std::move(weapons);
    m_weapons.resolveDamageTypes(m_damageTypes);
}

void Simulator::setDamageTypes(DamageTypeTable types)
{
    m_damageTypes = std::move(types);
    m_weapons.resolveDamageTypes(m_damageTypes);
}

void Simulator::setPlayerWeapon(std::string_view contentId)
{
    m_playerWeapon = std::string(contentId);
    equipPlayerCombat();
}

void Simulator::queueDamage(DamageEvent event)
{
    if (!std::isfinite(event.amount) || event.amount < 0.0) {
        ++m_rejectedInvalidDamage;
        return;
    }
    if (event.tick == 0) {
        event.tick = m_simTick;
    }
    const std::uint32_t sourceIndex_ = event.source.index;
    if (sourceIndex_ >= m_damageSequence.size()) {
        m_damageSequence.resize(static_cast<std::size_t>(sourceIndex_) + 1u, 0);
    }
    event.sequence = m_damageSequence[sourceIndex_];
    ++m_damageSequence[sourceIndex_];
    m_pendingDamage.push_back(event);
}

void Simulator::resolveWeaponLoadout(SpawnRequest& request)
{
    if (!request.weapon) {
        return;
    }
    Weapon weapon_ = *request.weapon;
    if (weapon_.definition == kInvalidWeapon && request.identity) {
        if (const EntityDefinition* definition_ = m_definitions.find(request.identity->definition)) {
            if (definition_->weapon) {
                if (const auto id_ = m_weapons.findId(definition_->weapon->id)) {
                    weapon_.definition = *id_;
                }
            }
        }
    }
    if (const WeaponDefinition* def_ = m_weapons.find(weapon_.definition)) {
        if (weapon_.ammo <= 0) {
            weapon_.ammo = def_->startingAmmo;
        }
    }
    request.weapon = weapon_;
}

EntityId Simulator::spawnEntity(const SpawnRequest& request)
{
    SpawnRequest resolved_ = request;
    resolveWeaponLoadout(resolved_);
    return m_registry.create(resolved_);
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
    SpawnRequest request_ = spawnFromDefinition(*definition_, *id_, transform);
    resolveWeaponLoadout(request_);
    return m_registry.create(request_);
}

void Simulator::queueSpawn(SpawnRequest request)
{
    SpawnRequest resolved_ = std::move(request);
    resolveWeaponLoadout(resolved_);
    m_registry.queueCreate(std::move(resolved_));
}

void Simulator::queueDestroy(EntityId id)
{
    m_registry.queueDestroy(id);
}

void Simulator::queueEffect(std::string_view contentId, Transform transform, int periodTicks)
{
    PeriodicEffect effect_;
    if (const auto id_ = m_definitions.findId(contentId)) {
        effect_.definition = *id_;
    }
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
        const EntityDefinition* definition_ = m_definitions.find(effect_.definition);
        if (definition_ != nullptr) {
            SpawnRequest request_ =
                spawnFromDefinition(*definition_, effect_.definition, effect_.transform);
            resolveWeaponLoadout(request_);
            m_registry.queueCreate(std::move(request_));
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
    Health health_;
    health_.maximum = m_config.playerMaxHealth;
    health_.current = m_config.playerMaxHealth;
    playerSpawn_.health = health_;
    if (!m_playerWeapon.empty()) {
        playerSpawn_.weapon = Weapon{};
        if (const auto weaponId_ = m_weapons.findId(m_playerWeapon)) {
            playerSpawn_.weapon->definition = *weaponId_;
        }
        resolveWeaponLoadout(playerSpawn_);
    }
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
    m_damageFlashTicks = 0;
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
        Health health_;
        health_.maximum = m_config.playerMaxHealth;
        health_.current = m_config.playerMaxHealth;
        playerSpawn_.health = health_;
        if (!m_playerWeapon.empty()) {
            playerSpawn_.weapon = Weapon{};
            if (const auto weaponId_ = m_weapons.findId(m_playerWeapon)) {
                playerSpawn_.weapon->definition = *weaponId_;
            }
            resolveWeaponLoadout(playerSpawn_);
        }
        (void)m_registry.create(playerSpawn_);
    }
    pushPlayerToRegistry();
    pullPlayerFromRegistry();
    m_previous = m_player;
    m_useHeld = false;
    m_damageFlashTicks = 0;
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

void Simulator::equipPlayerCombat()
{
    const EntityId player_ = m_registry.player();
    if (!m_registry.alive(player_) || m_playerWeapon.empty()) {
        return;
    }
    const auto id_ = m_weapons.findId(m_playerWeapon);
    if (!id_) {
        return;
    }
    Weapon weapon_;
    weapon_.definition = *id_;
    if (const WeaponDefinition* def_ = m_weapons.find(*id_)) {
        weapon_.ammo = def_->startingAmmo;
    }
    if (Weapon* existing_ = m_registry.weapon(player_)) {
        *existing_ = weapon_;
    }
}

HitscanQuery Simulator::playerHitscanQuery(double range) const
{
    HitscanQuery query_;
    const CameraPose pose_ = cameraFromPlayer(m_player, m_config.player);
    query_.originX = pose_.x;
    query_.originY = pose_.y;
    query_.originZ = pose_.z;
    query_.yaw = pose_.yaw;
    query_.range = range;
    query_.shooter = m_registry.player();
    query_.contactTolerance = m_config.contactTolerance;
    return query_;
}

HitscanQuery Simulator::actorHitscanQuery(EntityId shooter, double range) const
{
    HitscanQuery query_;
    query_.range = range;
    query_.shooter = shooter;
    query_.contactTolerance = m_config.contactTolerance;
    if (const Transform* transform_ = m_registry.transform(shooter)) {
        query_.originX = transform_->x;
        query_.originY = transform_->y;
        query_.yaw = transform_->yaw;
        query_.originZ = transform_->z;
        if (const AiBrain* brain_ = m_registry.ai(shooter)) {
            query_.originZ += brain_->eyeHeight;
        } else if (const Collider* collider_ = m_registry.collider(shooter)) {
            query_.originZ += collider_->height * 0.75;
        }
    }
    return query_;
}

void Simulator::recordCombatEvent(CombatEvent event)
{
    m_combatEvents.push_back(event);
    const std::size_t cap_ = static_cast<std::size_t>(
        m_config.combatEventCapacity > 0 ? m_config.combatEventCapacity : 1);
    if (m_combatEvents.size() > cap_) {
        m_combatEvents.erase(m_combatEvents.begin(),
                             m_combatEvents.begin() +
                                 static_cast<std::ptrdiff_t>(m_combatEvents.size() - cap_));
    }
}

void Simulator::applyDamageQueue()
{
    std::vector<DamageEvent> pending_ = std::move(m_pendingDamage);
    m_pendingDamage.clear();
    std::sort(pending_.begin(), pending_.end(), [](const DamageEvent& a, const DamageEvent& b) {
        if (a.tick != b.tick) {
            return a.tick < b.tick;
        }
        if (a.source.index != b.source.index) {
            return a.source.index < b.source.index;
        }
        if (a.source.generation != b.source.generation) {
            return a.source.generation < b.source.generation;
        }
        if (a.sequence != b.sequence) {
            return a.sequence < b.sequence;
        }
        if (a.target.index != b.target.index) {
            return a.target.index < b.target.index;
        }
        return a.target.generation < b.target.generation;
    });
    for (const DamageEvent& event_ : pending_) {
        Health* health_ = m_registry.health(event_.target);
        if (health_ == nullptr) {
            continue;
        }
        CombatEvent recorded_;
        recorded_.source = event_.source;
        recorded_.target = event_.target;
        recorded_.amount = event_.amount;
        recorded_.type = event_.type;
        recorded_.hitX = event_.hitX;
        recorded_.hitY = event_.hitY;
        recorded_.hitZ = event_.hitZ;
        recorded_.tick = event_.tick;
        if (!health_->alive) {
            ++m_ignoredDeadDamage;
            recorded_.kind = CombatEventKind::IgnoredDead;
            recordCombatEvent(recorded_);
            continue;
        }
        health_->current -= event_.amount;
        if (health_->current < 0.0) {
            health_->current = 0.0;
        }
        recorded_.kind = CombatEventKind::Damaged;
        recordCombatEvent(recorded_);
        if (event_.target == m_registry.player() && event_.amount > 0.0) {
            m_damageFlashTicks = m_config.damageFlashTicks;
        }
        if (health_->current <= 0.0 && !health_->deathFired) {
            health_->alive = false;
            health_->deathFired = true;
            health_->current = 0.0;
            if (Collider* collider_ = m_registry.collider(event_.target)) {
                collider_->solid = false;
            }
            if (Visual* visual_ = m_registry.visual(event_.target)) {
                if (!health_->deathAnimation.empty()) {
                    visual_->animation = health_->deathAnimation;
                }
                if (!health_->deathSprite.empty()) {
                    visual_->sprite = health_->deathSprite;
                }
                visual_->frame = 0;
                visual_->animTick = 0;
            }
            recorded_.kind = CombatEventKind::Death;
            recordCombatEvent(recorded_);
            if (AiBrain* brain_ = m_registry.ai(event_.target)) {
                brain_->state = AiState::Dead;
                brain_->wantsFire = false;
                brain_->seesTarget = false;
            }
            if (Motion* motion_ = m_registry.motion(event_.target)) {
                motion_->velocityX = 0.0;
                motion_->velocityY = 0.0;
            }
        }
    }
}

void Simulator::runAi()
{
    for (AiActorView& actor_ : m_aiView.actors) {
        const Weapon* weapon_ = m_registry.weapon(actor_.id);
        if (weapon_ == nullptr) {
            continue;
        }
        actor_.hasWeapon = true;
        if (const WeaponDefinition* def_ = m_weapons.find(weapon_->definition)) {
            actor_.shotRange = def_->range;
        }
    }
    updateAi(m_aiView, m_registry, m_config, m_aiOrder, m_aiShuffleSeed);
}

void Simulator::fireWeapon(EntityId shooter, double originX, double originY, double originZ,
                           double yaw, bool recordRay)
{
    Weapon* weapon_ = m_registry.weapon(shooter);
    const Health* health_ = m_registry.health(shooter);
    if (weapon_ == nullptr || (health_ != nullptr && !health_->alive)) {
        return;
    }
    const WeaponDefinition* def_ = m_weapons.find(weapon_->definition);
    if (def_ == nullptr || weapon_->cooldownTicks > 0 || weapon_->ammo < def_->ammoPerShot) {
        return;
    }
    weapon_->ammo -= def_->ammoPerShot;
    weapon_->cooldownTicks = def_->cooldownTicks;
    weapon_->anim = WeaponAnim::Fire;
    weapon_->animTicks = def_->fireTicks;

    CombatEvent fired_;
    fired_.kind = CombatEventKind::Fired;
    fired_.source = shooter;
    fired_.tick = m_simTick;
    recordCombatEvent(fired_);

    HitscanQuery query_;
    query_.originX = originX;
    query_.originY = originY;
    query_.originZ = originZ;
    query_.yaw = yaw;
    query_.range = def_->range;
    query_.shooter = shooter;
    query_.contactTolerance = m_config.contactTolerance;
    const HitscanHit hit_ = traceHitscan(m_world, m_registry, query_);
    if (recordRay) {
        m_lastRay.valid = true;
        m_lastRay.originX = query_.originX;
        m_lastRay.originY = query_.originY;
        m_lastRay.originZ = query_.originZ;
        const double rad_ = query_.yaw * (std::numbers::pi / 180.0);
        m_lastRay.endX = query_.originX + std::cos(rad_) * def_->range;
        m_lastRay.endY = query_.originY + std::sin(rad_) * def_->range;
        m_lastRay.endZ = query_.originZ;
        m_lastRay.impactX = hit_.x;
        m_lastRay.impactY = hit_.y;
        m_lastRay.impactZ = hit_.z;
        m_lastRay.hit = hit_.hit;
        m_lastRay.target = hit_.target;
        m_lastRay.segment = hit_.segment;
    }

    CombatEvent shot_;
    shot_.source = shooter;
    shot_.target = hit_.target;
    shot_.hitX = hit_.x;
    shot_.hitY = hit_.y;
    shot_.hitZ = hit_.z;
    shot_.type = def_->damageTypeId;
    shot_.amount = def_->damage;
    shot_.tick = m_simTick;
    if (hit_.hit) {
        shot_.kind = CombatEventKind::Hit;
        recordCombatEvent(shot_);
        DamageEvent damage_;
        damage_.source = shooter;
        damage_.target = hit_.target;
        damage_.amount = def_->damage;
        damage_.type = def_->damageTypeId;
        damage_.hitX = hit_.x;
        damage_.hitY = hit_.y;
        damage_.hitZ = hit_.z;
        damage_.tick = m_simTick;
        queueDamage(damage_);
        if (!def_->impactEffect.empty()) {
            if (const auto effectId_ = m_definitions.findId(def_->impactEffect)) {
                if (const EntityDefinition* effect_ = m_definitions.find(*effectId_)) {
                    Transform at_;
                    at_.x = hit_.x;
                    at_.y = hit_.y;
                    at_.z = hit_.z;
                    SpawnRequest request_ = spawnFromDefinition(*effect_, *effectId_, at_);
                    resolveWeaponLoadout(request_);
                    m_registry.queueCreate(std::move(request_));
                }
            }
        }
    } else if (hit_.blocked) {
        shot_.kind = CombatEventKind::Blocked;
        recordCombatEvent(shot_);
    } else {
        shot_.kind = CombatEventKind::Miss;
        recordCombatEvent(shot_);
    }
}

void Simulator::runCombat(const MoveCommand& command)
{
    if (m_damageFlashTicks > 0) {
        --m_damageFlashTicks;
    }

    for (std::uint32_t index_ : m_registry.liveIndices()) {
        const EntityId id_ = m_registry.idAt(index_);
        Weapon* weapon_ = m_registry.weapon(id_);
        if (weapon_ == nullptr) {
            continue;
        }
        if (weapon_->cooldownTicks > 0) {
            --weapon_->cooldownTicks;
        }
        if (weapon_->animTicks > 0) {
            --weapon_->animTicks;
        }
        if (weapon_->animTicks <= 0) {
            weapon_->anim = weapon_->cooldownTicks > 0 ? WeaponAnim::Cooldown : WeaponAnim::Idle;
        }
    }

    const EntityId player_ = m_registry.player();
    if (command.fire) {
        const HitscanQuery query_ = playerHitscanQuery(1.0);
        fireWeapon(player_, query_.originX, query_.originY, query_.originZ, query_.yaw, true);
    }

    for (std::uint32_t index_ : m_registry.liveIndices()) {
        const EntityId id_ = m_registry.idAt(index_);
        if (id_ == player_) {
            continue;
        }
        const AiBrain* brain_ = m_registry.ai(id_);
        const Health* health_ = m_registry.health(id_);
        if (brain_ == nullptr || !brain_->wantsFire || brain_->state == AiState::Dead) {
            continue;
        }
        if (health_ != nullptr && !health_->alive) {
            continue;
        }
        const Weapon* weapon_ = m_registry.weapon(id_);
        if (weapon_ == nullptr) {
            continue;
        }
        const WeaponDefinition* def_ = m_weapons.find(weapon_->definition);
        const double range_ = def_ != nullptr ? def_->range : 0.0;
        const HitscanQuery query_ = actorHitscanQuery(id_, range_);
        const HitscanHit preview_ = traceHitscan(m_world, m_registry, query_);
        // A body may have entered the line after the AI decision. Cancel
        // without spending ammo or starting cooldown when the first entity
        // hit is not the player.
        if (preview_.target.valid() && preview_.target != player_) {
            continue;
        }
        fireWeapon(id_, query_.originX, query_.originY, query_.originZ, query_.yaw, false);
    }

    applyDamageQueue();
    m_damageSequence.clear();
}

void Simulator::publishCombat()
{
    CombatSnapshot snapshot_;
    snapshot_.damageFlashTicks = m_damageFlashTicks;
    snapshot_.lastRay = m_lastRay;
    snapshot_.recentEvents = m_combatEvents;
    snapshot_.ignoredDeadDamage = m_ignoredDeadDamage;
    snapshot_.rejectedInvalidDamage = m_rejectedInvalidDamage;
    const EntityId player_ = m_registry.player();
    if (const Health* health_ = m_registry.health(player_)) {
        snapshot_.playerHealth = health_->current;
        snapshot_.playerMaxHealth = health_->maximum;
        snapshot_.playerAlive = health_->alive;
    }
    if (const Weapon* weapon_ = m_registry.weapon(player_)) {
        snapshot_.ammo = weapon_->ammo;
        snapshot_.cooldownTicks = weapon_->cooldownTicks;
        snapshot_.weaponAnim = weapon_->anim;
    }
    if (m_registry.weapon(player_) != nullptr) {
        double range_ = 1024.0;
        if (const Weapon* weapon_ = m_registry.weapon(player_)) {
            if (const WeaponDefinition* def_ = m_weapons.find(weapon_->definition)) {
                range_ = def_->range;
            }
        }
        const HitscanHit aim_ = traceHitscan(m_world, m_registry, playerHitscanQuery(range_));
        if (aim_.hit) {
            snapshot_.aimedTarget = aim_.target;
            if (const Health* health_ = m_registry.health(aim_.target)) {
                snapshot_.aimedHealth = health_->current;
                snapshot_.aimedMaxHealth = health_->maximum;
                snapshot_.aimedAlive = health_->alive;
            }
        }
    }
    snapshot_.version = m_combatSnapshot.version + 1;
    m_combatSnapshot = std::move(snapshot_);
}

void Simulator::publishAi()
{
    publishAiSnapshot(m_registry, m_aiSnapshot);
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
    bool hasAi_ = false;
    for (std::uint32_t index_ : m_registry.liveIndices()) {
        if (m_registry.ai(m_registry.idAt(index_)) != nullptr) {
            hasAi_ = true;
            break;
        }
    }
    if (hasAi_) {
        captureAiWorldView(m_world, m_registry, m_aiView);
    }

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

    // 6. AI reads the previous tick's world and actor state, then writes yaw,
    // velocity and fire intent. Iteration is ascending EntityId. Decisions
    // cannot depend on another actor's movement later in this tick.
    if (hasAi_) {
        runAi();
    }

    // 7. Process player movement and gravity, then other entity motion.
    applyHorizontal(clamped_, dt_);
    applyVertical(dt_);
    pushPlayerToRegistry();
    updateEntityMotion(m_world, m_registry, m_config, dt_);
    pullPlayerFromRegistry();
    // Walking into a closing door can overlap after the mover step. Reverse
    // before the snapshot so the ceiling never commits below the player.
    resolveClosingObstruction(m_world, m_player, m_config, m_previousCeilings, &m_registry);
    pushPlayerToRegistry();

    // 8. Record M10 crossing-trigger events for the next tick.
    recordCrossings(m_world, {m_previous.x, m_previous.y}, {m_player.x, m_player.y});

    // 9. Detect overlap events from trigger volumes.
    detectOverlapEvents(m_registry);

    // 10. Combat: cooldowns, one fire per tick, hitscan, queued damage, death.
    // This sits after movers, AI, movement and triggers, and before animation,
    // deferred destruction, and snapshot publication. Impact effects queued
    // here spawn at the next tick's create phase.
    runCombat(clamped_);

    // 11. Update animation and lifetime counters.
    updateAnimationAndLifetime(m_registry);

    // 12. Process destruction requests.
    m_registry.processDestroys();
    emitDestroyedOverlapExits(m_registry);

    // 13. Publish the completed snapshots. One writer, one copy.
    publishHeightSnapshot(m_world);
    m_registry.publishSnapshot(m_entitySnapshot);
    publishCombat();
    if (hasAi_) {
        publishAi();
    }
    pullPlayerFromRegistry();
    ++m_simTick;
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
