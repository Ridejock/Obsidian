// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Ai.h>

#include <Simulation/Hitscan.h>
#include <Simulation/Projectile.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <span>

namespace Simulation {

static std::uint64_t g_aiWorldViewCaptureCount = 0;

namespace {

constexpr double kArriveDistance = 8.0;
constexpr double kYawEpsilon = 1.0e-9;

[[nodiscard]] double wrapYaw(double yaw)
{
    double wrapped_ = yaw;
    while (wrapped_ >= 360.0) {
        wrapped_ -= 360.0;
    }
    while (wrapped_ < 0.0) {
        wrapped_ += 360.0;
    }
    return wrapped_;
}

[[nodiscard]] double yawToward(double fromX, double fromY, double toX, double toY)
{
    const double yaw_ = std::atan2(toY - fromY, toX - fromX) * (180.0 / std::numbers::pi);
    return wrapYaw(yaw_);
}

[[nodiscard]] double distanceXY(double ax, double ay, double bx, double by)
{
    const double dx_ = bx - ax;
    const double dy_ = by - ay;
    return std::sqrt(dx_ * dx_ + dy_ * dy_);
}

[[nodiscard]] const AiActorView* findActor(const AiWorldView& view, EntityId id)
{
    for (const AiActorView& actor_ : view.actors) {
        if (actor_.id == id) {
            return &actor_;
        }
    }
    return nullptr;
}

[[nodiscard]] SightQuery eyeQuery(const AiActorView& observer, const AiBrain& brain)
{
    SightQuery query_;
    query_.originX = observer.transform.x;
    query_.originY = observer.transform.y;
    query_.originZ = observer.transform.z + brain.eyeHeight;
    query_.range = brain.sightRange;
    query_.observer = observer.id;
    query_.contactTolerance = 1.0e-4;
    return query_;
}

[[nodiscard]] bool wallAhead(const AiWorldView& view, const AiActorView& observer,
                             const AiBrain& brain, double yaw)
{
    const double rad_ = yaw * (std::numbers::pi / 180.0);
    SightQuery query_ = eyeQuery(observer, brain);
    query_.targetX = observer.transform.x + std::cos(rad_) * brain.feelerLength;
    query_.targetY = observer.transform.y + std::sin(rad_) * brain.feelerLength;
    query_.targetZ = query_.originZ;
    query_.range = brain.feelerLength;
    query_.ignore = view.player;
    return !traceSight(view.world, view.bodies, query_);
}

void steerFromSense(const AiSense& sense, const AiBrain& brain, const Transform& self, double& yaw,
                    double& velocityX, double& velocityY, double goalX, double goalY)
{
    const double dist_ = distanceXY(self.x, self.y, goalX, goalY);
    if (dist_ <= kArriveDistance) {
        velocityX = 0.0;
        velocityY = 0.0;
        return;
    }
    yaw = sense.centerYaw;
    if (sense.feelerCenterBlocked) {
        if (!sense.feelerLeftBlocked && sense.feelerRightBlocked) {
            yaw = sense.leftYaw;
        } else if (!sense.feelerRightBlocked && sense.feelerLeftBlocked) {
            yaw = sense.rightYaw;
        } else if (!sense.feelerLeftBlocked && !sense.feelerRightBlocked) {
            yaw = sense.leftYaw;
        }
    }
    const double rad_ = yaw * (std::numbers::pi / 180.0);
    velocityX = std::cos(rad_) * brain.moveSpeed;
    velocityY = std::sin(rad_) * brain.moveSpeed;
}

[[nodiscard]] AiSense senseActor(const AiWorldView& view, const AiActorView& actor)
{
    AiSense sense_;
    sense_.perception = perceivePlayer(view, actor.id, actor.brain);
    if (sense_.perception.seen) {
        sense_.seenTarget = view.player;
    }
    double goalX_ = actor.transform.x;
    double goalY_ = actor.transform.y;
    if (sense_.perception.seen) {
        goalX_ = sense_.perception.seenAt.x;
        goalY_ = sense_.perception.seenAt.y;
        sense_.centerYaw = yawToward(actor.transform.x, actor.transform.y, goalX_, goalY_);
        sense_.clearShot =
            actor.hasWeapon &&
            hasClearShot(view, actor.id, actor.brain, sense_.perception.seenAt, sense_.centerYaw);
    } else if (actor.brain.hasLastKnown) {
        goalX_ = actor.brain.lastKnownX;
        goalY_ = actor.brain.lastKnownY;
        sense_.centerYaw = yawToward(actor.transform.x, actor.transform.y, goalX_, goalY_);
    } else {
        sense_.centerYaw = actor.transform.yaw;
    }
    sense_.leftYaw = wrapYaw(sense_.centerYaw + 40.0);
    sense_.rightYaw = wrapYaw(sense_.centerYaw - 40.0);
    sense_.feelerCenterBlocked = wallAhead(view, actor, actor.brain, sense_.centerYaw);
    sense_.feelerLeftBlocked = wallAhead(view, actor, actor.brain, sense_.leftYaw);
    sense_.feelerRightBlocked = wallAhead(view, actor, actor.brain, sense_.rightYaw);
    return sense_;
}

void remember(AiBrain& brain, const Transform& seenAt)
{
    brain.hasLastKnown = true;
    brain.lastKnownX = seenAt.x;
    brain.lastKnownY = seenAt.y;
    brain.lastKnownZ = seenAt.z;
    brain.alertRemaining = brain.alertDurationTicks;
}

void enterIdle(AiBrain& brain)
{
    brain.state = AiState::Idle;
    brain.seesTarget = false;
    brain.wantsFire = false;
    brain.reactionRemaining = 0;
    brain.alertRemaining = 0;
}

void enterDead(AiBrain& brain)
{
    brain.state = AiState::Dead;
    brain.seesTarget = false;
    brain.wantsFire = false;
}

void decideFromSense(const AiSelfState& self, const AiSense& sense, AiIntent& intent)
{
    intent.id = self.id;
    intent.yaw = self.transform.yaw;
    intent.velocityX = 0.0;
    intent.velocityY = 0.0;
    intent.applyYaw = false;
    intent.applyMotion = true;
    intent.brain.wantsFire = false;

    if (!self.alive || intent.brain.state == AiState::Dead) {
        enterDead(intent.brain);
        return;
    }

    const PerceptionResult& perception_ = sense.perception;
    intent.brain.seesTarget = perception_.seen;
    intent.brain.target = perception_.seen ? sense.seenTarget : EntityId{};

    if (perception_.seen) {
        remember(intent.brain, perception_.seenAt);
    } else if (intent.brain.state != AiState::Idle && intent.brain.alertRemaining > 0) {
        --intent.brain.alertRemaining;
    }

    const double seenDist_ = perception_.seen
                                 ? distanceXY(self.transform.x, self.transform.y,
                                              perception_.seenAt.x, perception_.seenAt.y)
                                 : 0.0;
    const bool inAttackRange_ =
        perception_.seen && seenDist_ <= intent.brain.attackRange + kYawEpsilon;
    const double faceYaw_ = perception_.seen ? sense.centerYaw : intent.yaw;
    const bool clearShot_ = perception_.seen && self.hasWeapon && sense.clearShot;

    switch (intent.brain.state) {
    case AiState::Idle:
        if (perception_.seen) {
            intent.brain.state = AiState::Alert;
            intent.brain.reactionRemaining = intent.brain.reactionDelayTicks;
        }
        break;
    case AiState::Alert:
        if (perception_.seen) {
            intent.yaw = faceYaw_;
            intent.applyYaw = true;
            if (intent.brain.reactionRemaining > 0) {
                --intent.brain.reactionRemaining;
            }
            if (intent.brain.reactionRemaining <= 0) {
                intent.brain.state =
                    (inAttackRange_ && clearShot_) ? AiState::Attack : AiState::Chase;
            }
        } else {
            intent.brain.state = AiState::Investigate;
        }
        break;
    case AiState::Chase:
        if (perception_.seen) {
            intent.yaw = faceYaw_;
            intent.applyYaw = true;
            if (inAttackRange_ && clearShot_) {
                intent.brain.state = AiState::Attack;
            } else {
                steerFromSense(sense, intent.brain, self.transform, intent.yaw, intent.velocityX,
                               intent.velocityY, perception_.seenAt.x, perception_.seenAt.y);
                intent.applyYaw = true;
            }
        } else {
            intent.brain.state = AiState::Investigate;
        }
        break;
    case AiState::Attack:
        if (perception_.seen && inAttackRange_ && clearShot_) {
            intent.yaw = faceYaw_;
            intent.applyYaw = true;
            intent.brain.wantsFire = self.hasWeapon;
        } else if (perception_.seen) {
            intent.brain.state = AiState::Chase;
            steerFromSense(sense, intent.brain, self.transform, intent.yaw, intent.velocityX,
                           intent.velocityY, perception_.seenAt.x, perception_.seenAt.y);
            intent.applyYaw = true;
        } else {
            intent.brain.state = AiState::Investigate;
        }
        break;
    case AiState::Investigate:
        if (perception_.seen) {
            intent.brain.state = (inAttackRange_ && clearShot_) ? AiState::Attack : AiState::Chase;
            break;
        }
        if (intent.brain.alertRemaining <= 0) {
            enterIdle(intent.brain);
            break;
        }
        if (intent.brain.hasLastKnown) {
            steerFromSense(sense, intent.brain, self.transform, intent.yaw, intent.velocityX,
                           intent.velocityY, intent.brain.lastKnownX, intent.brain.lastKnownY);
            intent.applyYaw = true;
        }
        break;
    case AiState::Dead:
        enterDead(intent.brain);
        break;
    }

    if (!perception_.seen && intent.brain.state != AiState::Idle &&
        intent.brain.state != AiState::Dead && intent.brain.alertRemaining <= 0 &&
        intent.brain.state != AiState::Investigate) {
        enterIdle(intent.brain);
        intent.velocityX = 0.0;
        intent.velocityY = 0.0;
    }
    if (intent.brain.state == AiState::Investigate && intent.brain.alertRemaining <= 0 &&
        !perception_.seen) {
        enterIdle(intent.brain);
        intent.velocityX = 0.0;
        intent.velocityY = 0.0;
    }
}

} // namespace

const char* aiStateName(AiState state)
{
    switch (state) {
    case AiState::Idle:
        return "Idle";
    case AiState::Alert:
        return "Alert";
    case AiState::Investigate:
        return "Investigate";
    case AiState::Chase:
        return "Chase";
    case AiState::Attack:
        return "Attack";
    case AiState::Dead:
        return "Dead";
    }
    return "Idle";
}

bool aiDefValid(const AiDef& definition, std::string& error)
{
    error.clear();
    if (!std::isfinite(definition.sightRange) || definition.sightRange <= 0.0 ||
        definition.sightRange > 65536.0) {
        error = "ai.sight_range is out of range";
        return false;
    }
    if (!std::isfinite(definition.fovDegrees) || definition.fovDegrees <= 0.0 ||
        definition.fovDegrees > 360.0) {
        error = "ai.fov_degrees is out of range";
        return false;
    }
    if (definition.alertDurationTicks < 0 || definition.alertDurationTicks > 1'000'000) {
        error = "ai.alert_duration_ticks is out of range";
        return false;
    }
    if (definition.reactionDelayTicks < 0 || definition.reactionDelayTicks > 1'000'000) {
        error = "ai.reaction_delay_ticks is out of range";
        return false;
    }
    if (!std::isfinite(definition.moveSpeed) || definition.moveSpeed < 0.0 ||
        definition.moveSpeed > 1024.0) {
        error = "ai.move_speed is out of range";
        return false;
    }
    if (!std::isfinite(definition.attackRange) || definition.attackRange <= 0.0 ||
        definition.attackRange > 65536.0) {
        error = "ai.attack_range is out of range";
        return false;
    }
    if (!std::isfinite(definition.eyeHeight) || definition.eyeHeight <= 0.0 ||
        definition.eyeHeight > 1024.0) {
        error = "ai.eye_height is out of range";
        return false;
    }
    if (!std::isfinite(definition.feelerLength) || definition.feelerLength <= 0.0 ||
        definition.feelerLength > 1024.0) {
        error = "ai.feeler_length is out of range";
        return false;
    }
    return true;
}

AiBrain brainFromDef(const AiDef& definition)
{
    AiBrain brain_;
    brain_.sightRange = definition.sightRange;
    brain_.fovDegrees = definition.fovDegrees;
    brain_.alertDurationTicks = definition.alertDurationTicks;
    brain_.reactionDelayTicks = definition.reactionDelayTicks;
    brain_.moveSpeed = definition.moveSpeed;
    brain_.attackRange = definition.attackRange;
    brain_.eyeHeight = definition.eyeHeight;
    brain_.feelerLength = definition.feelerLength;
    brain_.state = AiState::Idle;
    return brain_;
}

void captureAiWorldView(const World& world, const EntityRegistry& registry, AiWorldView& view)
{
    ++g_aiWorldViewCaptureCount;
    view.world = world;
    view.actors.clear();
    view.player = registry.player();
    view.actors.reserve(registry.liveCount());
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        const Transform* transform_ = registry.transform(id_);
        if (transform_ == nullptr) {
            continue;
        }
        AiActorView actor_;
        actor_.id = id_;
        actor_.transform = *transform_;
        actor_.player = id_ == view.player;
        if (const Collider* collider_ = registry.collider(id_)) {
            actor_.collider = *collider_;
            actor_.hasCollider = true;
        }
        if (const Health* health_ = registry.health(id_)) {
            actor_.hasHealth = true;
            actor_.alive = health_->alive;
        }
        if (const Weapon* weapon_ = registry.weapon(id_)) {
            actor_.hasWeapon = true;
            (void)weapon_;
        }
        if (const AiBrain* brain_ = registry.ai(id_)) {
            actor_.brain = *brain_;
            actor_.hasBrain = true;
        }
        view.actors.push_back(actor_);
    }
    collectHitscanBodies(registry, view.bodies);
}

