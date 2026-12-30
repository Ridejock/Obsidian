// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Render/Scene.h>

#include <Graphics/Colormap.h>
#include <Graphics/Flat.h>
#include <Graphics/Palette.h>
#include <Graphics/Patch.h>
#include <Graphics/Texture.h>
#include <Map/Types.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <span>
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
    static constexpr std::string_view kSkyNames[] = {"SKY1", "SKY2", "SKY3", "SKY4", "SKY5",
                                                     "SKY6", "SKY7", "SKY8", "SKY9"};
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

int Scene::lightTableForDistance(int light, double depth) const
{
    return Render::lightTableForDistance(lightTableFor(light), m_lightTableCount, depth);
}

const ResolvedSpriteImage* Scene::spriteImage(int index) const
{
    if (index < 0 || index >= static_cast<int>(m_spriteImages.size())) {
        return nullptr;
    }
    return &m_spriteImages[static_cast<std::size_t>(index)];
}

bool Scene::prepare(const Map::Level& level, const Graphics::Catalog& catalog, std::string& error,
                    std::string_view skyTexture)
{
    m_ready = false;
    m_level = nullptr;
    m_catalog = nullptr;
    m_sides.clear();
    m_sectors.clear();
    m_sideUpper.clear();
    m_sideLower.clear();
    m_sideMiddle.clear();
    m_sectorFloor.clear();
    m_sectorCeiling.clear();
    m_missingTextures.clear();
    m_missingFlats.clear();
    m_missingSprites.clear();
    m_unknownAnimations.clear();
    m_litColors.clear();
    m_spriteDefs.clear();
    m_spriteImages.clear();
    m_skyTexels.clear();
    m_skyNote.clear();
    m_tick = 0;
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
    m_lightTableCount =
        static_cast<int>(std::min(available_, static_cast<std::size_t>(kMaxLightTables)));
    m_litColors.resize(static_cast<std::size_t>(m_lightTableCount));
    for (int table_ = 0; table_ < m_lightTableCount; ++table_) {
        const Graphics::ColormapTable* map_ =
            catalog.colormaps()->table(static_cast<std::size_t>(table_));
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
    m_sideUpper.resize(level.sidedefs().size());
    m_sideLower.resize(level.sidedefs().size());
    m_sideMiddle.resize(level.sidedefs().size());
    for (std::size_t i_ = 0; i_ < level.sidedefs().size(); ++i_) {
        const Map::Sidedef& side_ = level.sidedefs()[i_];
        m_sideUpper[i_] = side_.upperTexture;
        m_sideLower[i_] = side_.lowerTexture;
        m_sideMiddle[i_] = side_.middleTexture;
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
    m_sectorFloor.resize(level.sectors().size());
    m_sectorCeiling.resize(level.sectors().size());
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
        m_sectorFloor[i_] = sector_.floorTexture;
        m_sectorCeiling[i_] = sector_.ceilingTexture;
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
            m_skyNote =
                std::string("missing sky ") + std::string(skyTexture) + ", using procedural sky";
        }
    }

    auto noteMissing_ = [&](std::uint16_t sideIndex, bool upper, bool lower, bool middle) {
        if (sideIndex >= m_sides.size() || sideIndex >= level.sidedefs().size()) {
            return;
        }
        const ResolvedSide& resolved_ = m_sides[sideIndex];
        const Map::Sidedef& side_ = level.sidedefs()[sideIndex];
        // "-" and empty names mean no texture, matching Doom. They are not
        // missing resources, even when an exposed upper or lower needs one.
        if (upper && resolved_.upper.missing && !resolved_.upper.absent) {
            rememberMissing(m_missingTextures, side_.upperTexture);
        }
        if (lower && resolved_.lower.missing && !resolved_.lower.absent) {
            rememberMissing(m_missingTextures, side_.lowerTexture);
        }
        if (middle && resolved_.middle.missing && !resolved_.middle.absent) {
            rememberMissing(m_missingTextures, side_.middleTexture);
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
                const bool twoSided_ =
                    line_.backSidedef != Map::kNoSidedef && line_.frontSidedef != Map::kNoSidedef;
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
                const bool hasMiddle_ = sideIndex_ < level.sidedefs().size() &&
                                        !isAbsentName(level.sidedefs()[sideIndex_].middleTexture);
                noteMissing_(sideIndex_,
                             backSector_.ceilingHeight < frontSector_.ceilingHeight && !sky_,
                             backSector_.floorHeight > frontSector_.floorHeight, hasMiddle_);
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
                if (front_.sector < level.sectors().size() &&
                    back_.sector < level.sectors().size()) {
                    const Map::Sector& frontSector_ = level.sectors()[front_.sector];
                    const Map::Sector& backSector_ = level.sectors()[back_.sector];
                    const bool sky_ = namesEqualIgnoreCase(frontSector_.ceilingTexture, "F_SKY1") &&
                                      namesEqualIgnoreCase(backSector_.ceilingTexture, "F_SKY1");
                    const bool frontMiddle_ = !isAbsentName(front_.middleTexture);
                    const bool backMiddle_ = !isAbsentName(back_.middleTexture);
                    noteMissing_(line_.frontSidedef,
                                 backSector_.ceilingHeight < frontSector_.ceilingHeight && !sky_,
                                 backSector_.floorHeight > frontSector_.floorHeight, frontMiddle_);
                    noteMissing_(line_.backSidedef,
                                 frontSector_.ceilingHeight < backSector_.ceilingHeight && !sky_,
                                 frontSector_.floorHeight > backSector_.floorHeight, backMiddle_);
                }
            }
        }
    }

    m_level = &level;
    m_catalog = &catalog;
    m_baseSides = m_sides;
    m_baseSectors = m_sectors;
    resolveSprites(catalog);
    resolveAnimations();
    applyAnimationTick();
    m_ready = true;
    clearSectorHeights();
    return true;
}

