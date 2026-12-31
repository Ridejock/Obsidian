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

// Test-only hooks. Not part of the public Simulation headers.
namespace Simulation {
[[nodiscard]] std::uint64_t aiWorldViewCaptureCount();
void resetAiWorldViewCaptureCount();
} // namespace Simulation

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

Simulation::World thinDoorWorld()
{
    Simulation::World world_;
    world_.sectors.push_back({0.0, 128.0, 0});
    world_.sectors.push_back({0.0, 0.0, 1});
    world_.sectors.push_back({0.0, 128.0, 0});
    Geom::addBox(world_, 0.0, 0.0, 240.0, 256.0, 0);
    world_.segments[2] = Geom::wall(240.0, 256.0, 240.0, 0.0, 0, 1, false);
    world_.segments.push_back(Geom::wall(240.0, 256.0, 272.0, 256.0, 1));
    world_.segments.push_back(Geom::wall(272.0, 256.0, 272.0, 0.0, 1, 2, false));
    world_.segments.push_back(Geom::wall(272.0, 0.0, 240.0, 0.0, 1));
    world_.segments.push_back(Geom::wall(272.0, 256.0, 512.0, 256.0, 2));
    world_.segments.push_back(Geom::wall(512.0, 256.0, 512.0, 0.0, 2));
    world_.segments.push_back(Geom::wall(512.0, 0.0, 272.0, 0.0, 2));
    Simulation::Trigger trigger_;
    trigger_.segment = 5;
    trigger_.kind = Simulation::TriggerKind::Use;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::DoorOpenWaitClose;
    trigger_.action.tag = 1;
    trigger_.action.speed = 70.0;
    trigger_.action.waitSeconds = 0.25;
    trigger_.action.manual = true;
    world_.triggers.push_back(trigger_);
    return world_;
}

} // namespace