PerceptionResult perceivePlayer(const AiWorldView& view, EntityId observer, const AiBrain& brain)
{
    PerceptionResult result_;
    const AiActorView* self_ = findActor(view, observer);
    const AiActorView* player_ = findActor(view, view.player);
    if (self_ == nullptr || player_ == nullptr || !player_->hasCollider || !player_->alive) {
        return result_;
    }
    SightQuery eye_ = eyeQuery(*self_, brain);
    eye_.ignore = view.player;
    if (!canSeeCylinder(view.world, view.bodies, eye_, player_->transform, player_->collider,
                        brain.fovDegrees, self_->transform.yaw)) {
        return result_;
    }
    result_.seen = true;
    result_.seenAt = player_->transform;
    return result_;
}

bool hasClearShot(const AiWorldView& view, EntityId observer, const AiBrain& brain,
                  const Transform& seenAt, double yaw)
{
    const AiActorView* self_ = findActor(view, observer);
    if (self_ == nullptr || !self_->hasWeapon || self_->shotRange <= 0.0) {
        return false;
    }
    HitscanQuery query_;
    query_.originX = self_->transform.x;
    query_.originY = self_->transform.y;
    query_.originZ = self_->transform.z + brain.eyeHeight;
    query_.yaw = yaw;
    query_.range = self_->shotRange;
    query_.shooter = observer;
    query_.contactTolerance = 1.0e-4;
    (void)seenAt;
    if (self_->projectileWeapon && self_->shotRadius > 0.0) {
        ProjectileSweepQuery sweep_;
        sweep_.originX = query_.originX;
        sweep_.originY = query_.originY;
        sweep_.originZ = query_.originZ - self_->shotHeight * 0.5;
        const double rad_ = yaw * (std::numbers::pi / 180.0);
        sweep_.dirX = std::cos(rad_);
        sweep_.dirY = std::sin(rad_);
        sweep_.distance = self_->shotRange;
        sweep_.radius = self_->shotRadius;
        sweep_.height = self_->shotHeight > 0.0 ? self_->shotHeight : 8.0;
        sweep_.owner = observer;
        sweep_.contactTolerance = 1.0e-4;
        return projectileClearShot(view.world, view.bodies, sweep_, view.player);
    }
    const HitscanHit hit_ = traceHitscan(view.world, view.bodies, query_);
    return hit_.hit && hit_.target == view.player;
}

