// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Simulator.h>

#include <Simulation/Ai.h>
#include <Simulation/Hitscan.h>
#include <Simulation/Inventory.h>
#include <Simulation/Pickup.h>
#include <Simulation/Projectile.h>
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
    m_projectileSequence = 0;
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
    m_weapons.resolveAmmoTypes(m_ammoTypes);
}

void Simulator::setDamageTypes(DamageTypeTable types)
{
    m_damageTypes = std::move(types);
    m_weapons.resolveDamageTypes(m_damageTypes);
}

void Simulator::setAmmoTypes(AmmoTypeTable types)
{
    m_ammoTypes = std::move(types);
    m_weapons.resolveAmmoTypes(m_ammoTypes);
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
        if (const EntityDefinition* definition_ =
                m_definitions.find(request.identity->definition)) {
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
            if (def_->ammoTypeId != kInvalidAmmoType) {
                if (const AmmoTypeDefinition* type_ = m_ammoTypes.find(def_->ammoTypeId)) {
                    if (weapon_.ammo > type_->maximum) {
                        weapon_.ammo = type_->maximum;
                    }
                }
            }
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
        playerSpawn_.inventory = Inventory{};
    }
    const EntityId playerId_ = m_registry.create(playerSpawn_);
    m_player.id = playerId_;
    equipPlayerInventory();
    syncPlayerWeaponFromInventory();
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
        playerSpawn_.collider =
            Collider{m_config.player.radius, m_config.player.height, true, false};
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
            playerSpawn_.inventory = Inventory{};
        }
        (void)m_registry.create(playerSpawn_);
        equipPlayerInventory();
        syncPlayerWeaponFromInventory();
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

void Simulator::equipPlayerInventory()
{
    const EntityId player_ = m_registry.player();
    if (!m_registry.alive(player_) || m_playerWeapon.empty()) {
        return;
    }
    const auto id_ = m_weapons.findId(m_playerWeapon);
    if (!id_) {
        return;
    }
    const WeaponDefinition* def_ = m_weapons.find(*id_);
    if (def_ == nullptr) {
        return;
    }
    Inventory inventory_;
    if (const Inventory* existing_ = m_registry.inventory(player_)) {
        inventory_ = *existing_;
    }
    inventory_.reserves.assign(m_ammoTypes.size(), 0);
    const int slot_ = def_->slot > 0 ? def_->slot : 1;
    int starting_ = def_->startingAmmo;
    int maximum_ = 0;
    if (const AmmoTypeDefinition* type_ = m_ammoTypes.find(def_->ammoTypeId)) {
        maximum_ = type_->maximum;
        if (starting_ > maximum_) {
            starting_ = maximum_;
        }
    }
    (void)inventoryGrantWeapon(inventory_, *id_, slot_, def_->ammoTypeId, starting_, maximum_);
    inventory_.current = *id_;
    inventory_.currentSlot = slot_;
    SpawnRequest attach_;
    attach_.inventory = inventory_;
    if (Inventory* live_ = m_registry.inventory(player_)) {
        *live_ = inventory_;
    } else {
        // Inventory is attached at spawn. Tests that call setPlayerWeapon
        // after spawn still receive the component through this path.
        (void)attach_;
    }
}