TEST(ClosedDoorBlocksSightUntilOpenThenCloses)
{
    Simulation::Simulator sim_ = makeAiSim(thinDoorWorld());
    CHECK(sim_.spawn(320.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.moveSpeed = 0.0;
    Simulation::SpawnRequest guardSpawn_;
    guardSpawn_.transform = {64.0, 128.0, 0.0, 0.0};
    guardSpawn_.collider = Simulation::Collider{16.0, 56.0, true, false};
    guardSpawn_.motion = Simulation::Motion{};
    guardSpawn_.motion->gravity = true;
    Simulation::Health hp_;
    hp_.maximum = 30.0;
    hp_.current = 30.0;
    guardSpawn_.health = hp_;
    guardSpawn_.ai = brain_;
    const Simulation::EntityId guard_ = sim_.spawnEntity(guardSpawn_);
    idle(sim_, 2);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    const Simulation::Health* playerHealth_ = sim_.registry().health(sim_.playerId());
    CHECK(live_ != nullptr);
    CHECK(playerHealth_ != nullptr);
    CHECK(playerHealth_->alive);
    CHECK(!live_->seesTarget);

    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    bool sawOpenSight_ = false;
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick({});
        live_ = sim_.registry().ai(guard_);
        playerHealth_ = sim_.registry().health(sim_.playerId());
        CHECK(playerHealth_ != nullptr && playerHealth_->alive);
        if (live_ != nullptr && live_->seesTarget && sim_.world().sectors[1].ceilingHeight > 50.0) {
            sawOpenSight_ = true;
            break;
        }
    }
    CHECK(sawOpenSight_);

    bool lostSight_ = false;
    for (int i_ = 0; i_ < 500; ++i_) {
        sim_.tick({});
        live_ = sim_.registry().ai(guard_);
        playerHealth_ = sim_.registry().health(sim_.playerId());
        CHECK(playerHealth_ != nullptr && playerHealth_->alive);
        CHECK(sim_.player().x > 272.0);
        if (live_ != nullptr && !live_->seesTarget && sim_.world().sectors[1].ceilingHeight < 8.0) {
            lostSight_ = true;
            break;
        }
    }
    CHECK(lostSight_);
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
    const Simulation::HitscanHit hit_ =
        Simulation::traceHitscan(sim_.world(), sim_.registry(), query_);
    CHECK(!hit_.hit);
    CHECK(hit_.blocked);
    const Simulation::Weapon* weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    CHECK_EQ(weapon_->ammo, 80);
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
    std::vector<int> fireTicks_;
    int lastAmmo_ = 80;
    for (int tick_ = 0; tick_ < 50; ++tick_) {
        sim_.tick({});
        const Simulation::Weapon* weapon_ = sim_.registry().weapon(guard_);
        CHECK(weapon_ != nullptr);
        if (weapon_->ammo < lastAmmo_) {
            fireTicks_.push_back(tick_);
            lastAmmo_ = weapon_->ammo;
        }
    }
    CHECK(fireTicks_.size() >= 3u);
    for (std::size_t i_ = 1; i_ < fireTicks_.size(); ++i_) {
        CHECK_EQ(fireTicks_[i_] - fireTicks_[i_ - 1], 12);
    }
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
    Simulation::Simulator sim_ = makeAiSim(thinDoorWorld());
    CHECK(sim_.spawn(320.0, 128.0, 180.0));
    Simulation::MoveCommand open_;
    open_.use = true;
    sim_.tick(open_);
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick({});
        if (sim_.world().sectors[1].ceilingHeight > 50.0) {
            break;
        }
    }
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 20.0;
    brain_.alertDurationTicks = 80;
    brain_.sightRange = 400.0;
    brain_.moveSpeed = 0.0;
    Simulation::SpawnRequest guardSpawn_;
    guardSpawn_.transform = {64.0, 128.0, 0.0, 0.0};
    guardSpawn_.collider = Simulation::Collider{16.0, 56.0, true, false};
    guardSpawn_.motion = Simulation::Motion{};
    guardSpawn_.motion->gravity = true;
    guardSpawn_.ai = brain_;
    const Simulation::EntityId guard_ = sim_.spawnEntity(guardSpawn_);
    idle(sim_, 6);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(live_->seesTarget);
    CHECK(std::abs(live_->lastKnownX - 320.0) < 1.0);
    CHECK(std::abs(live_->lastKnownY - 128.0) < 1.0);

    bool hidden_ = false;
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick({});
        live_ = sim_.registry().ai(guard_);
        if (live_ != nullptr && !live_->seesTarget && sim_.world().sectors[1].ceilingHeight < 8.0) {
            hidden_ = true;
            break;
        }
    }
    CHECK(hidden_);
    Simulation::PlayerState player_ = sim_.player();
    player_.x = 400.0;
    player_.y = 200.0;
    sim_.setPlayer(player_);
    idle(sim_, 2);
    live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(!live_->seesTarget);
    CHECK(live_->state == Simulation::AiState::Investigate);
    CHECK(std::abs(live_->lastKnownX - 320.0) < 1.0);
    CHECK(std::abs(live_->lastKnownY - 128.0) < 1.0);
    if (Simulation::AiBrain* mutableBrain_ = sim_.registry().ai(guard_)) {
        mutableBrain_->moveSpeed = 80.0;
    }
    idle(sim_, 40);
    const Simulation::Transform* pose_ = sim_.registry().transform(guard_);
    CHECK(pose_ != nullptr);
    const double toOld_ = std::hypot(pose_->x - 320.0, pose_->y - 128.0);
    const double toNew_ = std::hypot(pose_->x - 400.0, pose_->y - 200.0);
    CHECK(toOld_ < toNew_);

    // Reopen the door and put the player back in the east room at the new
    // hidden position. Memory must update only after sight returns.
    player_ = sim_.player();
    player_.x = 320.0;
    player_.y = 128.0;
    player_.yaw = 180.0;
    sim_.setPlayer(player_);
    sim_.tick(open_);
    bool reopened_ = false;
    for (int i_ = 0; i_ < 400; ++i_) {
        sim_.tick({});
        if (sim_.world().sectors[1].ceilingHeight > 50.0) {
            reopened_ = true;
            break;
        }
    }
    CHECK(reopened_);
    player_ = sim_.player();
    player_.x = 400.0;
    player_.y = 200.0;
    player_.yaw = 180.0;
    sim_.setPlayer(player_);
    bool reacquired_ = false;
    for (int i_ = 0; i_ < 20; ++i_) {
        sim_.tick({});
        live_ = sim_.registry().ai(guard_);
        if (live_ != nullptr && live_->seesTarget) {
            reacquired_ = true;
            break;
        }
    }
    CHECK(reacquired_);
    live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(live_->seesTarget);
    CHECK(std::abs(live_->lastKnownX - 400.0) < 1.0);
    CHECK(std::abs(live_->lastKnownY - 200.0) < 1.0);
}

