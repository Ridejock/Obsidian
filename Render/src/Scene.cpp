// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Render/Scene.h>

#include <Graphics/Colormap.h>
#include <Graphics/Palette.h>
#include <Graphics/Texture.h>
#include <Map/Types.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string_view>

namespace Render {
namespace {

[[nodiscard]] bool namesEqualIgnoreCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i_ = 0; i_ < a.size(); ++i_) {
        const unsigned char ca_ = static_cast<unsigned char>(a[i_]);
        const unsigned char cb_ = static_cast<unsigned char>(b[i_]);
        if (std::tolower(ca_) != std::tolower(cb_)) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool isAbsentName(std::string_view name)
{
    return name.empty() || name == "-";
}

void rememberMissing(std::vector<std::string>& missing, std::string_view name)
{
    for (const std::string& existing_ : missing) {
        if (namesEqualIgnoreCase(existing_, name)) {
            return;
        }
    }
    missing.emplace_back(name);
}

[[nodiscard]] Graphics::WallTexture makeFallback()
{
    Graphics::WallTexture texture_ = Graphics::WallTexture::create("FALLBACK", 16, 16);
    for (int x_ = 0; x_ < 16; ++x_) {
        for (int y_ = 0; y_ < 16; ++y_) {
            const bool dark_ = ((x_ / 4) + (y_ / 4)) % 2 == 0;
            texture_.setCoveredPixel(x_, y_, dark_ ? std::uint8_t{4} : std::uint8_t{176});
        }
    }
    return texture_;
}

} // namespace

const RasterForge::ColorTable& Scene::litColors(int table) const
{
    if (table < 0 || table >= static_cast<int>(m_litColors.size())) {
        return m_emptyColors;
    }
    return m_litColors[static_cast<std::size_t>(table)];
}

int Scene::lightTableFor(int light) const
{
    if (m_lightTableCount <= 0) {
        return 0;
    }
    const int clamped_ = std::clamp(light, 0, 255);
    int table_ = ((255 - clamped_) * m_lightTableCount) >> 8;
    if (table_ >= m_lightTableCount) {
        table_ = m_lightTableCount - 1;
    }
    if (table_ < 0) {
        table_ = 0;
    }
    return table_;
}

bool Scene::prepare(const Map::Level& level, const Graphics::Catalog& catalog, std::string& error)
{
    m_ready = false;
    m_level = nullptr;
    m_sides.clear();
    m_missingTextures.clear();
    m_litColors.clear();
    m_lightTableCount = 0;
    error.clear();

    if (!catalog.hasPalettes() || catalog.palettes() == nullptr ||
        catalog.palettes()->palette(0) == nullptr) {
        error = "PLAYPAL missing";
        return false;
    }
    if (!catalog.hasColormaps() || catalog.colormaps() == nullptr ||
        catalog.colormaps()->count() == 0) {
        error = "COLORMAP missing";
        return false;
    }

    const Graphics::Palette& palette_ = *catalog.palettes()->palette(0);
    const std::size_t available_ = catalog.colormaps()->count();
    m_lightTableCount = static_cast<int>(std::min(available_, static_cast<std::size_t>(kMaxLightTables)));
    m_litColors.resize(static_cast<std::size_t>(m_lightTableCount));
    for (int table_ = 0; table_ < m_lightTableCount; ++table_) {
        const Graphics::ColormapTable* map_ = catalog.colormaps()->table(static_cast<std::size_t>(table_));
        if (map_ == nullptr) {
            error = "COLORMAP table is missing";
            return false;
        }
        for (int i_ = 0; i_ < 256; ++i_) {
            const Graphics::RGB8 rgb_ = palette_[(*map_)[static_cast<std::size_t>(i_)]];
            m_litColors[static_cast<std::size_t>(table_)][static_cast<std::size_t>(i_)] =
                RasterForge::Color{rgb_.r, rgb_.g, rgb_.b, 255};
        }
    }

    m_fallback = makeFallback();
    m_sides.resize(level.sidedefs().size());
    for (std::size_t i_ = 0; i_ < level.sidedefs().size(); ++i_) {
        const Map::Sidedef& side_ = level.sidedefs()[i_];
        auto resolve_ = [&](const std::string& name) {
            ResolvedTexture resolved_;
            if (isAbsentName(name)) {
                resolved_.absent = true;
                resolved_.missing = true;
                resolved_.texture = &m_fallback;
                return resolved_;
            }
            resolved_.texture = catalog.findTexture(name);
            if (resolved_.texture == nullptr) {
                resolved_.missing = true;
                resolved_.texture = &m_fallback;
            }
            return resolved_;
        };
        m_sides[i_].upper = resolve_(side_.upperTexture);
        m_sides[i_].lower = resolve_(side_.lowerTexture);
        m_sides[i_].middle = resolve_(side_.middleTexture);
    }

    for (const Map::Linedef& line_ : level.linedefs()) {
        const bool twoSided_ = line_.backSidedef != Map::kNoSidedef;
        auto noteMissing_ = [&](std::uint16_t sideIndex, bool upper, bool lower, bool middle) {
            if (sideIndex >= m_sides.size() || sideIndex >= level.sidedefs().size()) {
                return;
            }
            const ResolvedSide& resolved_ = m_sides[sideIndex];
            const Map::Sidedef& side_ = level.sidedefs()[sideIndex];
            if (upper && resolved_.upper.missing) {
                rememberMissing(m_missingTextures,
                                resolved_.upper.absent ? std::string_view("-") : side_.upperTexture);
            }
            if (lower && resolved_.lower.missing) {
                rememberMissing(m_missingTextures,
                                resolved_.lower.absent ? std::string_view("-") : side_.lowerTexture);
            }
            if (middle && resolved_.middle.missing) {
                rememberMissing(m_missingTextures, resolved_.middle.absent ? std::string_view("-")
                                                                          : side_.middleTexture);
            }
        };
        if (!twoSided_) {
            noteMissing_(line_.frontSidedef, false, false, true);
            continue;
        }
        if (line_.frontSidedef < level.sidedefs().size() &&
            line_.backSidedef < level.sidedefs().size()) {
            const Map::Sidedef& front_ = level.sidedefs()[line_.frontSidedef];
            const Map::Sidedef& back_ = level.sidedefs()[line_.backSidedef];
            if (front_.sector < level.sectors().size() && back_.sector < level.sectors().size()) {
                const Map::Sector& frontSector_ = level.sectors()[front_.sector];
                const Map::Sector& backSector_ = level.sectors()[back_.sector];
                const bool sky_ = namesEqualIgnoreCase(frontSector_.ceilingTexture, "F_SKY1") &&
                                  namesEqualIgnoreCase(backSector_.ceilingTexture, "F_SKY1");
                noteMissing_(line_.frontSidedef,
                             backSector_.ceilingHeight < frontSector_.ceilingHeight && !sky_,
                             backSector_.floorHeight > frontSector_.floorHeight, false);
                noteMissing_(line_.backSidedef,
                             frontSector_.ceilingHeight < backSector_.ceilingHeight && !sky_,
                             frontSector_.floorHeight > backSector_.floorHeight, false);
            }
        }
    }

    m_level = &level;
    m_ready = true;
    return true;
}

} // namespace Render
