// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Scene.h>
#include <Render/Types.h>

#include <Map/Bsp.h>
#include <RasterForge/Framebuffer.h>
#include <View/Camera.h>

#include <cstdint>
#include <vector>

namespace Render {

// Front-to-back textured renderer. Walls stay vertical columns. Visible floor,
// ceiling and sky intervals are recorded during the walk, then drawn as
// horizontal spans. Scratch storage is reused between frames. Optional hits
// receives one SurfaceHit per visible pixel.
class Renderer {
public:
    void render(RasterForge::Framebuffer& framebuffer, const Scene& scene, const View::Camera& camera,
                FrameStats* stats = nullptr, std::vector<SurfaceHit>* hits = nullptr);

    [[nodiscard]] const std::vector<ColumnClip>& clips() const { return m_clips; }
    [[nodiscard]] std::size_t clipCapacity() const { return m_clips.capacity(); }
    [[nodiscard]] std::size_t walkCapacity() const { return m_walk.subsectors().capacity(); }
    [[nodiscard]] std::size_t planeCapacity() const { return m_planes.capacity(); }

private:
    struct VisPlane {
        int height = 0;
        int light = 0;
        int sector = -1;
        const std::uint8_t* texels = nullptr;
        int texWidth = kFlatSize;
        int texHeight = kFlatSize;
        bool sky = false;
        bool ceiling = false;
        int minX = 0;
        int maxX = -1;
        std::vector<int> top;
        std::vector<int> bottom;
    };

    Map::BspWalk m_walk;
    std::vector<ColumnClip> m_clips;
    std::vector<SurfaceHit> m_localHits;
    std::vector<VisPlane> m_planes;
    std::vector<std::uint8_t> m_coverage;
    std::size_t m_planeCount = 0;
};

} // namespace Render
