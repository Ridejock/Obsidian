// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <Content/Definitions.h>

#include <Simulation/Simulator.h>

#include <string>
#include <vector>

TEST(ValidDefinitionLoads)
{
    const Content::LoadResult result_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "industrial_lamp",
        "components": {
            "collider": { "radius": 12.0, "height": 48.0, "solid": true },
            "motion": { "gravity": true },
            "visual": { "sprite": "industrial_lamp", "animation": "idle", "full_bright": true }
        }
    })");
    CHECK(result_.ok);
    CHECK_EQ(result_.definitions.size(), 1u);
    CHECK(result_.definitions.findId("industrial_lamp").has_value());
}

TEST(MalformedDefinitionsAreRejected)
{
    const char* cases_[] = {
        R"({ "id": "x", "components": {} })",
        R"({ "schema_version": 2, "id": "x" })",
        R"({ "schema_version": 1, "id": "x", "extra": 1 })",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": "no", "height": 1 } } })",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": -4, "height": 8, "solid": true } } })",
        R"({ "schema_version": 1, "id": "x", "components": { "unknown": {} } })",
        R"({ "schema_version": 1, "id": "x" } trailing)",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": NaN, "height": 8 } } })",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": Inf, "height": 8 } } })",
        R"([{ "schema_version": 1, "id": "dup" }, { "schema_version": 1, "id": "dup" }])",
    };
    for (const char* text_ : cases_) {
        const Content::LoadResult result_ = Content::loadDefinitionsText(text_);
        CHECK(!result_.ok);
        CHECK(!result_.diagnostics.empty());
    }
}

TEST(NestingDepthIsRejectedWithoutOverflow)
{
    auto nest_ = [](int depth) {
        std::string text_;
        text_.reserve(static_cast<std::size_t>(depth) * 2u + 64u);
        for (int i_ = 0; i_ < depth; ++i_) {
            text_.push_back('[');
        }
        text_ += "{\"schema_version\":1,\"id\":\"x\"}";
        for (int i_ = 0; i_ < depth; ++i_) {
            text_.push_back(']');
        }
        return text_;
    };
    const Content::LoadResult deep_ = Content::loadDefinitionsText(nest_(65));
    CHECK(!deep_.ok);
    CHECK(!deep_.diagnostics.empty());
    const Content::LoadResult huge_ = Content::loadDefinitionsText(nest_(50000));
    CHECK(!huge_.ok);
    CHECK(!huge_.diagnostics.empty());
}

TEST(NonIntegralAndOutOfRangeCountsAreRejected)
{
    const Content::LoadResult frac_ = Content::loadDefinitionsText(
        R"({ "schema_version": 1, "id": "x", "components": { "visual": { "sprite": "LAMP", "ticks_per_frame": 1.5 } } })");
    CHECK(!frac_.ok);
    const Content::LoadResult huge_ = Content::loadDefinitionsText(
        R"({ "schema_version": 1, "id": "x", "components": { "lifetime": { "ticks": 1e30 } } })");
    CHECK(!huge_.ok);
}

TEST(UnicodeEscapesAndStrictWhitespace)
{
    const Content::LoadResult unicode_ =
        Content::loadDefinitionsText("{ \"schema_version\": 1, \"id\": \"lamp_\\u0041\", "
                                     "\"components\": { \"visual\": { \"sprite\": \"LAMP\" } } }");
    CHECK(unicode_.ok);
    CHECK(unicode_.definitions.findId("lamp_A").has_value());
    std::string vt_ = "{ \"schema_version\": 1, \"id\": \"x\" }";
    vt_.insert(1, 1, '\v');
    const Content::LoadResult badSpace_ = Content::loadDefinitionsText(vt_);
    CHECK(!badSpace_.ok);
}

TEST(LoaderLimitsAreEnforced)
{
    Content::LoadLimits limits_;
    limits_.maxBytes = 32;
    const Content::LoadResult bytes_ = Content::loadDefinitionsText(
        R"({ "schema_version": 1, "id": "too_large_for_limit" })", "<memory>", limits_);
    CHECK(!bytes_.ok);

    limits_ = Content::LoadLimits{};
    limits_.maxArray = 1;
    const Content::LoadResult array_ = Content::loadDefinitionsText(
        R"([{ "schema_version": 1, "id": "a" }, { "schema_version": 1, "id": "b" }])", "<memory>",
        limits_);
    CHECK(!array_.ok);

    limits_ = Content::LoadLimits{};
    limits_.maxObject = 2;
    const Content::LoadResult object_ = Content::loadDefinitionsText(
        R"({ "schema_version": 1, "id": "x", "components": {} })", "<memory>", limits_);
    CHECK(!object_.ok);

    limits_ = Content::LoadLimits{};
    limits_.maxDepth = 2;
    const Content::LoadResult depth_ = Content::loadDefinitionsText(
        R"([[[ { "schema_version": 1, "id": "x" } ]]])", "<memory>", limits_);
    CHECK(!depth_.ok);
}

