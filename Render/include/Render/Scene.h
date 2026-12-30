// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Types.h>

#include <Graphics/Catalog.h>
#include <Graphics/Texture.h>
#include <Map/Level.h>
#include <RasterForge/Indexed.h>

#include <cstdint>
#include <string>
#include <string_view>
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

struct ResolvedFlat {
    const std::uint8_t* texels = nullptr;
    bool missing = false;
    bool sky = false;
};

struct ResolvedSector {
    ResolvedFlat floor;
    ResolvedFlat ceiling;
};

// Prepared map, textures, flats, sky and lighting. Pointers into the catalog
// stay valid only while that catalog remains alive and unmodified. prepare()
// resolves every sidedef name, sector flat and the requested sky once; later
// frames do not search the catalog. Render does not parse map names: the
// caller chooses skyTexture.
class Scene {
public:
    [[nodiscard]] bool prepare(const Map::Level& level, const Graphics::Catalog& catalog,
                               std::string& error, std::string_view skyTexture = "SKY1");

    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] const Map::Level* level() const { return m_level; }
    [[nodiscard]] const std::vector<ResolvedSide>& sides() const { return m_sides; }
    [[nodiscard]] const std::vector<ResolvedSector>& sectors() const { return m_sectors; }
    [[nodiscard]] const std::vector<std::string>& missingTextures() const
    {
        return m_missingTextures;
    }
    [[nodiscard]] const std::vector<std::string>& missingFlats() const { return m_missingFlats; }
    [[nodiscard]] const std::string& skyNote() const { return m_skyNote; }
    [[nodiscard]] const RasterForge::ColorTable& litColors(int table) const;
    [[nodiscard]] int lightTableCount() const { return m_lightTableCount; }
    [[nodiscard]] int lightTableFor(int light) const;
    [[nodiscard]] const Graphics::WallTexture& fallbackTexture() const { return m_fallback; }
    [[nodiscard]] const std::uint8_t* fallbackFlat() const { return m_fallbackFlat.data(); }
    [[nodiscard]] const std::uint8_t* skyTexels() const { return m_skyTexels.data(); }
    [[nodiscard]] int skyWidth() const { return m_skyWidth; }
    [[nodiscard]] int skyHeight() const { return m_skyHeight; }
    [[nodiscard]] bool skyMissing() const { return m_skyMissing; }

private:
    const Map::Level* m_level = nullptr;
    RasterForge::ColorTable m_emptyColors{};
    std::vector<ResolvedSide> m_sides;
    std::vector<ResolvedSector> m_sectors;
    std::vector<std::string> m_missingTextures;
    std::vector<std::string> m_missingFlats;
    std::vector<RasterForge::ColorTable> m_litColors;
    Graphics::WallTexture m_fallback;
    std::vector<std::uint8_t> m_fallbackFlat;
    std::vector<std::uint8_t> m_skyTexels;
    std::string m_skyNote;
    int m_lightTableCount = 0;
    int m_skyWidth = 0;
    int m_skyHeight = 0;
    bool m_skyMissing = false;
    bool m_ready = false;
};

} // namespace Render
