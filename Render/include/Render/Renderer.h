// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Scene.h>
#include <Render/Types.h>

#include <Map/Bsp.h>
#include <RasterForge/Framebuffer.h>
#include <View/Camera.h>

#include <vector>

namespace Render {

// Front-to-back textured wall renderer. Scratch storage is reused between
// frames. Optional hits receives one SurfaceHit per visible pixel.
class Renderer {
public:
    void render(RasterForge::Framebuffer& framebuffer, const Scene& scene, const View::Camera& camera,
                FrameStats* stats = nullptr, std::vector<SurfaceHit>* hits = nullptr);

    [[nodiscard]] const std::vector<ColumnClip>& clips() const { return m_clips; }
    [[nodiscard]] std::size_t clipCapacity() const { return m_clips.capacity(); }
    [[nodiscard]] std::size_t walkCapacity() const { return m_walk.subsectors().capacity(); }

private:
    Map::BspWalk m_walk;
    std::vector<ColumnClip> m_clips;
    std::vector<SurfaceHit> m_localHits;
};

} // namespace Render