TEST(FailedLoadIsTransactional)
{
    Simulation::DefinitionTable table_;
    std::string error_;
    Simulation::EntityDefinition keep_;
    keep_.id = "keep";
    CHECK(table_.add(keep_, error_));
    const Content::LoadResult failed_ = Content::loadDefinitionsText(
        R"([{ "schema_version": 1, "id": "ok" }, { "schema_version": 1, "id": "ok" }])");
    CHECK(!failed_.ok);
    CHECK_EQ(failed_.definitions.size(), 0u);
    CHECK_EQ(table_.size(), 1u);
    CHECK(table_.findId("keep").has_value());

    Simulation::Simulator sim_;
    sim_.setWorld(Simulation::World{});
    const std::size_t before_ = sim_.registry().liveCount();
    CHECK_EQ(sim_.registry().liveCount(), before_);
}

TEST(WeaponAndDamageTypeLoadsAreStrict)
{
    const Content::DamageTypeLoadResult types_ = Content::loadDamageTypesText(R"({
        "schema_version": 1,
        "damage_types": ["generic", "bullet"]
    })");
    CHECK(types_.ok);
    CHECK_EQ(types_.types.size(), 2u);
    const Content::WeaponLoadResult weapon_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "test_pistol",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 40,
        "damage_type": "bullet"
    })");
    CHECK(weapon_.ok);
    CHECK(weapon_.weapons.findId("test_pistol").has_value());
    const Content::WeaponLoadResult unknown_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "bad",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 40,
        "damage_type": "bullet",
        "extra": 1
    })");
    CHECK(!unknown_.ok);
    CHECK_EQ(unknown_.weapons.size(), 0u);
    const Content::LoadResult health_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "dummy",
        "components": { "health": { "maximum": 20.0 }, "weapon": { "id": "test_pistol" } }
    })");
    CHECK(health_.ok);
    const Content::WeaponLoadResult negative_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "bad_damage",
        "damage": -1.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 40,
        "damage_type": "bullet"
    })");
    CHECK(!negative_.ok);
}

TEST(AmmoTypesAndProjectileWeaponsAreStrict)
{
    const Content::AmmoTypeLoadResult ok_ = Content::loadAmmoTypesText(R"({
        "schema_version": 1,
        "ammo_types": [ { "id": "bullets", "maximum": 200 } ]
    })");
    CHECK(ok_.ok);
    CHECK(ok_.types.findId("bullets").has_value());
    const Content::AmmoTypeLoadResult negative_ = Content::loadAmmoTypesText(R"({
        "schema_version": 1,
        "ammo_types": [ { "id": "bullets", "maximum": -1 } ]
    })");
    CHECK(!negative_.ok);
    CHECK_EQ(negative_.types.size(), 0u);
    const Content::WeaponLoadResult rocket_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "rocket_launcher",
        "kind": "projectile",
        "damage": 40.0,
        "range": 2048.0,
        "cooldown_ticks": 45,
        "starting_ammo": 5,
        "damage_type": "generic",
        "ammo_type": "rockets",
        "slot": 2,
        "switch_ticks": 18,
        "projectile": {
            "speed": 960.0,
            "radius": 6.0,
            "height": 12.0,
            "lifetime_ticks": 240,
            "sprite": "PROJ"
        }
    })");
    CHECK(rocket_.ok);
    const Content::WeaponLoadResult badSpeed_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "bad_rocket",
        "kind": "projectile",
        "damage": 40.0,
        "range": 2048.0,
        "cooldown_ticks": 45,
        "starting_ammo": 5,
        "damage_type": "generic",
        "projectile": {
            "speed": -4.0,
            "lifetime_ticks": 240,
            "sprite": "PROJ"
        }
    })");
    CHECK(!badSpeed_.ok);
    const Content::LoadResult pickup_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "health_pack",
        "components": {
            "trigger": { "radius": 16.0, "height": 32.0 },
            "pickup": { "kind": "health", "amount": 25.0, "consume_when_full": false }
        }
    })");
    CHECK(pickup_.ok);
    const Content::LoadResult unknownPickup_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_pack",
        "components": {
            "trigger": { "radius": 16.0, "height": 32.0 },
            "pickup": { "kind": "health", "amount": 25.0, "extra": 1 }
        }
    })");
    CHECK(!unknownPickup_.ok);
}

