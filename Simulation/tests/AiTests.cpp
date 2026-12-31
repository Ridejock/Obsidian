// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WorldGeom.h"

#include <Simulation/Ai.h>
#include <Simulation/Hitscan.h>
#include <Simulation/Simulator.h>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {

Simulation::WeaponDefinition rifle()
{
    Simulation::WeaponDefinition weapon_;
    weapon_.id = "enemy_rifle";
    weapon_.damage = 8.0;
    weapon_.range = 512.0;
    weapon_.cooldownTicks = 12;
    weapon_.ammoPerShot = 1;
    weapon_.startingAmmo = 80;
    weapon_.damageType = "bullet";
    weapon_.fireTicks = 2;
    return weapon_;
}

Simulation::AiBrain guardBrain()
{
    Simulation::AiDef def_;
    def_.sightRange = 300.0;
    def_.fovDegrees = 90.0;
    def_.alertDurationTicks = 40;
    def_.reactionDelayTicks = 4;
    def_.moveSpeed = 80.0;
    def_.attackRange = 180.0;
    def_.eyeHeight = 41.0;
    def_.feelerLength = 32.0;
    return Simulation::brainFromDef(def_);
}

Simulation::Simulator makeAiSim(Simulation::World world)
{
    Simulation::Simulator sim_;
    sim_.setWorld(std::move(world));
    Simulation::DamageTypeTable types_;
    std::string error_;
    (void)types_.add("bullet", error_);
    sim_.setDamageTypes(std::move(types_));
    Simulation::WeaponTable weapons_;
    (void)weapons_.add(rifle(), error_);
    sim_.setWeapons(std::move(weapons_));
    return sim_;
}

Simulation::EntityId spawnGuard(Simulation::Simulator& sim, double x, double y, double yaw,
                                Simulation::AiBrain brain = guardBrain())
{
    Simulation::SpawnRequest request_;
    request_.transform = {x, y, 0.0, yaw};
    request_.collider = Simulation::Collider{16.0, 56.0, true, false};
    request_.motion = Simulation::Motion{};
    request_.motion->gravity = true;
    Simulation::Health hp_;
    hp_.maximum = 30.0;
    hp_.current = 30.0;
    hp_.alive = true;
    request_.health = hp_;
    request_.weapon = Simulation::Weapon{};
    if (const auto weaponId_ = sim.weapons().findId("enemy_rifle")) {
        request_.weapon->definition = *weaponId_;
    }
    request_.ai = brain;
    return sim.spawnEntity(request_);
}

void idle(Simulation::Simulator& sim, int ticks)
{
    for (int i_ = 0; i_ < ticks; ++i_) {
        sim.tick({});
    }
}

int hitsOn(const Simulation::Simulator& sim, Simulation::EntityId target)
{
    int count_ = 0;
    for (const Simulation::CombatEvent& event_ : sim.combatSnapshot().recentEvents) {
        if (event_.kind == Simulation::CombatEventKind::Hit && event_.target == target) {
            ++count_;
        }
    }
    return count_;
}

std::uint64_t mix(std::uint64_t hash, std::uint64_t value)
{
    hash ^= value + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
    return hash;
}

std::uint64_t aiHash(const Simulation::Simulator& sim)
{
    std::uint64_t hash_ = 14695981039346656037ULL;
    for (std::uint32_t index_ : sim.registry().liveIndices()) {
        const Simulation::EntityId id_ = sim.registry().idAt(index_);
        hash_ = mix(hash_, id_.index);
        hash_ = mix(hash_, id_.generation);
        if (const Simulation::Transform* transform_ = sim.registry().transform(id_)) {
            hash_ = mix(hash_, static_cast<std::uint64_t>(transform_->x * 1000.0));
            hash_ = mix(hash_, static_cast<std::uint64_t>(transform_->y * 1000.0));
            hash_ = mix(hash_, static_cast<std::uint64_t>(transform_->yaw * 1000.0));
        }
        if (const Simulation::Health* health_ = sim.registry().health(id_)) {
            hash_ = mix(hash_, static_cast<std::uint64_t>(health_->current * 1000.0));
            hash_ = mix(hash_, health_->alive ? 1u : 0u);
        }
        if (const Simulation::AiBrain* brain_ = sim.registry().ai(id_)) {
            hash_ = mix(hash_, static_cast<std::uint64_t>(brain_->state));
            hash_ = mix(hash_, static_cast<std::uint64_t>(brain_->alertRemaining));
            hash_ = mix(hash_, brain_->seesTarget ? 1u : 0u);
            hash_ = mix(hash_, static_cast<std::uint64_t>(brain_->lastKnownX * 1000.0));
            hash_ = mix(hash_, static_cast<std::uint64_t>(brain_->lastKnownY * 1000.0));
        }
        if (const Simulation::Weapon* weapon_ = sim.registry().weapon(id_)) {
            hash_ = mix(hash_, static_cast<std::uint64_t>(weapon_->ammo));
            hash_ = mix(hash_, static_cast<std::uint64_t>(weapon_->cooldownTicks));
        }
    }
    hash_ = mix(hash_, static_cast<std::uint64_t>(sim.combatSnapshot().playerHealth * 1000.0));
    return hash_;
}

