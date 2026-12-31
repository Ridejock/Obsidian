// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Systems.h>

#include <Simulation/Collision.h>
#include <Simulation/Query.h>

#include <utility>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace Simulation {
namespace {

void applyScript(EntityRegistry& registry, EntityId id, Transform& transform, Motion& motion,
                 double dt)
{
    Script* script_ = registry.script(id);
    if (script_ == nullptr || script_->kind != ScriptKind::Patrol || script_->points.size() < 2) {
        return;
    }
    if (script_->target < 0 ||
        static_cast<std::size_t>(script_->target) >= script_->points.size()) {
        script_->target = 0;
    }
    const Vec2 goal_ = script_->points[static_cast<std::size_t>(script_->target)];
    const double dx_ = goal_.x - transform.x;
    const double dy_ = goal_.y - transform.y;
    const double dist_ = std::sqrt(dx_ * dx_ + dy_ * dy_);
    if (dist_ <= 1.0) {
        script_->target = (script_->target + 1) % static_cast<int>(script_->points.size());
        motion.velocityX = 0.0;
        motion.velocityY = 0.0;
        return;
    }
    const double speed_ = script_->speed;
    motion.velocityX = dx_ / dist_ * speed_;
    motion.velocityY = dy_ / dist_ * speed_;
    transform.yaw = std::atan2(dy_, dx_) * (180.0 / std::numbers::pi);
    if (transform.yaw < 0.0) {
        transform.yaw += 360.0;
    }
    (void)dt;
}

void moveActor(World& world, EntityRegistry& registry, EntityId id, const SimulationConfig& config,
               double dt)
{
    Transform* transform_ = registry.transform(id);
    Collider* collider_ = registry.collider(id);
    Motion* motion_ = registry.motion(id);
    if (transform_ == nullptr) {
        return;
    }
    if (const Health* health_ = registry.health(id); health_ != nullptr && !health_->alive) {
        if (motion_ != nullptr) {
            motion_->velocityX = 0.0;
            motion_->velocityY = 0.0;
        }
    }
    const Health* health_ = registry.health(id);
    const bool living_ = health_ == nullptr || health_->alive;
    if (living_ && motion_ != nullptr && registry.ai(id) == nullptr) {
        applyScript(registry, id, *transform_, *motion_, dt);
    }

    const double radius_ = collider_ != nullptr ? collider_->radius : 0.0;
    const double height_ = collider_ != nullptr ? collider_->height : config.player.height;
    SimulationConfig actorConfig_ = config;
    actorConfig_.player.radius = radius_ > 0.0 ? radius_ : config.player.radius;
    actorConfig_.player.height = height_;

    PlayerState body_;
    body_.x = transform_->x;
    body_.y = transform_->y;
    body_.z = transform_->z;
    body_.yaw = transform_->yaw;

    if (motion_ != nullptr && collider_ != nullptr) {
        const Vec2 delta_{motion_->velocityX * dt, motion_->velocityY * dt};
        depenetrate(world, body_, actorConfig_, &registry, id);
        const SlideResult slide_ = slideMove(world, body_, delta_, actorConfig_, &registry, id);
        body_.x = slide_.position.x;
        body_.y = slide_.position.y;
        depenetrate(world, body_, actorConfig_, &registry, id);
    }

    const Support support_ = collider_ != nullptr
                                 ? querySupport(world, body_.x, body_.y, collider_->radius)
                                 : querySupport(world, body_.x, body_.y, 0.0);
    if (support_.valid) {
        body_.floorHeight = support_.floorHeight;
        body_.ceilingHeight = support_.ceilingHeight;
        body_.sector = support_.sector;
    }

    if (motion_ != nullptr && motion_->gravity) {
        if (motion_->grounded && support_.valid && support_.floorHeight + 1.0e-6 < body_.z) {
            motion_->grounded = false;
        }
        if (!motion_->grounded) {
            motion_->velocityZ -= config.player.gravity * dt;
            body_.z += motion_->velocityZ * dt;
            if (support_.valid && body_.z <= support_.floorHeight) {
                body_.z = support_.floorHeight;
                motion_->velocityZ = 0.0;
                motion_->grounded = true;
            }
        } else if (support_.valid) {
            body_.z = support_.floorHeight;
            motion_->velocityZ = 0.0;
        }
        if (support_.valid && body_.z + height_ > support_.ceilingHeight) {
            body_.z = support_.ceilingHeight - height_;
            if (motion_->velocityZ > 0.0) {
                motion_->velocityZ = 0.0;
            }
        }
    }

    transform_->x = body_.x;
    transform_->y = body_.y;
    transform_->z = body_.z;
    transform_->yaw = body_.yaw;
}

} // namespace