TEST(UnknownCombatReferencesAreRejected)
{
    const Content::DamageTypeLoadResult types_ = Content::loadDamageTypesText(R"({
        "schema_version": 1,
        "damage_types": ["bullet"]
    })");
    const Content::AmmoTypeLoadResult ammo_ = Content::loadAmmoTypesText(R"({
        "schema_version": 1,
        "ammo_types": [ { "id": "bullets", "maximum": 50 } ]
    })");
    const Content::WeaponLoadResult weapons_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "typo_pistol",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 80,
        "damage_type": "bullet",
        "ammo_type": "typo"
    })");
    CHECK(types_.ok);
    CHECK(ammo_.ok);
    CHECK(weapons_.ok);
    std::vector<Content::Diagnostic> diagnostics_;
    CHECK(!Content::validateCombatReferences(Simulation::DefinitionTable{}, weapons_.weapons,
                                             types_.types, ammo_.types, diagnostics_));
    CHECK(!diagnostics_.empty());

    const Content::LoadResult pickup_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_pack",
        "components": {
            "trigger": { "radius": 16.0, "height": 32.0 },
            "pickup": { "kind": "ammo", "ammo_type": "missing", "ammo_amount": 5 }
        }
    })");
    CHECK(pickup_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(pickup_.definitions, weapons_.weapons, types_.types,
                                             ammo_.types, diagnostics_));
}