void decideAi(const AiWorldView& view, AiProcessOrder order, std::uint32_t shuffleSeed,
              std::vector<AiIntent>& intents)
{
    intents.clear();
    std::vector<const AiActorView*> brains_;
    for (const AiActorView& actor_ : view.actors) {
        if (actor_.hasBrain) {
            brains_.push_back(&actor_);
        }
    }
    if (order == AiProcessOrder::Reverse) {
        std::reverse(brains_.begin(), brains_.end());
    } else if (order == AiProcessOrder::Shuffle) {
        std::mt19937 rng_(shuffleSeed);
        std::shuffle(brains_.begin(), brains_.end(), rng_);
    }
    intents.reserve(brains_.size());
    for (const AiActorView* actor_ : brains_) {
        const AiSense sense_ = senseActor(view, *actor_);
        AiSelfState self_;
        self_.id = actor_->id;
        self_.transform = actor_->transform;
        self_.alive = actor_->alive;
        self_.hasWeapon = actor_->hasWeapon;
        AiIntent intent_;
        intent_.brain = actor_->brain;
        decideFromSense(self_, sense_, intent_);
        intents.push_back(intent_);
    }
}

void applyAiIntents(EntityRegistry& registry, std::span<const AiIntent> intents)
{
    std::vector<AiIntent> ordered_(intents.begin(), intents.end());
    std::sort(ordered_.begin(), ordered_.end(),
              [](const AiIntent& a, const AiIntent& b) { return a.id < b.id; });
    for (const AiIntent& intent_ : ordered_) {
        if (AiBrain* brain_ = registry.ai(intent_.id)) {
            *brain_ = intent_.brain;
        }
        if (intent_.applyYaw) {
            if (Transform* transform_ = registry.transform(intent_.id)) {
                transform_->yaw = intent_.yaw;
            }
        }
        if (intent_.applyMotion) {
            if (Motion* motion_ = registry.motion(intent_.id)) {
                motion_->velocityX = intent_.velocityX;
                motion_->velocityY = intent_.velocityY;
            }
        }
    }
}

