// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include "MapView.h"

#include <Map/Bsp.h>
#include <Map/MapSet.h>
#include <RasterForge/Framebuffer.h>
#include <Resources/ResourceManager.h>
#include <View/Camera.h>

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
    ResetMap,
    ResetCamera,
    ToggleView,
    TogglePartitions,
    ToggleBoxes,
    ToggleTraversal,
    StepTraversalPrev,
    StepTraversalNext,
};

enum class ViewerMode {
    Map,
    Perspective,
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
    ViewerMode mode = ViewerMode::Map;
    bool overrideCamera = false;
    bool overrideYaw = false;
    double cameraX = 0.0;
    double cameraY = 0.0;
    double cameraZ = 0.0;
    double yaw = 0.0;
};

class MapViewerSession {
public:
    [[nodiscard]] bool load(const MapViewerConfig& config, std::string& error);

    void handle(MapViewerKey key);
    void panPixels(double dx, double dy);
    void zoomAt(double screenX, double screenY, double factor);
    void tick(double dtSeconds, bool forward, bool back, bool strafeLeft, bool strafeRight,
              bool turnLeft, bool turnRight, bool up, bool down);
    void draw(RasterForge::Framebuffer& framebuffer);

    [[nodiscard]] int mapIndex() const { return m_index; }
    [[nodiscard]] const Map::MapSet& maps() const { return m_maps; }
    [[nodiscard]] const MapView& view() const { return m_view; }
    [[nodiscard]] const View::Camera& camera() const { return m_camera; }
    [[nodiscard]] ViewerMode mode() const { return m_mode; }
    [[nodiscard]] std::string statusLine() const;
    void writeDiagnostics() const;
    void fitCurrent();

private:
    void selectMap(int index);
    void spawnCamera();
    void boundsOfCurrent(double& minX, double& minY, double& maxX, double& maxY) const;
    void refreshWalk();
    void drawMap(RasterForge::Framebuffer& framebuffer);
    void drawPerspective(RasterForge::Framebuffer& framebuffer);

    Resources::ResourceManager m_resources;
    Map::MapSet m_maps;
    MapView m_view;
    View::Camera m_camera;
    View::Camera m_spawn;
    Map::BspWalk m_walk;
    int m_index = 0;
    ViewerMode m_mode = ViewerMode::Map;
    bool m_showPartitions = false;
    bool m_showBoxes = false;
    bool m_inspectTraversal = false;
    int m_inspectIndex = 0;
};

[[nodiscard]] bool parseMapViewerArgs(int argc, char** argv, MapViewerConfig& config,
                                      std::string& error);

} // namespace Obsidian
