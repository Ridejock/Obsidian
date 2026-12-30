// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Map {

inline constexpr std::uint16_t kNoSidedef = 0xffffu;
inline constexpr std::uint16_t kLinedefTwoSided = 0x0004u;

inline constexpr std::size_t kVertexBytes = 4;
inline constexpr std::size_t kLinedefBytes = 14;
inline constexpr std::size_t kHexenLinedefBytes = 16;
inline constexpr std::size_t kSidedefBytes = 30;
inline constexpr std::size_t kSectorBytes = 26;

struct Vertex {
    std::int16_t x = 0;
    std::int16_t y = 0;
};

struct Linedef {
    std::uint16_t startVertex = 0;
    std::uint16_t endVertex = 0;
    std::uint16_t flags = 0;
    std::uint16_t special = 0;
    std::uint16_t tag = 0;
    std::uint16_t frontSidedef = kNoSidedef;
    std::uint16_t backSidedef = kNoSidedef;
};

struct Sidedef {
    std::int16_t xOffset = 0;
    std::int16_t yOffset = 0;
    std::string upperTexture;
    std::string lowerTexture;
    std::string middleTexture;
    std::uint16_t sector = 0;
};

struct Sector {
    std::int16_t floorHeight = 0;
    std::int16_t ceilingHeight = 0;
    std::string floorTexture;
    std::string ceilingTexture;
    std::int16_t lightLevel = 0;
    std::uint16_t special = 0;
    std::uint16_t tag = 0;
};

struct MapLimits {
    std::size_t maxMaps = 1024;
    std::size_t maxVertices = 65536;
    std::size_t maxLinedefs = 65536;
    std::size_t maxSidedefs = 65536;
    std::size_t maxSectors = 65536;
};

enum class Severity {
    Error,
    Warning,
};

enum class MapErrorCode {
    None,
    Truncated,
    Malformed,
    Overflow,
    LimitExceeded,
    Unsupported,
};

struct MapError {
    MapErrorCode code = MapErrorCode::None;
    std::size_t offset = 0;
    std::string reason;
};

struct Diagnostic {
    std::string map;
    std::string lump;
    std::size_t index = 0;
    bool hasIndex = false;
    Severity severity = Severity::Error;
    std::string reason;
};

[[nodiscard]] const char* mapErrorCodeName(MapErrorCode code);
[[nodiscard]] const char* severityName(Severity severity);
[[nodiscard]] std::string formatDiagnostic(const Diagnostic& diagnostic);

} // namespace Map