void updateAi(const AiWorldView& view, EntityRegistry& registry, const SimulationConfig& config,
              AiProcessOrder order, std::uint32_t shuffleSeed)
{
    (void)config;
    std::vector<AiIntent> intents_;
    decideAi(view, order, shuffleSeed, intents_);
    applyAiIntents(registry, intents_);
}

void publishAiSnapshot(const EntityRegistry& registry, AiSnapshot& snapshot)
{
    snapshot.agents.clear();
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        const AiBrain* brain_ = registry.ai(id_);
        const Transform* transform_ = registry.transform(id_);
        if (brain_ == nullptr || transform_ == nullptr) {
            continue;
        }
        AiDebugAgent agent_;
        agent_.id = id_;
        agent_.state = brain_->state;
        agent_.x = transform_->x;
        agent_.y = transform_->y;
        agent_.z = transform_->z;
        agent_.yaw = transform_->yaw;
        agent_.sightRange = brain_->sightRange;
        agent_.fovDegrees = brain_->fovDegrees;
        agent_.eyeHeight = brain_->eyeHeight;
        agent_.seesTarget = brain_->seesTarget;
        agent_.hasLastKnown = brain_->hasLastKnown;
        agent_.lastKnownX = brain_->lastKnownX;
        agent_.lastKnownY = brain_->lastKnownY;
        agent_.lastKnownZ = brain_->lastKnownZ;
        snapshot.agents.push_back(agent_);
    }
    ++snapshot.version;
}

// Test-only capture counter. Declared in Simulation/tests, not the public header.
std::uint64_t aiWorldViewCaptureCount()
{
    return g_aiWorldViewCaptureCount;
}

void resetAiWorldViewCaptureCount()
{
    g_aiWorldViewCaptureCount = 0;
}

} // namespace Simulation
