// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Content/Definitions.h>

#include "Json.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <ios>
#include <sstream>

namespace Content {
namespace {

void addDiag(LoadResult& result, std::string file, std::string path, std::string reason)
{
    result.diagnostics.push_back(Diagnostic{std::move(file), std::move(path), std::move(reason)});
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

const bool* asBool(const JsonValue& value)
{
    return std::get_if<bool>(&value.data);
}

bool rejectUnknown(const JsonObject& object, const std::vector<std::string>& allowed,
                   const std::string& file, const std::string& path, LoadResult& result)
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
            addDiag(result, file, path + "." + key_, "unknown key");
            ok_ = false;
        }
    }
    return ok_;
}

bool readNumber(const JsonObject& object, const char* key, bool required, double& out,
                const std::string& file, const std::string& path, LoadResult& result)
{
    const auto found_ = object.find(key);
    if (found_ == object.end()) {
        if (required) {
            addDiag(result, file, path + "." + key, "missing number");
            return false;
        }
        return true;
    }
    const double* number_ = asNumber(found_->second);
    if (number_ == nullptr || !std::isfinite(*number_)) {
        addDiag(result, file, path + "." + key, "expected a finite number");
        return false;
    }
    out = *number_;
    return true;
}

bool readIntegral(const JsonObject& object, const char* key, bool required, int minValue,
                  int maxValue, int& out, const std::string& file, const std::string& path,
                  LoadResult& result)
{
    const auto found_ = object.find(key);
    if (found_ == object.end()) {
        if (required) {
            addDiag(result, file, path + "." + key, "missing integer");
            return false;
        }
        return true;
    }
    const double* number_ = asNumber(found_->second);
    if (number_ == nullptr || !std::isfinite(*number_) || std::floor(*number_) != *number_ ||
        *number_ < static_cast<double>(minValue) || *number_ > static_cast<double>(maxValue)) {
        addDiag(result, file, path + "." + key, "expected an integer in range");
        return false;
    }
    out = static_cast<int>(*number_);
    return true;
}

bool readBool(const JsonObject& object, const char* key, bool required, bool& out,
              const std::string& file, const std::string& path, LoadResult& result)
{
    const auto found_ = object.find(key);
    if (found_ == object.end()) {
        if (required) {
            addDiag(result, file, path + "." + key, "missing boolean");
            return false;
        }
        return true;
    }
    const bool* flag_ = asBool(found_->second);
    if (flag_ == nullptr) {
        addDiag(result, file, path + "." + key, "expected a boolean");
        return false;
    }
    out = *flag_;
    return true;
}

bool readString(const JsonObject& object, const char* key, bool required, std::string& out,
                const std::string& file, const std::string& path, LoadResult& result)
{
    const auto found_ = object.find(key);
    if (found_ == object.end()) {
        if (required) {
            addDiag(result, file, path + "." + key, "missing string");
            return false;
        }
        return true;
    }
    const std::string* text_ = asString(found_->second);
    if (text_ == nullptr) {
        addDiag(result, file, path + "." + key, "expected a string");
        return false;
    }
    out = *text_;
    return true;
}

