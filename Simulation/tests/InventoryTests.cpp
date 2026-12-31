// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Projectile.h>
#include <Simulation/Simulator.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

Simulation::AmmoTypeTable ammoTypes()
{
    Simulation::AmmoTypeTable types_;
    std::string error_;
    Simulation::AmmoTypeDefinition bullets_;
    bullets_.id = "bullets";
    bullets_.maximum = 50;
    Simulation::AmmoTypeDefinition rockets_;
    rockets_.id = "rockets";
    rockets_.maximum = 10;
    (void)types_.add(bullets_, error_);
    (void)types_.add(rockets_, error_);
    return types_;
}

Simulation::WeaponDefinition pistol()
{
    Simulation::WeaponDefinition weapon_;
    weapon_.id = "arsenal_pistol";
    weapon_.kind = Simulation::WeaponKind::Hitscan;
    weapon_.damage = 10.0;
    weapon_.range = 512.0;
    weapon_.cooldownTicks = 4;
    weapon_.ammoPerShot = 1;
    weapon_.startingAmmo = 8;
    weapon_.damageType = "bullet";
    weapon_.fireTicks = 2;
    weapon_.ammoType = "bullets";
    weapon_.slot = 1;
    weapon_.switchTicks = 6;
    return weapon_;
}

Simulation::WeaponDefinition launcher()
{
    Simulation::WeaponDefinition weapon_;
    weapon_.id = "rocket_launcher";
    weapon_.kind = Simulation::WeaponKind::Projectile;
    weapon_.damage = 25.0;
    weapon_.range = 1024.0;
    weapon_.cooldownTicks = 4;
    weapon_.ammoPerShot = 1;
    weapon_.startingAmmo = 3;
    weapon_.damageType = "bullet";
    weapon_.fireTicks = 2;
    weapon_.ammoType = "rockets";
    weapon_.slot = 2;
    weapon_.switchTicks = 6;
    weapon_.projectile.speed = 24000.0;
    weapon_.projectile.radius = 4.0;
    weapon_.projectile.height = 8.0;
    weapon_.projectile.lifetimeTicks = 30;
    weapon_.projectile.sprite = "PROJ";
    return weapon_;
}

Simulation::Simulator makeSim(Simulation::World world)
{
    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world));
    Simulation::DamageTypeTable types_;
    std::string error_;
    (void)types_.add("bullet", error_);
    sim_.setDamageTypes(std::move(types_));
    sim_.setAmmoTypes(ammoTypes());
    Simulation::WeaponTable weapons_;
    (void)weapons_.add(pistol(), error_);
    (void)weapons_.add(launcher(), error_);
    sim_.setWeapons(std::move(weapons_));
    sim_.setPlayerWeapon("arsenal_pistol");
    return sim_;
}

Simulation::EntityId spawnDummy(Simulation::Simulator& sim, double x, double y, double health)
{
    Simulation::SpawnRequest request_;
    request_.transform = {x, y, 0.0, 0.0};
    request_.collider = Simulation::Collider{16.0, 56.0, true, false};
    Simulation::Health hp_;
    hp_.maximum = health;
    hp_.current = health;
    hp_.alive = true;
    request_.health = hp_;
    return sim.spawnEntity(request_);
}

void ticks(Simulation::Simulator& sim, int count, Simulation::MoveCommand command = {})
{
    for (int i_ = 0; i_ < count; ++i_) {
        sim.tick(command);
        command = {};
    }
}

int liveProjectiles(const Simulation::Simulator& sim)
{
    int count_ = 0;
    for (std::uint32_t index_ : sim.registry().liveIndices()) {
        if (sim.registry().projectile(sim.registry().idAt(index_)) != nullptr) {
            ++count_;
        }
    }
    return count_;
}

} // namespace

TEST(InventoryRejectsUnownedAndEmptyWeapons)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::Inventory* inventory_ = sim_.registry().inventory(sim_.playerId());
    CHECK(inventory_ != nullptr);
    CHECK(Simulation::inventoryOwns(*inventory_, *sim_.weapons().findId("arsenal_pistol")));
    CHECK(!Simulation::inventoryOwns(*inventory_, *sim_.weapons().findId("rocket_launcher")));

    Simulation::MoveCommand selectLauncher_;
    selectLauncher_.weaponSlot = 2;
    sim_.tick(selectLauncher_);
    CHECK_EQ(sim_.registry().inventory(sim_.playerId())->currentSlot, 1);

    Simulation::MoveCommand fire_;
    fire_.fire = true;
    const int ammoBefore_ = sim_.combatSnapshot().ammo;
    sim_.tick(fire_);
    CHECK(sim_.combatSnapshot().ammo < ammoBefore_);

    Simulation::Weapon* weapon_ = sim_.registry().weapon(sim_.playerId());
    Simulation::Inventory* owned_ = sim_.registry().inventory(sim_.playerId());
    CHECK(weapon_ != nullptr);
    CHECK(owned_ != nullptr);
    owned_->current = *sim_.weapons().findId("rocket_launcher");
    Simulation::inventorySetReserve(*owned_, *sim_.ammoTypes().findId("rockets"), 5, 10);
    weapon_->definition = owned_->current;
    weapon_->cooldownTicks = 0;
    const int bulletsBefore_ =
        Simulation::inventoryReserve(*owned_, *sim_.ammoTypes().findId("bullets"));
    sim_.tick(fire_);
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("rockets")),
             5);
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("bullets")),
             bulletsBefore_);
    int firedCount_ = 0;
    for (const Simulation::CombatEvent& event_ : sim_.combatSnapshot().recentEvents) {
        if (event_.kind == Simulation::CombatEventKind::Fired) {
            ++firedCount_;
        }
    }
    CHECK_EQ(firedCount_, 1);
}