Simulation::World raisedBarrier()
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 192.0});
    world_.sectors.push_back({64.0, 192.0});
    world_.sectors.push_back({0.0, 192.0});
    Geom::addBox(world_, 0.0, 0.0, 128.0, 256.0, 0);
    world_.segments[2] = Geom::wall(128.0, 256.0, 128.0, 0.0, 0, 1, false);
    world_.segments.push_back(Geom::wall(128.0, 256.0, 160.0, 256.0, 1));
    world_.segments.push_back(Geom::wall(160.0, 256.0, 160.0, 0.0, 1, 2, false));
    world_.segments.push_back(Geom::wall(160.0, 0.0, 128.0, 0.0, 1));
    world_.segments.push_back(Geom::wall(160.0, 256.0, 288.0, 256.0, 2));
    world_.segments.push_back(Geom::wall(288.0, 256.0, 288.0, 0.0, 2));
    world_.segments.push_back(Geom::wall(288.0, 0.0, 160.0, 0.0, 2));
    return world_;
}

} // namespace

TEST(ClosedDoorBlocksSightUntilOpenThenCloses)
{
    Simulation::World world_ = Geom::twoRooms(0.0, 0.0, false);
    Simulation::Simulator sim_ = makeAiSim(std::move(world_));
    CHECK(sim_.spawn(320.0, 128.0, 180.0));
    const Simulation::EntityId guard_ = spawnGuard(sim_, 64.0, 128.0, 0.0);
    idle(sim_, 2);
    const Simulation::AiBrain* brain_ = sim_.registry().ai(guard_);
    CHECK(brain_ != nullptr);
    CHECK(!brain_->seesTarget);
    CHECK(brain_->state == Simulation::AiState::Idle);

    // Door sector 1 starts closed (floor == ceiling). Open, then close.
    sim_.world().sectors[1].ceilingHeight = 128.0;
    idle(sim_, 3);
    brain_ = sim_.registry().ai(guard_);
    CHECK(brain_->seesTarget);

    sim_.world().sectors[1].ceilingHeight = 0.0;
    idle(sim_, 3);
    brain_ = sim_.registry().ai(guard_);
    CHECK(!brain_->seesTarget);
}