void updateEntityMotion(World& world, EntityRegistry& registry, const SimulationConfig& config,
                        double dt)
{
    std::vector<std::pair<EntityId, Transform>> preTick_;
    preTick_.reserve(registry.liveCount());
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (const Transform* transform_ = registry.transform(id_)) {
            preTick_.push_back({id_, *transform_});
        }
    }

    auto restorePreTick_ = [&]() {
        for (const auto& pose_ : preTick_) {
            if (pose_.first == registry.player()) {
                continue;
            }
            if (Transform* transform_ = registry.transform(pose_.first)) {
                transform_->x = pose_.second.x;
                transform_->y = pose_.second.y;
                transform_->z = pose_.second.z;
            }
        }
    };

    // Projectiles are moved by the dedicated sweep step, not the actor solver.
    // AI movers collide against pre-tick poses of other non-player bodies.
    // Each result is stored, then written back after the loop so an earlier
    // mover is not rewound by a later one.
    std::vector<std::pair<EntityId, Transform>> moved_;
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (id_ == registry.player() || registry.ai(id_) == nullptr) {
            continue;
        }
        restorePreTick_();
        moveActor(world, registry, id_, config, dt);
        if (const Transform* transform_ = registry.transform(id_)) {
            moved_.push_back({id_, *transform_});
        }
    }
    restorePreTick_();
    for (const auto& pose_ : moved_) {
        if (Transform* transform_ = registry.transform(pose_.first)) {
            *transform_ = pose_.second;
        }
    }

    for (std::uint32_t indexA_ : registry.liveIndices()) {
        const EntityId a_ = registry.idAt(indexA_);
        if (registry.ai(a_) == nullptr) {
            continue;
        }
        const Transform* ta_ = registry.transform(a_);
        const Collider* ca_ = registry.collider(a_);
        if (ta_ == nullptr || ca_ == nullptr || !ca_->solid) {
            continue;
        }
        for (std::uint32_t indexB_ : registry.liveIndices()) {
            if (indexB_ <= indexA_) {
                continue;
            }
            const EntityId b_ = registry.idAt(indexB_);
            if (registry.ai(b_) == nullptr) {
                continue;
            }
            Transform* tb_ = registry.transform(b_);
            const Collider* cb_ = registry.collider(b_);
            if (tb_ == nullptr || cb_ == nullptr || !cb_->solid) {
                continue;
            }
            if (!intervalsOverlapZ(ta_->z, ca_->height, tb_->z, cb_->height)) {
                continue;
            }
            const double dx_ = tb_->x - ta_->x;
            const double dy_ = tb_->y - ta_->y;
            const double dist_ = std::sqrt(dx_ * dx_ + dy_ * dy_);
            const double minDist_ = ca_->radius + cb_->radius;
            if (dist_ + 1.0e-9 >= minDist_) {
                continue;
            }
            const Transform before_ = *tb_;
            Vec2 push_{minDist_, 0.0};
            if (dist_ > 1.0e-9) {
                const double amount_ = minDist_ - dist_;
                push_ = {dx_ / dist_ * amount_, dy_ / dist_ * amount_};
            }
            PlayerState body_;
            body_.x = tb_->x;
            body_.y = tb_->y;
            body_.z = tb_->z;
            SimulationConfig actorConfig_ = config;
            actorConfig_.player.radius = cb_->radius;
            actorConfig_.player.height = cb_->height;
            const SlideResult slide_ = slideMove(world, body_, push_, actorConfig_, &registry, b_);
            tb_->x = slide_.position.x;
            tb_->y = slide_.position.y;
            const Transform* taAfter_ = registry.transform(a_);
            if (taAfter_ != nullptr && cylindersOverlapXY(taAfter_->x, taAfter_->y, ca_->radius,
                                                          tb_->x, tb_->y, cb_->radius)) {
                *tb_ = before_;
            }
        }
    }

    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (id_ == registry.player() || registry.ai(id_) != nullptr ||
            registry.projectile(id_) != nullptr) {
            continue;
        }
        moveActor(world, registry, id_, config, dt);
    }
}

