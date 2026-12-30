// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Map/Types.h>

#include <cstddef>
#include <string>
#include <vector>

namespace Map {

// One decoded classic map. usable is false when an error made the geometry
// unsafe to draw. Warnings leave the map drawable.
class Level {
public:
    [[nodiscard]] const std::string& name() const { return m_name; }
    [[nodiscard]] bool usable() const { return m_usable; }
    [[nodiscard]] std::size_t archiveIndex() const { return m_archiveIndex; }

    [[nodiscard]] const std::vector<Vertex>& vertices() const { return m_vertices; }
    [[nodiscard]] const std::vector<Linedef>& linedefs() const { return m_linedefs; }
    [[nodiscard]] const std::vector<Sidedef>& sidedefs() const { return m_sidedefs; }
    [[nodiscard]] const std::vector<Sector>& sectors() const { return m_sectors; }

    [[nodiscard]] bool linedefDrawable(std::size_t index) const;

private:
    friend class MapSet;
    friend Level decodeGroup(const struct MapGroup&, MapLimits, std::vector<Diagnostic>&);
    friend void validateGeometry(Level&, std::vector<Diagnostic>&);

    std::string m_name;
    bool m_usable = false;
    std::size_t m_archiveIndex = 0;
    std::vector<Vertex> m_vertices;
    std::vector<Linedef> m_linedefs;
    std::vector<Sidedef> m_sidedefs;
    std::vector<Sector> m_sectors;
    std::vector<char> m_linedefDrawable;
};

} // namespace Map