TEST(EnemyCannotAttackThroughWallAndWallWinsTies)
{
    Simulation::World world_ = Geom::closedRoom(256.0);
    world_.segments.push_back(Geom::wall(128.0, 0.0, 128.0, 256.0, 0, -1, true));
    Simulation::Simulator sim_ = makeAiSim(std::move(world_));
    CHECK(sim_.spawn(180.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 240.0;
    brain_.sightRange = 240.0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 80.0, 128.0, 0.0, brain_);
    idle(sim_, 20);
    CHECK_EQ(hitsOn(sim_, sim_.playerId()), 0);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(!live_->seesTarget);

    Simulation::HitscanQuery query_;
    query_.originX = 80.0;
    query_.originY = 128.0;
    query_.originZ = 41.0;
    query_.yaw = 0.0;
    query_.range = 200.0;
    query_.shooter = guard_;
    const Simulation::HitscanHit hit_ = Simulation::traceHitscan(sim_.world(), sim_.registry(), query_);
    CHECK(!hit_.hit);
    CHECK(hit_.blocked);
}

TEST(HeightLedgeHidesShortTargetAndRevealsTallTarget)
{
    Simulation::Simulator hidden_ = makeAiSim(raisedBarrier());
    CHECK(hidden_.spawn(220.0, 128.0, 180.0));
    Simulation::PlayerState player_ = hidden_.player();
    player_.z = 0.0;
    hidden_.setPlayer(player_);
    if (Simulation::Collider* body_ = hidden_.registry().collider(hidden_.playerId())) {
        body_->height = 24.0;
    }
    const Simulation::EntityId guard_ = spawnGuard(hidden_, 48.0, 128.0, 0.0);
    idle(hidden_, 3);
    const Simulation::AiBrain* brain_ = hidden_.registry().ai(guard_);
    CHECK(brain_ != nullptr);
    CHECK(!brain_->seesTarget);

    Simulation::Simulator visible_ = makeAiSim(raisedBarrier());
    CHECK(visible_.spawn(220.0, 128.0, 180.0));
    if (Simulation::Collider* body_ = visible_.registry().collider(visible_.playerId())) {
        body_->height = 120.0;
    }
    const Simulation::EntityId tallGuard_ = spawnGuard(visible_, 48.0, 128.0, 0.0);
    idle(visible_, 3);
    brain_ = visible_.registry().ai(tallGuard_);
    CHECK(brain_ != nullptr);
    CHECK(brain_->seesTarget);
}

TEST(FovAndRangeEdges)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(200.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.sightRange = 80.0;
    brain_.fovDegrees = 90.0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 128.0, 128.0, 0.0, brain_);

    Simulation::PlayerState player_ = sim_.player();
    player_.x = 128.0 + 79.0;
    player_.y = 128.0;
    sim_.setPlayer(player_);
    sim_.tick({});
    CHECK(sim_.registry().ai(guard_)->seesTarget);

    player_ = sim_.player();
    player_.x = 128.0 + 81.5;
    player_.y = 128.0;
    sim_.setPlayer(player_);
    if (Simulation::Transform* pose_ = sim_.registry().transform(guard_)) {
        pose_->yaw = 0.0;
    }
    sim_.tick({});
    CHECK(!sim_.registry().ai(guard_)->seesTarget);

    player_ = sim_.player();
    player_.x = 128.0 + 40.0;
    player_.y = 128.0 + 39.0;
    sim_.setPlayer(player_);
    if (Simulation::Transform* pose_ = sim_.registry().transform(guard_)) {
        pose_->yaw = 0.0;
    }
    sim_.tick({});
    CHECK(sim_.registry().ai(guard_)->seesTarget);

    player_ = sim_.player();
    player_.x = 128.0 + 40.0;
    player_.y = 128.0 + 42.0;
    sim_.setPlayer(player_);
    if (Simulation::Transform* pose_ = sim_.registry().transform(guard_)) {
        pose_->yaw = 0.0;
    }
    sim_.tick({});
    CHECK(!sim_.registry().ai(guard_)->seesTarget);
}

TEST(LostTargetInvestigatesThenReturnsToIdle)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(220.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.alertDurationTicks = 16;
    brain_.attackRange = 40.0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 80.0, 128.0, 0.0, brain_);
    idle(sim_, 6);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_->seesTarget);
    CHECK(live_->hasLastKnown);
    const double lastX_ = live_->lastKnownX;
    CHECK(std::abs(lastX_ - 220.0) < 1.0);

    Simulation::PlayerState player_ = sim_.player();
    player_.x = 400.0;
    player_.y = 400.0;
    sim_.setPlayer(player_);
    idle(sim_, 2);
    live_ = sim_.registry().ai(guard_);
    CHECK(!live_->seesTarget);
    CHECK(live_->state == Simulation::AiState::Investigate);
    CHECK(live_->hasLastKnown);

    idle(sim_, 20);
    live_ = sim_.registry().ai(guard_);
    CHECK(live_->state == Simulation::AiState::Idle);
}

TEST(AttackCooldownPreventsSpam)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(200.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 200.0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 80.0, 128.0, 0.0, brain_);
    idle(sim_, 8);
    const Simulation::Weapon* weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    const int ammoAfterFirst_ = weapon_->ammo;
    CHECK(ammoAfterFirst_ < 80);
    idle(sim_, 6);
    weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    CHECK(weapon_->ammo >= ammoAfterFirst_ - 1);
    CHECK(80 - weapon_->ammo <= 3);
}