TEST(ReversedAiDecisionOrderMatchesForwardHashes)
{
    auto run_ = [](Simulation::AiProcessOrder order, std::uint32_t seed) {
        Simulation::World world_ = Geom::closedRoom(256.0);
        world_.segments.push_back(Geom::wall(96.0, 80.0, 96.0, 176.0, 0, -1, true));
        world_.segments.push_back(Geom::wall(160.0, 80.0, 160.0, 176.0, 0, -1, true));
        Simulation::Simulator sim_ = makeAiSim(std::move(world_));
        sim_.setAiProcessOrder(order);
        sim_.setAiShuffleSeed(seed);
        CHECK(sim_.spawn(128.0, 40.0, 90.0));
        std::vector<Simulation::EntityId> guards_;
        std::vector<Simulation::Transform> start_;
        for (int i_ = 0; i_ < 8; ++i_) {
            const double x_ = 40.0 + static_cast<double>(i_ % 4) * 18.0;
            const double y_ = 100.0 + static_cast<double>(i_ / 4) * 28.0;
            const Simulation::EntityId id_ = spawnGuard(sim_, x_, y_, 0.0);
            guards_.push_back(id_);
            start_.push_back(*sim_.registry().transform(id_));
        }
        for (int i_ = 0; i_ < 300; ++i_) {
            Simulation::MoveCommand command_;
            command_.forward = (i_ % 13) == 0 ? 0.3 : 0.0;
            command_.strafe = (i_ % 17) == 0 ? 0.2 : 0.0;
            sim_.tick(command_);
        }
        int moved_ = 0;
        for (std::size_t i_ = 0; i_ < guards_.size(); ++i_) {
            const Simulation::Transform* pose_ = sim_.registry().transform(guards_[i_]);
            if (pose_ != nullptr &&
                std::hypot(pose_->x - start_[i_].x, pose_->y - start_[i_].y) > 4.0) {
                ++moved_;
            }
        }
        CHECK(moved_ >= 6);
        return aiHash(sim_);
    };
    const std::uint64_t forward_ = run_(Simulation::AiProcessOrder::Forward, 1);
    CHECK_EQ(forward_, run_(Simulation::AiProcessOrder::Reverse, 1));
    CHECK_EQ(forward_, run_(Simulation::AiProcessOrder::Shuffle, 3));
    CHECK_EQ(forward_, run_(Simulation::AiProcessOrder::Shuffle, 11));
    CHECK_EQ(forward_, run_(Simulation::AiProcessOrder::Shuffle, 29));
}

TEST(EveryChasingEnemyMovesIncludingGravity)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(300.0, 256.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 20.0;
    std::vector<Simulation::EntityId> guards_;
    std::vector<Simulation::Transform> start_;
    for (int i_ = 0; i_ < 3; ++i_) {
        const Simulation::EntityId id_ =
            spawnGuard(sim_, 80.0, 180.0 + static_cast<double>(i_) * 40.0, 0.0, brain_);
        guards_.push_back(id_);
        start_.push_back(*sim_.registry().transform(id_));
        if (Simulation::Transform* pose_ = sim_.registry().transform(id_)) {
            pose_->z = 24.0;
        }
        if (Simulation::Motion* motion_ = sim_.registry().motion(id_)) {
            motion_->grounded = false;
            motion_->gravity = true;
        }
    }
    idle(sim_, 120);
    for (std::size_t i_ = 0; i_ < guards_.size(); ++i_) {
        const Simulation::Transform* pose_ = sim_.registry().transform(guards_[i_]);
        CHECK(pose_ != nullptr);
        const double moved_ = std::hypot(pose_->x - start_[i_].x, pose_->y - start_[i_].y);
        CHECK(moved_ > 8.0);
        CHECK(pose_->z < 1.0);
    }
}

