// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace BenchWad {

struct Lump {
    std::string name;
    std::vector<std::byte> payload;
};

void appendU8(std::vector<std::byte>& out, std::uint8_t value);
void appendU16(std::vector<std::byte>& out, std::uint16_t value);
void appendI16(std::vector<std::byte>& out, std::int16_t value);
void appendI32(std::vector<std::byte>& out, std::int32_t value);
void appendName8(std::vector<std::byte>& out, std::string_view name);

[[nodiscard]] std::vector<std::byte> buildPwad(const std::vector<Lump>& lumps);

[[nodiscard]] Lump marker(std::string_view name);
[[nodiscard]] Lump lump(std::string_view name, std::vector<std::byte> payload);

struct Vertex {
    std::int16_t x = 0;
    std::int16_t y = 0;
};

struct Linedef {
    std::uint16_t start = 0;
    std::uint16_t end = 0;
    std::uint16_t flags = 0;
    std::uint16_t front = 0;
    std::uint16_t back = 0xffffu;
};

struct Sidedef {
    std::int16_t xOff = 0;
    std::int16_t yOff = 0;
    std::string upper = "-";
    std::string lower = "-";
    std::string middle = "WALLA";
    std::uint16_t sector = 0;
};

struct Sector {
    std::int16_t floor = 0;
    std::int16_t ceiling = 128;
    std::string floorTex = "FLOOR0_1";
    std::string ceilTex = "CEIL1_1";
    std::int16_t light = 160;
};

struct Seg {
    std::uint16_t start = 0;
    std::uint16_t end = 0;
    std::int16_t angle = 0;
    std::uint16_t linedef = 0;
    std::uint16_t direction = 0;
    std::int16_t offset = 0;
};

struct Subsector {
    std::uint16_t count = 0;
    std::uint16_t first = 0;
};

struct Node {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t dx = 0;
    std::int16_t dy = 0;
    std::int16_t rightTop = 0;
    std::int16_t rightBottom = 0;
    std::int16_t rightLeft = 0;
    std::int16_t rightRight = 0;
    std::int16_t leftTop = 0;
    std::int16_t leftBottom = 0;
    std::int16_t leftLeft = 0;
    std::int16_t leftRight = 0;
    std::uint16_t rightChild = 0;
    std::uint16_t leftChild = 0;
};

struct Thing {
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t angle = 0;
    std::int16_t type = 1;
    std::int16_t flags = 7;
};

inline constexpr std::uint16_t kLeaf = 0x8000u;

[[nodiscard]] std::vector<std::byte> vertices(const std::vector<Vertex>& list);
[[nodiscard]] std::vector<std::byte> linedefs(const std::vector<Linedef>& list);
[[nodiscard]] std::vector<std::byte> sidedefs(const std::vector<Sidedef>& list);
[[nodiscard]] std::vector<std::byte> sectors(const std::vector<Sector>& list);
[[nodiscard]] std::vector<std::byte> segs(const std::vector<Seg>& list);
[[nodiscard]] std::vector<std::byte> subsectors(const std::vector<Subsector>& list);
[[nodiscard]] std::vector<std::byte> nodes(const std::vector<Node>& list);
[[nodiscard]] std::vector<std::byte> things(const std::vector<Thing>& list);

struct Post {
    std::uint8_t top = 0;
    std::vector<std::uint8_t> pixels;
};

struct TexturePatch {
    std::int16_t originX = 0;
    std::int16_t originY = 0;
    std::int16_t patch = 0;
};

struct Texture {
    std::string name;
    std::int16_t width = 0;
    std::int16_t height = 0;
    std::vector<TexturePatch> patches;
};

[[nodiscard]] std::vector<std::byte> paletteLump();
[[nodiscard]] std::vector<std::byte> colormapLump();
[[nodiscard]] std::vector<std::byte> pnamesLump(const std::vector<std::string>& names);
[[nodiscard]] std::vector<std::byte> patchLump(std::int16_t width, std::int16_t height,
                                              std::int16_t left, std::int16_t top,
                                              const std::vector<std::vector<Post>>& columns);
[[nodiscard]] std::vector<std::byte> textureLump(const std::vector<Texture>& textures);
[[nodiscard]] std::vector<std::byte> flatLump(std::uint8_t base);

[[nodiscard]] std::vector<std::vector<Post>> solidPosts(int width, int height, int seed);
[[nodiscard]] std::vector<std::vector<Post>> gratePosts(int width, int height);
[[nodiscard]] std::vector<std::vector<Post>> spritePosts(int width, int height);

void appendGraphics(std::vector<Lump>& lumps);
void appendMap(std::vector<Lump>& lumps, std::string_view markerName, const std::vector<Thing>& thingsList,
               const std::vector<Linedef>& lines, const std::vector<Sidedef>& sides,
               const std::vector<Vertex>& verts, const std::vector<Seg>& segsList,
               const std::vector<Subsector>& subs, const std::vector<Node>& nodeList,
               const std::vector<Sector>& sectorList);

} // namespace BenchWad