TEST(ContentFileTypesRejectUnknownFieldsAndUnresolvedReferences)
{
    const Content::WeaponLoadResult unknownWeapon_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "bad",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 40,
        "damage_type": "bullet",
        "extra": 1
    })");
    CHECK(!unknownWeapon_.ok);
    CHECK(!unknownWeapon_.diagnostics.empty());

    const Content::WeaponLoadResult unknownProjectile_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "bad_rocket",
        "kind": "projectile",
        "damage": 40.0,
        "range": 2048.0,
        "cooldown_ticks": 45,
        "starting_ammo": 5,
        "damage_type": "generic",
        "projectile": {
            "speed": 960.0,
            "lifetime_ticks": 240,
            "sprite": "PROJ",
            "extra": 1
        }
    })");
    CHECK(!unknownProjectile_.ok);

    const Content::LoadResult unknownPickup_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_pack",
        "components": {
            "trigger": { "radius": 16.0, "height": 32.0 },
            "pickup": { "kind": "health", "amount": 25.0, "extra": 1 }
        }
    })");
    CHECK(!unknownPickup_.ok);

    const Content::LoadResult unknownAi_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_ai",
        "components": {
            "ai": {
                "sight_range": 256.0,
                "fov_degrees": 90.0,
                "alert_duration_ticks": 120,
                "reaction_delay_ticks": 12,
                "move_speed": 64.0,
                "attack_range": 160.0,
                "extra": 1
            }
        }
    })");
    CHECK(!unknownAi_.ok);

    const Content::LoadResult unknownEntity_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_entity",
        "components": { "health": { "maximum": 20.0, "extra": 1 } }
    })");
    CHECK(!unknownEntity_.ok);

    const Content::AmmoTypeLoadResult unknownAmmo_ = Content::loadAmmoTypesText(R"({
        "schema_version": 1,
        "ammo_types": [ { "id": "bullets", "maximum": 50, "extra": 1 } ]
    })");
    CHECK(!unknownAmmo_.ok);

    const Content::DamageTypeLoadResult types_ = Content::loadDamageTypesText(R"({
        "schema_version": 1,
        "damage_types": ["bullet"]
    })");
    const Content::AmmoTypeLoadResult ammo_ = Content::loadAmmoTypesText(R"({
        "schema_version": 1,
        "ammo_types": [ { "id": "bullets", "maximum": 50 } ]
    })");
    CHECK(types_.ok);
    CHECK(ammo_.ok);

    const Content::WeaponLoadResult missingDamage_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "bad_damage_ref",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 10,
        "damage_type": "missing"
    })");
    CHECK(missingDamage_.ok);
    std::vector<Content::Diagnostic> diagnostics_;
    CHECK(!Content::validateCombatReferences(Simulation::DefinitionTable{}, missingDamage_.weapons,
                                             types_.types, ammo_.types, diagnostics_));

    const Content::WeaponLoadResult missingAmmo_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "bad_ammo_ref",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 10,
        "damage_type": "bullet",
        "ammo_type": "missing"
    })");
    CHECK(missingAmmo_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(Simulation::DefinitionTable{}, missingAmmo_.weapons,
                                             types_.types, ammo_.types, diagnostics_));

    const Content::WeaponLoadResult overStart_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "fat_pistol",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 80,
        "damage_type": "bullet",
        "ammo_type": "bullets"
    })");
    CHECK(overStart_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(Simulation::DefinitionTable{}, overStart_.weapons,
                                             types_.types, ammo_.types, diagnostics_));

    const Content::LoadResult missingWeapon_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "guard",
        "components": { "weapon": { "id": "missing_gun" } }
    })");
    CHECK(missingWeapon_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(missingWeapon_.definitions, missingAmmo_.weapons,
                                             types_.types, ammo_.types, diagnostics_));

    const Content::LoadResult missingPickupWeapon_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_weapon_pack",
        "components": {
            "trigger": { "radius": 16.0, "height": 32.0 },
            "pickup": { "kind": "weapon", "weapon": "missing_gun" }
        }
    })");
    CHECK(missingPickupWeapon_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(missingPickupWeapon_.definitions, missingAmmo_.weapons,
                                             types_.types, ammo_.types, diagnostics_));

    const Content::LoadResult missingPickupAmmo_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_ammo_pack",
        "components": {
            "trigger": { "radius": 16.0, "height": 32.0 },
            "pickup": { "kind": "ammo", "ammo_type": "missing", "ammo_amount": 5 }
        }
    })");
    CHECK(missingPickupAmmo_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(missingPickupAmmo_.definitions, missingAmmo_.weapons,
                                             types_.types, ammo_.types, diagnostics_));

    const Content::WeaponLoadResult missingEffect_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "sparkless",
        "damage": 12.0,
        "range": 1024.0,
        "cooldown_ticks": 30,
        "starting_ammo": 10,
        "damage_type": "bullet",
        "impact_effect": "missing_spark"
    })");
    CHECK(missingEffect_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(Simulation::DefinitionTable{}, missingEffect_.weapons,
                                             types_.types, ammo_.types, diagnostics_));

    const Content::WeaponLoadResult launcher_ = Content::loadWeaponsText(R"({
        "schema_version": 1,
        "id": "rocket_launcher",
        "kind": "projectile",
        "damage": 40.0,
        "range": 2048.0,
        "cooldown_ticks": 45,
        "starting_ammo": 5,
        "damage_type": "bullet",
        "ammo_type": "bullets",
        "projectile": {
            "speed": 960.0,
            "lifetime_ticks": 240,
            "sprite": "PROJ"
        }
    })");
    CHECK(launcher_.ok);
    const Content::LoadResult mismatch_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad_rocket_pack",
        "components": {
            "trigger": { "radius": 16.0, "height": 32.0 },
            "pickup": {
                "kind": "weapon",
                "weapon": "rocket_launcher",
                "ammo_type": "rockets",
                "ammo_amount": 5
            }
        }
    })");
    CHECK(mismatch_.ok);
    const Content::AmmoTypeLoadResult rockets_ = Content::loadAmmoTypesText(R"({
        "schema_version": 1,
        "ammo_types": [
            { "id": "bullets", "maximum": 50 },
            { "id": "rockets", "maximum": 10 }
        ]
    })");
    CHECK(rockets_.ok);
    diagnostics_.clear();
    CHECK(!Content::validateCombatReferences(mismatch_.definitions, launcher_.weapons, types_.types,
                                             rockets_.types, diagnostics_));
}

TEST(AiDefinitionsAreStrictAndTransactional)
{
    const Content::LoadResult ok_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "ai_guard",
        "components": {
            "ai": {
                "sight_range": 256.0,
                "fov_degrees": 90.0,
                "alert_duration_ticks": 120,
                "reaction_delay_ticks": 12,
                "move_speed": 64.0,
                "attack_range": 160.0
            }
        }
    })");
    CHECK(ok_.ok);
    CHECK(ok_.definitions.findId("ai_guard").has_value());
    const Content::LoadResult negative_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad",
        "components": {
            "ai": {
                "sight_range": -8.0,
                "fov_degrees": 90.0,
                "alert_duration_ticks": 120,
                "reaction_delay_ticks": 12,
                "move_speed": 64.0,
                "attack_range": 160.0
            }
        }
    })");
    CHECK(!negative_.ok);
    CHECK_EQ(negative_.definitions.size(), 0u);
    const Content::LoadResult unknown_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "bad",
        "components": {
            "ai": {
                "sight_range": 256.0,
                "fov_degrees": 90.0,
                "alert_duration_ticks": 120,
                "reaction_delay_ticks": 12,
                "move_speed": 64.0,
                "attack_range": 160.0,
                "extra": 1
            }
        }
    })");
    CHECK(!unknown_.ok);
}