TEST(OverlapSeparationDoesNotPushThroughWalls)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.moveSpeed = 0.0;
    brain_.sightRange = 1.0;
    const Simulation::EntityId a_ = spawnGuard(sim_, 470.0, 256.0, 0.0, brain_);
    const Simulation::EntityId b_ = spawnGuard(sim_, 490.0, 256.0, 0.0, brain_);
    for (int i_ = 0; i_ < 8; ++i_) {
        sim_.tick({});
        const Simulation::Transform* ta_ = sim_.registry().transform(a_);
        const Simulation::Transform* tb_ = sim_.registry().transform(b_);
        CHECK(ta_ != nullptr && tb_ != nullptr);
        CHECK(ta_->x + 16.0 <= 512.0 + 1.0e-3);
        CHECK(tb_->x + 16.0 <= 512.0 + 1.0e-3);
        CHECK(ta_->x - 16.0 >= -1.0e-3);
        CHECK(tb_->x - 16.0 >= -1.0e-3);
    }
}

TEST(NearWallGroupMoversStayInsideRoom)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(490.0, 256.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 8.0;
    brain_.sightRange = 300.0;
    const Simulation::EntityId a_ = spawnGuard(sim_, 400.0, 200.0, 0.0, brain_);
    const Simulation::EntityId b_ = spawnGuard(sim_, 400.0, 256.0, 0.0, brain_);
    const Simulation::EntityId c_ = spawnGuard(sim_, 400.0, 312.0, 0.0, brain_);
    const double startXa_ = sim_.registry().transform(a_)->x;
    const double startXb_ = sim_.registry().transform(b_)->x;
    const double startXc_ = sim_.registry().transform(c_)->x;
    bool sawChase_ = false;
    for (int i_ = 0; i_ < 120; ++i_) {
        sim_.tick({});
        const Simulation::Health* playerHealth_ = sim_.registry().health(sim_.playerId());
        CHECK(playerHealth_ != nullptr && playerHealth_->alive);
        for (Simulation::EntityId id_ : {a_, b_, c_}) {
            const Simulation::Transform* pose_ = sim_.registry().transform(id_);
            const Simulation::AiBrain* live_ = sim_.registry().ai(id_);
            CHECK(pose_ != nullptr);
            CHECK(live_ != nullptr);
            CHECK(pose_->x + 16.0 <= 512.0 + 1.0e-3);
            CHECK(pose_->x - 16.0 >= -1.0e-3);
            CHECK(pose_->y + 16.0 <= 512.0 + 1.0e-3);
            CHECK(pose_->y - 16.0 >= -1.0e-3);
            if (live_->seesTarget && (live_->state == Simulation::AiState::Chase ||
                                      live_->state == Simulation::AiState::Attack)) {
                sawChase_ = true;
            }
        }
    }
    CHECK(sawChase_);
    CHECK(sim_.registry().transform(a_)->x > startXa_ + 8.0);
    CHECK(sim_.registry().transform(b_)->x > startXb_ + 8.0);
    CHECK(sim_.registry().transform(c_)->x > startXc_ + 8.0);
}

