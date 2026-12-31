// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Content/Definitions.h>

#include "Json.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <ios>
#include <sstream>
#include <string>

namespace Content {
namespace {

void addDiag(std::vector<Diagnostic>& diagnostics, std::string file, std::string path,
             std::string reason)
{
    diagnostics.push_back(Diagnostic{std::move(file), std::move(path), std::move(reason)});
}

const JsonObject* asObject(const JsonValue& value)
{
    return std::get_if<JsonObject>(&value.data);
}

const JsonArray* asArray(const JsonValue& value)
{
    return std::get_if<JsonArray>(&value.data);
}

const std::string* asString(const JsonValue& value)
{
    return std::get_if<std::string>(&value.data);
}

const double* asNumber(const JsonValue& value)
{
    return std::get_if<double>(&value.data);
}

bool rejectUnknown(const JsonObject& object, const std::vector<std::string>& allowed,
                   const std::string& file, const std::string& path,
                   std::vector<Diagnostic>& diagnostics)
{
    bool ok_ = true;
    for (const auto& [key_, value_] : object) {
        (void)value_;
        bool found_ = false;
        for (const std::string& name_ : allowed) {
            if (name_ == key_) {
                found_ = true;
                break;
            }
        }
        if (!found_) {
            addDiag(diagnostics, file, path + "." + key_, "unknown key");
            ok_ = false;
        }
    }
    return ok_;
}

bool readNumber(const JsonObject& object, const char* key, bool required, double& out,
                const std::string& file, const std::string& path,
                std::vector<Diagnostic>& diagnostics)
{
    const auto found_ = object.find(key);
    if (found_ == object.end()) {
        if (required) {
            addDiag(diagnostics, file, path + "." + key, "missing number");
            return false;
        }
        return true;
    }
    const double* number_ = asNumber(found_->second);
    if (number_ == nullptr || !std::isfinite(*number_)) {
        addDiag(diagnostics, file, path + "." + key, "expected a finite number");
        return false;
    }
    out = *number_;
    return true;
}

bool readIntegral(const JsonObject& object, const char* key, bool required, int minValue,
                  int maxValue, int& out, const std::string& file, const std::string& path,
                  std::vector<Diagnostic>& diagnostics)
{
    const auto found_ = object.find(key);
    if (found_ == object.end()) {
        if (required) {
            addDiag(diagnostics, file, path + "." + key, "missing integer");
            return false;
        }
        return true;
    }
    const double* number_ = asNumber(found_->second);
    if (number_ == nullptr || !std::isfinite(*number_) || std::floor(*number_) != *number_ ||
        *number_ < static_cast<double>(minValue) || *number_ > static_cast<double>(maxValue)) {
        addDiag(diagnostics, file, path + "." + key, "expected an integer in range");
        return false;
    }
    out = static_cast<int>(*number_);
    return true;
}

bool readString(const JsonObject& object, const char* key, bool required, std::string& out,
                const std::string& file, const std::string& path,
                std::vector<Diagnostic>& diagnostics)
{
    const auto found_ = object.find(key);
    if (found_ == object.end()) {
        if (required) {
            addDiag(diagnostics, file, path + "." + key, "missing string");
            return false;
        }
        return true;
    }
    const std::string* text_ = asString(found_->second);
    if (text_ == nullptr) {
        addDiag(diagnostics, file, path + "." + key, "expected a string");
        return false;
    }
    out = *text_;
    return true;
}

JsonLimits toJsonLimits(LoadLimits limits)
{
    JsonLimits out_;
    out_.maxDepth = limits.maxDepth;
    out_.maxBytes = limits.maxBytes;
    out_.maxArray = limits.maxArray;
    out_.maxObject = limits.maxObject;
    return out_;
}

bool parseWeapon(const JsonValue& value, const std::string& file, const std::string& path,
                 Simulation::WeaponDefinition& out, std::vector<Diagnostic>& diagnostics)
{
    const JsonObject* object_ = asObject(value);
    if (object_ == nullptr) {
        addDiag(diagnostics, file, path, "weapon must be an object");
        return false;
    }
    if (!rejectUnknown(*object_,
                       {"schema_version", "id", "damage", "range", "cooldown_ticks",
                        "ammo_per_shot", "starting_ammo", "damage_type", "fire_ticks",
                        "impact_effect", "kind", "ammo_type", "slot", "switch_ticks", "projectile"},
                       file, path, diagnostics)) {
        return false;
    }
    const auto version_ = object_->find("schema_version");
    if (version_ == object_->end()) {
        addDiag(diagnostics, file, path + ".schema_version", "missing schema_version");
        return false;
    }
    const double* versionNumber_ = asNumber(version_->second);
    if (versionNumber_ == nullptr || *versionNumber_ != 1.0) {
        addDiag(diagnostics, file, path + ".schema_version", "unsupported schema_version");
        return false;
    }
    if (!readString(*object_, "id", true, out.id, file, path, diagnostics) ||
        !readNumber(*object_, "damage", true, out.damage, file, path, diagnostics) ||
        !readNumber(*object_, "range", true, out.range, file, path, diagnostics) ||
        !readIntegral(*object_, "cooldown_ticks", true, 0, 1'000'000, out.cooldownTicks, file, path,
                      diagnostics) ||
        !readIntegral(*object_, "ammo_per_shot", false, 1, 1000, out.ammoPerShot, file, path,
                      diagnostics) ||
        !readIntegral(*object_, "starting_ammo", true, 0, 1'000'000, out.startingAmmo, file, path,
                      diagnostics) ||
        !readString(*object_, "damage_type", true, out.damageType, file, path, diagnostics) ||
        !readIntegral(*object_, "fire_ticks", false, 1, 1024, out.fireTicks, file, path,
                      diagnostics) ||
        !readString(*object_, "impact_effect", false, out.impactEffect, file, path, diagnostics) ||
        !readString(*object_, "ammo_type", false, out.ammoType, file, path, diagnostics) ||
        !readIntegral(*object_, "slot", false, 0, 9, out.slot, file, path, diagnostics) ||
        !readIntegral(*object_, "switch_ticks", false, 0, 1'000'000, out.switchTicks, file, path,
                      diagnostics)) {
        return false;
    }
    std::string kind_;
    if (!readString(*object_, "kind", false, kind_, file, path, diagnostics)) {
        return false;
    }
    if (!kind_.empty()) {
        if (kind_ == "hitscan") {
            out.kind = Simulation::WeaponKind::Hitscan;
        } else if (kind_ == "projectile") {
            out.kind = Simulation::WeaponKind::Projectile;
        } else {
            addDiag(diagnostics, file, path + ".kind", "unknown weapon kind");
            return false;
        }
    }
    if (const auto projectile_ = object_->find("projectile"); projectile_ != object_->end()) {
        const JsonObject* body_ = asObject(projectile_->second);
        if (body_ == nullptr) {
            addDiag(diagnostics, file, path + ".projectile", "projectile must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"speed", "radius", "height", "lifetime_ticks", "sprite"}, file,
                           path + ".projectile", diagnostics)) {
            return false;
        }
        if (!readNumber(*body_, "speed", true, out.projectile.speed, file, path + ".projectile",
                        diagnostics) ||
            !readNumber(*body_, "radius", false, out.projectile.radius, file, path + ".projectile",
                        diagnostics) ||
            !readNumber(*body_, "height", false, out.projectile.height, file, path + ".projectile",
                        diagnostics) ||
            !readIntegral(*body_, "lifetime_ticks", true, 1, 1'000'000,
                          out.projectile.lifetimeTicks, file, path + ".projectile", diagnostics) ||
            !readString(*body_, "sprite", true, out.projectile.sprite, file, path + ".projectile",
                        diagnostics)) {
            return false;
        }
        out.kind = Simulation::WeaponKind::Projectile;
    }
    std::string error_;
    if (!Simulation::weaponDefinitionValid(out, error_)) {
        addDiag(diagnostics, file, path, error_);
        return false;
    }
    return true;
}

bool ingestWeapons(const JsonValue& value, const std::string& file, WeaponLoadResult& result)
{
    if (const JsonArray* array_ = asArray(value)) {
        for (std::size_t i_ = 0; i_ < array_->size(); ++i_) {
            Simulation::WeaponDefinition weapon_;
            const std::string path_ = "$[" + std::to_string(i_) + "]";
            if (!parseWeapon((*array_)[i_], file, path_, weapon_, result.diagnostics)) {
                return false;
            }
            std::string error_;
            if (!result.weapons.add(std::move(weapon_), error_)) {
                addDiag(result.diagnostics, file, path_ + ".id", error_);
                return false;
            }
        }
        return true;
    }
    const JsonObject* object_ = asObject(value);
    if (object_ != nullptr && object_->find("weapons") != object_->end()) {
        if (!rejectUnknown(*object_, {"schema_version", "weapons"}, file, "$",
                           result.diagnostics)) {
            return false;
        }
        const auto version_ = object_->find("schema_version");
        if (version_ == object_->end() || asNumber(version_->second) == nullptr ||
            *asNumber(version_->second) != 1.0) {
            addDiag(result.diagnostics, file, "$.schema_version",
                    "missing or unsupported schema_version");
            return false;
        }
        const JsonArray* array_ = asArray(object_->at("weapons"));
        if (array_ == nullptr) {
            addDiag(result.diagnostics, file, "$.weapons", "weapons must be an array");
            return false;
        }
        JsonValue wrapped_;
        wrapped_.data = *array_;
        return ingestWeapons(wrapped_, file, result);
    }
    Simulation::WeaponDefinition weapon_;
    if (!parseWeapon(value, file, "$", weapon_, result.diagnostics)) {
        return false;
    }
    std::string error_;
    if (!result.weapons.add(std::move(weapon_), error_)) {
        addDiag(result.diagnostics, file, "$.id", error_);
        return false;
    }
    return true;
}

std::string readFile(const std::filesystem::path& path, LoadLimits limits, std::string& error)
{
    std::ifstream in_(path, std::ios::binary);
    if (!in_) {
        error = "could not open file";
        return {};
    }
    in_.seekg(0, std::ios::end);
    const std::streamoff size_ = in_.tellg();
    if (size_ < 0 || static_cast<std::size_t>(size_) > limits.maxBytes) {
        error = "document exceeds maximum size";
        return {};
    }
    in_.seekg(0, std::ios::beg);
    std::ostringstream buffer_;
    buffer_ << in_.rdbuf();
    return buffer_.str();
}

} // namespace

WeaponLoadResult loadWeaponsText(std::string_view text, std::string_view fileName,
                                 LoadLimits limits)
{
    WeaponLoadResult staged_;
    if (text.size() > limits.maxBytes) {
        addDiag(staged_.diagnostics, std::string(fileName), "$", "document exceeds maximum size");
        return staged_;
    }
    const JsonParse parsed_ = parseJson(text, toJsonLimits(limits));
    if (!parsed_.ok) {
        addDiag(staged_.diagnostics, std::string(fileName), parsed_.path, parsed_.reason);
        return staged_;
    }
    staged_.ok = ingestWeapons(parsed_.value, std::string(fileName), staged_);
    if (!staged_.ok) {
        staged_.weapons.clear();
        if (staged_.diagnostics.empty()) {
            addDiag(staged_.diagnostics, std::string(fileName), "$", "weapon load failed");
        }
    }
    return staged_;
}

WeaponLoadResult loadWeaponsFile(const std::filesystem::path& path, LoadLimits limits)
{
    std::string error_;
    const std::string text_ = readFile(path, limits, error_);
    if (!error_.empty()) {
        WeaponLoadResult result_;
        addDiag(result_.diagnostics, path.string(), "$", error_);
        return result_;
    }
    return loadWeaponsText(text_, path.string(), limits);
}

WeaponLoadResult loadWeaponsDirectory(const std::filesystem::path& directory, LoadLimits limits)
{
    WeaponLoadResult staged_;
    staged_.ok = true;
    std::error_code error_;
    if (!std::filesystem::exists(directory, error_)) {
        addDiag(staged_.diagnostics, directory.string(), "$", "directory does not exist");
        staged_.ok = false;
        return staged_;
    }
    std::vector<std::filesystem::path> files_;
    for (const auto& entry_ : std::filesystem::directory_iterator(directory, error_)) {
        if (entry_.path().extension() == ".json") {
            files_.push_back(entry_.path());
        }
    }
    std::sort(files_.begin(), files_.end());
    for (const auto& file_ : files_) {
        WeaponLoadResult one_ = loadWeaponsFile(file_, limits);
        if (!one_.ok) {
            staged_.ok = false;
            staged_.diagnostics.insert(staged_.diagnostics.end(), one_.diagnostics.begin(),
                                       one_.diagnostics.end());
            continue;
        }
        for (const Simulation::WeaponDefinition& weapon_ : one_.weapons.weapons()) {
            std::string addError_;
            if (!staged_.weapons.add(weapon_, addError_)) {
                addDiag(staged_.diagnostics, file_.string(), "$.id", addError_);
                staged_.ok = false;
            }
        }
    }
    if (!staged_.ok) {
        staged_.weapons.clear();
    }
    return staged_;
}

DamageTypeLoadResult loadDamageTypesText(std::string_view text, std::string_view fileName,
                                         LoadLimits limits)
{
    DamageTypeLoadResult staged_;
    if (text.size() > limits.maxBytes) {
        addDiag(staged_.diagnostics, std::string(fileName), "$", "document exceeds maximum size");
        return staged_;
    }
    const JsonParse parsed_ = parseJson(text, toJsonLimits(limits));
    if (!parsed_.ok) {
        addDiag(staged_.diagnostics, std::string(fileName), parsed_.path, parsed_.reason);
        return staged_;
    }
    const JsonObject* object_ = asObject(parsed_.value);
    if (object_ == nullptr) {
        addDiag(staged_.diagnostics, std::string(fileName), "$", "damage types must be an object");
        return staged_;
    }
    if (!rejectUnknown(*object_, {"schema_version", "damage_types"}, std::string(fileName), "$",
                       staged_.diagnostics)) {
        return staged_;
    }
    const auto version_ = object_->find("schema_version");
    if (version_ == object_->end() || asNumber(version_->second) == nullptr ||
        *asNumber(version_->second) != 1.0) {
        addDiag(staged_.diagnostics, std::string(fileName), "$.schema_version",
                "missing or unsupported schema_version");
        return staged_;
    }
    const auto types_ = object_->find("damage_types");
    if (types_ == object_->end()) {
        addDiag(staged_.diagnostics, std::string(fileName), "$.damage_types",
                "missing damage_types");
        return staged_;
    }
    const JsonArray* array_ = asArray(types_->second);
    if (array_ == nullptr) {
        addDiag(staged_.diagnostics, std::string(fileName), "$.damage_types",
                "damage_types must be an array");
        return staged_;
    }
    for (std::size_t i_ = 0; i_ < array_->size(); ++i_) {
        const std::string* name_ = asString((*array_)[i_]);
        if (name_ == nullptr) {
            addDiag(staged_.diagnostics, std::string(fileName),
                    "$.damage_types[" + std::to_string(i_) + "]", "expected a string");
            staged_.types.clear();
            return staged_;
        }
        std::string error_;
        if (!staged_.types.add(*name_, error_)) {
            addDiag(staged_.diagnostics, std::string(fileName),
                    "$.damage_types[" + std::to_string(i_) + "]", error_);
            staged_.types.clear();
            return staged_;
        }
    }
    staged_.ok = true;
    return staged_;
}

DamageTypeLoadResult loadDamageTypesFile(const std::filesystem::path& path, LoadLimits limits)
{
    std::string error_;
    const std::string text_ = readFile(path, limits, error_);
    if (!error_.empty()) {
        DamageTypeLoadResult result_;
        addDiag(result_.diagnostics, path.string(), "$", error_);
        return result_;
    }
    return loadDamageTypesText(text_, path.string(), limits);
}

AmmoTypeLoadResult loadAmmoTypesText(std::string_view text, std::string_view fileName,
                                     LoadLimits limits)
{
    AmmoTypeLoadResult staged_;
    if (text.size() > limits.maxBytes) {
        addDiag(staged_.diagnostics, std::string(fileName), "$", "document exceeds maximum size");
        return staged_;
    }
    const JsonParse parsed_ = parseJson(text, toJsonLimits(limits));
    if (!parsed_.ok) {
        addDiag(staged_.diagnostics, std::string(fileName), parsed_.path, parsed_.reason);
        return staged_;
    }
    const JsonObject* object_ = asObject(parsed_.value);
    if (object_ == nullptr) {
        addDiag(staged_.diagnostics, std::string(fileName), "$", "ammo types must be an object");
        return staged_;
    }
    if (!rejectUnknown(*object_, {"schema_version", "ammo_types"}, std::string(fileName), "$",
                       staged_.diagnostics)) {
        return staged_;
    }
    const auto version_ = object_->find("schema_version");
    if (version_ == object_->end() || asNumber(version_->second) == nullptr ||
        *asNumber(version_->second) != 1.0) {
        addDiag(staged_.diagnostics, std::string(fileName), "$.schema_version",
                "missing or unsupported schema_version");
        return staged_;
    }
    const auto types_ = object_->find("ammo_types");
    if (types_ == object_->end()) {
        addDiag(staged_.diagnostics, std::string(fileName), "$.ammo_types", "missing ammo_types");
        return staged_;
    }
    const JsonArray* array_ = asArray(types_->second);
    if (array_ == nullptr) {
        addDiag(staged_.diagnostics, std::string(fileName), "$.ammo_types",
                "ammo_types must be an array");
        return staged_;
    }
    for (std::size_t i_ = 0; i_ < array_->size(); ++i_) {
        const std::string path_ = "$.ammo_types[" + std::to_string(i_) + "]";
        const JsonObject* body_ = asObject((*array_)[i_]);
        if (body_ == nullptr) {
            addDiag(staged_.diagnostics, std::string(fileName), path_,
                    "ammo type must be an object");
            staged_.types.clear();
            return staged_;
        }
        if (!rejectUnknown(*body_, {"id", "maximum"}, std::string(fileName), path_,
                           staged_.diagnostics)) {
            staged_.types.clear();
            return staged_;
        }
        Simulation::AmmoTypeDefinition type_;
        if (!readString(*body_, "id", true, type_.id, std::string(fileName), path_,
                        staged_.diagnostics) ||
            !readIntegral(*body_, "maximum", true, 1, 1'000'000, type_.maximum,
                          std::string(fileName), path_, staged_.diagnostics)) {
            staged_.types.clear();
            return staged_;
        }
        std::string error_;
        if (!staged_.types.add(std::move(type_), error_)) {
            addDiag(staged_.diagnostics, std::string(fileName), path_ + ".id", error_);
            staged_.types.clear();
            return staged_;
        }
    }
    staged_.ok = true;
    return staged_;
}

AmmoTypeLoadResult loadAmmoTypesFile(const std::filesystem::path& path, LoadLimits limits)
{
    std::string error_;
    const std::string text_ = readFile(path, limits, error_);
    if (!error_.empty()) {
        AmmoTypeLoadResult result_;
        addDiag(result_.diagnostics, path.string(), "$", error_);
        return result_;
    }
    return loadAmmoTypesText(text_, path.string(), limits);
}

bool validateCombatReferences(const Simulation::DefinitionTable& definitions,
                              const Simulation::WeaponTable& weapons,
                              const Simulation::DamageTypeTable& damageTypes,
                              const Simulation::AmmoTypeTable& ammoTypes,
                              std::vector<Diagnostic>& diagnostics)
{
    bool ok_ = true;
    for (const Simulation::WeaponDefinition& weapon_ : weapons.weapons()) {
        if (!damageTypes.findId(weapon_.damageType)) {
            addDiag(diagnostics, weapon_.id, "damage_type",
                    "unknown damage type '" + weapon_.damageType + "'");
            ok_ = false;
        }
        if (!weapon_.ammoType.empty() && !ammoTypes.findId(weapon_.ammoType)) {
            addDiag(diagnostics, weapon_.id, "ammo_type",
                    "unknown ammo type '" + weapon_.ammoType + "'");
            ok_ = false;
        } else if (!weapon_.ammoType.empty()) {
            if (const Simulation::AmmoTypeDefinition* type_ =
                    ammoTypes.find(*ammoTypes.findId(weapon_.ammoType))) {
                if (weapon_.startingAmmo > type_->maximum) {
                    addDiag(diagnostics, weapon_.id, "starting_ammo",
                            "starting_ammo exceeds ammo type maximum");
                    ok_ = false;
                }
            }
        }
        if (!weapon_.impactEffect.empty() && !definitions.findId(weapon_.impactEffect)) {
            addDiag(diagnostics, weapon_.id, "impact_effect",
                    "unknown impact effect '" + weapon_.impactEffect + "'");
            ok_ = false;
        }
    }
    for (const Simulation::EntityDefinition& definition_ : definitions.definitions()) {
        if (definition_.weapon && !weapons.findId(definition_.weapon->id)) {
            addDiag(diagnostics, definition_.id, "weapon.id",
                    "unknown weapon '" + definition_.weapon->id + "'");
            ok_ = false;
        }
        if (!definition_.pickup) {
            continue;
        }
        if (!definition_.pickup->weapon.empty() && !weapons.findId(definition_.pickup->weapon)) {
            addDiag(diagnostics, definition_.id, "pickup.weapon",
                    "unknown weapon '" + definition_.pickup->weapon + "'");
            ok_ = false;
        }
        if (!definition_.pickup->ammoType.empty() &&
            !ammoTypes.findId(definition_.pickup->ammoType)) {
            addDiag(diagnostics, definition_.id, "pickup.ammo_type",
                    "unknown ammo type '" + definition_.pickup->ammoType + "'");
            ok_ = false;
        }
        if (definition_.pickup->kind == Simulation::PickupKind::Weapon &&
            !definition_.pickup->ammoType.empty()) {
            if (const auto weaponId_ = weapons.findId(definition_.pickup->weapon)) {
                if (const Simulation::WeaponDefinition* weapon_ = weapons.find(*weaponId_)) {
                    if (!weapon_->ammoType.empty() &&
                        weapon_->ammoType != definition_.pickup->ammoType) {
                        addDiag(diagnostics, definition_.id, "pickup.ammo_type",
                                "pickup ammo type does not match the weapon ammo type");
                        ok_ = false;
                    }
                }
            }
        }
    }
    return ok_;
}

} // namespace Content
