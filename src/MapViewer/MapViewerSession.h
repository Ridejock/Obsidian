// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include "AiMap.h"
#include "ArsenalMap.h"
#include "CollisionWorld.h"
#include "CombatMap.h"
#include "EntityMap.h"
#include "InteractiveMap.h"
#include "MapView.h"
#include "SpriteLoad.h"

#include <Content/Definitions.h>

#include <Graphics/Catalog.h>
#include <Map/Bsp.h>
#include <Map/MapSet.h>
#include <RasterForge/Framebuffer.h>
#include <Render/Renderer.h>
#include <Render/Scene.h>
#include <Resources/ResourceManager.h>
#include <Simulation/Simulator.h>
#include <View/Camera.h>

#include <filesystem>
#include <string>
#include <unordered_map>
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
    ToggleStats,
    TogglePlayer,
    Use,
    ToggleHitscanRays,
    ToggleAiDebug,
    SelectWeapon1,
    SelectWeapon2,
    SelectWeapon3,
    SelectWeapon4,
    SelectWeapon5,
    SelectWeapon6,
    SelectWeapon7,
    SelectWeapon8,
    SelectWeapon9,
    CycleWeapon,
};

enum class ViewerMode {
    Map,
    Perspective,
    Textured,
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
    int tick = 0;
    std::filesystem::path spritesPath;
    std::filesystem::path animsPath;
    bool presentBench = false;
    int warmup = 8;
    // Degrees of yaw per mouse pixel. Default 0.15.
    double mouseSensitivity = 0.15;
    bool synthetic = false;
    bool syntheticEntities = false;
    bool syntheticCombat = false;
    bool syntheticAi = false;
    bool syntheticArsenal = false;
    double useReach = 64.0;
    std::filesystem::path dataDir;
};

class MapViewerSession {
public:
    [[nodiscard]] bool load(const MapViewerConfig& config, std::string& error);

    void handle(MapViewerKey key);
    void panPixels(double dx, double dy);
    void zoomAt(double screenX, double screenY, double factor);
    void tick(double dtSeconds, bool forward, bool back, bool strafeLeft, bool strafeRight,
              bool turnLeft, bool turnRight, bool up, bool down);
    void tickPlayer(double dtSeconds, bool forward, bool back, bool strafeLeft, bool strafeRight,
                    bool turnLeft, bool turnRight, bool run, bool use, bool fire = false);
    void addLookDelta(double mouseDx);
    void setPlayerMode(bool enabled);
    void setMouseSensitivity(double sensitivity);
    [[nodiscard]] double mouseSensitivity() const { return m_mouseSensitivity; }
    [[nodiscard]] bool advanceAnimation(double dtSeconds);
    void draw(RasterForge::Framebuffer& framebuffer, bool overlayRuntime = false);