TEST(BodyEnteringLineCancelsAiShotWithoutAmmo)
{
    Simulation::Simulator sim_;
    Simulation::SimulationConfig config_ = sim_.config();
    config_.playerMaxHealth = 10000.0;
    sim_.setConfig(config_);
    sim_.setWorld(Geom::closedRoom(512.0));
    Simulation::DamageTypeTable types_;
    std::string error_;
    (void)types_.add("bullet", error_);
    sim_.setDamageTypes(std::move(types_));
    Simulation::WeaponTable weapons_;
    (void)weapons_.add(rifle(), error_);
    sim_.setWeapons(std::move(weapons_));
    CHECK(sim_.spawn(240.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.reactionDelayTicks = 0;
    brain_.attackRange = 220.0;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 80.0, 128.0, 0.0, brain_);
    idle(sim_, 10);
    const Simulation::Weapon* weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    CHECK(weapon_->ammo < 80);
    CHECK(weapon_->ammo > 0);
    const Simulation::Health* playerHealth_ = sim_.registry().health(sim_.playerId());
    CHECK(playerHealth_ != nullptr);
    CHECK(playerHealth_->alive);

    // Stop one tick before the next shot. Waiting until cooldown is already 0
    // lets the guard fire on that same tick and drain ammo, which hid a
    // disabled cancel check.
    while (sim_.registry().weapon(guard_)->cooldownTicks > 1) {
        sim_.tick({});
        playerHealth_ = sim_.registry().health(sim_.playerId());
        CHECK(playerHealth_ != nullptr && playerHealth_->alive);
    }
    CHECK_EQ(sim_.registry().weapon(guard_)->cooldownTicks, 1);
    Simulation::SpawnRequest blocker_;
    blocker_.transform = {160.0, 168.0, 0.0, 0.0};
    blocker_.collider = Simulation::Collider{16.0, 56.0, true, false};
    blocker_.motion = Simulation::Motion{};
    blocker_.motion->velocityY = -4800.0;
    Simulation::Health hp_;
    hp_.maximum = 30.0;
    hp_.current = 30.0;
    blocker_.health = hp_;
    const Simulation::EntityId ally_ = sim_.spawnEntity(blocker_);
    const int ammoBefore_ = sim_.registry().weapon(guard_)->ammo;
    CHECK(ammoBefore_ > 0);
    sim_.tick({});
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(live_->wantsFire);
    playerHealth_ = sim_.registry().health(sim_.playerId());
    CHECK(playerHealth_ != nullptr && playerHealth_->alive);
    weapon_ = sim_.registry().weapon(guard_);
    CHECK(weapon_ != nullptr);
    CHECK_EQ(weapon_->ammo, ammoBefore_);
    CHECK_EQ(weapon_->cooldownTicks, 0);
    const Simulation::Health* allyHealth_ = sim_.registry().health(ally_);
    CHECK(allyHealth_ != nullptr);
    CHECK_EQ(allyHealth_->current, 30.0);
    const Simulation::Transform* allyPose_ = sim_.registry().transform(ally_);
    CHECK(allyPose_ != nullptr);
    CHECK(std::abs(allyPose_->y - 128.0) < 20.0);
}

TEST(SlopedSightRayHitsCylinderVolume)
{
    Simulation::World world_ = Geom::closedRoom(512.0);
    Simulation::EntityRegistry registry_;
    Simulation::SpawnRequest body_;
    body_.transform = {200.0, 200.0, 0.0, 0.0};
    body_.collider = Simulation::Collider{40.0, 40.0, true, false};
    const Simulation::EntityId id_ = registry_.create(body_);
    Simulation::SightQuery query_;
    query_.originX = 100.0;
    query_.originY = 200.0;
    query_.originZ = 100.0;
    query_.targetX = 300.0;
    query_.targetY = 200.0;
    query_.targetZ = 0.0;
    query_.range = 250.0;
    query_.ignore = {};
    CHECK(!Simulation::traceSight(world_, registry_, query_));
    (void)id_;
}

TEST(DeadCorpseKeepsGravityAndSettles)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(200.0, 128.0, 180.0));
    const Simulation::EntityId guard_ = spawnGuard(sim_, 80.0, 128.0, 0.0);
    if (Simulation::Transform* pose_ = sim_.registry().transform(guard_)) {
        pose_->z = 40.0;
    }
    if (Simulation::Motion* motion_ = sim_.registry().motion(guard_)) {
        motion_->grounded = false;
        motion_->gravity = true;
    }
    Simulation::Health* health_ = sim_.registry().health(guard_);
    CHECK(health_ != nullptr);
    health_->alive = false;
    health_->current = 0.0;
    idle(sim_, 60);
    const Simulation::Transform* pose_ = sim_.registry().transform(guard_);
    CHECK(pose_ != nullptr);
    CHECK(pose_->z < 1.0);
}

TEST(DeadScriptedEnemyStopsPatrolling)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(300.0, 300.0, 0.0));
    Simulation::SpawnRequest request_;
    request_.transform = {80.0, 80.0, 0.0, 0.0};
    request_.collider = Simulation::Collider{12.0, 40.0, true, false};
    request_.motion = Simulation::Motion{};
    request_.motion->gravity = true;
    Simulation::Health hp_;
    hp_.maximum = 10.0;
    hp_.current = 10.0;
    request_.health = hp_;
    Simulation::Script script_;
    script_.kind = Simulation::ScriptKind::Patrol;
    script_.speed = 80.0;
    script_.points = {{80.0, 80.0}, {180.0, 80.0}};
    request_.script = script_;
    const Simulation::EntityId id_ = sim_.spawnEntity(request_);
    idle(sim_, 20);
    const Simulation::Transform* moving_ = sim_.registry().transform(id_);
    CHECK(moving_ != nullptr);
    CHECK(moving_->x > 82.0);
    Simulation::Health* health_ = sim_.registry().health(id_);
    CHECK(health_ != nullptr);
    health_->alive = false;
    health_->current = 0.0;
    const double x_ = sim_.registry().transform(id_)->x;
    const double y_ = sim_.registry().transform(id_)->y;
    idle(sim_, 40);
    const Simulation::Transform* pose_ = sim_.registry().transform(id_);
    CHECK(pose_ != nullptr);
    CHECK(std::abs(pose_->x - x_) < 1.0e-6);
    CHECK(std::abs(pose_->y - y_) < 1.0e-6);
}