TEST(SwitchDelayBlocksFiring)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoType = "rockets";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    CHECK(Simulation::inventoryOwns(*sim_.registry().inventory(sim_.playerId()),
                                    *sim_.weapons().findId("rocket_launcher")));

    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    CHECK_EQ(sim_.registry().inventory(sim_.playerId())->currentSlot, 1);
    CHECK(sim_.combatSnapshot().switchTicks > 0);
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    const int rockets_ = Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                                      *sim_.ammoTypes().findId("rockets"));
    const int switchTicks_ = 6;
    for (int tick_ = 2; tick_ < switchTicks_; ++tick_) {
        sim_.tick(fire_);
        CHECK_EQ(sim_.registry().inventory(sim_.playerId())->currentSlot, 1);
        CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                              *sim_.ammoTypes().findId("rockets")),
                 rockets_);
    }
    sim_.tick({});
    CHECK_EQ(sim_.registry().inventory(sim_.playerId())->currentSlot, 2);
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("rockets")),
             rockets_);
    sim_.tick(fire_);
    CHECK(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                       *sim_.ammoTypes().findId("rockets")) < rockets_);
}

TEST(SharedAmmoReserveIsCapped)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup ammo_;
    ammo_.kind = Simulation::PickupKind::Ammo;
    ammo_.ammoType = "bullets";
    ammo_.ammoAmount = 100;
    pickup_.pickup = ammo_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("bullets")),
             50);
}

TEST(HealthPickupHonoursFullRule)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::Health* health_ = sim_.registry().health(sim_.playerId());
    CHECK(health_ != nullptr);
    health_->current = 100.0;
    health_->maximum = 100.0;
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup pack_;
    pack_.kind = Simulation::PickupKind::Health;
    pack_.amount = 25.0;
    pack_.maximum = 100.0;
    pack_.consumeWhenFull = false;
    pickup_.pickup = pack_;
    const Simulation::EntityId id_ = sim_.spawnEntity(pickup_);
    sim_.tick({});
    CHECK(sim_.registry().alive(id_));
    CHECK_EQ(sim_.registry().health(sim_.playerId())->current, 100.0);

    health_ = sim_.registry().health(sim_.playerId());
    health_->current = 80.0;
    sim_.tick({});
    CHECK(!sim_.registry().alive(id_));
    CHECK_EQ(sim_.registry().health(sim_.playerId())->current, 100.0);
}

TEST(PickupContentionUsesLowestEntityId)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    sim_.registry().health(sim_.playerId())->current = 50.0;

    Simulation::SpawnRequest other_;
    other_.transform = {64.0, 128.0, 0.0, 0.0};
    other_.collider = Simulation::Collider{16.0, 56.0, true, false};
    Simulation::Health hp_;
    hp_.maximum = 100.0;
    hp_.current = 50.0;
    other_.health = hp_;
    other_.inventory = Simulation::Inventory{};
    const Simulation::EntityId otherId_ = sim_.spawnEntity(other_);

    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{24.0, 56.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup pack_;
    pack_.kind = Simulation::PickupKind::Health;
    pack_.amount = 25.0;
    pack_.maximum = 100.0;
    pickup_.pickup = pack_;
    const Simulation::EntityId pickupId_ = sim_.spawnEntity(pickup_);
    sim_.tick({});
    CHECK(!sim_.registry().alive(pickupId_));
    const Simulation::EntityId winner_ = sim_.playerId() < otherId_ ? sim_.playerId() : otherId_;
    const Simulation::EntityId loser_ = sim_.playerId() < otherId_ ? otherId_ : sim_.playerId();
    CHECK_EQ(sim_.registry().health(winner_)->current, 75.0);
    CHECK_EQ(sim_.registry().health(loser_)->current, 50.0);
}

