// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Types.h>

#include <Graphics/Catalog.h>
#include <Map/Level.h>
#include <RasterForge/Indexed.h>

#include <cstdint>
#include <string>
#include <vector>

namespace Render {

struct ResolvedTexture {
    const Graphics::WallTexture* texture = nullptr;
    bool missing = false;
    bool absent = false;
};

struct ResolvedSide {
    ResolvedTexture upper;
    ResolvedTexture lower;
    ResolvedTexture middle;
};

// Prepared map, textures and lighting. Pointers into the catalog stay valid
// only while that catalog remains alive and unmodified. prepare() resolves
// every sidedef name once; later frames do not search the catalog.
class Scene {
public:
    [[nodiscard]] bool prepare(const Map::Level& level, const Graphics::Catalog& catalog,
                               std::string& error);

    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] const Map::Level* level() const { return m_level; }
    [[nodiscard]] const std::vector<ResolvedSide>& sides() const { return m_sides; }
    [[nodiscard]] const std::vector<std::string>& missingTextures() const
    {
        return m_missingTextures;
    }
    [[nodiscard]] const RasterForge::ColorTable& litColors(int table) const;
    [[nodiscard]] int lightTableCount() const { return m_lightTableCount; }
    [[nodiscard]] int lightTableFor(int light) const;
    [[nodiscard]] const Graphics::WallTexture& fallbackTexture() const { return m_fallback; }

private:

    const Map::Level* m_level = nullptr;
    RasterForge::ColorTable m_emptyColors{};
    std::vector<ResolvedSide> m_sides;
    std::vector<std::string> m_missingTextures;
    std::vector<RasterForge::ColorTable> m_litColors;
    Graphics::WallTexture m_fallback;
    int m_lightTableCount = 0;
    bool m_ready = false;
};

} // namespace Render