TEST(AiCaptureSkippedWithoutLiveAi)
{
    Simulation::resetAiWorldViewCaptureCount();
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(256.0));
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    idle(sim_, 8);
    CHECK_EQ(Simulation::aiWorldViewCaptureCount(), 0u);
    CHECK(sim_.aiSnapshot().version > 0u);
    (void)spawnGuard(sim_, 120.0, 120.0, 0.0);
    idle(sim_, 2);
    CHECK_EQ(Simulation::aiWorldViewCaptureCount(), 2u);
    CHECK(sim_.aiSnapshot().version > 0u);
}

TEST(VerticalSeparationDoesNotPushStackedBodies)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(64.0, 64.0, 0.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.moveSpeed = 0.0;
    brain_.sightRange = 1.0;
    const Simulation::EntityId low_ = spawnGuard(sim_, 200.0, 200.0, 0.0, brain_);
    const Simulation::EntityId high_ = spawnGuard(sim_, 208.0, 200.0, 0.0, brain_);
    if (Simulation::Transform* pose_ = sim_.registry().transform(high_)) {
        pose_->z = 80.0;
    }
    if (Simulation::Collider* body_ = sim_.registry().collider(high_)) {
        body_->height = 20.0;
    }
    if (Simulation::Motion* motion_ = sim_.registry().motion(high_)) {
        motion_->gravity = false;
        motion_->grounded = false;
    }
    idle(sim_, 6);
    const Simulation::Transform* lowPose_ = sim_.registry().transform(low_);
    const Simulation::Transform* highPose_ = sim_.registry().transform(high_);
    CHECK(lowPose_ != nullptr && highPose_ != nullptr);
    CHECK(std::abs(lowPose_->x - 200.0) < 1.0e-6);
    CHECK(std::abs(highPose_->x - 208.0) < 1.0e-6);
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

Simulation::WeaponDefinition bolt()
{
    Simulation::WeaponDefinition weapon_;
    weapon_.id = "enemy_bolt";
    weapon_.kind = Simulation::WeaponKind::Projectile;
    weapon_.damage = 8.0;
    weapon_.range = 512.0;
    weapon_.cooldownTicks = 12;
    weapon_.ammoPerShot = 1;
    weapon_.startingAmmo = 80;
    weapon_.damageType = "bullet";
    weapon_.fireTicks = 2;
    weapon_.projectile.speed = 960.0;
    weapon_.projectile.radius = 8.0;
    weapon_.projectile.height = 10.0;
    weapon_.projectile.lifetimeTicks = 120;
    weapon_.projectile.sprite = "PROJ";
    return weapon_;
}

TEST(AiProjectileClearShotAccountsForRadius)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom(512.0));
    Simulation::DamageTypeTable types_;
    std::string error_;
    (void)types_.add("bullet", error_);
    sim_.setDamageTypes(std::move(types_));
    Simulation::WeaponTable weapons_;
    (void)weapons_.add(bolt(), error_);
    sim_.setWeapons(std::move(weapons_));
    CHECK(sim_.spawn(220.0, 128.0, 180.0));

    Simulation::SpawnRequest guard_;
    guard_.transform = {80.0, 128.0, 0.0, 0.0};
    guard_.collider = Simulation::Collider{16.0, 56.0, true, false};
    guard_.motion = Simulation::Motion{};
    Simulation::Health hp_;
    hp_.maximum = 30.0;
    hp_.current = 30.0;
    guard_.health = hp_;
    guard_.weapon = Simulation::Weapon{};
    guard_.weapon->definition = *sim_.weapons().findId("enemy_bolt");
    guard_.ai = guardBrain();
    guard_.ai->reactionDelayTicks = 1;
    guard_.ai->attackRange = 220.0;
    (void)sim_.spawnEntity(guard_);

    Simulation::SpawnRequest obstacle_;
    obstacle_.transform = {140.0, 140.0, 0.0, 0.0};
    obstacle_.collider = Simulation::Collider{8.0, 56.0, true, false};
    (void)sim_.spawnEntity(obstacle_);

    const double healthBefore_ = sim_.registry().health(sim_.playerId())->current;
    idle(sim_, 40);
    CHECK_EQ(sim_.registry().health(sim_.playerId())->current, healthBefore_);
    bool fired_ = false;
    for (const Simulation::CombatEvent& event_ : sim_.combatSnapshot().recentEvents) {
        if (event_.kind == Simulation::CombatEventKind::Fired) {
            fired_ = true;
        }
    }
    CHECK(!fired_);
}

