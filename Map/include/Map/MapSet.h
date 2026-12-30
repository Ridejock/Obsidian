// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Map/Level.h>
#include <Map/Types.h>

#include <Resources/ResourceManager.h>

#include <string_view>
#include <vector>

namespace Map {

// Discovers and decodes classic map groups from an ordered ResourceManager.
//
// Discovery:
// - A map is a marker lump followed by recognised map lumps in the same
//   archive. Markers are ExMy, MAPxx, or any other name identified by the
//   lumps that follow it.
// - VERTEXES, LINEDEFS, SIDEDEFS and SECTORS are taken only from that group,
//   never from a global name lookup.
// - If several archives contain the same map name, the last archive's whole
//   group wins. Groups are never mixed across archives.
// - Hexen maps (BEHAVIOR, or 16-byte linedefs) and UDMF maps (TEXTMAP) are
//   reported as unsupported and are not decoded as classic records.
// - One bad map does not stop the others from loading.
class MapSet {
public:
    [[nodiscard]] static MapSet load(const Resources::ResourceManager& resources,
                                     MapLimits limits = {});

    [[nodiscard]] const std::vector<Level>& maps() const { return m_maps; }
    [[nodiscard]] const std::vector<Diagnostic>& diagnostics() const { return m_diagnostics; }
    [[nodiscard]] const Level* find(std::string_view name) const;

private:
    std::vector<Level> m_maps;
    std::vector<Diagnostic> m_diagnostics;
};

} // namespace Map