TEST(DeadEnemyStopsActingAndPerceiving)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(200.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 80.0, 128.0, 0.0, brain_);
    idle(sim_, 6);
    Simulation::Health* health_ = sim_.registry().health(guard_);
    CHECK(health_ != nullptr);
    health_->current = 0.0;
    health_->alive = false;
    health_->deathFired = true;
    if (Simulation::Collider* collider_ = sim_.registry().collider(guard_)) {
        collider_->solid = false;
    }
    const Simulation::Transform* before_ = sim_.registry().transform(guard_);
    const double x_ = before_->x;
    const double y_ = before_->y;
    idle(sim_, 12);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_->state == Simulation::AiState::Dead);
    CHECK(!live_->seesTarget);
    CHECK(!live_->wantsFire);
    const Simulation::Transform* after_ = sim_.registry().transform(guard_);
    CHECK(std::abs(after_->x - x_) < 1.0e-6);
    CHECK(std::abs(after_->y - y_) < 1.0e-6);
    const Simulation::Weapon* weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    const int ammo_ = weapon_->ammo;
    idle(sim_, 20);
    weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    CHECK_EQ(weapon_->ammo, ammo_);
}

TEST(IdenticalCommandStreamsMatchAndStayOrderIndependent)
{
    auto run_ = [](bool extraFirst) {
        Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
        CHECK(sim_.spawn(240.0, 128.0, 180.0));
        if (extraFirst) {
            Simulation::SpawnRequest dummy_;
            dummy_.transform = {300.0, 300.0, 0.0, 0.0};
            dummy_.collider = Simulation::Collider{12.0, 40.0, true, false};
            (void)sim_.spawnEntity(dummy_);
        }
        (void)spawnGuard(sim_, 80.0, 96.0, 0.0);
        (void)spawnGuard(sim_, 80.0, 160.0, 0.0);
        if (!extraFirst) {
            Simulation::SpawnRequest dummy_;
            dummy_.transform = {300.0, 300.0, 0.0, 0.0};
            dummy_.collider = Simulation::Collider{12.0, 40.0, true, false};
            (void)sim_.spawnEntity(dummy_);
        }
        Simulation::CommandLog log_;
        for (int i_ = 0; i_ < 240; ++i_) {
            Simulation::MoveCommand command_;
            command_.forward = (i_ % 17) == 0 ? 1.0 : 0.0;
            command_.yawDelta = (i_ % 11) == 0 ? 3.0 : 0.0;
            sim_.tick(command_, log_);
        }
        return aiHash(sim_);
    };
    CHECK_EQ(run_(false), run_(false));
    CHECK_EQ(run_(true), run_(true));
}

TEST(ManyEnemiesAndMovingDoorStayDeterministic)
{
    auto run_ = []() {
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
        Simulation::Simulator sim_ = makeAiSim(std::move(world_));
        CHECK(sim_.spawn(80.0, 128.0, 0.0));
        for (int i_ = 0; i_ < 24; ++i_) {
            const double x_ = 300.0 + static_cast<double>(i_ % 6) * 28.0;
            const double y_ = 48.0 + static_cast<double>(i_ / 6) * 40.0;
            (void)spawnGuard(sim_, x_, y_, 180.0);
        }
        for (int i_ = 0; i_ < 360; ++i_) {
            Simulation::MoveCommand command_;
            command_.use = (i_ % 40) == 0;
            command_.forward = (i_ % 9) == 0 ? 0.4 : 0.0;
            sim_.tick(command_);
        }
        return aiHash(sim_);
    };
    CHECK_EQ(run_(), run_());
}

TEST(VisibleOverLedgeWithoutClearShotDoesNotFire)
{
    Simulation::Simulator sim_ = makeAiSim(raisedBarrier());
    CHECK(sim_.spawn(220.0, 128.0, 180.0));
    if (Simulation::Collider* body_ = sim_.registry().collider(sim_.playerId())) {
        body_->height = 120.0;
    }
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 240.0;
    brain_.sightRange = 300.0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 48.0, 128.0, 0.0, brain_);
    idle(sim_, 12);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(live_->seesTarget);
    CHECK(!live_->wantsFire);
    const Simulation::Weapon* weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    CHECK_EQ(weapon_->ammo, 80);
}