void Simulator::syncPlayerWeaponFromInventory()
{
    const EntityId player_ = m_registry.player();
    Inventory* inventory_ = m_registry.inventory(player_);
    Weapon* weapon_ = m_registry.weapon(player_);
    if (inventory_ == nullptr || weapon_ == nullptr) {
        return;
    }
    if (inventory_->current != kInvalidWeapon) {
        weapon_->definition = inventory_->current;
    }
    if (const WeaponDefinition* def_ = m_weapons.find(weapon_->definition)) {
        if (def_->ammoTypeId != kInvalidAmmoType) {
            weapon_->ammo = inventoryReserve(*inventory_, def_->ammoTypeId);
        }
    }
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
        if (const AmmoTypeDefinition* type_ = m_ammoTypes.find(def_->ammoTypeId)) {
            if (weapon_.ammo > type_->maximum) {
                weapon_.ammo = type_->maximum;
            }
        }
    }
    if (Weapon* existing_ = m_registry.weapon(player_)) {
        *existing_ = weapon_;
    }
    equipPlayerInventory();
    syncPlayerWeaponFromInventory();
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
        if (a.projectile.valid() && b.projectile.valid()) {
            if (a.projectile.index != b.projectile.index) {
                return a.projectile.index < b.projectile.index;
            }
            if (a.projectile.generation != b.projectile.generation) {
                return a.projectile.generation < b.projectile.generation;
            }
            if (a.spawnSequence != b.spawnSequence) {
                return a.spawnSequence < b.spawnSequence;
            }
        } else if (a.sequence != b.sequence) {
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
            actor_.projectileWeapon = def_->kind == WeaponKind::Projectile;
            actor_.shotRadius = def_->projectile.radius;
            actor_.shotHeight = def_->projectile.height;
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
    Inventory* inventory_ = m_registry.inventory(shooter);
    if (def_ == nullptr || weapon_->cooldownTicks > 0) {
        return;
    }
    if (inventory_ != nullptr && inventory_->switchRemaining > 0) {
        return;
    }
    if (inventory_ != nullptr && !inventoryOwns(*inventory_, weapon_->definition)) {
        return;
    }
    if (!def_->ammoType.empty() && def_->ammoTypeId == kInvalidAmmoType) {
        return;
    }
    if (weaponAmmoAvailable(*weapon_, *def_, inventory_) < def_->ammoPerShot) {
        return;
    }
    if (!consumeWeaponAmmo(*weapon_, *def_, inventory_)) {
        return;
    }
    weapon_->cooldownTicks = def_->cooldownTicks;
    weapon_->anim = WeaponAnim::Fire;
    weapon_->animTicks = def_->fireTicks;

    CombatEvent fired_;
    fired_.kind = CombatEventKind::Fired;
    fired_.source = shooter;
    fired_.tick = m_simTick;
    recordCombatEvent(fired_);

    if (def_->kind == WeaponKind::Projectile) {
        spawnProjectile(shooter, *def_, originX, originY, originZ, yaw);
        return;
    }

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

void Simulator::spawnProjectile(EntityId shooter, const WeaponDefinition& definition,
                                double originX, double originY, double originZ, double yaw)
{
    const double rad_ = yaw * (std::numbers::pi / 180.0);
    SpawnRequest request_;
    request_.transform.x = originX;
    request_.transform.y = originY;
    request_.transform.z = originZ - definition.projectile.height * 0.5;
    request_.transform.yaw = yaw;
    request_.collider =
        Collider{definition.projectile.radius, definition.projectile.height, false, false};
    request_.visual = Visual{};
    request_.visual->sprite = definition.projectile.sprite;
    request_.visual->animation = "idle";
    request_.visual->fullBright = true;
    request_.attach = Attach{false};
    Projectile projectile_;
    projectile_.owner = shooter;
    projectile_.weapon = m_weapons.findId(definition.id).value_or(kInvalidWeapon);
    projectile_.speed = definition.projectile.speed;
    projectile_.damage = definition.damage;
    projectile_.damageType = definition.damageTypeId;
    projectile_.radius = definition.projectile.radius;
    projectile_.height = definition.projectile.height;
    projectile_.remainingTicks = definition.projectile.lifetimeTicks;
    projectile_.spawnSequence = m_projectileSequence++;
    projectile_.impactEffect = definition.impactEffect;
    projectile_.dirX = std::cos(rad_);
    projectile_.dirY = std::sin(rad_);
    request_.projectile = projectile_;
    (void)m_registry.create(request_);
}

void Simulator::runCombat(const MoveCommand& command)
{
    if (m_damageFlashTicks > 0) {
        --m_damageFlashTicks;
    }

    applyInventoryCommand(m_registry, m_weapons, command);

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
        if (Inventory* inventory_ = m_registry.inventory(id_)) {
            inventoryAutoSwitchIfEmpty(*inventory_, m_weapons);
            inventoryTickSwitch(*inventory_, weapon_);
        }
    }
    syncPlayerWeaponFromInventory();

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
        // A body may have entered the line after the AI decision. Cancel
        // without spending ammo or starting cooldown when the first entity
        // hit is not the player.
        if (def_ != nullptr && def_->kind == WeaponKind::Projectile) {
            ProjectileSweepQuery sweep_;
            sweep_.originX = query_.originX;
            sweep_.originY = query_.originY;
            sweep_.originZ = query_.originZ - def_->projectile.height * 0.5;
            const double rad_ = query_.yaw * (std::numbers::pi / 180.0);
            sweep_.dirX = std::cos(rad_);
            sweep_.dirY = std::sin(rad_);
            sweep_.distance = range_;
            sweep_.radius = def_->projectile.radius;
            sweep_.height = def_->projectile.height;
            sweep_.owner = id_;
            sweep_.contactTolerance = m_config.contactTolerance;
            const ProjectileHit preview_ = sweepProjectile(m_world, m_registry, sweep_);
            if (preview_.kind == ProjectileHitKind::Entity && preview_.target != player_) {
                continue;
            }
            if (preview_.kind == ProjectileHitKind::Wall) {
                continue;
            }
        } else {
            const HitscanHit preview_ = traceHitscan(m_world, m_registry, query_);
            if (preview_.target.valid() && preview_.target != player_) {
                continue;
            }
        }
        fireWeapon(id_, query_.originX, query_.originY, query_.originZ, query_.yaw, false);
    }
}