void detectOverlapEvents(EntityRegistry& registry)
{
    registry.clearOverlaps();
    std::vector<std::pair<EntityId, EntityId>> current_;
    for (std::uint32_t triggerIndex_ : registry.liveIndices()) {
        const EntityId triggerId_ = registry.idAt(triggerIndex_);
        const OverlapSensor* trigger_ = registry.trigger(triggerId_);
        const Transform* triggerT_ = registry.transform(triggerId_);
        const Collider* triggerC_ = registry.collider(triggerId_);
        if (trigger_ == nullptr || triggerT_ == nullptr || triggerC_ == nullptr) {
            continue;
        }
        for (std::uint32_t otherIndex_ : registry.liveIndices()) {
            if (otherIndex_ == triggerIndex_) {
                continue;
            }
            const EntityId otherId_ = registry.idAt(otherIndex_);
            const Transform* otherT_ = registry.transform(otherId_);
            const Collider* otherC_ = registry.collider(otherId_);
            if (otherT_ == nullptr) {
                continue;
            }
            Collider probe_ = otherC_ != nullptr ? *otherC_ : Collider{0.0, 1.0, false, false};
            if (entitiesOverlap(*triggerT_, *triggerC_, *otherT_, probe_)) {
                current_.push_back({triggerId_, otherId_});
            }
        }
    }
    std::sort(current_.begin(), current_.end(), [](const auto& a, const auto& b) {
        if (a.first.index != b.first.index) {
            return a.first.index < b.first.index;
        }
        return a.second.index < b.second.index;
    });
    const std::vector<std::pair<EntityId, EntityId>>& previous_ = registry.activeOverlaps();
    std::size_t i_ = 0;
    std::size_t j_ = 0;
    while (i_ < previous_.size() || j_ < current_.size()) {
        const bool havePrev_ = i_ < previous_.size();
        const bool haveCur_ = j_ < current_.size();
        const bool prevLess_ =
            havePrev_ && (!haveCur_ || previous_[i_].first.index < current_[j_].first.index ||
                          (previous_[i_].first.index == current_[j_].first.index &&
                           previous_[i_].second.index < current_[j_].second.index));
        const bool curLess_ =
            haveCur_ && (!havePrev_ || current_[j_].first.index < previous_[i_].first.index ||
                         (current_[j_].first.index == previous_[i_].first.index &&
                          current_[j_].second.index < previous_[i_].second.index));
        if (prevLess_) {
            registry.recordOverlap(
                OverlapEvent{previous_[i_].first, previous_[i_].second, OverlapKind::Exit});
            ++i_;
        } else if (curLess_) {
            registry.recordOverlap(
                OverlapEvent{current_[j_].first, current_[j_].second, OverlapKind::Enter});
            ++j_;
        } else {
            const OverlapSensor* sensor_ = registry.trigger(current_[j_].first);
            if (sensor_ != nullptr && sensor_->stayEvents) {
                registry.recordOverlap(
                    OverlapEvent{current_[j_].first, current_[j_].second, OverlapKind::Stay});
            }
            ++i_;
            ++j_;
        }
    }
    registry.setActiveOverlaps(std::move(current_));
}

void emitDestroyedOverlapExits(EntityRegistry& registry)
{
    std::vector<std::pair<EntityId, EntityId>> kept_;
    for (const auto& pair_ : registry.activeOverlaps()) {
        if (registry.alive(pair_.first) && registry.alive(pair_.second)) {
            kept_.push_back(pair_);
            continue;
        }
        registry.recordOverlap(OverlapEvent{pair_.first, pair_.second, OverlapKind::Exit});
    }
    registry.setActiveOverlaps(std::move(kept_));
}

void updateAnimationAndLifetime(EntityRegistry& registry)
{
    for (std::uint32_t index_ : registry.liveIndices()) {
        const EntityId id_ = registry.idAt(index_);
        if (Visual* visual_ = registry.visual(id_)) {
            visual_->animTick += 1;
            const int ticks_ = visual_->ticksPerFrame > 0 ? visual_->ticksPerFrame : 1;
            const int frames_ = visual_->frameCount > 0 ? visual_->frameCount : 1;
            visual_->frame = (visual_->animTick / ticks_) % frames_;
        }
        if (Lifetime* lifetime_ = registry.lifetime(id_)) {
            lifetime_->remainingTicks -= 1;
            if (lifetime_->remainingTicks <= 0) {
                registry.queueDestroy(id_);
            }
        }
    }
}

} // namespace Simulation
