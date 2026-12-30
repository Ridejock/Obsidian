// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Map/Types.h>

#include <cstddef>
#include <span>
#include <vector>

namespace Map {

[[nodiscard]] bool decodeVertices(std::span<const std::byte> data, std::vector<Vertex>& out,
                                  MapError& error, MapLimits limits);
[[nodiscard]] bool decodeLinedefs(std::span<const std::byte> data, std::vector<Linedef>& out,
                                  MapError& error, MapLimits limits);
[[nodiscard]] bool decodeSidedefs(std::span<const std::byte> data, std::vector<Sidedef>& out,
                                  MapError& error, MapLimits limits);
[[nodiscard]] bool decodeSectors(std::span<const std::byte> data, std::vector<Sector>& out,
                                 MapError& error, MapLimits limits);

} // namespace Map
