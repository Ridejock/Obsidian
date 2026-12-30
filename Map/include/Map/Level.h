// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Map/Types.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace Map {

// One decoded classic map. usable is false when an error made the geometry
// unsafe to draw. Warnings leave the map drawable. bspUsable is independent:
// malformed BSP data disables BSP features without changing usable.
class Level {
public:
    [[nodiscard]] const std::string& name() const { return m_name; }
    [[nodiscard]] bool usable() const { return m_usable; }
    [[nodiscard]] bool bspUsable() const { return m_bspUsable; }
    [[nodiscard]] bool thingsLoaded() const { return m_thingsLoaded; }
    [[nodiscard]] std::size_t archiveIndex() const { return m_archiveIndex; }

    [[nodiscard]] const std::vector<Vertex>& vertices() const { return m_vertices; }
    [[nodiscard]] const std::vector<Linedef>& linedefs() const { return m_linedefs; }
    [[nodiscard]] const std::vector<Sidedef>& sidedefs() const { return m_sidedefs; }
    [[nodiscard]] const std::vector<Sector>& sectors() const { return m_sectors; }
    [[nodiscard]] const std::vector<Seg>& segs() const { return m_segs; }
    [[nodiscard]] const std::vector<Subsector>& subsectors() const { return m_subsectors; }
    [[nodiscard]] const std::vector<Node>& nodes() const { return m_nodes; }
    [[nodiscard]] const std::vector<Thing>& things() const { return m_things; }

    [[nodiscard]] bool linedefDrawable(std::size_t index) const;
    [[nodiscard]] bool segDrawable(std::size_t index) const;
    [[nodiscard]] std::optional<std::size_t> subsectorSector(std::size_t index) const;

private:
    friend class MapSet;
    friend Level decodeGroup(const struct MapGroup&, MapLimits, std::vector<Diagnostic>&);
    friend void validateGeometry(Level&, std::vector<Diagnostic>&);
    friend void validateBsp(Level&, std::vector<Diagnostic>&);

    std::string m_name;
    bool m_usable = false;
    bool m_bspUsable = false;
    bool m_thingsLoaded = false;
    std::size_t m_archiveIndex = 0;
    std::vector<Vertex> m_vertices;
    std::vector<Linedef> m_linedefs;
    std::vector<Sidedef> m_sidedefs;
    std::vector<Sector> m_sectors;
    std::vector<Seg> m_segs;
    std::vector<Subsector> m_subsectors;
    std::vector<Node> m_nodes;
    std::vector<Thing> m_things;
    std::vector<char> m_linedefDrawable;
    std::vector<char> m_segDrawable;
    std::vector<int> m_subsectorSector;
};

} // namespace Map