void Scene::setAnimations(std::span<const AnimSequence> sequences)
{
    m_animations.assign(sequences.begin(), sequences.end());
    m_unknownAnimations.clear();
    if (m_ready) {
        resolveAnimations();
        applyAnimationTick();
    }
}

void Scene::setSpriteDefs(std::span<const SpriteDef> defs)
{
    m_spriteDefSource.assign(defs.begin(), defs.end());
    if (m_ready && m_catalog != nullptr) {
        resolveSprites(*m_catalog);
    }
}

void Scene::setSprites(std::span<const SpriteInstance> sprites)
{
    m_sprites.assign(sprites.begin(), sprites.end());
}

void Scene::clearSectorHeights()
{
    m_heights.clear();
    m_dirtySectors.clear();
    if (m_level != nullptr) {
        m_heights.resize(m_level->sectors().size());
        for (std::size_t i_ = 0; i_ < m_level->sectors().size(); ++i_) {
            m_heights[i_].floor = static_cast<double>(m_level->sectors()[i_].floorHeight);
            m_heights[i_].ceiling = static_cast<double>(m_level->sectors()[i_].ceilingHeight);
        }
    }
    ++m_heightVersion;
}

void Scene::setSectorHeights(std::span<const SectorHeight> heights)
{
    if (m_level == nullptr) {
        return;
    }
    if (m_heights.size() != m_level->sectors().size()) {
        clearSectorHeights();
    }
    m_dirtySectors.clear();
    const std::size_t count_ = std::min(heights.size(), m_heights.size());
    bool changed_ = false;
    for (std::size_t i_ = 0; i_ < count_; ++i_) {
        if (m_heights[i_].floor != heights[i_].floor ||
            m_heights[i_].ceiling != heights[i_].ceiling) {
            m_heights[i_] = heights[i_];
            m_dirtySectors.push_back(static_cast<int>(i_));
            changed_ = true;
        }
    }
    if (changed_) {
        ++m_heightVersion;
    }
}

double Scene::floorHeight(std::size_t sector) const
{
    if (sector < m_heights.size()) {
        return m_heights[sector].floor;
    }
    if (m_level != nullptr && sector < m_level->sectors().size()) {
        return static_cast<double>(m_level->sectors()[sector].floorHeight);
    }
    return 0.0;
}

double Scene::ceilingHeight(std::size_t sector) const
{
    if (sector < m_heights.size()) {
        return m_heights[sector].ceiling;
    }
    if (m_level != nullptr && sector < m_level->sectors().size()) {
        return static_cast<double>(m_level->sectors()[sector].ceilingHeight);
    }
    return 0.0;
}

void Scene::setTick(int tick)
{
    m_tick = tick < 0 ? 0 : tick;
    if (m_ready) {
        applyAnimationTick();
    }
}

