// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Colormap.h>
#include <Graphics/Flat.h>
#include <Graphics/Palette.h>
#include <Graphics/Patch.h>
#include <Graphics/Texture.h>
#include <Graphics/Types.h>

#include <Resources/ResourceManager.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Graphics {

// Decoded graphics from an ordered ResourceManager.
//
// Lookup rules:
// - PLAYPAL, COLORMAP, PNAMES, TEXTURE1, TEXTURE2 use M1 last-matching-lump.
// - Flats come from F_START/F_END ranges, including nested F1_ markers and
//   PWAD FF_ markers. Later archives override earlier flats of the same name.
// - Patches used for browsing come from P_START/P_END ranges with the same
//   nested and PP_ rules. Texture composition resolves PNAMES first against
//   that catalog, then falls back to M1 last-match lump lookup so marker-less
//   archives still compose.
// - Sprite patches come from S_START/S_END ranges with the same nested and
//   SS_ rules. Later archives override earlier sprite patches of the same
//   name. Sprite lookup is separate from wall-patch lookup.
// - Duplicate wall-texture names: first successfully decoded declaration wins,
//   searching TEXTURE1 then TEXTURE2. A malformed definition does not reserve
//   its name, so a later valid duplicate may load. Later duplicates of a
//   successfully loaded name are diagnosed and ignored. This is intentional
//   and differs from M1 lump lookup.
// - A bad individual TEXTURE1/TEXTURE2 definition is diagnosed and skipped.
//   The rest of that lump still loads. An unusable count or offset table
//   rejects the whole lump.
class Catalog {
public:
    [[nodiscard]] static Catalog load(const Resources::ResourceManager& resources,
                                      GraphicsLimits limits = {});

    [[nodiscard]] const std::vector<Diagnostic>& diagnostics() const { return m_diagnostics; }

    [[nodiscard]] bool hasPalettes() const { return m_palettes.has_value(); }
    [[nodiscard]] PaletteSet* palettes() { return m_palettes ? &*m_palettes : nullptr; }
    [[nodiscard]] const PaletteSet* palettes() const { return m_palettes ? &*m_palettes : nullptr; }

    [[nodiscard]] bool hasColormaps() const { return m_colormaps.has_value(); }
    [[nodiscard]] ColormapSet* colormaps() { return m_colormaps ? &*m_colormaps : nullptr; }
    [[nodiscard]] const ColormapSet* colormaps() const
    {
        return m_colormaps ? &*m_colormaps : nullptr;
    }

    [[nodiscard]] const std::vector<Flat>& flats() const { return m_flats; }
    [[nodiscard]] const std::vector<Patch>& patches() const { return m_patches; }
    [[nodiscard]] const std::vector<Patch>& sprites() const { return m_sprites; }
    [[nodiscard]] const std::vector<WallTexture>& textures() const { return m_textures; }

    [[nodiscard]] const Flat* findFlat(std::string_view name) const;
    [[nodiscard]] const Patch* findPatch(std::string_view name) const;
    [[nodiscard]] const Patch* findSprite(std::string_view name) const;
    [[nodiscard]] const WallTexture* findTexture(std::string_view name) const;

private:
    std::optional<PaletteSet> m_palettes;
    std::optional<ColormapSet> m_colormaps;
    std::vector<Flat> m_flats;
    std::vector<Patch> m_patches;
    std::vector<Patch> m_sprites;
    std::vector<WallTexture> m_textures;
    std::vector<Diagnostic> m_diagnostics;
};

} // namespace Graphics