TEST(FastProjectileDoesNotTunnelWallOrEntity)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 128.0, true);
    Simulation::Simulator sim_ = makeSim(std::move(world_));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::Inventory* inventory_ = sim_.registry().inventory(sim_.playerId());
    CHECK(inventory_ != nullptr);
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {200.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    ticks(sim_, 8);
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 320.0, 128.0, 40.0);
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    ticks(sim_, 8);
    CHECK_EQ(sim_.registry().health(dummy_)->current, 40.0);
    CHECK_EQ(liveProjectiles(sim_), 0);

    Simulation::Simulator open_ = makeSim(Geom::closedRoom(512.0));
    CHECK(open_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest grantOpen_ = pickup_;
    grantOpen_.transform = {64.0, 128.0, 0.0, 0.0};
    (void)open_.spawnEntity(grantOpen_);
    open_.tick({});
    open_.tick(select_);
    ticks(open_, 8);
    const Simulation::EntityId target_ = spawnDummy(open_, 200.0, 128.0, 40.0);
    open_.tick(fire_);
    ticks(open_, 8);
    CHECK(open_.registry().health(target_)->current < 40.0);
}

TEST(ProjectileLifetimeExpiresWithoutDamage)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    ticks(sim_, 8);
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 400.0, 128.0, 40.0);
    Simulation::SpawnRequest request_;
    request_.transform = {80.0, 128.0, 20.0, 0.0};
    request_.collider = Simulation::Collider{4.0, 8.0, false, false};
    Simulation::Projectile shot_;
    shot_.owner = sim_.playerId();
    shot_.speed = 60.0;
    shot_.damage = 25.0;
    shot_.radius = 4.0;
    shot_.height = 8.0;
    shot_.remainingTicks = 3;
    shot_.dirX = 1.0;
    shot_.dirY = 0.0;
    request_.projectile = shot_;
    (void)sim_.spawnEntity(request_);
    CHECK(liveProjectiles(sim_) >= 1);
    ticks(sim_, 4);
    CHECK_EQ(liveProjectiles(sim_), 0);
    CHECK_EQ(sim_.registry().health(dummy_)->current, 40.0);
}

TEST(OwnerAndDeadEntitiesAreNotHit)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const double healthBefore_ = sim_.registry().health(sim_.playerId())->current;
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    ticks(sim_, 8);
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    ticks(sim_, 4);
    CHECK_EQ(sim_.registry().health(sim_.playerId())->current, healthBefore_);

    const Simulation::Transform* ownerPose_ = sim_.registry().transform(sim_.playerId());
    CHECK(ownerPose_ != nullptr);
    if (ownerPose_ == nullptr) {
        return;
    }
    Simulation::SpawnRequest selfShot_;
    selfShot_.transform = {ownerPose_->x, ownerPose_->y, 20.0, 0.0};
    selfShot_.collider = Simulation::Collider{4.0, 8.0, false, false};
    Simulation::Projectile self_;
    self_.owner = sim_.playerId();
    self_.speed = 240.0;
    self_.damage = 10.0;
    self_.radius = 4.0;
    self_.height = 8.0;
    self_.remainingTicks = 8;
    self_.dirX = 1.0;
    selfShot_.projectile = self_;
    const Simulation::EntityId selfId_ = sim_.spawnEntity(selfShot_);
    sim_.tick({});
    CHECK(sim_.registry().alive(selfId_));
    CHECK_EQ(sim_.registry().health(sim_.playerId())->current, healthBefore_);

    const Simulation::EntityId corpse_ = spawnDummy(sim_, 160.0, 128.0, 10.0);
    sim_.registry().health(corpse_)->alive = false;
    sim_.registry().health(corpse_)->current = 0.0;
    sim_.registry().collider(corpse_)->solid = false;
    const Simulation::EntityId behind_ = spawnDummy(sim_, 220.0, 128.0, 40.0);
    ticks(sim_, 20);
    fire_.fire = true;
    ticks(sim_, 8);
    sim_.tick(fire_);
    ticks(sim_, 10);
    CHECK_EQ(sim_.registry().health(corpse_)->current, 0.0);
    CHECK(sim_.registry().health(behind_)->current < 40.0);
}