void Scene::resolveAnimations()
{
    m_resolvedAnims.clear();
    m_unknownAnimations.clear();
    if (m_catalog == nullptr) {
        return;
    }
    auto resolveWall_ = [&](const std::string& name) {
        ResolvedTexture resolved_;
        if (isAbsentName(name)) {
            resolved_.absent = true;
            resolved_.missing = true;
            resolved_.texture = &m_fallback;
            return resolved_;
        }
        resolved_.texture = m_catalog->findTexture(name);
        if (resolved_.texture == nullptr) {
            resolved_.missing = true;
            resolved_.texture = &m_fallback;
            rememberMissing(m_unknownAnimations, name);
        }
        return resolved_;
    };
    auto resolveFlat_ = [&](const std::string& name) {
        ResolvedFlat resolved_;
        if (isSkyFlat(name)) {
            resolved_.sky = true;
            return resolved_;
        }
        const Graphics::Flat* flat_ = m_catalog->findFlat(name);
        if (flat_ == nullptr) {
            resolved_.missing = true;
            resolved_.texels = m_fallbackFlat.data();
            rememberMissing(m_unknownAnimations, name);
            return resolved_;
        }
        resolved_.texels = flat_->pixels().data();
        return resolved_;
    };
    for (const AnimSequence& sequence_ : m_animations) {
        ResolvedAnim resolved_;
        resolved_.kind = sequence_.kind;
        resolved_.ticksPerFrame = sequence_.ticksPerFrame;
        resolved_.names = sequence_.frames;
        bool missing_ = false;
        for (const std::string& frame_ : sequence_.frames) {
            if (sequence_.kind == AnimKind::Flat) {
                resolved_.flats.push_back(resolveFlat_(frame_));
                missing_ = missing_ || resolved_.flats.back().missing;
            } else {
                resolved_.walls.push_back(resolveWall_(frame_));
                missing_ = missing_ || resolved_.walls.back().missing;
            }
        }
        // Doom leaves an animation inactive when its pictures are absent.
        // The names stay in unknownAnimations for callers that want a count.
        if (missing_) {
            continue;
        }
        m_resolvedAnims.push_back(std::move(resolved_));
    }
}

void Scene::applyAnimationTick()
{
    if (m_baseSides.size() != m_sides.size() || m_baseSectors.size() != m_sectors.size()) {
        return;
    }
    m_sides = m_baseSides;
    m_sectors = m_baseSectors;
    auto frameIndex_ = [&](const ResolvedAnim& sequence) {
        if (sequence.names.empty() || sequence.ticksPerFrame <= 0) {
            return 0;
        }
        const int count_ = static_cast<int>(sequence.names.size());
        return (m_tick / sequence.ticksPerFrame) % count_;
    };
    auto animatedWall_ = [&](std::string_view original, const ResolvedTexture& fallback) {
        for (const ResolvedAnim& sequence_ : m_resolvedAnims) {
            if (sequence_.kind != AnimKind::Wall || sequence_.walls.empty()) {
                continue;
            }
            bool match_ = false;
            for (const std::string& name_ : sequence_.names) {
                if (namesEqualIgnoreCase(name_, original)) {
                    match_ = true;
                    break;
                }
            }
            if (!match_) {
                continue;
            }
            return sequence_.walls[static_cast<std::size_t>(frameIndex_(sequence_))];
        }
        return fallback;
    };
    auto animatedFlat_ = [&](std::string_view original, const ResolvedFlat& fallback) {
        for (const ResolvedAnim& sequence_ : m_resolvedAnims) {
            if (sequence_.kind != AnimKind::Flat || sequence_.flats.empty()) {
                continue;
            }
            bool match_ = false;
            for (const std::string& name_ : sequence_.names) {
                if (namesEqualIgnoreCase(name_, original)) {
                    match_ = true;
                    break;
                }
            }
            if (!match_) {
                continue;
            }
            return sequence_.flats[static_cast<std::size_t>(frameIndex_(sequence_))];
        }
        return fallback;
    };
    for (std::size_t i_ = 0; i_ < m_sides.size(); ++i_) {
        m_sides[i_].upper = animatedWall_(m_sideUpper[i_], m_baseSides[i_].upper);
        m_sides[i_].lower = animatedWall_(m_sideLower[i_], m_baseSides[i_].lower);
        m_sides[i_].middle = animatedWall_(m_sideMiddle[i_], m_baseSides[i_].middle);
    }
    for (std::size_t i_ = 0; i_ < m_sectors.size(); ++i_) {
        m_sectors[i_].floor = animatedFlat_(m_sectorFloor[i_], m_baseSectors[i_].floor);
        m_sectors[i_].ceiling = animatedFlat_(m_sectorCeiling[i_], m_baseSectors[i_].ceiling);
    }
}

