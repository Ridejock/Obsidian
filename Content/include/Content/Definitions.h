// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Simulation/Entity.h>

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

// Unknown keys are errors. schema_version must be 1. The public header
// contains no JSON types.
[[nodiscard]] LoadResult loadDefinitionsText(std::string_view text,
                                             std::string_view fileName = "<memory>");
[[nodiscard]] LoadResult loadDefinitionsFile(const std::filesystem::path& path);
[[nodiscard]] LoadResult loadDefinitionsDirectory(const std::filesystem::path& directory);

} // namespace Content