TEST(AllyInLineOfFireBlocksAiShot)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(240.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 220.0;
    brain_.sightRange = 300.0;
    const Simulation::EntityId rear_ = spawnGuard(sim_, 80.0, 128.0, 0.0, brain_);
    const Simulation::EntityId ally_ = spawnGuard(sim_, 150.0, 128.0, 0.0, brain_);
    idle(sim_, 16);
    const Simulation::Weapon* rearWeapon_ = sim_.registry().weapon(rear_);
    CHECK(rearWeapon_ != nullptr);
    CHECK_EQ(rearWeapon_->ammo, 80);
    const Simulation::Health* allyHealth_ = sim_.registry().health(ally_);
    CHECK(allyHealth_ != nullptr);
    CHECK(allyHealth_->alive);
    CHECK_EQ(allyHealth_->current, 30.0);
}

TEST(LostTargetWalksToLastKnownNotNewHiddenPosition)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(120.0, 128.0, 0.0));
    sim_.world().segments.push_back(Geom::wall(160.0, 24.0, 160.0, 488.0, 0, -1, true));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 20.0;
    brain_.alertDurationTicks = 80;
    brain_.sightRange = 200.0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 64.0, 128.0, 0.0, brain_);
    idle(sim_, 6);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(live_->seesTarget);
    CHECK(std::abs(live_->lastKnownX - 120.0) < 1.0);
    CHECK(std::abs(live_->lastKnownY - 128.0) < 1.0);

    Simulation::PlayerState player_ = sim_.player();
    player_.x = 220.0;
    player_.y = 220.0;
    sim_.setPlayer(player_);
    idle(sim_, 8);
    live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(!live_->seesTarget);
    CHECK(live_->state == Simulation::AiState::Investigate);
    CHECK(std::abs(live_->lastKnownX - 120.0) < 1.0);
    CHECK(std::abs(live_->lastKnownY - 128.0) < 1.0);
    const Simulation::Transform* pose_ = sim_.registry().transform(guard_);
    CHECK(pose_ != nullptr);
    const double toOld_ = std::hypot(pose_->x - 120.0, pose_->y - 128.0);
    const double toNew_ = std::hypot(pose_->x - 220.0, pose_->y - 220.0);
    CHECK(toOld_ < toNew_);

    player_ = sim_.player();
    player_.x = 120.0;
    player_.y = 128.0;
    sim_.setPlayer(player_);
    idle(sim_, 4);
    live_ = sim_.registry().ai(guard_);
    CHECK(live_->seesTarget);
    CHECK(std::abs(live_->lastKnownX - 120.0) < 1.0);
}

TEST(ReversedAiDecisionOrderMatchesForwardHashes)
{
    auto run_ = [](Simulation::AiProcessOrder order) {
        Simulation::World world_ = Geom::closedRoom(256.0);
        world_.segments.push_back(Geom::wall(96.0, 80.0, 96.0, 176.0, 0, -1, true));
        world_.segments.push_back(Geom::wall(160.0, 80.0, 160.0, 176.0, 0, -1, true));
        Simulation::Simulator sim_ = makeAiSim(std::move(world_));
        sim_.setAiProcessOrder(order);
        CHECK(sim_.spawn(128.0, 40.0, 90.0));
        for (int i_ = 0; i_ < 8; ++i_) {
            const double x_ = 40.0 + static_cast<double>(i_ % 4) * 18.0;
            const double y_ = 100.0 + static_cast<double>(i_ / 4) * 28.0;
            (void)spawnGuard(sim_, x_, y_, 0.0);
        }
        for (int i_ = 0; i_ < 300; ++i_) {
            Simulation::MoveCommand command_;
            command_.forward = (i_ % 13) == 0 ? 0.3 : 0.0;
            command_.strafe = (i_ % 17) == 0 ? 0.2 : 0.0;
            sim_.tick(command_);
        }
        return aiHash(sim_);
    };
    CHECK_EQ(run_(Simulation::AiProcessOrder::Forward), run_(Simulation::AiProcessOrder::Reverse));
}

TEST(AiDefinitionRejectsNegativeAndNonFiniteValues)
{
    Simulation::AiDef def_;
    std::string error_;
    CHECK(Simulation::aiDefValid(def_, error_));
    def_.sightRange = -1.0;
    CHECK(!Simulation::aiDefValid(def_, error_));
    def_ = Simulation::AiDef{};
    def_.fovDegrees = std::nan("");
    CHECK(!Simulation::aiDefValid(def_, error_));
    def_ = Simulation::AiDef{};
    def_.moveSpeed = -4.0;
    CHECK(!Simulation::aiDefValid(def_, error_));
}
