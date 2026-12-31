// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Entity.h>

#include <Simulation/Ai.h>

#include <cmath>
#include <format>

namespace Simulation {
namespace {

[[nodiscard]] bool finitePositive(double value)
{
    return std::isfinite(value) && value > 0.0;
}

} // namespace

void DefinitionTable::clear()
{
    m_definitions.clear();
}

bool DefinitionTable::add(EntityDefinition definition, std::string& error)
{
    error.clear();
    if (!definitionValid(definition, error)) {
        return false;
    }
    if (findId(definition.id)) {
        error = std::format("duplicate definition id '{}'", definition.id);
        return false;
    }
    m_definitions.push_back(std::move(definition));
    return true;
}

const EntityDefinition* DefinitionTable::find(DefinitionId id) const
{
    if (id >= m_definitions.size()) {
        return nullptr;
    }
    return &m_definitions[id];
}

std::optional<DefinitionId> DefinitionTable::findId(std::string_view contentId) const
{
    for (std::size_t i_ = 0; i_ < m_definitions.size(); ++i_) {
        if (m_definitions[i_].id == contentId) {
            return static_cast<DefinitionId>(i_);
        }
    }
    return std::nullopt;
}

bool definitionValid(const EntityDefinition& definition, std::string& error)
{
    error.clear();
    if (definition.id.empty()) {
        error = "definition id is empty";
        return false;
    }
    if (definition.collider) {
        if (!finitePositive(definition.collider->radius) || definition.collider->radius > 1024.0) {
            error = "collider.radius is out of range";
            return false;
        }
        if (!finitePositive(definition.collider->height) || definition.collider->height > 1024.0) {
            error = "collider.height is out of range";
            return false;
        }
        if (definition.collider->solid && definition.collider->overlap) {
            error = "collider cannot be both solid and overlap-only";
            return false;
        }
    }
    if (definition.visual) {
        if (definition.visual->sprite.empty()) {
            error = "visual.sprite is empty";
            return false;
        }
        if (definition.visual->ticksPerFrame <= 0 || definition.visual->ticksPerFrame > 1024) {
            error = "visual.ticks_per_frame is out of range";
            return false;
        }
        if (definition.visual->frameCount <= 0 || definition.visual->frameCount > 256) {
            error = "visual.frame_count is out of range";
            return false;
        }
    }
    if (definition.lifetime) {
        if (definition.lifetime->ticks <= 0 || definition.lifetime->ticks > 1'000'000) {
            error = "lifetime.ticks is out of range";
            return false;
        }
    }
    if (definition.trigger) {
        if (!finitePositive(definition.trigger->radius) || definition.trigger->radius > 1024.0) {
            error = "trigger.radius is out of range";
            return false;
        }
        if (!finitePositive(definition.trigger->height) || definition.trigger->height > 1024.0) {
            error = "trigger.height is out of range";
            return false;
        }
    }
    if (definition.script) {
        if (definition.script->kind == ScriptKind::Patrol) {
            if (!std::isfinite(definition.script->speed) || definition.script->speed < 0.0 ||
                definition.script->speed > 1024.0) {
                error = "script.speed is out of range";
                return false;
            }
            if (definition.script->points.size() < 2) {
                error = "script.points needs at least two waypoints";
                return false;
            }
            for (const Vec2& point_ : definition.script->points) {
                if (!std::isfinite(point_.x) || !std::isfinite(point_.y)) {
                    error = "script.points contains a non-finite coordinate";
                    return false;
                }
            }
        }
    }
    if (definition.health) {
        if (!std::isfinite(definition.health->maximum) || definition.health->maximum <= 0.0 ||
            definition.health->maximum > 1.0e6) {
            error = "health.maximum is out of range";
            return false;
        }
    }
    if (definition.weapon) {
        if (definition.weapon->id.empty()) {
            error = "weapon.id is empty";
            return false;
        }
    }
    if (definition.ai) {
        if (!aiDefValid(*definition.ai, error)) {
            return false;
        }
    }
    if (definition.pickup) {
        const PickupDef& pickup_ = *definition.pickup;
        if (!std::isfinite(pickup_.amount) || pickup_.amount < 0.0 || pickup_.amount > 1.0e6) {
            error = "pickup.amount is out of range";
            return false;
        }
        if (pickup_.ammoAmount < 0 || pickup_.ammoAmount > 1'000'000) {
            error = "pickup.ammo_amount is out of range";
            return false;
        }
        if (!std::isfinite(pickup_.maximum) || pickup_.maximum < 0.0 || pickup_.maximum > 1.0e6) {
            error = "pickup.maximum is out of range";
            return false;
        }
        if (pickup_.ammoMaximum < 0 || pickup_.ammoMaximum > 1'000'000) {
            error = "pickup.ammo_maximum is out of range";
            return false;
        }
        if (pickup_.kind == PickupKind::Weapon && pickup_.weapon.empty()) {
            error = "pickup.weapon is empty";
            return false;
        }
        if (pickup_.kind == PickupKind::Ammo && pickup_.ammoType.empty()) {
            error = "pickup.ammo_type is empty";
            return false;
        }
        if (!definition.trigger) {
            error = "pickup requires a trigger volume";
            return false;
        }
    }
    return true;
}

SpawnRequest spawnFromDefinition(const EntityDefinition& definition, DefinitionId id,
                                 Transform transform)
{
    SpawnRequest request_;
    request_.transform = transform;
    request_.identity = Identity{id};
    if (definition.collider) {
        Collider collider_;
        collider_.radius = definition.collider->radius;
        collider_.height = definition.collider->height;
        collider_.solid = definition.collider->solid;
        collider_.overlap = definition.collider->overlap;
        request_.collider = collider_;
    } else if (definition.trigger) {
        Collider collider_;
        collider_.radius = definition.trigger->radius;
        collider_.height = definition.trigger->height;
        collider_.solid = false;
        collider_.overlap = true;
        request_.collider = collider_;
        OverlapSensor sensor_;
        sensor_.stayEvents = definition.trigger->stay;
        request_.trigger = sensor_;
    }
    if (definition.motion) {
        Motion motion_;
        motion_.gravity = definition.motion->gravity;
        request_.motion = motion_;
    }
    if (definition.visual) {
        Visual visual_;
        visual_.sprite = definition.visual->sprite;
        visual_.animation = definition.visual->animation;
        visual_.fullBright = definition.visual->fullBright;
        visual_.ticksPerFrame = definition.visual->ticksPerFrame;
        visual_.frameCount = definition.visual->frameCount;
        request_.visual = visual_;
    }
    if (definition.lifetime) {
        request_.lifetime = Lifetime{definition.lifetime->ticks};
    }
    if (definition.script) {
        Script script_;
        script_.kind = definition.script->kind;
        script_.speed = definition.script->speed;
        script_.points = definition.script->points;
        request_.script = script_;
        if (!request_.motion) {
            request_.motion = Motion{};
        }
    }
    if (definition.attach) {
        request_.attach = Attach{definition.attach->floor};
    } else if ((definition.motion && definition.motion->gravity) ||
               (definition.visual && !definition.lifetime && !definition.trigger)) {
        request_.attach = Attach{true};
    }
    if (definition.health) {
        Health health_;
        health_.maximum = definition.health->maximum;
        health_.current = definition.health->maximum;
        health_.alive = true;
        health_.deathAnimation = definition.health->deathAnimation;
        health_.deathSprite = definition.health->deathSprite;
        request_.health = health_;
    }
    if (definition.weapon) {
        request_.weapon = Weapon{};
    }
    if (definition.ai) {
        request_.ai = brainFromDef(*definition.ai);
        if (!request_.motion) {
            request_.motion = Motion{};
        }
        request_.motion->gravity = true;
    }
    if (definition.pickup) {
        Pickup pickup_;
        pickup_.kind = definition.pickup->kind;
        pickup_.amount = definition.pickup->amount;
        pickup_.ammoAmount = definition.pickup->ammoAmount;
        pickup_.maximum = definition.pickup->maximum;
        pickup_.ammoMaximum = definition.pickup->ammoMaximum;
        pickup_.consumeWhenFull = definition.pickup->consumeWhenFull;
        pickup_.overheal = definition.pickup->overheal;
        pickup_.weapon = definition.pickup->weapon;
        pickup_.ammoType = definition.pickup->ammoType;
        request_.pickup = pickup_;
    }
    return request_;
}

} // namespace Simulation