bool parseDefinition(const JsonValue& value, const std::string& file, const std::string& path,
                     Simulation::EntityDefinition& out, LoadResult& result)
{
    const JsonObject* object_ = asObject(value);
    if (object_ == nullptr) {
        addDiag(result, file, path, "definition must be an object");
        return false;
    }
    if (!rejectUnknown(*object_, {"schema_version", "id", "components"}, file, path, result)) {
        return false;
    }
    const auto version_ = object_->find("schema_version");
    if (version_ == object_->end()) {
        addDiag(result, file, path + ".schema_version", "missing schema_version");
        return false;
    }
    const double* versionNumber_ = asNumber(version_->second);
    if (versionNumber_ == nullptr || *versionNumber_ != 1.0) {
        addDiag(result, file, path + ".schema_version", "unsupported schema_version");
        return false;
    }
    if (!readString(*object_, "id", true, out.id, file, path, result)) {
        return false;
    }
    const auto components_ = object_->find("components");
    if (components_ == object_->end()) {
        return true;
    }
    const JsonObject* comps_ = asObject(components_->second);
    if (comps_ == nullptr) {
        addDiag(result, file, path + ".components", "components must be an object");
        return false;
    }
    if (!rejectUnknown(*comps_,
                       {"collider", "motion", "visual", "lifetime", "trigger", "attach", "script",
                        "health", "weapon", "ai", "pickup"},
                       file, path + ".components", result)) {
        return false;
    }
    if (const auto collider_ = comps_->find("collider"); collider_ != comps_->end()) {
        const JsonObject* body_ = asObject(collider_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.collider", "collider must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"radius", "height", "solid", "overlap"}, file,
                           path + ".components.collider", result)) {
            return false;
        }
        Simulation::ColliderDef def_;
        if (!readNumber(*body_, "radius", true, def_.radius, file, path + ".components.collider",
                        result) ||
            !readNumber(*body_, "height", true, def_.height, file, path + ".components.collider",
                        result) ||
            !readBool(*body_, "solid", false, def_.solid, file, path + ".components.collider",
                      result) ||
            !readBool(*body_, "overlap", false, def_.overlap, file, path + ".components.collider",
                      result)) {
            return false;
        }
        out.collider = def_;
    }
    if (const auto motion_ = comps_->find("motion"); motion_ != comps_->end()) {
        const JsonObject* body_ = asObject(motion_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.motion", "motion must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"gravity"}, file, path + ".components.motion", result)) {
            return false;
        }
        Simulation::MotionDef def_;
        if (!readBool(*body_, "gravity", false, def_.gravity, file, path + ".components.motion",
                      result)) {
            return false;
        }
        out.motion = def_;
    }
    if (const auto visual_ = comps_->find("visual"); visual_ != comps_->end()) {
        const JsonObject* body_ = asObject(visual_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.visual", "visual must be an object");
            return false;
        }
        if (!rejectUnknown(*body_,
                           {"sprite", "animation", "full_bright", "ticks_per_frame", "frame_count"},
                           file, path + ".components.visual", result)) {
            return false;
        }
        Simulation::VisualDef def_;
        if (!readString(*body_, "sprite", true, def_.sprite, file, path + ".components.visual",
                        result) ||
            !readString(*body_, "animation", false, def_.animation, file,
                        path + ".components.visual", result) ||
            !readBool(*body_, "full_bright", false, def_.fullBright, file,
                      path + ".components.visual", result) ||
            !readIntegral(*body_, "ticks_per_frame", false, 1, 1024, def_.ticksPerFrame, file,
                          path + ".components.visual", result) ||
            !readIntegral(*body_, "frame_count", false, 1, 256, def_.frameCount, file,
                          path + ".components.visual", result)) {
            return false;
        }
        out.visual = def_;
    }
    if (const auto lifetime_ = comps_->find("lifetime"); lifetime_ != comps_->end()) {
        const JsonObject* body_ = asObject(lifetime_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.lifetime", "lifetime must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"ticks"}, file, path + ".components.lifetime", result)) {
            return false;
        }
        int ticks_ = 0;
        if (!readIntegral(*body_, "ticks", true, 1, 1'000'000, ticks_, file,
                          path + ".components.lifetime", result)) {
            return false;
        }
        out.lifetime = Simulation::LifetimeDef{ticks_};
    }
    if (const auto trigger_ = comps_->find("trigger"); trigger_ != comps_->end()) {
        const JsonObject* body_ = asObject(trigger_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.trigger", "trigger must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"radius", "height", "stay"}, file, path + ".components.trigger",
                           result)) {
            return false;
        }
        Simulation::TriggerDef def_;
        if (!readNumber(*body_, "radius", true, def_.radius, file, path + ".components.trigger",
                        result) ||
            !readNumber(*body_, "height", true, def_.height, file, path + ".components.trigger",
                        result) ||
            !readBool(*body_, "stay", false, def_.stay, file, path + ".components.trigger",
                      result)) {
            return false;
        }
        out.trigger = def_;
    }
    if (const auto attach_ = comps_->find("attach"); attach_ != comps_->end()) {
        const JsonObject* body_ = asObject(attach_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.attach", "attach must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"floor"}, file, path + ".components.attach", result)) {
            return false;
        }
        Simulation::AttachDef def_;
        if (!readBool(*body_, "floor", false, def_.floor, file, path + ".components.attach",
                      result)) {
            return false;
        }
        out.attach = def_;
    }
    if (const auto script_ = comps_->find("script"); script_ != comps_->end()) {
        const JsonObject* body_ = asObject(script_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.script", "script must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"kind", "speed", "points"}, file, path + ".components.script",
                           result)) {
            return false;
        }
        Simulation::ScriptDef def_;
        std::string kind_;
        if (!readString(*body_, "kind", true, kind_, file, path + ".components.script", result) ||
            !readNumber(*body_, "speed", false, def_.speed, file, path + ".components.script",
                        result)) {
            return false;
        }
        if (kind_ == "patrol") {
            def_.kind = Simulation::ScriptKind::Patrol;
        } else {
            addDiag(result, file, path + ".components.script.kind", "unknown script kind");
            return false;
        }
        const auto points_ = body_->find("points");
        if (points_ == body_->end()) {
            addDiag(result, file, path + ".components.script.points", "missing points");
            return false;
        }
        const JsonArray* array_ = asArray(points_->second);
        if (array_ == nullptr) {
            addDiag(result, file, path + ".components.script.points", "points must be an array");
            return false;
        }
        for (std::size_t i_ = 0; i_ < array_->size(); ++i_) {
            const JsonArray* pair_ = asArray((*array_)[i_]);
            if (pair_ == nullptr || pair_->size() != 2) {
                addDiag(result, file, path + ".components.script.points",
                        "each point must be [x, y]");
                return false;
            }
            const double* x_ = asNumber((*pair_)[0]);
            const double* y_ = asNumber((*pair_)[1]);
            if (x_ == nullptr || y_ == nullptr) {
                addDiag(result, file, path + ".components.script.points",
                        "point values must be numbers");
                return false;
            }
            def_.points.push_back({*x_, *y_});
        }
        out.script = def_;
    }
    if (const auto health_ = comps_->find("health"); health_ != comps_->end()) {
        const JsonObject* body_ = asObject(health_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.health", "health must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"maximum", "death_animation", "death_sprite"}, file,
                           path + ".components.health", result)) {
            return false;
        }
        Simulation::HealthDef def_;
        if (!readNumber(*body_, "maximum", true, def_.maximum, file, path + ".components.health",
                        result) ||
            !readString(*body_, "death_animation", false, def_.deathAnimation, file,
                        path + ".components.health", result) ||
            !readString(*body_, "death_sprite", false, def_.deathSprite, file,
                        path + ".components.health", result)) {
            return false;
        }
        out.health = def_;
    }
    if (const auto weapon_ = comps_->find("weapon"); weapon_ != comps_->end()) {
        const JsonObject* body_ = asObject(weapon_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.weapon", "weapon must be an object");
            return false;
        }
        if (!rejectUnknown(*body_, {"id"}, file, path + ".components.weapon", result)) {
            return false;
        }
        Simulation::WeaponDefRef def_;
        if (!readString(*body_, "id", true, def_.id, file, path + ".components.weapon", result)) {
            return false;
        }
        out.weapon = def_;
    }
    if (const auto ai_ = comps_->find("ai"); ai_ != comps_->end()) {
        const JsonObject* body_ = asObject(ai_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.ai", "ai must be an object");
            return false;
        }
        if (!rejectUnknown(*body_,
                           {"sight_range", "fov_degrees", "alert_duration_ticks",
                            "reaction_delay_ticks", "move_speed", "attack_range", "eye_height",
                            "feeler_length"},
                           file, path + ".components.ai", result)) {
            return false;
        }
        Simulation::AiDef def_;
        if (!readNumber(*body_, "sight_range", true, def_.sightRange, file, path + ".components.ai",
                        result) ||
            !readNumber(*body_, "fov_degrees", true, def_.fovDegrees, file, path + ".components.ai",
                        result) ||
            !readIntegral(*body_, "alert_duration_ticks", true, 0, 1'000'000,
                          def_.alertDurationTicks, file, path + ".components.ai", result) ||
            !readIntegral(*body_, "reaction_delay_ticks", true, 0, 1'000'000,
                          def_.reactionDelayTicks, file, path + ".components.ai", result) ||
            !readNumber(*body_, "move_speed", true, def_.moveSpeed, file, path + ".components.ai",
                        result) ||
            !readNumber(*body_, "attack_range", true, def_.attackRange, file,
                        path + ".components.ai", result) ||
            !readNumber(*body_, "eye_height", false, def_.eyeHeight, file, path + ".components.ai",
                        result) ||
            !readNumber(*body_, "feeler_length", false, def_.feelerLength, file,
                        path + ".components.ai", result)) {
            return false;
        }
        out.ai = def_;
    }
    if (const auto pickup_ = comps_->find("pickup"); pickup_ != comps_->end()) {
        const JsonObject* body_ = asObject(pickup_->second);
        if (body_ == nullptr) {
            addDiag(result, file, path + ".components.pickup", "pickup must be an object");
            return false;
        }
        if (!rejectUnknown(*body_,
                           {"kind", "amount", "ammo_amount", "maximum", "ammo_maximum",
                            "consume_when_full", "overheal", "weapon", "ammo_type"},
                           file, path + ".components.pickup", result)) {
            return false;
        }
        Simulation::PickupDef def_;
        std::string kind_;
        if (!readString(*body_, "kind", true, kind_, file, path + ".components.pickup", result) ||
            !readNumber(*body_, "amount", false, def_.amount, file, path + ".components.pickup",
                        result) ||
            !readIntegral(*body_, "ammo_amount", false, 0, 1'000'000, def_.ammoAmount, file,
                          path + ".components.pickup", result) ||
            !readNumber(*body_, "maximum", false, def_.maximum, file, path + ".components.pickup",
                        result) ||
            !readIntegral(*body_, "ammo_maximum", false, 0, 1'000'000, def_.ammoMaximum, file,
                          path + ".components.pickup", result) ||
            !readBool(*body_, "consume_when_full", false, def_.consumeWhenFull, file,
                      path + ".components.pickup", result) ||
            !readBool(*body_, "overheal", false, def_.overheal, file, path + ".components.pickup",
                      result) ||
            !readString(*body_, "weapon", false, def_.weapon, file, path + ".components.pickup",
                        result) ||
            !readString(*body_, "ammo_type", false, def_.ammoType, file,
                        path + ".components.pickup", result)) {
            return false;
        }
        if (kind_ == "health") {
            def_.kind = Simulation::PickupKind::Health;
        } else if (kind_ == "ammo") {
            def_.kind = Simulation::PickupKind::Ammo;
        } else if (kind_ == "weapon") {
            def_.kind = Simulation::PickupKind::Weapon;
        } else {
            addDiag(result, file, path + ".components.pickup.kind", "unknown pickup kind");
            return false;
        }
        out.pickup = def_;
    }
    std::string error_;
    if (!Simulation::definitionValid(out, error_)) {
        addDiag(result, file, path, error_);
        return false;
    }
    return true;
}

