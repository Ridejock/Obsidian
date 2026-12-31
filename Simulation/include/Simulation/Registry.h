// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Entity.h>

#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Simulation {

// Owns identity, lifetime and component storage. Handles are generational:
// a stale index+generation pair never names a later occupant of the same
// slot. Live entities iterate in ascending index order.
class EntityRegistry {
public:
    void reset();

    [[nodiscard]] EntityId create(const SpawnRequest& request);
    void queueCreate(SpawnRequest request);
    void queueDestroy(EntityId id);
    void processCreates();
    void processDestroys();

    [[nodiscard]] bool alive(EntityId id) const;
    [[nodiscard]] std::span<const std::uint32_t> liveIndices() const { return m_live; }
    [[nodiscard]] EntityId idAt(std::uint32_t index) const;
    [[nodiscard]] std::size_t liveCount() const { return m_live.size(); }

    [[nodiscard]] Transform* transform(EntityId id);
    [[nodiscard]] const Transform* transform(EntityId id) const;
    [[nodiscard]] Collider* collider(EntityId id);
    [[nodiscard]] const Collider* collider(EntityId id) const;
    [[nodiscard]] Motion* motion(EntityId id);
    [[nodiscard]] const Motion* motion(EntityId id) const;
    [[nodiscard]] Visual* visual(EntityId id);
    [[nodiscard]] const Visual* visual(EntityId id) const;
    [[nodiscard]] Identity* identity(EntityId id);
    [[nodiscard]] const Identity* identity(EntityId id) const;
    [[nodiscard]] Lifetime* lifetime(EntityId id);
    [[nodiscard]] const Lifetime* lifetime(EntityId id) const;
    [[nodiscard]] OverlapSensor* trigger(EntityId id);
    [[nodiscard]] const OverlapSensor* trigger(EntityId id) const;
    [[nodiscard]] Attach* attach(EntityId id);
    [[nodiscard]] const Attach* attach(EntityId id) const;
    [[nodiscard]] Script* script(EntityId id);
    [[nodiscard]] const Script* script(EntityId id) const;
    [[nodiscard]] Health* health(EntityId id);
    [[nodiscard]] const Health* health(EntityId id) const;
    [[nodiscard]] Weapon* weapon(EntityId id);
    [[nodiscard]] const Weapon* weapon(EntityId id) const;
    [[nodiscard]] AiBrain* ai(EntityId id);
    [[nodiscard]] const AiBrain* ai(EntityId id) const;
    [[nodiscard]] Inventory* inventory(EntityId id);
    [[nodiscard]] const Inventory* inventory(EntityId id) const;
    [[nodiscard]] Pickup* pickup(EntityId id);
    [[nodiscard]] const Pickup* pickup(EntityId id) const;
    [[nodiscard]] Projectile* projectile(EntityId id);
    [[nodiscard]] const Projectile* projectile(EntityId id) const;

    [[nodiscard]] EntityId player() const { return m_player; }
    void setPlayer(EntityId id);

    void publishSnapshot(EntitySnapshot& snapshot) const;
    void recordOverlap(OverlapEvent event);
    [[nodiscard]] const std::vector<OverlapEvent>& overlaps() const { return m_overlaps; }
    void clearOverlaps();
    [[nodiscard]] const std::vector<std::pair<EntityId, EntityId>>& activeOverlaps() const
    {
        return m_activeOverlaps;
    }
    void setActiveOverlaps(std::vector<std::pair<EntityId, EntityId>> overlaps);

    // Test seam for generation overflow. Production code never calls this.
    void debugForceGeneration(std::uint32_t index, std::uint32_t generation);

private:
    struct Slot {
        std::uint32_t generation = 1;
        bool alive = false;
        bool retired = false;
        std::optional<Transform> transform;
        std::optional<Collider> collider;
        std::optional<Motion> motion;
        std::optional<Visual> visual;
        std::optional<Identity> identity;
        std::optional<Lifetime> lifetime;
        std::optional<OverlapSensor> trigger;
        std::optional<Attach> attach;
        std::optional<Script> script;
        std::optional<Health> health;
        std::optional<Weapon> weapon;
        std::optional<AiBrain> ai;
        std::optional<Inventory> inventory;
        std::optional<Pickup> pickup;
        std::optional<Projectile> projectile;
        bool player = false;
    };

    [[nodiscard]] Slot* slot(EntityId id);
    [[nodiscard]] const Slot* slot(EntityId id) const;
    void rebuildLive();
    void destroyImmediate(EntityId id);

    std::vector<Slot> m_slots;
    std::vector<std::uint32_t> m_free;
    std::vector<std::uint32_t> m_live;
    std::vector<SpawnRequest> m_pendingCreates;
    std::vector<EntityId> m_pendingDestroys;
    std::vector<OverlapEvent> m_overlaps;
    std::vector<std::pair<EntityId, EntityId>> m_activeOverlaps;
    EntityId m_player;
};

} // namespace Simulation