TEST(SimultaneousImpactsFollowProjectileOrder)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 256.0, 0.0));
    const Simulation::EntityId ownerA_ = spawnDummy(sim_, 40.0, 200.0, 50.0);
    const Simulation::EntityId ownerB_ = spawnDummy(sim_, 40.0, 312.0, 50.0);
    const Simulation::EntityId front_ = spawnDummy(sim_, 200.0, 256.0, 15.0);
    const Simulation::EntityId back_ = spawnDummy(sim_, 280.0, 256.0, 40.0);

    auto spawnShot_ = [&](double x, double y, Simulation::EntityId owner) {
        Simulation::SpawnRequest request_;
        request_.transform = {x, y, 20.0, 0.0};
        request_.collider = Simulation::Collider{4.0, 8.0, false, false};
        Simulation::Projectile shot_;
        shot_.owner = owner;
        shot_.speed = 24000.0;
        shot_.damage = 20.0;
        shot_.damageType = 0;
        shot_.radius = 4.0;
        shot_.height = 8.0;
        shot_.remainingTicks = 10;
        shot_.dirX = 1.0;
        shot_.dirY = 0.0;
        request_.projectile = shot_;
        return sim_.spawnEntity(request_);
    };
    const Simulation::EntityId first_ = spawnShot_(120.0, 256.0, ownerA_);
    const Simulation::EntityId second_ = spawnShot_(120.0, 256.0, ownerB_);
    CHECK(first_ < second_);
    sim_.tick({});
    CHECK_EQ(sim_.registry().health(front_)->current, 0.0);
    CHECK(!sim_.registry().health(front_)->alive);
    CHECK(sim_.registry().health(back_)->current < 40.0);

    std::vector<Simulation::EntityId> damagedTargets_;
    std::vector<Simulation::EntityId> damagedSources_;
    for (const Simulation::CombatEvent& event_ : sim_.combatSnapshot().recentEvents) {
        if (event_.kind == Simulation::CombatEventKind::Damaged) {
            damagedTargets_.push_back(event_.target);
            damagedSources_.push_back(event_.source);
        }
    }
    CHECK(damagedTargets_.size() >= 2);
    CHECK(damagedTargets_[0] == front_);
    CHECK(damagedSources_[0] == ownerA_);
    CHECK(damagedTargets_[1] == back_);
    CHECK(damagedSources_[1] == ownerB_);
    CHECK(!sim_.registry().alive(first_));
    CHECK(!sim_.registry().alive(second_));
}

TEST(ClosedDoorBlocksProjectileUntilOpen)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 0.0, false);
    world_.sectors[1].tag = 1;
    Simulation::Trigger trigger_;
    trigger_.segment = 2;
    trigger_.kind = Simulation::TriggerKind::Use;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::DoorOpenStay;
    trigger_.action.tag = 1;
    trigger_.action.speed = 70.0;
    trigger_.action.manual = true;
    world_.triggers.push_back(trigger_);
    Simulation::Simulator sim_ = makeSim(std::move(world_));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {200.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 4;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    ticks(sim_, 8);
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 320.0, 128.0, 80.0);
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    ticks(sim_, 8);
    CHECK_EQ(sim_.registry().health(dummy_)->current, 80.0);

    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    ticks(sim_, 280);
    ticks(sim_, 8);
    sim_.tick(fire_);
    ticks(sim_, 12);
    CHECK(sim_.registry().health(dummy_)->current < 80.0);
}

TEST(ProjectileRespectsFloorAndCeiling)
{
    Simulation::World low_ = Geom::twoRooms(0.0, 12.0, false);
    Simulation::Simulator sim_ = makeSim(std::move(low_));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {200.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    ticks(sim_, 8);
    const Simulation::EntityId dummy_ = spawnDummy(sim_, 320.0, 128.0, 40.0);
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    ticks(sim_, 10);
    CHECK_EQ(sim_.registry().health(dummy_)->current, 40.0);
}

TEST(AutoSwitchSelectsNextOwnedWeaponWithAmmo)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    for (int i_ = 0; i_ < 8; ++i_) {
        sim_.tick(fire_);
        ticks(sim_, 4);
    }
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("bullets")),
             0);
    ticks(sim_, 8);
    CHECK_EQ(sim_.registry().inventory(sim_.playerId())->currentSlot, 2);
}

TEST(ProjectileDeterminismOverLongRun)
{
    auto run_ = []() {
        Simulation::Simulator sim_ = makeSim(Geom::closedRoom(512.0));
        (void)sim_.spawn(64.0, 128.0, 0.0);
        Simulation::SpawnRequest pickup_;
        pickup_.transform = {64.0, 128.0, 0.0, 0.0};
        pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
        pickup_.trigger = Simulation::OverlapSensor{};
        Simulation::Pickup grant_;
        grant_.kind = Simulation::PickupKind::Weapon;
        grant_.weapon = "rocket_launcher";
        grant_.ammoAmount = 8;
        pickup_.pickup = grant_;
        (void)sim_.spawnEntity(pickup_);
        sim_.tick({});
        Simulation::MoveCommand select_;
        select_.weaponSlot = 2;
        sim_.tick(select_);
        ticks(sim_, 8);
        std::uint64_t hash_ = 14695981039346656037ULL;
        for (int i_ = 0; i_ < 240; ++i_) {
            Simulation::MoveCommand command_;
            command_.fire = (i_ % 10) == 0;
            command_.yawDelta = (i_ % 7) == 0 ? 5.0 : 0.0;
            sim_.tick(command_);
            hash_ ^= static_cast<std::uint64_t>(sim_.combatSnapshot().playerHealth * 1000.0);
            hash_ *= 1099511628211ULL;
            hash_ ^= static_cast<std::uint64_t>(sim_.registry().liveCount());
            hash_ *= 1099511628211ULL;
            for (std::uint32_t index_ : sim_.registry().liveIndices()) {
                const Simulation::EntityId id_ = sim_.registry().idAt(index_);
                if (const Simulation::Transform* transform_ = sim_.registry().transform(id_)) {
                    hash_ ^= static_cast<std::uint64_t>(transform_->x * 1000.0);
                    hash_ *= 1099511628211ULL;
                }
            }
        }
        return hash_;
    };
    CHECK_EQ(run_(), run_());
}

