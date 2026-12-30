// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Render/Scene.h>

#include <Graphics/Colormap.h>
#include <Graphics/Flat.h>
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

[[nodiscard]] bool isSkyFlat(std::string_view name)
{
    return namesEqualIgnoreCase(name, "F_SKY1");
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

void fillFallbackFlat(std::vector<std::uint8_t>& texels)
{
    texels.assign(static_cast<std::size_t>(kFlatSize * kFlatSize), 0);
    for (int y_ = 0; y_ < kFlatSize; ++y_) {
        for (int x_ = 0; x_ < kFlatSize; ++x_) {
            const bool dark_ = ((x_ / 8) + (y_ / 8)) % 2 == 0;
            texels[static_cast<std::size_t>(y_ * kFlatSize + x_)] =
                dark_ ? std::uint8_t{4} : std::uint8_t{176};
        }
    }
}

void fillProceduralSky(std::vector<std::uint8_t>& texels, int& width, int& height)
{
    width = 256;
    height = 128;
    texels.assign(static_cast<std::size_t>(width * height), 0);
    for (int y_ = 0; y_ < height; ++y_) {
        for (int x_ = 0; x_ < width; ++x_) {
            const int band_ = y_ / 16;
            const int stripe_ = (x_ / 16) & 1;
            const std::uint8_t index_ =
                static_cast<std::uint8_t>(96 + band_ * 8 + stripe_ * 12 + ((x_ + y_) & 3));
            texels[static_cast<std::size_t>(y_ * width + x_)] = index_;
        }
    }
}

[[nodiscard]] const Graphics::WallTexture* findSkyTexture(const Graphics::Catalog& catalog,
                                                          std::string_view requested)
{
    if (!requested.empty()) {
        if (const Graphics::WallTexture* found_ = catalog.findTexture(requested)) {
            return found_;
        }
    }
    static constexpr std::string_view kSkyNames[] = {"SKY1", "SKY2", "SKY3", "SKY4",
                                                     "SKY5", "SKY6", "SKY7", "SKY8", "SKY9"};
    for (std::string_view name_ : kSkyNames) {
        if (const Graphics::WallTexture* found_ = catalog.findTexture(name_)) {
            return found_;
        }
    }
    for (const Graphics::WallTexture& texture_ : catalog.textures()) {
        const std::string& name_ = texture_.name();
        if (name_.size() >= 3) {
            const unsigned char a_ = static_cast<unsigned char>(name_[0]);
            const unsigned char b_ = static_cast<unsigned char>(name_[1]);
            const unsigned char c_ = static_cast<unsigned char>(name_[2]);
            if (std::tolower(a_) == 's' && std::tolower(b_) == 'k' && std::tolower(c_) == 'y') {
                return &texture_;
            }
        }
    }
    return nullptr;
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

bool Scene::prepare(const Map::Level& level, const Graphics::Catalog& catalog, std::string& error,
                    std::string_view skyTexture)
{
    m_ready = false;
    m_level = nullptr;
    m_sides.clear();
    m_sectors.clear();
    m_missingTextures.clear();
    m_missingFlats.clear();
    m_litColors.clear();
    m_skyTexels.clear();
    m_skyNote.clear();
    m_lightTableCount = 0;
    m_skyWidth = 0;
    m_skyHeight = 0;
    m_skyMissing = false;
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
    fillFallbackFlat(m_fallbackFlat);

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

    m_sectors.resize(level.sectors().size());
    auto resolveFlat_ = [&](const std::string& name) {
        ResolvedFlat resolved_;
        if (isSkyFlat(name)) {
            resolved_.sky = true;
            return resolved_;
        }
        if (isAbsentName(name)) {
            resolved_.missing = true;
            resolved_.texels = m_fallbackFlat.data();
            rememberMissing(m_missingFlats, name.empty() ? std::string_view("-") : name);
            return resolved_;
        }
        const Graphics::Flat* flat_ = catalog.findFlat(name);
        if (flat_ == nullptr) {
            resolved_.missing = true;
            resolved_.texels = m_fallbackFlat.data();
            rememberMissing(m_missingFlats, name);
            return resolved_;
        }
        resolved_.texels = flat_->pixels().data();
        return resolved_;
    };
    for (std::size_t i_ = 0; i_ < level.sectors().size(); ++i_) {
        const Map::Sector& sector_ = level.sectors()[i_];
        m_sectors[i_].floor = resolveFlat_(sector_.floorTexture);
        m_sectors[i_].ceiling = resolveFlat_(sector_.ceilingTexture);
    }

    const Graphics::WallTexture* skyTexture_ = findSkyTexture(catalog, skyTexture);
    if (skyTexture_ != nullptr && skyTexture_->width() > 0 && skyTexture_->height() > 0) {
        m_skyWidth = skyTexture_->width();
        m_skyHeight = skyTexture_->height();
        std::vector<std::uint8_t> coverage_;
        skyTexture_->rasterizeRowMajor(m_skyTexels, coverage_);
        if (!skyTexture.empty() && !namesEqualIgnoreCase(skyTexture_->name(), skyTexture)) {
            m_skyMissing = true;
            m_skyNote = std::string("missing sky ") + std::string(skyTexture) + ", using " +
                        skyTexture_->name();
        }
    } else {
        fillProceduralSky(m_skyTexels, m_skyWidth, m_skyHeight);
        m_skyMissing = true;
        if (skyTexture.empty()) {
            m_skyNote = "missing sky, using procedural sky";
        } else {
            m_skyNote = std::string("missing sky ") + std::string(skyTexture) +
                        ", using procedural sky";
        }
    }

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
            rememberMissing(m_missingTextures,
                            resolved_.middle.absent ? std::string_view("-") : side_.middleTexture);
        }
    };

    if (level.bspUsable()) {
        // Front heights come from the subsector sector, matching wall rendering.
        // Textures still come from the seg's own sidedef.
        for (std::size_t subIndex_ = 0; subIndex_ < level.subsectors().size(); ++subIndex_) {
            const auto frontSectorIndex_ = level.subsectorSector(subIndex_);
            if (!frontSectorIndex_ || *frontSectorIndex_ >= level.sectors().size()) {
                continue;
            }
            const Map::Sector& frontSector_ = level.sectors()[*frontSectorIndex_];
            const Map::Subsector& sub_ = level.subsectors()[subIndex_];
            for (std::uint16_t s_ = 0; s_ < sub_.segCount; ++s_) {
                const std::size_t segIndex_ = static_cast<std::size_t>(sub_.firstSeg) + s_;
                if (segIndex_ >= level.segs().size() || !level.segDrawable(segIndex_)) {
                    continue;
                }
                const Map::Seg& seg_ = level.segs()[segIndex_];
                if (seg_.linedef >= level.linedefs().size()) {
                    continue;
                }
                const Map::Linedef& line_ = level.linedefs()[seg_.linedef];
                const std::uint16_t sideIndex_ =
                    seg_.direction == 0 ? line_.frontSidedef : line_.backSidedef;
                const bool twoSided_ = line_.backSidedef != Map::kNoSidedef &&
                                       line_.frontSidedef != Map::kNoSidedef;
                if (!twoSided_) {
                    noteMissing_(sideIndex_, false, false, true);
                    continue;
                }
                const std::uint16_t backIndex_ =
                    seg_.direction == 0 ? line_.backSidedef : line_.frontSidedef;
                if (backIndex_ >= level.sidedefs().size()) {
                    continue;
                }
                const std::uint16_t backSectorIndex_ = level.sidedefs()[backIndex_].sector;
                if (backSectorIndex_ >= level.sectors().size()) {
                    continue;
                }
                const Map::Sector& backSector_ = level.sectors()[backSectorIndex_];
                const bool sky_ = namesEqualIgnoreCase(frontSector_.ceilingTexture, "F_SKY1") &&
                                  namesEqualIgnoreCase(backSector_.ceilingTexture, "F_SKY1");
                noteMissing_(sideIndex_,
                             backSector_.ceilingHeight < frontSector_.ceilingHeight && !sky_,
                             backSector_.floorHeight > frontSector_.floorHeight, false);
            }
        }
    } else {
        for (const Map::Linedef& line_ : level.linedefs()) {
            const bool twoSided_ = line_.backSidedef != Map::kNoSidedef;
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
    }

    m_level = &level;
    m_ready = true;
    return true;
}

} // namespace Render
