// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Combat.h>
#include <Simulation/Entity.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Content {

struct Diagnostic {
    std::string file;
    std::string path;
    std::string reason;
};

struct LoadResult {
    bool ok = false;
    Simulation::DefinitionTable definitions;
    std::vector<Diagnostic> diagnostics;
};

struct WeaponLoadResult {
    bool ok = false;
    Simulation::WeaponTable weapons;
    std::vector<Diagnostic> diagnostics;
};

struct DamageTypeLoadResult {
    bool ok = false;
    Simulation::DamageTypeTable types;
    std::vector<Diagnostic> diagnostics;
};

struct AmmoTypeLoadResult {
    bool ok = false;
    Simulation::AmmoTypeTable types;
    std::vector<Diagnostic> diagnostics;
};

// Limits live in one place. The public header contains no JSON types.
struct LoadLimits {
    int maxDepth = 64;
    std::size_t maxBytes = 1u << 20;
    std::size_t maxArray = 4096;
    std::size_t maxObject = 256;
};

inline constexpr LoadLimits kDefaultLoadLimits{};

// Unknown keys are errors. schema_version must be 1. A failed load leaves
// definitions empty: parse and validate into a staging result, then commit
// only on full success.
[[nodiscard]] LoadResult loadDefinitionsText(std::string_view text,
                                             std::string_view fileName = "<memory>",
                                             LoadLimits limits = kDefaultLoadLimits);
[[nodiscard]] LoadResult loadDefinitionsFile(const std::filesystem::path& path,
                                             LoadLimits limits = kDefaultLoadLimits);
[[nodiscard]] LoadResult loadDefinitionsDirectory(const std::filesystem::path& directory,
                                                  LoadLimits limits = kDefaultLoadLimits);

[[nodiscard]] WeaponLoadResult loadWeaponsText(std::string_view text,
                                               std::string_view fileName = "<memory>",
                                               LoadLimits limits = kDefaultLoadLimits);
[[nodiscard]] WeaponLoadResult loadWeaponsFile(const std::filesystem::path& path,
                                               LoadLimits limits = kDefaultLoadLimits);
[[nodiscard]] WeaponLoadResult loadWeaponsDirectory(const std::filesystem::path& directory,
                                                    LoadLimits limits = kDefaultLoadLimits);

[[nodiscard]] DamageTypeLoadResult loadDamageTypesText(std::string_view text,
                                                       std::string_view fileName = "<memory>",
                                                       LoadLimits limits = kDefaultLoadLimits);
[[nodiscard]] DamageTypeLoadResult loadDamageTypesFile(const std::filesystem::path& path,
                                                       LoadLimits limits = kDefaultLoadLimits);

[[nodiscard]] AmmoTypeLoadResult loadAmmoTypesText(std::string_view text,
                                                   std::string_view fileName = "<memory>",
                                                   LoadLimits limits = kDefaultLoadLimits);
[[nodiscard]] AmmoTypeLoadResult loadAmmoTypesFile(const std::filesystem::path& path,
                                                   LoadLimits limits = kDefaultLoadLimits);

// Cross-check weapon, pickup and ammo references after every table has
// loaded. A failure is transactional: callers must discard the staged tables.
[[nodiscard]] bool validateCombatReferences(const Simulation::DefinitionTable& definitions,
                                            const Simulation::WeaponTable& weapons,
                                            const Simulation::DamageTypeTable& damageTypes,
                                            const Simulation::AmmoTypeTable& ammoTypes,
                                            std::vector<Diagnostic>& diagnostics);

} // namespace Content
