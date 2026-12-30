// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Sprite.h>
#include <Render/Types.h>

#include <Graphics/Catalog.h>
#include <Graphics/Texture.h>
#include <Map/Level.h>
#include <RasterForge/Indexed.h>

#include <cstdint>
#include <span>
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

// Column-major sprite image resolved at scene preparation. Pointers stay
// valid while the scene remains prepared and unmodified.
struct ResolvedSpriteImage {
    int width = 0;
    int height = 0;
    int leftOffset = 0;
    int topOffset = 0;
    std::vector<std::uint8_t> pixels;
    std::vector<std::uint8_t> coverage;
    bool missing = false;
};

struct ResolvedSpriteFrame {
    int image = -1;
    int frame = 0;
    int rotation = 0;
    bool mirror = false;
    bool fullBright = false;
};

struct ResolvedSpriteDef {
    std::string name;
    double worldWidth = 0.0;
    double worldHeight = 0.0;
    std::vector<ResolvedSpriteFrame> frames;
};

struct SectorHeight {
    double floor = 0.0;
    double ceiling = 128.0;
};

// Prepared map, textures, flats, sky, lighting, animations and sprites.
// Pointers into the catalog stay valid only while that catalog remains alive
// and unmodified. prepare() resolves every sidedef name, sector flat and the
// requested sky once. Animation frames and sprite pictures are also resolved
// then; later frames do not search the catalog. Render does not parse map
// names: the caller chooses skyTexture. The caller supplies simulation ticks;
// the scene never advances time itself.
class Scene {
public:
    [[nodiscard]] bool prepare(const Map::Level& level, const Graphics::Catalog& catalog,
                               std::string& error, std::string_view skyTexture = "SKY1");

    void setAnimations(std::span<const AnimSequence> sequences);
    void setSpriteDefs(std::span<const SpriteDef> defs);
    void setSprites(std::span<const SpriteInstance> sprites);
    void setTick(int tick);
    // Empty span restores the immutable map heights. Heights stay doubles so
    // fractional mover positions are not truncated. Only sectors whose values
    // change are marked dirty.
    void setSectorHeights(std::span<const SectorHeight> heights);
    void clearSectorHeights();

    [[nodiscard]] bool ready() const { return m_ready; }
    [[nodiscard]] double floorHeight(std::size_t sector) const;
    [[nodiscard]] double ceilingHeight(std::size_t sector) const;
    [[nodiscard]] std::uint64_t heightVersion() const { return m_heightVersion; }
    [[nodiscard]] const std::vector<int>& dirtySectors() const { return m_dirtySectors; }
    [[nodiscard]] const Map::Level* level() const { return m_level; }
    [[nodiscard]] const std::vector<ResolvedSide>& sides() const { return m_sides; }
    [[nodiscard]] const std::vector<ResolvedSector>& sectors() const { return m_sectors; }
    [[nodiscard]] const std::vector<std::string>& missingTextures() const
    {
        return m_missingTextures;
    }
    [[nodiscard]] const std::vector<std::string>& missingFlats() const { return m_missingFlats; }
    [[nodiscard]] const std::vector<std::string>& missingSprites() const
    {
        return m_missingSprites;
    }
    // Frame names from animation sequences whose pictures are absent. Those
    // sequences stay inactive, matching Doom.
    [[nodiscard]] const std::vector<std::string>& unknownAnimations() const
    {
        return m_unknownAnimations;
    }
    [[nodiscard]] const std::string& skyNote() const { return m_skyNote; }
    [[nodiscard]] const RasterForge::ColorTable& litColors(int table) const;
    [[nodiscard]] int lightTableCount() const { return m_lightTableCount; }
    [[nodiscard]] int lightTableFor(int light) const;
    [[nodiscard]] int lightTableForDistance(int light, double depth) const;
    [[nodiscard]] const Graphics::WallTexture& fallbackTexture() const { return m_fallback; }
    [[nodiscard]] const std::uint8_t* fallbackFlat() const { return m_fallbackFlat.data(); }
    [[nodiscard]] const std::uint8_t* skyTexels() const { return m_skyTexels.data(); }
    [[nodiscard]] int skyWidth() const { return m_skyWidth; }
    [[nodiscard]] int skyHeight() const { return m_skyHeight; }
    [[nodiscard]] bool skyMissing() const { return m_skyMissing; }
    [[nodiscard]] int tick() const { return m_tick; }
    [[nodiscard]] const std::vector<SpriteInstance>& sprites() const { return m_sprites; }
    [[nodiscard]] const std::vector<ResolvedSpriteDef>& spriteDefs() const { return m_spriteDefs; }
    [[nodiscard]] const ResolvedSpriteImage* spriteImage(int index) const;
    [[nodiscard]] const ResolvedSpriteFrame* selectSpriteFrame(int def, int frame, double viewAngle,
                                                               double spriteAngle) const;

private:
    void resolveAnimations();
    void applyAnimationTick();
    void resolveSprites(const Graphics::Catalog& catalog);

    const Map::Level* m_level = nullptr;
    const Graphics::Catalog* m_catalog = nullptr;
    RasterForge::ColorTable m_emptyColors{};
    std::vector<ResolvedSide> m_sides;
    std::vector<ResolvedSector> m_sectors;
    std::vector<std::string> m_sideUpper;
    std::vector<std::string> m_sideLower;
    std::vector<std::string> m_sideMiddle;
    std::vector<std::string> m_sectorFloor;
    std::vector<std::string> m_sectorCeiling;
    std::vector<std::string> m_missingTextures;
    std::vector<std::string> m_missingFlats;
    std::vector<std::string> m_missingSprites;
    std::vector<std::string> m_unknownAnimations;
    std::vector<RasterForge::ColorTable> m_litColors;
    std::vector<AnimSequence> m_animations;
    struct ResolvedAnim {
        AnimKind kind = AnimKind::Wall;
        int ticksPerFrame = 8;
        std::vector<std::string> names;
        std::vector<ResolvedTexture> walls;
        std::vector<ResolvedFlat> flats;
    };
    std::vector<ResolvedAnim> m_resolvedAnims;
    std::vector<ResolvedSide> m_baseSides;
    std::vector<ResolvedSector> m_baseSectors;
    std::vector<SpriteDef> m_spriteDefSource;
    std::vector<ResolvedSpriteDef> m_spriteDefs;
    std::vector<ResolvedSpriteImage> m_spriteImages;
    std::vector<SpriteInstance> m_sprites;
    Graphics::WallTexture m_fallback;
    std::vector<std::uint8_t> m_fallbackFlat;
    std::vector<std::uint8_t> m_skyTexels;
    std::string m_skyNote;
    int m_lightTableCount = 0;
    int m_skyWidth = 0;
    int m_skyHeight = 0;
    int m_tick = 0;
    bool m_skyMissing = false;
    bool m_ready = false;
    std::vector<SectorHeight> m_heights;
    std::vector<int> m_dirtySectors;
    std::uint64_t m_heightVersion = 0;
};

} // namespace Render