void Scene::resolveSprites(const Graphics::Catalog& catalog)
{
    m_spriteDefs.clear();
    m_spriteImages.clear();
    m_missingSprites.clear();
    m_spriteDefs.resize(m_spriteDefSource.size());
    auto rasterize_ = [&](const Graphics::Patch& patch) {
        ResolvedSpriteImage image_;
        image_.width = patch.width();
        image_.height = patch.height();
        image_.leftOffset = patch.leftOffset();
        image_.topOffset = patch.topOffset();
        if (image_.width <= 0 || image_.height <= 0) {
            image_.missing = true;
            return image_;
        }
        std::vector<std::uint8_t> rowMajor_;
        std::vector<std::uint8_t> coverage_;
        patch.rasterize(rowMajor_, coverage_);
        image_.pixels.assign(static_cast<std::size_t>(image_.width * image_.height), 0);
        image_.coverage.assign(static_cast<std::size_t>(image_.width * image_.height), 0);
        for (int x_ = 0; x_ < image_.width; ++x_) {
            for (int y_ = 0; y_ < image_.height; ++y_) {
                const std::size_t src_ = static_cast<std::size_t>(y_ * image_.width + x_);
                const std::size_t dst_ = static_cast<std::size_t>(x_ * image_.height + y_);
                if (src_ < rowMajor_.size()) {
                    image_.pixels[dst_] = rowMajor_[src_];
                }
                if (src_ < coverage_.size()) {
                    image_.coverage[dst_] = coverage_[src_];
                }
            }
        }
        return image_;
    };

    auto findImage_ = [&](std::string_view name) {
        const Graphics::Patch* patch_ = catalog.findSprite(name);
        if (patch_ == nullptr) {
            patch_ = catalog.findPatch(name);
        }
        if (patch_ == nullptr) {
            rememberMissing(m_missingSprites, name);
            return -1;
        }
        m_spriteImages.push_back(rasterize_(*patch_));
        return static_cast<int>(m_spriteImages.size() - 1);
    };

    std::vector<std::string> imageNames_;
    auto imageIndex_ = [&](std::string_view name) {
        for (std::size_t i_ = 0; i_ < imageNames_.size(); ++i_) {
            if (namesEqualIgnoreCase(imageNames_[i_], name)) {
                return static_cast<int>(i_);
            }
        }
        const int index_ = findImage_(name);
        if (index_ < 0) {
            ResolvedSpriteImage fallback_;
            fallback_.width = 8;
            fallback_.height = 8;
            fallback_.leftOffset = 4;
            fallback_.topOffset = 8;
            fallback_.missing = true;
            fallback_.pixels.assign(64, 0);
            fallback_.coverage.assign(64, 1);
            for (int x_ = 0; x_ < 8; ++x_) {
                for (int y_ = 0; y_ < 8; ++y_) {
                    fallback_.pixels[static_cast<std::size_t>(x_ * 8 + y_)] =
                        ((x_ / 2) + (y_ / 2)) % 2 == 0 ? std::uint8_t{4} : std::uint8_t{176};
                }
            }
            m_spriteImages.push_back(std::move(fallback_));
            imageNames_.emplace_back(name);
            return static_cast<int>(m_spriteImages.size() - 1);
        }
        imageNames_.emplace_back(name);
        return index_;
    };

    for (std::size_t d_ = 0; d_ < m_spriteDefSource.size(); ++d_) {
        const SpriteDef& src_ = m_spriteDefSource[d_];
        m_spriteDefs[d_].name = src_.name;
        m_spriteDefs[d_].worldWidth = src_.worldWidth;
        m_spriteDefs[d_].worldHeight = src_.worldHeight;
        for (const SpriteFrameDef& frame_ : src_.frames) {
            ResolvedSpriteFrame resolved_;
            resolved_.image = imageIndex_(frame_.patch);
            resolved_.frame = frame_.frame;
            resolved_.rotation = frame_.rotation;
            resolved_.mirror = frame_.mirror;
            resolved_.fullBright = frame_.fullBright;
            m_spriteDefs[d_].frames.push_back(resolved_);
        }
    }
}

const ResolvedSpriteFrame* Scene::selectSpriteFrame(int def, int frame, double viewAngle,
                                                    double spriteAngle) const
{
    if (def < 0 || def >= static_cast<int>(m_spriteDefs.size())) {
        return nullptr;
    }
    const ResolvedSpriteDef& sprite_ = m_spriteDefs[static_cast<std::size_t>(def)];
    double relative_ = viewAngle - spriteAngle;
    if (!std::isfinite(relative_)) {
        relative_ = 0.0;
    }
    relative_ += 22.5;
    relative_ = std::fmod(relative_, 360.0);
    if (!std::isfinite(relative_)) {
        relative_ = 0.0;
    }
    if (relative_ < 0.0) {
        relative_ += 360.0;
    }
    if (relative_ >= 360.0) {
        relative_ = 0.0;
    }
    int rotation_ = 1 + static_cast<int>(relative_ / 45.0);
    if (rotation_ < 1) {
        rotation_ = 1;
    }
    if (rotation_ > 8) {
        rotation_ = 8;
    }
    const ResolvedSpriteFrame* any_ = nullptr;
    const ResolvedSpriteFrame* match_ = nullptr;
    for (const ResolvedSpriteFrame& candidate_ : sprite_.frames) {
        if (candidate_.frame != frame) {
            continue;
        }
        if (candidate_.rotation == 0) {
            any_ = &candidate_;
        }
        if (candidate_.rotation == rotation_) {
            match_ = &candidate_;
        }
    }
    if (match_ != nullptr) {
        return match_;
    }
    return any_;
}

} // namespace Render