    [[nodiscard]] int mapIndex() const { return m_index; }
    [[nodiscard]] const Map::MapSet& maps() const { return m_maps; }
    [[nodiscard]] const MapView& view() const { return m_view; }
    [[nodiscard]] const View::Camera& camera() const { return m_camera; }
    [[nodiscard]] ViewerMode mode() const { return m_mode; }
    [[nodiscard]] bool playerMode() const { return m_playerMode; }
    [[nodiscard]] const Simulation::PlayerState& player() const { return m_simulator.player(); }
    [[nodiscard]] double sceneFloorHeight(int sector) const
    {
        return m_scene.floorHeight(static_cast<std::size_t>(sector));
    }
    [[nodiscard]] std::string statusLine() const;
    [[nodiscard]] const std::string& playerModeNote() const { return m_playerModeNote; }
    [[nodiscard]] const Render::FrameStats& stats() const { return m_stats; }
    [[nodiscard]] std::size_t liveEntityCount() const { return m_simulator.registry().liveCount(); }
    [[nodiscard]] Simulation::EntityId playerId() const { return m_simulator.playerId(); }
    [[nodiscard]] const Simulation::CombatSnapshot& combatSnapshot() const
    {
        return m_simulator.combatSnapshot();
    }
    [[nodiscard]] const Simulation::WeaponTable& weapons() const { return m_simulator.weapons(); }
    [[nodiscard]] const Simulation::AmmoTypeTable& ammoTypes() const
    {
        return m_simulator.ammoTypes();
    }
    [[nodiscard]] const Simulation::DefinitionTable& definitions() const
    {
        return m_simulator.definitions();
    }
    [[nodiscard]] std::vector<Simulation::EntityId> liveEntityIds() const;
    [[nodiscard]] std::size_t spriteInstanceCount() const { return m_sprites.size(); }
    [[nodiscard]] int overlapEnterCount() const { return m_overlapEnters; }
    [[nodiscard]] int overlapExitCount() const { return m_overlapExits; }
    void writeDiagnostics() const;
    void fitCurrent();

private:
    void selectMap(int index);
    void spawnCamera();
    void rebuildCollisionWorld();
    void spawnPlayer();
    void syncCameraFromPlayer(double alpha);
    void boundsOfCurrent(double& minX, double& minY, double& maxX, double& maxY) const;
    void refreshWalk();
    void drawMap(RasterForge::Framebuffer& framebuffer);
    void drawPerspective(RasterForge::Framebuffer& framebuffer);
    void drawTextured(RasterForge::Framebuffer& framebuffer);
    void prepareScene();
    void applyDynamicHeights();
    void reanchorSprites();
    void applyEntitySprites();
    void loadViewerData();
    [[nodiscard]] bool loadEntityDefinitions(Simulation::DefinitionTable& definitions,
                                             std::unordered_map<int, std::string>& things,
                                             std::string& error);
    [[nodiscard]] bool loadCombatDefinitions(const Simulation::DefinitionTable& definitions,
                                             Simulation::WeaponTable& weapons,
                                             Simulation::DamageTypeTable& damageTypes,
                                             Simulation::AmmoTypeTable& ammoTypes,
                                             std::string& error);
    void spawnWorldEntities();
    void drawCombatOverlay(RasterForge::Framebuffer& framebuffer);
    void drawHitscanRays(RasterForge::Framebuffer& framebuffer);
    void drawAiDebug(RasterForge::Framebuffer& framebuffer);
    [[nodiscard]] std::filesystem::path resolveDataFile(const std::filesystem::path& requested,
                                                        std::string_view fallback) const;

    Resources::ResourceManager m_resources;
    Graphics::Catalog m_catalog;
    Map::MapSet m_maps;
    Render::Scene m_scene;
    Render::Renderer m_renderer;
    Render::FrameStats m_stats;
    MapView m_view;
    View::Camera m_camera;
    View::Camera m_spawn;
    Simulation::Simulator m_simulator;
    Simulation::World m_collisionWorld;
    bool m_playerMode = false;
    double m_pendingYaw = 0.0;
    double m_mouseSensitivity = 0.15;
    std::string m_playerModeNote;
    Map::BspWalk m_walk;
    int m_index = 0;
    ViewerMode m_mode = ViewerMode::Map;
    bool m_showPartitions = false;
    bool m_showBoxes = false;
    bool m_inspectTraversal = false;
    int m_inspectIndex = 0;
    bool m_showStats = false;
    bool m_showHitscanRays = false;
    bool m_showAiDebug = false;
    int m_pendingWeaponSlot = 0;
    bool m_pendingCycleWeapon = false;
    bool m_sceneReady = false;
    std::string m_sceneError;
    double m_lastRenderMs = 0.0;
    double m_animTime = 0.0;
    int m_tick = 0;
    bool m_tickLocked = false;
    ViewerSpriteData m_spriteData;
    std::vector<Render::SpriteDef> m_spriteDefs;
    std::vector<Render::SpriteInstance> m_sprites;
    std::vector<Render::SpriteInstance> m_staticSprites;
    std::vector<int> m_staticThingTypes;
    std::unordered_map<std::string, int> m_spriteIndex;
    Simulation::DefinitionTable m_entityDefinitions;
    Simulation::WeaponTable m_weapons;
    Simulation::DamageTypeTable m_damageTypes;
    Simulation::AmmoTypeTable m_ammoTypes;
    std::unordered_map<int, std::string> m_doomEntityThings;
    bool m_entityWorld = false;
    bool m_entitiesSpawned = false;
    int m_overlapEvents = 0;
    int m_overlapEnters = 0;
    int m_overlapExits = 0;
    std::uint64_t m_appliedHeightVersion = 0;
    std::filesystem::path m_spritesPath;
    std::filesystem::path m_animsPath;
    std::filesystem::path m_dataDir;
};

[[nodiscard]] bool parseMapViewerArgs(int argc, char** argv, MapViewerConfig& config,
                                      std::string& error);

} // namespace Obsidian