TEST(AiAndMoverTimersAdvanceExactlyOncePerTick)
{
    Simulation::Simulator sim_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(sim_.spawn(220.0, 128.0, 180.0));
    Simulation::AiBrain brain_ = guardBrain();
    brain_.moveSpeed = 0.0;
    brain_.reactionDelayTicks = 20;
    brain_.alertDurationTicks = 30;
    const Simulation::EntityId guard_ = spawnGuard(sim_, 80.0, 128.0, 0.0, brain_);
    idle(sim_, 2);
    const Simulation::AiBrain* live_ = sim_.registry().ai(guard_);
    CHECK(live_ != nullptr);
    CHECK(live_->seesTarget);
    CHECK(live_->state == Simulation::AiState::Alert);
    const int reaction0_ = live_->reactionRemaining;
    CHECK(reaction0_ > 0);
    idle(sim_, 3);
    live_ = sim_.registry().ai(guard_);
    CHECK_EQ(live_->reactionRemaining, reaction0_ - 3);

    Simulation::AiBrain hunt_ = guardBrain();
    hunt_.moveSpeed = 0.0;
    hunt_.alertDurationTicks = 40;
    hunt_.reactionDelayTicks = 1;
    Simulation::Simulator open_ = makeAiSim(Geom::closedRoom(512.0));
    CHECK(open_.spawn(200.0, 128.0, 180.0));
    const Simulation::EntityId watcher_ = spawnGuard(open_, 80.0, 128.0, 0.0, hunt_);
    idle(open_, 4);
    CHECK(open_.registry().ai(watcher_)->seesTarget);
    Simulation::PlayerState pose_ = open_.player();
    pose_.x = 40.0;
    pose_.yaw = 180.0;
    open_.setPlayer(pose_);
    open_.tick({});
    const int alert0_ = open_.registry().ai(watcher_)->alertRemaining;
    CHECK(alert0_ > 0);
    idle(open_, 5);
    CHECK_EQ(open_.registry().ai(watcher_)->alertRemaining, alert0_ - 5);
}

