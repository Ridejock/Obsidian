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
inline constexpr std::uint16_t kNfSubsector = 0x8000u;
inline constexpr std::uint16_t kPlayer1Start = 1;
inline constexpr double kDefaultEyeHeight = 41.0;

inline constexpr std::size_t kVertexBytes = 4;
inline constexpr std::size_t kLinedefBytes = 14;
inline constexpr std::size_t kHexenLinedefBytes = 16;
inline constexpr std::size_t kSidedefBytes = 30;
inline constexpr std::size_t kSectorBytes = 26;
inline constexpr std::size_t kSegBytes = 12;
inline constexpr std::size_t kSubsectorBytes = 4;
inline constexpr std::size_t kNodeBytes = 28;
inline constexpr std::size_t kThingBytes = 10;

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

// Classic SEGS record. Vertex and linedef indices are unsigned so a map with
// more than 32,767 of either still addresses them. Angle is a signed BAM
// (0 east, 16384 north). Direction 0 uses the linedef's front/right side.
struct Seg {
    std::uint16_t startVertex = 0;
    std::uint16_t endVertex = 0;
    std::int16_t angle = 0;
    std::uint16_t linedef = 0;
    std::uint16_t direction = 0;
    std::int16_t offset = 0;
};

struct Subsector {
    std::uint16_t segCount = 0;
    std::uint16_t firstSeg = 0;
};

struct BoundingBox {
    std::int16_t top = 0;
    std::int16_t bottom = 0;
    std::int16_t left = 0;
    std::int16_t right = 0;
};

enum class ChildKind {
    Node,
    Subsector,
};

// Explicit node-or-subsector child. The on-disk 0x8000 bit is decoded here
// and is not passed around as a raw integer.
struct BspChild {
    ChildKind kind = ChildKind::Node;
    std::uint16_t index = 0;
};

struct Node {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t dx = 0;
    std::int16_t dy = 0;
    BoundingBox rightBox;
    BoundingBox leftBox;
    BspChild rightChild;
    BspChild leftChild;
};

struct Thing {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t angle = 0;
    std::uint16_t type = 0;
    std::uint16_t flags = 0;
};

struct MapLimits {
    std::size_t maxMaps = 1024;
    std::size_t maxVertices = 65536;
    std::size_t maxLinedefs = 65536;
    std::size_t maxSidedefs = 65536;
    std::size_t maxSectors = 65536;
    std::size_t maxSegs = 65536;
    std::size_t maxSubsectors = 65536;
    std::size_t maxNodes = 65536;
    std::size_t maxThings = 65536;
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

[[nodiscard]] inline BspChild decodeChild(std::uint16_t raw)
{
    BspChild child_;
    if ((raw & kNfSubsector) != 0) {
        child_.kind = ChildKind::Subsector;
        child_.index = static_cast<std::uint16_t>(raw & static_cast<std::uint16_t>(~kNfSubsector));
    } else {
        child_.kind = ChildKind::Node;
        child_.index = raw;
    }
    return child_;
}

} // namespace Map