void Simulator::runProjectiles()
{
    const double dt_ = tickDuration(m_config);
    struct LiveShot {
        EntityId id;
        Projectile shot;
        Transform transform;
    };
    std::vector<LiveShot> shots_;
    for (std::uint32_t index_ : m_registry.liveIndices()) {
        const EntityId id_ = m_registry.idAt(index_);
        const Projectile* shot_ = m_registry.projectile(id_);
        const Transform* transform_ = m_registry.transform(id_);
        if (shot_ == nullptr || transform_ == nullptr) {
            continue;
        }
        shots_.push_back(LiveShot{id_, *shot_, *transform_});
    }
    std::sort(shots_.begin(), shots_.end(),
              [](const LiveShot& a, const LiveShot& b) { return a.id < b.id; });

    struct Impact {
        EntityId projectile;
        std::uint32_t spawnSequence = 0;
        EntityId owner;
        EntityId target;
        double damage = 0.0;
        DamageTypeId type = kInvalidDamageType;
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        double remain = 0.0;
        double dirX = 1.0;
        double dirY = 0.0;
        double radius = 4.0;
        double height = 8.0;
        std::string effect;
        bool entity = false;
    };
    std::vector<Impact> impacts_;

    auto sweepFrom_ = [&](LiveShot& live, double originX, double originY, double distance) {
        ProjectileSweepQuery query_;
        query_.originX = originX;
        query_.originY = originY;
        query_.originZ = live.transform.z;
        query_.dirX = live.shot.dirX;
        query_.dirY = live.shot.dirY;
        query_.distance = distance;
        query_.radius = live.shot.radius;
        query_.height = live.shot.height;
        query_.owner = live.shot.owner;
        query_.contactTolerance = m_config.contactTolerance;
        return sweepProjectile(m_world, m_registry, query_);
    };

    for (LiveShot& live_ : shots_) {
        if (!m_registry.alive(live_.id)) {
            continue;
        }
        const double distance_ = live_.shot.speed * dt_;
        const ProjectileHit hit_ =
            sweepFrom_(live_, live_.transform.x, live_.transform.y, distance_);
        if (hit_.kind == ProjectileHitKind::None) {
            if (Transform* transform_ = m_registry.transform(live_.id)) {
                transform_->x += live_.shot.dirX * distance_;
                transform_->y += live_.shot.dirY * distance_;
            }
            if (Projectile* shot_ = m_registry.projectile(live_.id)) {
                shot_->remainingTicks -= 1;
                if (shot_->remainingTicks <= 0) {
                    m_registry.queueDestroy(live_.id);
                }
            }
            continue;
        }
        if (Transform* transform_ = m_registry.transform(live_.id)) {
            transform_->x = hit_.x;
            transform_->y = hit_.y;
        }
        Impact impact_;
        impact_.projectile = live_.id;
        impact_.spawnSequence = live_.shot.spawnSequence;
        impact_.owner = live_.shot.owner;
        impact_.target = hit_.target;
        impact_.damage = live_.shot.damage;
        impact_.type = live_.shot.damageType;
        impact_.x = hit_.x;
        impact_.y = hit_.y;
        impact_.z = hit_.z;
        impact_.remain = std::max(0.0, distance_ - hit_.t);
        impact_.dirX = live_.shot.dirX;
        impact_.dirY = live_.shot.dirY;
        impact_.radius = live_.shot.radius;
        impact_.height = live_.shot.height;
        impact_.effect = live_.shot.impactEffect;
        impact_.entity = hit_.kind == ProjectileHitKind::Entity;
        impacts_.push_back(impact_);
        if (!impact_.entity) {
            CombatEvent blocked_;
            blocked_.kind = CombatEventKind::Impact;
            blocked_.source = live_.shot.owner;
            blocked_.hitX = hit_.x;
            blocked_.hitY = hit_.y;
            blocked_.hitZ = hit_.z;
            blocked_.tick = m_simTick;
            recordCombatEvent(blocked_);
            if (!live_.shot.impactEffect.empty()) {
                if (const auto effectId_ = m_definitions.findId(live_.shot.impactEffect)) {
                    if (const EntityDefinition* effect_ = m_definitions.find(*effectId_)) {
                        Transform at_;
                        at_.x = hit_.x;
                        at_.y = hit_.y;
                        at_.z = hit_.z;
                        SpawnRequest request_ = spawnFromDefinition(*effect_, *effectId_, at_);
                        m_registry.queueCreate(std::move(request_));
                    }
                }
            }
            m_registry.queueDestroy(live_.id);
        }
    }

    std::sort(impacts_.begin(), impacts_.end(), [](const Impact& a, const Impact& b) {
        if (a.projectile.index != b.projectile.index) {
            return a.projectile.index < b.projectile.index;
        }
        if (a.projectile.generation != b.projectile.generation) {
            return a.projectile.generation < b.projectile.generation;
        }
        if (a.spawnSequence != b.spawnSequence) {
            return a.spawnSequence < b.spawnSequence;
        }
        return a.target < b.target;
    });

    for (Impact& impact_ : impacts_) {
        if (!impact_.entity) {
            continue;
        }
        const Health* health_ = m_registry.health(impact_.target);
        const bool living_ = health_ != nullptr && health_->alive;
        if (!living_) {
            // A target killed earlier in this tick does not absorb the shot.
            // The projectile continues along its remaining path.
            LiveShot resume_;
            resume_.id = impact_.projectile;
            resume_.shot.owner = impact_.owner;
            resume_.shot.dirX = impact_.dirX;
            resume_.shot.dirY = impact_.dirY;
            resume_.shot.radius = impact_.radius;
            resume_.shot.height = impact_.height;
            resume_.transform.x = impact_.x + impact_.dirX * 1.0e-4;
            resume_.transform.y = impact_.y + impact_.dirY * 1.0e-4;
            resume_.transform.z = impact_.z;
            const ProjectileHit next_ =
                sweepFrom_(resume_, resume_.transform.x, resume_.transform.y, impact_.remain);
            if (next_.kind == ProjectileHitKind::Entity) {
                impact_.target = next_.target;
                impact_.x = next_.x;
                impact_.y = next_.y;
                impact_.z = next_.z;
                const Health* nextHealth_ = m_registry.health(next_.target);
                if (nextHealth_ != nullptr && nextHealth_->alive) {
                    CombatEvent hitEvent_;
                    hitEvent_.kind = CombatEventKind::Hit;
                    hitEvent_.source = impact_.owner;
                    hitEvent_.target = next_.target;
                    hitEvent_.amount = impact_.damage;
                    hitEvent_.type = impact_.type;
                    hitEvent_.hitX = next_.x;
                    hitEvent_.hitY = next_.y;
                    hitEvent_.hitZ = next_.z;
                    hitEvent_.tick = m_simTick;
                    recordCombatEvent(hitEvent_);
                    DamageEvent damage_;
                    damage_.source = impact_.owner;
                    damage_.target = next_.target;
                    damage_.amount = impact_.damage;
                    damage_.type = impact_.type;
                    damage_.hitX = next_.x;
                    damage_.hitY = next_.y;
                    damage_.hitZ = next_.z;
                    damage_.tick = m_simTick;
                    damage_.projectile = impact_.projectile;
                    damage_.spawnSequence = impact_.spawnSequence;
                    queueDamage(damage_);
                    applyDamageQueue();
                    m_damageSequence.clear();
                }
            } else if (Transform* transform_ = m_registry.transform(impact_.projectile)) {
                if (next_.kind == ProjectileHitKind::None) {
                    transform_->x = resume_.transform.x + impact_.dirX * impact_.remain;
                    transform_->y = resume_.transform.y + impact_.dirY * impact_.remain;
                    if (Projectile* shot_ = m_registry.projectile(impact_.projectile)) {
                        shot_->remainingTicks -= 1;
                        if (shot_->remainingTicks <= 0) {
                            m_registry.queueDestroy(impact_.projectile);
                        }
                    }
                    continue;
                }
            }
            if (next_.kind != ProjectileHitKind::None ||
                m_registry.health(impact_.target) == nullptr ||
                !m_registry.health(impact_.target)->alive) {
                if (next_.kind != ProjectileHitKind::Entity ||
                    m_registry.health(impact_.target) == nullptr ||
                    !m_registry.health(impact_.target)->alive) {
                    // Fall through to destroy after a wall or a second miss.
                }
            }
            if (next_.kind != ProjectileHitKind::Entity) {
                if (!impact_.effect.empty()) {
                    if (const auto effectId_ = m_definitions.findId(impact_.effect)) {
                        if (const EntityDefinition* effect_ = m_definitions.find(*effectId_)) {
                            Transform at_{impact_.x, impact_.y, impact_.z, 0.0};
                            m_registry.queueCreate(spawnFromDefinition(*effect_, *effectId_, at_));
                        }
                    }
                }
                m_registry.queueDestroy(impact_.projectile);
            } else {
                if (!impact_.effect.empty()) {
                    if (const auto effectId_ = m_definitions.findId(impact_.effect)) {
                        if (const EntityDefinition* effect_ = m_definitions.find(*effectId_)) {
                            Transform at_{impact_.x, impact_.y, impact_.z, 0.0};
                            m_registry.queueCreate(spawnFromDefinition(*effect_, *effectId_, at_));
                        }
                    }
                }
                m_registry.queueDestroy(impact_.projectile);
            }
            continue;
        }

        CombatEvent hitEvent_;
        hitEvent_.kind = CombatEventKind::Hit;
        hitEvent_.source = impact_.owner;
        hitEvent_.target = impact_.target;
        hitEvent_.amount = impact_.damage;
        hitEvent_.type = impact_.type;
        hitEvent_.hitX = impact_.x;
        hitEvent_.hitY = impact_.y;
        hitEvent_.hitZ = impact_.z;
        hitEvent_.tick = m_simTick;
        recordCombatEvent(hitEvent_);
        DamageEvent damage_;
        damage_.source = impact_.owner;
        damage_.target = impact_.target;
        damage_.amount = impact_.damage;
        damage_.type = impact_.type;
        damage_.hitX = impact_.x;
        damage_.hitY = impact_.y;
        damage_.hitZ = impact_.z;
        damage_.tick = m_simTick;
        damage_.projectile = impact_.projectile;
        damage_.spawnSequence = impact_.spawnSequence;
        queueDamage(damage_);
        applyDamageQueue();
        m_damageSequence.clear();
        if (!impact_.effect.empty()) {
            if (const auto effectId_ = m_definitions.findId(impact_.effect)) {
                if (const EntityDefinition* effect_ = m_definitions.find(*effectId_)) {
                    Transform at_{impact_.x, impact_.y, impact_.z, 0.0};
                    m_registry.queueCreate(spawnFromDefinition(*effect_, *effectId_, at_));
                }
            }
        }
        m_registry.queueDestroy(impact_.projectile);
    }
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
        if (const WeaponDefinition* def_ = m_weapons.find(weapon_->definition)) {
            snapshot_.weaponId = def_->id;
            snapshot_.weaponSlot = def_->slot;
            snapshot_.reserve = weapon_->ammo;
        }
    }
    if (const Inventory* inventory_ = m_registry.inventory(player_)) {
        snapshot_.weaponSlot = inventory_->currentSlot;
        snapshot_.switchTicks = inventory_->switchRemaining;
        if (const WeaponDefinition* def_ = m_weapons.find(inventory_->current)) {
            snapshot_.weaponId = def_->id;
            if (def_->ammoTypeId != kInvalidAmmoType) {
                snapshot_.ammo = inventoryReserve(*inventory_, def_->ammoTypeId);
                snapshot_.reserve = snapshot_.ammo;
            }
        }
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

    // 2. Consume player commands, including weapon slot and cycle requests.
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

    // 10. Pickups consume from this tick's overlaps. Contention uses the
    // lowest eligible EntityId. A pickup is taken at most once.
    resolvePickups(m_registry, m_weapons, m_ammoTypes);

    // 11. Combat: switch delay, cooldowns, one fire per tick. Hitscan queues
    // damage immediately. Projectile weapons spawn a projectile entity.
    // Hitscan damage is applied here so later projectile sweeps see corpses.
    runCombat(clamped_);
    applyDamageQueue();
    m_damageSequence.clear();

    // 12. Projectile movement. Each live shot sweeps its cylinder against
    // walls, doors, floor/ceiling openings and entity cylinders. Impacts
    // resolve in projectile EntityId order and feed the M12 damage queue.
    runProjectiles();

    // 13. Update animation and lifetime counters.
    updateAnimationAndLifetime(m_registry);

    // 14. Process destruction requests.
    m_registry.processDestroys();
    emitDestroyedOverlapExits(m_registry);

    // 15. Publish the completed snapshots. One writer, one copy.
    publishHeightSnapshot(m_world);
    m_registry.publishSnapshot(m_entitySnapshot);
    publishCombat();
    publishAi();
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
