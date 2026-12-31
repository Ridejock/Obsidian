// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Registry.h>

#include <algorithm>
#include <limits>

namespace Simulation {

void EntityRegistry::reset()
{
    for (Slot& slot_ : m_slots) {
        if (slot_.generation == std::numeric_limits<std::uint32_t>::max()) {
            slot_.retired = true;
            slot_.generation = 0;
        } else if (slot_.generation == 0) {
            slot_.generation = 1;
        } else {
            ++slot_.generation;
        }
        slot_.alive = false;
        slot_.transform.reset();
        slot_.collider.reset();
        slot_.motion.reset();
        slot_.visual.reset();
        slot_.identity.reset();
        slot_.lifetime.reset();
        slot_.trigger.reset();
        slot_.attach.reset();
        slot_.script.reset();
        slot_.health.reset();
        slot_.weapon.reset();
        slot_.ai.reset();
        slot_.inventory.reset();
        slot_.pickup.reset();
        slot_.projectile.reset();
        slot_.player = false;
    }
    m_free.clear();
    for (std::uint32_t i_ = 0; i_ < m_slots.size(); ++i_) {
        if (!m_slots[i_].retired) {
            m_free.push_back(i_);
        }
    }
    m_live.clear();
    m_pendingCreates.clear();
    m_pendingDestroys.clear();
    m_overlaps.clear();
    m_activeOverlaps.clear();
    m_player = {};
}

EntityId EntityRegistry::create(const SpawnRequest& request)
{
    std::uint32_t index_ = 0;
    if (!m_free.empty()) {
        index_ = m_free.front();
        m_free.erase(m_free.begin());
    } else {
        index_ = static_cast<std::uint32_t>(m_slots.size());
        m_slots.push_back(Slot{});
    }
    Slot& slot_ = m_slots[index_];
    if (slot_.generation == 0) {
        slot_.generation = 1;
    }
    slot_.alive = true;
    slot_.retired = false;
    slot_.transform = request.transform;
    slot_.collider = request.collider;
    slot_.motion = request.motion;
    slot_.visual = request.visual;
    slot_.identity = request.identity;
    slot_.lifetime = request.lifetime;
    slot_.trigger = request.trigger;
    slot_.attach = request.attach;
    slot_.script = request.script;
    slot_.health = request.health;
    slot_.weapon = request.weapon;
    slot_.ai = request.ai;
    slot_.inventory = request.inventory;
    slot_.pickup = request.pickup;
    slot_.projectile = request.projectile;
    slot_.player = request.player;
    EntityId id_{index_, slot_.generation};
    if (request.player) {
        m_player = id_;
    }
    rebuildLive();
    return id_;
}

void EntityRegistry::queueCreate(SpawnRequest request)
{
    m_pendingCreates.push_back(std::move(request));
}

void EntityRegistry::queueDestroy(EntityId id)
{
    m_pendingDestroys.push_back(id);
}

void EntityRegistry::processCreates()
{
    std::vector<SpawnRequest> pending_ = std::move(m_pendingCreates);
    m_pendingCreates.clear();
    for (SpawnRequest& request_ : pending_) {
        (void)create(request_);
    }
}

void EntityRegistry::processDestroys()
{
    std::vector<EntityId> pending_ = std::move(m_pendingDestroys);
    m_pendingDestroys.clear();
    std::sort(pending_.begin(), pending_.end());
    pending_.erase(std::unique(pending_.begin(), pending_.end()), pending_.end());
    for (EntityId id_ : pending_) {
        destroyImmediate(id_);
    }
}

bool EntityRegistry::alive(EntityId id) const
{
    return slot(id) != nullptr;
}

EntityId EntityRegistry::idAt(std::uint32_t index) const
{
    if (index >= m_slots.size() || !m_slots[index].alive) {
        return {};
    }
    return EntityId{index, m_slots[index].generation};
}

Transform* EntityRegistry::transform(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->transform ? &*slot_->transform : nullptr;
}

const Transform* EntityRegistry::transform(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->transform ? &*slot_->transform : nullptr;
}

Collider* EntityRegistry::collider(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->collider ? &*slot_->collider : nullptr;
}

const Collider* EntityRegistry::collider(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->collider ? &*slot_->collider : nullptr;
}

Motion* EntityRegistry::motion(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->motion ? &*slot_->motion : nullptr;
}

const Motion* EntityRegistry::motion(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->motion ? &*slot_->motion : nullptr;
}

Visual* EntityRegistry::visual(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->visual ? &*slot_->visual : nullptr;
}

const Visual* EntityRegistry::visual(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->visual ? &*slot_->visual : nullptr;
}

Identity* EntityRegistry::identity(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->identity ? &*slot_->identity : nullptr;
}

const Identity* EntityRegistry::identity(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->identity ? &*slot_->identity : nullptr;
}

Lifetime* EntityRegistry::lifetime(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->lifetime ? &*slot_->lifetime : nullptr;
}

const Lifetime* EntityRegistry::lifetime(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->lifetime ? &*slot_->lifetime : nullptr;
}

OverlapSensor* EntityRegistry::trigger(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->trigger ? &*slot_->trigger : nullptr;
}

const OverlapSensor* EntityRegistry::trigger(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->trigger ? &*slot_->trigger : nullptr;
}

Attach* EntityRegistry::attach(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->attach ? &*slot_->attach : nullptr;
}

const Attach* EntityRegistry::attach(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->attach ? &*slot_->attach : nullptr;
}

Script* EntityRegistry::script(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->script ? &*slot_->script : nullptr;
}

const Script* EntityRegistry::script(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->script ? &*slot_->script : nullptr;
}

Health* EntityRegistry::health(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->health ? &*slot_->health : nullptr;
}

const Health* EntityRegistry::health(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->health ? &*slot_->health : nullptr;
}

Weapon* EntityRegistry::weapon(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->weapon ? &*slot_->weapon : nullptr;
}

const Weapon* EntityRegistry::weapon(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->weapon ? &*slot_->weapon : nullptr;
}

AiBrain* EntityRegistry::ai(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->ai ? &*slot_->ai : nullptr;
}

const AiBrain* EntityRegistry::ai(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->ai ? &*slot_->ai : nullptr;
}

Inventory* EntityRegistry::inventory(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->inventory ? &*slot_->inventory : nullptr;
}

const Inventory* EntityRegistry::inventory(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->inventory ? &*slot_->inventory : nullptr;
}

Pickup* EntityRegistry::pickup(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->pickup ? &*slot_->pickup : nullptr;
}

const Pickup* EntityRegistry::pickup(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->pickup ? &*slot_->pickup : nullptr;
}

Projectile* EntityRegistry::projectile(EntityId id)
{
    Slot* slot_ = slot(id);
    return slot_ && slot_->projectile ? &*slot_->projectile : nullptr;
}

const Projectile* EntityRegistry::projectile(EntityId id) const
{
    const Slot* slot_ = slot(id);
    return slot_ && slot_->projectile ? &*slot_->projectile : nullptr;
}

void EntityRegistry::setPlayer(EntityId id)
{
    m_player = alive(id) ? id : EntityId{};
}

void EntityRegistry::publishSnapshot(EntitySnapshot& snapshot) const
{
    snapshot.visuals.clear();
    snapshot.overlaps = m_overlaps;
    for (std::uint32_t index_ : m_live) {
        const Slot& slot_ = m_slots[index_];
        if (!slot_.visual || !slot_.transform) {
            continue;
        }
        EntityVisualState visual_;
        visual_.id = EntityId{index_, slot_.generation};
        visual_.x = slot_.transform->x;
        visual_.y = slot_.transform->y;
        visual_.z = slot_.transform->z;
        visual_.yaw = slot_.transform->yaw;
        visual_.sprite = slot_.visual->sprite;
        visual_.frame = slot_.visual->frame;
        visual_.fullBright = slot_.visual->fullBright;
        snapshot.visuals.push_back(std::move(visual_));
    }
    ++snapshot.version;
}

void EntityRegistry::recordOverlap(OverlapEvent event)
{
    m_overlaps.push_back(event);
}

void EntityRegistry::clearOverlaps()
{
    m_overlaps.clear();
}

void EntityRegistry::setActiveOverlaps(std::vector<std::pair<EntityId, EntityId>> overlaps)
{
    m_activeOverlaps = std::move(overlaps);
}

void EntityRegistry::debugForceGeneration(std::uint32_t index, std::uint32_t generation)
{
    if (index >= m_slots.size()) {
        return;
    }
    m_slots[index].generation = generation;
}

EntityRegistry::Slot* EntityRegistry::slot(EntityId id)
{
    if (!id.valid() || id.index >= m_slots.size()) {
        return nullptr;
    }
    Slot& slot_ = m_slots[id.index];
    if (!slot_.alive || slot_.generation != id.generation) {
        return nullptr;
    }
    return &slot_;
}

const EntityRegistry::Slot* EntityRegistry::slot(EntityId id) const
{
    if (!id.valid() || id.index >= m_slots.size()) {
        return nullptr;
    }
    const Slot& slot_ = m_slots[id.index];
    if (!slot_.alive || slot_.generation != id.generation) {
        return nullptr;
    }
    return &slot_;
}

void EntityRegistry::rebuildLive()
{
    m_live.clear();
    for (std::uint32_t i_ = 0; i_ < m_slots.size(); ++i_) {
        if (m_slots[i_].alive) {
            m_live.push_back(i_);
        }
    }
}

void EntityRegistry::destroyImmediate(EntityId id)
{
    Slot* slot_ = slot(id);
    if (slot_ == nullptr) {
        return;
    }
    if (m_player == id) {
        m_player = {};
    }
    slot_->alive = false;
    slot_->transform.reset();
    slot_->collider.reset();
    slot_->motion.reset();
    slot_->visual.reset();
    slot_->identity.reset();
    slot_->lifetime.reset();
    slot_->trigger.reset();
    slot_->attach.reset();
    slot_->script.reset();
    slot_->health.reset();
    slot_->weapon.reset();
    slot_->ai.reset();
    slot_->inventory.reset();
    slot_->pickup.reset();
    slot_->projectile.reset();
    slot_->player = false;
    if (slot_->generation == std::numeric_limits<std::uint32_t>::max()) {
        slot_->retired = true;
        slot_->generation = 0;
    } else {
        ++slot_->generation;
        m_free.push_back(id.index);
    }
    rebuildLive();
}

} // namespace Simulation