bool ingestValue(const JsonValue& value, const std::string& file, LoadResult& result)
{
    if (const JsonArray* array_ = asArray(value)) {
        for (std::size_t i_ = 0; i_ < array_->size(); ++i_) {
            Simulation::EntityDefinition definition_;
            const std::string path_ = "$[" + std::to_string(i_) + "]";
            if (!parseDefinition((*array_)[i_], file, path_, definition_, result)) {
                return false;
            }
            std::string error_;
            if (!result.definitions.add(std::move(definition_), error_)) {
                addDiag(result, file, path_ + ".id", error_);
                return false;
            }
        }
        return true;
    }
    const JsonObject* object_ = asObject(value);
    if (object_ != nullptr && object_->find("definitions") != object_->end()) {
        if (!rejectUnknown(*object_, {"schema_version", "definitions"}, file, "$", result)) {
            return false;
        }
        const auto version_ = object_->find("schema_version");
        if (version_ == object_->end() || asNumber(version_->second) == nullptr ||
            *asNumber(version_->second) != 1.0) {
            addDiag(result, file, "$.schema_version", "missing or unsupported schema_version");
            return false;
        }
        const JsonArray* array_ = asArray(object_->at("definitions"));
        if (array_ == nullptr) {
            addDiag(result, file, "$.definitions", "definitions must be an array");
            return false;
        }
        JsonValue wrapped_;
        wrapped_.data = *array_;
        return ingestValue(wrapped_, file, result);
    }
    Simulation::EntityDefinition definition_;
    if (!parseDefinition(value, file, "$", definition_, result)) {
        return false;
    }
    std::string error_;
    if (!result.definitions.add(std::move(definition_), error_)) {
        addDiag(result, file, "$.id", error_);
        return false;
    }
    return true;
}

} // namespace

