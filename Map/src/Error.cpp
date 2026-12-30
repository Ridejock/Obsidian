// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Map/Types.h>

#include <format>

namespace Map {

const char* mapErrorCodeName(MapErrorCode code)
{
    switch (code) {
    case MapErrorCode::None:
        return "none";
    case MapErrorCode::Truncated:
        return "truncated";
    case MapErrorCode::Malformed:
        return "malformed";
    case MapErrorCode::Overflow:
        return "overflow";
    case MapErrorCode::LimitExceeded:
        return "limit exceeded";
    case MapErrorCode::Unsupported:
        return "unsupported";
    }
    return "unknown";
}

const char* severityName(Severity severity)
{
    return severity == Severity::Warning ? "warning" : "error";
}

std::string formatDiagnostic(const Diagnostic& diagnostic)
{
    if (diagnostic.hasIndex) {
        return std::format("{} {}[{}]: {}: {}", diagnostic.map, diagnostic.lump, diagnostic.index,
                           severityName(diagnostic.severity), diagnostic.reason);
    }
    if (!diagnostic.lump.empty()) {
        return std::format("{} {}: {}: {}", diagnostic.map, diagnostic.lump,
                           severityName(diagnostic.severity), diagnostic.reason);
    }
    return std::format("{}: {}: {}", diagnostic.map, severityName(diagnostic.severity),
                       diagnostic.reason);
}

} // namespace Map
