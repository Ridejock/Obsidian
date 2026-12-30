// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace Content {

struct JsonValue;

using JsonObject = std::map<std::string, JsonValue>;
using JsonArray = std::vector<JsonValue>;

struct JsonValue {
    std::variant<std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> data;
};

struct JsonParse {
    bool ok = false;
    JsonValue value;
    std::string path;
    std::string reason;
};

struct JsonLimits {
    int maxDepth = 64;
    std::size_t maxBytes = 1u << 20;
    std::size_t maxArray = 4096;
    std::size_t maxObject = 256;
};

[[nodiscard]] JsonParse parseJson(std::string_view text, JsonLimits limits = {});

} // namespace Content