JsonLimits toJsonLimits(LoadLimits limits)
{
    JsonLimits out_;
    out_.maxDepth = limits.maxDepth;
    out_.maxBytes = limits.maxBytes;
    out_.maxArray = limits.maxArray;
    out_.maxObject = limits.maxObject;
    return out_;
}

LoadResult loadDefinitionsText(std::string_view text, std::string_view fileName, LoadLimits limits)
{
    LoadResult staged_;
    if (text.size() > limits.maxBytes) {
        addDiag(staged_, std::string(fileName), "$", "document exceeds maximum size");
        return staged_;
    }
    const JsonParse parsed_ = parseJson(text, toJsonLimits(limits));
    if (!parsed_.ok) {
        addDiag(staged_, std::string(fileName), parsed_.path, parsed_.reason);
        return staged_;
    }
    staged_.ok = ingestValue(parsed_.value, std::string(fileName), staged_);
    if (!staged_.ok) {
        staged_.definitions.clear();
        if (staged_.diagnostics.empty()) {
            addDiag(staged_, std::string(fileName), "$", "definition load failed");
        }
    }
    return staged_;
}

LoadResult loadDefinitionsFile(const std::filesystem::path& path, LoadLimits limits)
{
    std::ifstream in_(path, std::ios::binary);
    if (!in_) {
        LoadResult result_;
        addDiag(result_, path.string(), "$", "could not open file");
        return result_;
    }
    in_.seekg(0, std::ios::end);
    const std::streamoff size_ = in_.tellg();
    if (size_ < 0 || static_cast<std::size_t>(size_) > limits.maxBytes) {
        LoadResult result_;
        addDiag(result_, path.string(), "$", "document exceeds maximum size");
        return result_;
    }
    in_.seekg(0, std::ios::beg);
    std::ostringstream buffer_;
    buffer_ << in_.rdbuf();
    return loadDefinitionsText(buffer_.str(), path.string(), limits);
}

LoadResult loadDefinitionsDirectory(const std::filesystem::path& directory, LoadLimits limits)
{
    LoadResult staged_;
    staged_.ok = true;
    std::error_code error_;
    if (!std::filesystem::exists(directory, error_)) {
        addDiag(staged_, directory.string(), "$", "directory does not exist");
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
        LoadResult one_ = loadDefinitionsFile(file_, limits);
        if (!one_.ok) {
            staged_.ok = false;
            staged_.diagnostics.insert(staged_.diagnostics.end(), one_.diagnostics.begin(),
                                       one_.diagnostics.end());
            continue;
        }
        for (const Simulation::EntityDefinition& definition_ : one_.definitions.definitions()) {
            std::string addError_;
            if (!staged_.definitions.add(definition_, addError_)) {
                addDiag(staged_, file_.string(), "$.id", addError_);
                staged_.ok = false;
            }
        }
    }
    if (!staged_.ok) {
        staged_.definitions.clear();
    }
    return staged_;
}

} // namespace Content