TEST(FullActorDoesNotBlockPickupForOthers)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    sim_.registry().health(sim_.playerId())->current = 100.0;
    sim_.registry().health(sim_.playerId())->maximum = 100.0;

    auto spawnHurt_ = [&](double y) {
        Simulation::SpawnRequest request_;
        request_.transform = {64.0, y, 0.0, 0.0};
        request_.collider = Simulation::Collider{16.0, 56.0, true, false};
        Simulation::Health hp_;
        hp_.maximum = 100.0;
        hp_.current = 40.0;
        request_.health = hp_;
        return sim_.spawnEntity(request_);
    };
    const Simulation::EntityId firstHurt_ = spawnHurt_(128.0);
    const Simulation::EntityId secondHurt_ = spawnHurt_(128.0);
    CHECK(sim_.playerId() < firstHurt_);
    CHECK(firstHurt_ < secondHurt_);

    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{24.0, 56.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup pack_;
    pack_.kind = Simulation::PickupKind::Health;
    pack_.amount = 25.0;
    pack_.maximum = 100.0;
    pack_.consumeWhenFull = false;
    pickup_.pickup = pack_;
    const Simulation::EntityId pickupId_ = sim_.spawnEntity(pickup_);
    sim_.tick({});
    CHECK(!sim_.registry().alive(pickupId_));
    CHECK_EQ(sim_.registry().health(sim_.playerId())->current, 100.0);
    CHECK_EQ(sim_.registry().health(firstHurt_)->current, 65.0);
    CHECK_EQ(sim_.registry().health(secondHurt_)->current, 40.0);
}

TEST(AmmoPickupHonoursTypeMaximum)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup ammo_;
    ammo_.kind = Simulation::PickupKind::Ammo;
    ammo_.ammoType = "bullets";
    ammo_.ammoAmount = 100;
    ammo_.ammoMaximum = 100;
    pickup_.pickup = ammo_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("bullets")),
             50);
}

TEST(WeaponPickupWithoutAmmoTypeUsesWeaponCap)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 20;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    CHECK(Simulation::inventoryOwns(*sim_.registry().inventory(sim_.playerId()),
                                    *sim_.weapons().findId("rocket_launcher")));
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("rockets")),
             10);
}

TEST(UnknownAmmoTypeDoesNotFallBackToWeaponAmmo)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    Simulation::WeaponDefinition bad_ = pistol();
    bad_.id = "typo_pistol";
    bad_.ammoType = "typo";
    bad_.startingAmmo = 80;
    Simulation::WeaponTable weapons_ = sim_.weapons();
    std::string error_;
    CHECK(weapons_.add(bad_, error_));
    sim_.setWeapons(std::move(weapons_));
    sim_.setAmmoTypes(ammoTypes());
    sim_.setPlayerWeapon("typo_pistol");
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const int ammoBefore_ = sim_.registry().weapon(sim_.playerId())->ammo;
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    CHECK_EQ(sim_.registry().weapon(sim_.playerId())->ammo, ammoBefore_);
    bool fired_ = false;
    for (const Simulation::CombatEvent& event_ : sim_.combatSnapshot().recentEvents) {
        if (event_.kind == Simulation::CombatEventKind::Fired) {
            fired_ = true;
        }
    }
    CHECK(!fired_);
}

TEST(ContinuingProjectileStillExpires)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 256.0, 0.0));
    const Simulation::EntityId front_ = spawnDummy(sim_, 180.0, 256.0, 10.0);
    auto spawnShot_ = [&](Simulation::EntityId owner, int life) {
        Simulation::SpawnRequest request_;
        request_.transform = {120.0, 256.0, 20.0, 0.0};
        request_.collider = Simulation::Collider{4.0, 8.0, false, false};
        Simulation::Projectile shot_;
        shot_.owner = owner;
        shot_.speed = 24000.0;
        shot_.damage = 20.0;
        shot_.radius = 4.0;
        shot_.height = 8.0;
        shot_.remainingTicks = life;
        shot_.dirX = 1.0;
        request_.projectile = shot_;
        return sim_.spawnEntity(request_);
    };
    (void)spawnShot_(sim_.playerId(), 8);
    const Simulation::EntityId second_ = spawnShot_(sim_.playerId(), 1);
    sim_.tick({});
    CHECK(!sim_.registry().health(front_)->alive);
    CHECK(!sim_.registry().alive(second_));
}

