// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Render/Scene.h>
#include <Render/Types.h>

#include <Graphics/Texture.h>
#include <Map/Bsp.h>
#include <RasterForge/Framebuffer.h>
#include <View/Camera.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Render {

// Front-to-back textured renderer. Walls stay vertical columns. Visible floor,
// ceiling and sky intervals are recorded during the walk, then drawn as
// horizontal spans. Masked walls and sprites are collected as vertical
// fragments and drawn after the opaque pass. Scratch storage is reused
// between frames. Optional hits receives one SurfaceHit per visible pixel.
class Renderer {
public:
    void render(RasterForge::Framebuffer& framebuffer, const Scene& scene,
                const View::Camera& camera, FrameStats* stats = nullptr,
                std::vector<SurfaceHit>* hits = nullptr);

    [[nodiscard]] const std::vector<ColumnClip>& clips() const { return m_clips; }
    [[nodiscard]] std::size_t clipCapacity() const { return m_clips.capacity(); }
    [[nodiscard]] std::size_t walkCapacity() const { return m_walk.subsectors().capacity(); }
    [[nodiscard]] std::size_t planeCapacity() const { return m_planes.capacity(); }
    [[nodiscard]] std::size_t fragmentCapacity() const { return m_fragments.capacity(); }

private:
    struct VisPlane {
        double height = 0.0;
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

    struct Occluder {
        double depth = 0.0;
        int y0 = 0;
        int y1 = 0;
    };

    struct PlaneOccluder {
        double height = 0.0;
        int y0 = 0;
        int y1 = 0;
        bool sky = false;
        bool used = false;
    };

    struct MaskedFragment {
        double depth = 0.0;
        int x = 0;
        int y0 = 0;
        int y1 = 0;
        int uIndex = 0;
        int linedef = -1;
        int side = -1;
        int sector = -1;
        int light = 0;
        int sprite = -1;
        double pegZ = 0.0;
        double yOffset = 0.0;
        double v0 = 0.0;
        double vStep = 0.0;
        bool fromBottom = false;
        bool spriteFrag = false;
        bool fullBright = false;
        bool mirror = false;
        const Graphics::WallTexture* wall = nullptr;
        const ResolvedSpriteImage* image = nullptr;
        SurfaceKind kind = SurfaceKind::Masked;
    };

    Map::BspWalk m_walk;
    std::vector<ColumnClip> m_clips;
    std::vector<SurfaceHit> m_localHits;
    std::vector<VisPlane> m_planes;
    std::vector<std::uint8_t> m_coverage;
    std::vector<std::vector<Occluder>> m_occluders;
    std::vector<std::vector<PlaneOccluder>> m_planeOccluders;
    std::vector<MaskedFragment> m_fragments;
    std::vector<std::vector<int>> m_columnFragments;
    std::vector<double> m_nearDepth;
    std::vector<int> m_visibleRuns;
    std::size_t m_planeCount = 0;
};

} // namespace Render
