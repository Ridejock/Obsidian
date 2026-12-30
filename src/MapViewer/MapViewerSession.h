// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include "MapView.h"

#include <Map/MapSet.h>
#include <RasterForge/Framebuffer.h>
#include <Resources/ResourceManager.h>

#include <filesystem>
#include <string>
#include <vector>

namespace Obsidian {

enum class MapViewerKey {
    PrevMap,
    NextMap,
    PanLeft,
    PanRight,
    PanUp,
    PanDown,
    ZoomIn,
    ZoomOut,
    Fit,
    Reset,
};

struct MapViewerConfig {
    std::filesystem::path wadPath;
    std::vector<std::filesystem::path> extraWads;
    int framebufferWidth = 640;
    int framebufferHeight = 400;
    bool headless = false;
    int frames = 0;
    std::string outputPath;
    std::string mapName;
    int index = 0;
};

class MapViewerSession {
public:
    [[nodiscard]] bool load(const MapViewerConfig& config, std::string& error);

    void handle(MapViewerKey key);
    void panPixels(double dx, double dy);
    void zoomAt(double screenX, double screenY, double factor);
    void draw(RasterForge::Framebuffer& framebuffer);

    [[nodiscard]] int mapIndex() const { return m_index; }
    [[nodiscard]] const Map::MapSet& maps() const { return m_maps; }
    [[nodiscard]] const MapView& view() const { return m_view; }
    [[nodiscard]] std::string statusLine() const;
    void writeDiagnostics() const;
    void fitCurrent();

private:
    void selectMap(int index);
    void boundsOfCurrent(double& minX, double& minY, double& maxX, double& maxY) const;

    Resources::ResourceManager m_resources;
    Map::MapSet m_maps;
    MapView m_view;
    int m_index = 0;
    bool m_dragging = false;
};

[[nodiscard]] bool parseMapViewerArgs(int argc, char** argv, MapViewerConfig& config,
                                      std::string& error);

} // namespace Obsidian