TEST(ProjectileMayLeaveAnOverlappingWall)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(20.0, 128.0, 0.0));
    Simulation::SpawnRequest request_;
    request_.transform = {2.0, 128.0, 20.0, 0.0};
    request_.collider = Simulation::Collider{4.0, 8.0, false, false};
    Simulation::Projectile shot_;
    shot_.owner = sim_.playerId();
    shot_.speed = 240.0;
    shot_.damage = 10.0;
    shot_.radius = 4.0;
    shot_.height = 8.0;
    shot_.remainingTicks = 20;
    shot_.dirX = 1.0;
    shot_.dirY = 0.0;
    request_.projectile = shot_;
    const Simulation::EntityId away_ = sim_.spawnEntity(request_);
    sim_.tick({});
    CHECK(sim_.registry().alive(away_));
    if (const Simulation::Transform* pose_ = sim_.registry().transform(away_)) {
        CHECK(pose_->x > 2.0);
    }

    request_.transform.x = 2.0;
    shot_.dirX = -1.0;
    request_.projectile = shot_;
    const Simulation::EntityId into_ = sim_.spawnEntity(request_);
    sim_.tick({});
    CHECK(!sim_.registry().alive(into_));

    CHECK(sim_.spawn(18.0, 128.0, 0.0));
    Simulation::SpawnRequest pickup_;
    pickup_.transform = {18.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    ticks(sim_, 8);
    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    CHECK(liveProjectiles(sim_) >= 1);
}

TEST(TimersAdvanceExactlyOncePerTick)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom(512.0));
    Simulation::WeaponDefinition timed_ = pistol();
    timed_.cooldownTicks = 8;
    timed_.fireTicks = 8;
    Simulation::WeaponTable weapons_;
    std::string weaponError_;
    CHECK(weapons_.add(timed_, weaponError_));
    CHECK(weapons_.add(launcher(), weaponError_));
    sim_.setWeapons(std::move(weapons_));
    sim_.setPlayerWeapon("arsenal_pistol");
    CHECK(sim_.spawn(64.0, 128.0, 0.0));

    Simulation::MoveCommand fire_;
    fire_.fire = true;
    sim_.tick(fire_);
    const int cooldown0_ = sim_.registry().weapon(sim_.playerId())->cooldownTicks;
    const int anim0_ = sim_.registry().weapon(sim_.playerId())->animTicks;
    CHECK(cooldown0_ > 3);
    CHECK(anim0_ > 3);
    constexpr int kSteps = 3;
    for (int step_ = 1; step_ <= kSteps; ++step_) {
        sim_.tick({});
        CHECK_EQ(sim_.registry().weapon(sim_.playerId())->cooldownTicks, cooldown0_ - step_);
        CHECK_EQ(sim_.registry().weapon(sim_.playerId())->animTicks, anim0_ - step_);
    }

    Simulation::SpawnRequest pickup_;
    pickup_.transform = {64.0, 128.0, 0.0, 0.0};
    pickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    pickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup grant_;
    grant_.kind = Simulation::PickupKind::Weapon;
    grant_.weapon = "rocket_launcher";
    grant_.ammoAmount = 3;
    pickup_.pickup = grant_;
    (void)sim_.spawnEntity(pickup_);
    sim_.tick({});
    Simulation::MoveCommand select_;
    select_.weaponSlot = 2;
    sim_.tick(select_);
    const int switch0_ = sim_.registry().inventory(sim_.playerId())->switchRemaining;
    CHECK(switch0_ > 0);
    ticks(sim_, 2);
    CHECK_EQ(sim_.registry().inventory(sim_.playerId())->switchRemaining, switch0_ - 2);

    Simulation::SpawnRequest shotReq_;
    shotReq_.transform = {80.0, 200.0, 20.0, 0.0};
    shotReq_.collider = Simulation::Collider{4.0, 8.0, false, false};
    Simulation::Projectile shot_;
    shot_.owner = sim_.playerId();
    shot_.speed = 1.0;
    shot_.damage = 1.0;
    shot_.radius = 4.0;
    shot_.height = 8.0;
    shot_.remainingTicks = 12;
    shot_.dirX = 1.0;
    shotReq_.projectile = shot_;
    const Simulation::EntityId projectile_ = sim_.spawnEntity(shotReq_);
    sim_.tick({});
    const int life0_ = sim_.registry().projectile(projectile_)->remainingTicks;
    ticks(sim_, 4);
    CHECK(sim_.registry().alive(projectile_));
    CHECK_EQ(sim_.registry().projectile(projectile_)->remainingTicks, life0_ - 4);

    Simulation::SpawnRequest spark_;
    spark_.transform = {90.0, 90.0, 0.0, 0.0};
    spark_.lifetime = Simulation::Lifetime{10};
    spark_.visual = Simulation::Visual{};
    spark_.visual->sprite = "IMPK";
    const Simulation::EntityId sparkId_ = sim_.spawnEntity(spark_);
    sim_.tick({});
    const int spark0_ = sim_.registry().lifetime(sparkId_)->remainingTicks;
    ticks(sim_, 3);
    CHECK(sim_.registry().alive(sparkId_));
    CHECK_EQ(sim_.registry().lifetime(sparkId_)->remainingTicks, spark0_ - 3);
}

