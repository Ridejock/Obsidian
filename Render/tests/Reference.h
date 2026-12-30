// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Scene.h>
#include <Render/Sprite.h>
#include <Render/Types.h>

#include <Graphics/Catalog.h>
#include <Map/Level.h>
#include <View/Camera.h>

#include <span>
#include <vector>

namespace RenderTest {

struct ReferenceStats {
    int compared = 0;
    int mismatches = 0;
    int excluded = 0;
};

// Independent ray walker. Does not use BSP traversal, segs, ColumnClip,
// View projection, or Render helpers.
void renderReference(const Map::Level& level, const Graphics::Catalog& catalog,
                     const View::Camera& camera, int width, int height,
                     std::vector<Render::SurfaceHit>& hits,
                     std::span<const Render::SpriteInstance> sprites = {},
                     std::span<const Render::SpriteDef> defs = {},
                     std::span<const Render::SectorHeight> heights = {});

[[nodiscard]] ReferenceStats compareHits(const std::vector<Render::SurfaceHit>& rendered,
                                         const std::vector<Render::SurfaceHit>& reference,
                                         int width, int height);

} // namespace RenderTest