TEST(DoorAndLiftWaitTimersAdvanceExactlyOncePerTick)
{
    Simulation::World door_ = Geom::twoRooms(0.0, 0.0, false);
    door_.sectors[1].tag = 1;
    Simulation::Trigger trigger_;
    trigger_.segment = 2;
    trigger_.kind = Simulation::TriggerKind::Use;
    trigger_.repeat = Simulation::RepeatMode::Repeatable;
    trigger_.action.kind = Simulation::ActionKind::DoorOpenWaitClose;
    trigger_.action.tag = 1;
    trigger_.action.speed = 400.0;
    trigger_.action.waitSeconds = 1.0;
    trigger_.action.manual = true;
    door_.triggers.push_back(trigger_);
    Simulation::Simulator sim_;
    sim_.setWorld(std::move(door_));
    CHECK(sim_.spawn(200.0, 128.0, 0.0));
    Simulation::MoveCommand use_;
    use_.use = true;
    sim_.tick(use_);
    for (int i_ = 0; i_ < 200 && (sim_.world().doors.empty() ||
                                  sim_.world().doors[0].phase != Simulation::DoorPhase::Open);
         ++i_) {
        sim_.tick({});
    }
    CHECK(!sim_.world().doors.empty());
    CHECK(sim_.world().doors[0].phase == Simulation::DoorPhase::Open);
    const double wait0_ = sim_.world().doors[0].waitRemaining;
    const double dt_ = Simulation::tickDuration(sim_.config());
    sim_.tick({});
    sim_.tick({});
    sim_.tick({});
    CHECK(std::abs(sim_.world().doors[0].waitRemaining - (wait0_ - 3.0 * dt_)) < 1.0e-9);

    Simulation::World liftWorld_;
    liftWorld_.sectors.push_back({0.0, 192.0, 0});
    liftWorld_.sectors.push_back({64.0, 192.0, 2});
    liftWorld_.sectors.push_back({0.0, 192.0, 0});
    Geom::addBox(liftWorld_, 0.0, 0.0, 128.0, 128.0, 0);
    liftWorld_.segments[2] = Geom::wall(128.0, 128.0, 128.0, 0.0, 0, 1, false);
    liftWorld_.segments.push_back(Geom::wall(128.0, 128.0, 192.0, 128.0, 1));
    liftWorld_.segments.push_back(Geom::wall(192.0, 128.0, 192.0, 0.0, 1, 2, false));
    liftWorld_.segments.push_back(Geom::wall(192.0, 0.0, 128.0, 0.0, 1));
    liftWorld_.segments.push_back(Geom::wall(192.0, 128.0, 320.0, 128.0, 2));
    liftWorld_.segments.push_back(Geom::wall(320.0, 128.0, 320.0, 0.0, 2));
    liftWorld_.segments.push_back(Geom::wall(320.0, 0.0, 192.0, 0.0, 2));
    Simulation::Trigger liftTrigger_;
    liftTrigger_.segment = 2;
    liftTrigger_.kind = Simulation::TriggerKind::WalkOver;
    liftTrigger_.repeat = Simulation::RepeatMode::Repeatable;
    liftTrigger_.action.kind = Simulation::ActionKind::LiftLowerWaitRaise;
    liftTrigger_.action.tag = 2;
    liftTrigger_.action.speed = 400.0;
    liftTrigger_.action.waitSeconds = 1.0;
    liftWorld_.segments.push_back(Geom::wall(150.0, 16.0, 150.0, 112.0, 1, 1, false));
    liftTrigger_.segment = static_cast<int>(liftWorld_.segments.size() - 1);
    liftWorld_.triggers.push_back(liftTrigger_);
    Simulation::Simulator liftSim_;
    liftSim_.setWorld(std::move(liftWorld_));
    CHECK(liftSim_.spawn(140.0, 64.0, 0.0));
    Simulation::MoveCommand walk_;
    walk_.forward = 1.0;
    for (int i_ = 0; i_ < 20; ++i_) {
        liftSim_.tick(walk_);
    }
    for (int i_ = 0; i_ < 400; ++i_) {
        liftSim_.tick({});
        if (!liftSim_.world().lifts.empty() &&
            liftSim_.world().lifts[0].phase == Simulation::LiftPhase::WaitingLow) {
            break;
        }
    }
    CHECK(!liftSim_.world().lifts.empty());
    CHECK(liftSim_.world().lifts[0].phase == Simulation::LiftPhase::WaitingLow);
    const double liftWait0_ = liftSim_.world().lifts[0].waitRemaining;
    liftSim_.tick({});
    liftSim_.tick({});
    CHECK(std::abs(liftSim_.world().lifts[0].waitRemaining - (liftWait0_ - 2.0 * dt_)) < 1.0e-9);
}

TEST(AiProjectileFireHitsThePlayer)
{
    Simulation::Simulator sim_;
    sim_.setWorld(Geom::closedRoom(512.0));
    Simulation::DamageTypeTable types_;
    std::string error_;
    (void)types_.add("bullet", error_);
    sim_.setDamageTypes(std::move(types_));
    Simulation::WeaponTable weapons_;
    (void)weapons_.add(bolt(), error_);
    sim_.setWeapons(std::move(weapons_));
    CHECK(sim_.spawn(220.0, 128.0, 180.0));

    Simulation::SpawnRequest guard_;
    guard_.transform = {80.0, 128.0, 0.0, 0.0};
    guard_.collider = Simulation::Collider{16.0, 56.0, true, false};
    guard_.motion = Simulation::Motion{};
    Simulation::Health hp_;
    hp_.maximum = 30.0;
    hp_.current = 30.0;
    guard_.health = hp_;
    guard_.weapon = Simulation::Weapon{};
    guard_.weapon->definition = *sim_.weapons().findId("enemy_bolt");
    guard_.ai = guardBrain();
    guard_.ai->reactionDelayTicks = 1;
    guard_.ai->attackRange = 220.0;
    (void)sim_.spawnEntity(guard_);

    const double healthBefore_ = sim_.registry().health(sim_.playerId())->current;
    idle(sim_, 80);
    CHECK(sim_.registry().health(sim_.playerId())->current < healthBefore_);
}