TEST(NearWallClosingShotDoesNotTunnel)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 128.0, true);
    Simulation::Simulator sim_ = makeSim(std::move(world_));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId target_ = spawnDummy(sim_, 270.0, 200.0, 40.0);
    Simulation::SpawnRequest request_;
    request_.transform = {255.999, 128.0, 20.0, 0.0};
    request_.collider = Simulation::Collider{4.0, 8.0, false, false};
    Simulation::Projectile shot_;
    shot_.owner = sim_.playerId();
    shot_.speed = 24000.0;
    shot_.damage = 10.0;
    shot_.radius = 4.0;
    shot_.height = 8.0;
    shot_.remainingTicks = 8;
    const double len_ = std::sqrt(0.00005 * 0.00005 + 1.0);
    shot_.dirX = 0.00005 / len_;
    shot_.dirY = 1.0 / len_;
    request_.projectile = shot_;
    const Simulation::EntityId id_ = sim_.spawnEntity(request_);
    sim_.tick({});
    CHECK(!sim_.registry().alive(id_));
    CHECK_EQ(sim_.registry().health(target_)->current, 40.0);
    CHECK_EQ(liveProjectiles(sim_), 0);
}

TEST(ContactBandUsesDirectionalRule)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    CHECK(sim_.spawn(64.0, 128.0, 0.0));

    Simulation::SpawnRequest away_;
    away_.transform = {4.0, 128.0, 20.0, 0.0};
    away_.collider = Simulation::Collider{4.0, 8.0, false, false};
    Simulation::Projectile shot_;
    shot_.owner = sim_.playerId();
    shot_.speed = 240.0;
    shot_.damage = 1.0;
    shot_.radius = 4.0;
    shot_.height = 8.0;
    shot_.remainingTicks = 10;
    shot_.dirX = 1.0;
    shot_.dirY = 0.0;
    away_.projectile = shot_;
    const Simulation::EntityId wallAway_ = sim_.spawnEntity(away_);
    sim_.tick({});
    CHECK(sim_.registry().alive(wallAway_));
    if (!sim_.registry().alive(wallAway_)) {
        return;
    }
    CHECK(sim_.registry().transform(wallAway_)->x > 4.0);

    const Simulation::EntityId body_ = spawnDummy(sim_, 128.0, 128.0, 40.0);
    Simulation::SpawnRequest parallel_;
    parallel_.transform = {128.0, 148.0, 20.0, 0.0};
    parallel_.collider = Simulation::Collider{4.0, 8.0, false, false};
    shot_.dirX = 1.0;
    shot_.dirY = 0.0;
    parallel_.projectile = shot_;
    const Simulation::EntityId cylinderParallel_ = sim_.spawnEntity(parallel_);
    sim_.tick({});
    CHECK(sim_.registry().alive(cylinderParallel_));
    if (!sim_.registry().alive(cylinderParallel_)) {
        return;
    }
    CHECK(sim_.registry().transform(cylinderParallel_)->x > 128.0);
    CHECK_EQ(sim_.registry().health(body_)->current, 40.0);
}

TEST(ProjectileCenteredOnEntityHitsImmediately)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    const Simulation::EntityId body_ = spawnDummy(sim_, 200.0, 200.0, 40.0);
    Simulation::SpawnRequest request_;
    request_.transform = {200.0, 200.0, 20.0, 0.0};
    request_.collider = Simulation::Collider{4.0, 8.0, false, false};
    Simulation::Projectile shot_;
    shot_.owner = sim_.playerId();
    shot_.speed = 240.0;
    shot_.damage = 10.0;
    shot_.radius = 4.0;
    shot_.height = 8.0;
    shot_.remainingTicks = 8;
    shot_.dirX = 1.0;
    shot_.dirY = 0.0;
    request_.projectile = shot_;
    const Simulation::EntityId id_ = sim_.spawnEntity(request_);
    sim_.tick({});
    CHECK(!sim_.registry().alive(id_));
    CHECK(sim_.registry().health(body_)->current < 40.0);
}

TEST(EnemyAndPlayerStartingAmmoClampToTypeMaximum)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    Simulation::WeaponDefinition fat_ = pistol();
    fat_.startingAmmo = 80;
    Simulation::WeaponTable weapons_;
    std::string error_;
    CHECK(weapons_.add(fat_, error_));
    sim_.setWeapons(std::move(weapons_));
    sim_.setAmmoTypes(ammoTypes());
    sim_.setPlayerWeapon("arsenal_pistol");
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    CHECK_EQ(sim_.registry().weapon(sim_.playerId())->ammo, 50);

    Simulation::SpawnRequest enemy_;
    enemy_.transform = {120.0, 128.0, 0.0, 0.0};
    enemy_.collider = Simulation::Collider{16.0, 56.0, true, false};
    enemy_.weapon = Simulation::Weapon{};
    enemy_.weapon->definition = *sim_.weapons().findId("arsenal_pistol");
    const Simulation::EntityId guard_ = sim_.spawnEntity(enemy_);
    CHECK_EQ(sim_.registry().weapon(guard_)->ammo, 50);

    Simulation::SpawnRequest explicitAmmo_;
    explicitAmmo_.transform = {160.0, 128.0, 0.0, 0.0};
    explicitAmmo_.collider = Simulation::Collider{16.0, 56.0, true, false};
    explicitAmmo_.weapon = Simulation::Weapon{};
    explicitAmmo_.weapon->definition = *sim_.weapons().findId("arsenal_pistol");
    explicitAmmo_.weapon->ammo = 80;
    const Simulation::EntityId capped_ = sim_.spawnEntity(explicitAmmo_);
    CHECK_EQ(sim_.registry().weapon(capped_)->ammo, 50);
}

TEST(StartingAmmoAndGrantsClampToTypeMaximum)
{
    Simulation::Simulator sim_ = makeSim(Geom::closedRoom());
    Simulation::WeaponDefinition fat_ = pistol();
    fat_.startingAmmo = 80;
    Simulation::WeaponTable weapons_;
    std::string error_;
    CHECK(weapons_.add(fat_, error_));
    CHECK(weapons_.add(launcher(), error_));
    sim_.setWeapons(std::move(weapons_));
    sim_.setAmmoTypes(ammoTypes());
    sim_.setPlayerWeapon("arsenal_pistol");
    CHECK(sim_.spawn(64.0, 128.0, 0.0));
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("bullets")),
             50);

    Simulation::Inventory* inventory_ = sim_.registry().inventory(sim_.playerId());
    Simulation::inventorySetReserve(*inventory_, *sim_.ammoTypes().findId("rockets"), 0, 10);
    CHECK(Simulation::inventoryGrantWeapon(*inventory_, *sim_.weapons().findId("rocket_launcher"),
                                           2, *sim_.ammoTypes().findId("rockets"), 80, 10));
    CHECK_EQ(Simulation::inventoryReserve(*inventory_, *sim_.ammoTypes().findId("rockets")), 10);

    Simulation::inventorySetReserve(*inventory_, *sim_.ammoTypes().findId("bullets"), 0, 50);
    Simulation::SpawnRequest ammoPickup_;
    ammoPickup_.transform = {64.0, 128.0, 0.0, 0.0};
    ammoPickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    ammoPickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup ammo_;
    ammo_.kind = Simulation::PickupKind::Ammo;
    ammo_.ammoType = "bullets";
    ammo_.ammoAmount = 80;
    ammoPickup_.pickup = ammo_;
    (void)sim_.spawnEntity(ammoPickup_);
    sim_.tick({});
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("bullets")),
             50);

    Simulation::inventorySetReserve(*sim_.registry().inventory(sim_.playerId()),
                                    *sim_.ammoTypes().findId("rockets"), 0, 10);
    Simulation::SpawnRequest weaponPickup_;
    weaponPickup_.transform = {64.0, 128.0, 0.0, 0.0};
    weaponPickup_.collider = Simulation::Collider{20.0, 32.0, false, true};
    weaponPickup_.trigger = Simulation::OverlapSensor{};
    Simulation::Pickup withType_;
    withType_.kind = Simulation::PickupKind::Weapon;
    withType_.weapon = "rocket_launcher";
    withType_.ammoType = "rockets";
    withType_.ammoAmount = 80;
    weaponPickup_.pickup = withType_;
    (void)sim_.spawnEntity(weaponPickup_);
    sim_.tick({});
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("rockets")),
             10);

    Simulation::inventorySetReserve(*sim_.registry().inventory(sim_.playerId()),
                                    *sim_.ammoTypes().findId("rockets"), 0, 10);
    weaponPickup_.pickup->ammoType.clear();
    weaponPickup_.pickup->ammoAmount = 80;
    (void)sim_.spawnEntity(weaponPickup_);
    sim_.tick({});
    CHECK_EQ(Simulation::inventoryReserve(*sim_.registry().inventory(sim_.playerId()),
                                          *sim_.ammoTypes().findId("rockets")),
             10);
}
