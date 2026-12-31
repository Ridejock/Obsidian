// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "MapViewerSession.h"

#include "../Viewer/Font.h"

#include <RasterForge/Line.h>
#include <Render/Sprite.h>
#include <View/Projection.h>

#include <fstream>
#include <sstream>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>

namespace Obsidian {
namespace {

constexpr RasterForge::Color kBackground{12, 14, 18, 255};
constexpr RasterForge::Color kOneSided{230, 230, 230, 255};
constexpr RasterForge::Color kTwoSided{80, 170, 210, 255};
constexpr RasterForge::Color kText{220, 220, 220, 255};
constexpr RasterForge::Color kWarn{220, 160, 80, 255};
constexpr RasterForge::Color kCamera{240, 200, 70, 255};
constexpr RasterForge::Color kFov{180, 140, 50, 255};
constexpr RasterForge::Color kHighlight{90, 220, 120, 255};
constexpr RasterForge::Color kPartition{160, 90, 200, 255};
constexpr RasterForge::Color kBox{70, 90, 130, 255};
constexpr RasterForge::Color kInspect{240, 90, 90, 255};

[[nodiscard]] std::string skyTextureForMap(std::string_view name)
{
    auto digit_ = [](char ch) { return ch >= '0' && ch <= '9'; };
    if (name.size() >= 5 && (name[0] == 'M' || name[0] == 'm') &&
        (name[1] == 'A' || name[1] == 'a') && (name[2] == 'P' || name[2] == 'p') &&
        digit_(name[3]) && digit_(name[4])) {
        const int map_ = (name[3] - '0') * 10 + (name[4] - '0');
        if (map_ >= 21) {
            return "SKY3";
        }
        if (map_ >= 12) {
            return "SKY2";
        }
        return "SKY1";
    }
    if (name.size() >= 4 && (name[0] == 'E' || name[0] == 'e') && digit_(name[1]) &&
        (name[2] == 'M' || name[2] == 'm') && digit_(name[3])) {
        const int episode_ = name[1] - '0';
        if (episode_ >= 4) {
            return "SKY4";
        }
        if (episode_ == 3) {
            return "SKY3";
        }
        if (episode_ == 2) {
            return "SKY2";
        }
        return "SKY1";
    }
    return "SKY1";
}

void drawText(RasterForge::Framebuffer& framebuffer, int x, int y, std::string_view text,
              RasterForge::Color color)
{
    int cursor_ = x;
    for (char raw_ : text) {
        const auto ch_ = static_cast<unsigned char>(raw_);
        const int index_ =
            (ch_ >= kFontFirst && ch_ <= kFontLast) ? (ch_ - kFontFirst) : ('?' - kFontFirst);
        for (int row_ = 0; row_ < kFontHeight; ++row_) {
            const std::uint8_t bits_ = kFontGlyphs[index_][row_];
            for (int col_ = 0; col_ < kFontWidth; ++col_) {
                if ((bits_ & static_cast<std::uint8_t>(0x80u >> col_)) != 0) {
                    framebuffer.setPixel(cursor_ + col_, y + row_, color);
                }
            }
        }
        cursor_ += kFontWidth;
    }
}

bool parseInt(const char* text, int& value)
{
    if (text == nullptr) {
        return false;
    }
    const std::string_view view_(text);
    if (view_.empty()) {
        return false;
    }
    int parsed_ = 0;
    const char* const begin_ = view_.data();
    const char* const end_ = begin_ + view_.size();
    const std::from_chars_result result_ = std::from_chars(begin_, end_, parsed_);
    if (result_.ec != std::errc() || result_.ptr != end_) {
        return false;
    }
    value = parsed_;
    return true;
}

bool parseDouble(const char* text, double& value)
{
    if (text == nullptr) {
        return false;
    }
    const std::string_view view_(text);
    if (view_.empty()) {
        return false;
    }
    // libc++ on Apple Clang does not provide floating-point std::from_chars.
    if (view_.front() == '+' || view_.front() == ' ' || view_.front() == '\t') {
        return false;
    }
    errno = 0;
    char* end_ = nullptr;
    const double parsed_ = std::strtod(view_.data(), &end_);
    if (end_ != view_.data() + view_.size() || errno == ERANGE || !std::isfinite(parsed_)) {
        return false;
    }
    value = parsed_;
    return true;
}

[[nodiscard]] std::int32_t toScreenCoord(double value)
{
    if (value > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
        return std::numeric_limits<std::int32_t>::max();
    }
    if (value < static_cast<double>(std::numeric_limits<std::int32_t>::min())) {
        return std::numeric_limits<std::int32_t>::min();
    }
    return static_cast<std::int32_t>(std::llround(value));
}

[[nodiscard]] bool toDrawCoord(double value, std::int32_t& out)
{
    if (!std::isfinite(value)) {
        return false;
    }
    if (value < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
        value > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
        return false;
    }
    out = static_cast<std::int32_t>(std::llround(value));
    return true;
}

void drawWorldLine(RasterForge::Framebuffer& framebuffer, const MapView& view, double x0, double y0,
                   double x1, double y1, RasterForge::Color color)
{
    const ScreenPoint a_ = view.worldToScreen(x0, y0);
    const ScreenPoint b_ = view.worldToScreen(x1, y1);
    (void)RasterForge::drawLine(framebuffer, toScreenCoord(a_.x), toScreenCoord(a_.y),
                                toScreenCoord(b_.x), toScreenCoord(b_.y), color);
}

struct ClippedDraw {
    bool visible = false;
    bool clippedA = false;
    bool clippedB = false;
};

ClippedDraw drawProjectedEdge(RasterForge::Framebuffer& framebuffer, const View::Camera& camera,
                              double x0, double y0, double z0, double x1, double y1, double z1,
                              RasterForge::Color color)
{
    ClippedDraw result_;
    const View::CameraPoint a_ = View::worldToCamera(camera, x0, y0, z0);
    const View::CameraPoint b_ = View::worldToCamera(camera, x1, y1, z1);
    const View::ClippedSegment clipped_ = View::clipToNearPlane(a_, b_, camera.nearPlane);
    if (!clipped_.visible) {
        return result_;
    }
    View::ScreenPoint sa_;
    View::ScreenPoint sb_;
    if (!View::projectPoint(camera, clipped_.a, framebuffer.width(), framebuffer.height(), sa_) ||
        !View::projectPoint(camera, clipped_.b, framebuffer.width(), framebuffer.height(), sb_)) {
        return result_;
    }
    std::int32_t xA_ = 0;
    std::int32_t yA_ = 0;
    std::int32_t xB_ = 0;
    std::int32_t yB_ = 0;
    if (!toDrawCoord(sa_.x, xA_) || !toDrawCoord(sa_.y, yA_) || !toDrawCoord(sb_.x, xB_) ||
        !toDrawCoord(sb_.y, yB_)) {
        return result_;
    }
    (void)RasterForge::drawLine(framebuffer, xA_, yA_, xB_, yB_, color);
    result_.visible = true;
    result_.clippedA = clipped_.clippedA;
    result_.clippedB = clipped_.clippedB;
    return result_;
}

void drawProjectedVertical(RasterForge::Framebuffer& framebuffer, const View::Camera& camera,
                           double wx, double wy, double floorZ, double ceilZ,
                           RasterForge::Color color)
{
    const View::CameraPoint floor_ = View::worldToCamera(camera, wx, wy, floorZ);
    const View::CameraPoint ceil_ = View::worldToCamera(camera, wx, wy, ceilZ);
    if (floor_.depth < camera.nearPlane || ceil_.depth < camera.nearPlane) {
        return;
    }
    View::ScreenPoint sf_;
    View::ScreenPoint sc_;
    if (!View::projectPoint(camera, floor_, framebuffer.width(), framebuffer.height(), sf_) ||
        !View::projectPoint(camera, ceil_, framebuffer.width(), framebuffer.height(), sc_)) {
        return;
    }
    std::int32_t xf_ = 0;
    std::int32_t yf_ = 0;
    std::int32_t xc_ = 0;
    std::int32_t yc_ = 0;
    if (!toDrawCoord(sf_.x, xf_) || !toDrawCoord(sf_.y, yf_) || !toDrawCoord(sc_.x, xc_) ||
        !toDrawCoord(sc_.y, yc_)) {
        return;
    }
    (void)RasterForge::drawLine(framebuffer, xf_, yf_, xc_, yc_, color);
}

} // namespace

bool MapViewerSession::load(const MapViewerConfig& config, std::string& error)
{
    const std::filesystem::path previousDataDir_ = m_dataDir;
    m_dataDir = config.dataDir;
    Simulation::DefinitionTable stagedDefs_;
    std::unordered_map<int, std::string> stagedThings_;
    Simulation::WeaponTable stagedWeapons_;
    Simulation::DamageTypeTable stagedTypes_;
    Simulation::AmmoTypeTable stagedAmmo_;
    if (!loadEntityDefinitions(stagedDefs_, stagedThings_, error) ||
        !loadCombatDefinitions(stagedDefs_, stagedWeapons_, stagedTypes_, stagedAmmo_, error)) {
        m_dataDir = previousDataDir_;
        return false;
    }

    m_resources = Resources::ResourceManager{};
    Resources::WadError wadError_;
    if (config.syntheticArsenal) {
        if (!m_resources.loadMemory(buildArsenalWad(), wadError_)) {
            error =
                std::format("synthetic map: {} at offset {}", wadError_.reason, wadError_.offset);
            return false;
        }
    } else if (config.syntheticAi) {
        if (!m_resources.loadMemory(buildAiWad(), wadError_)) {
            error =
                std::format("synthetic map: {} at offset {}", wadError_.reason, wadError_.offset);
            return false;
        }
    } else if (config.syntheticCombat) {
        if (!m_resources.loadMemory(buildCombatWad(), wadError_)) {
            error =
                std::format("synthetic map: {} at offset {}", wadError_.reason, wadError_.offset);
            return false;
        }
    } else if (config.syntheticEntities) {
        if (!m_resources.loadMemory(buildEntityWad(), wadError_)) {
            error =
                std::format("synthetic map: {} at offset {}", wadError_.reason, wadError_.offset);
            return false;
        }
    } else if (config.synthetic) {
        if (!m_resources.loadMemory(buildInteractiveWad(), wadError_)) {
            error =
                std::format("synthetic map: {} at offset {}", wadError_.reason, wadError_.offset);
            return false;
        }
    } else if (!m_resources.loadFile(config.wadPath, wadError_)) {
        error = std::format("{}: {} at offset {}", config.wadPath.string(), wadError_.reason,
                            wadError_.offset);
        return false;
    }
    for (const auto& extra_ : config.extraWads) {
        if (!m_resources.loadFile(extra_, wadError_)) {
            error = std::format("{}: {} at offset {}", extra_.string(), wadError_.reason,
                                wadError_.offset);
            return false;
        }
    }
    m_maps = Map::MapSet::load(m_resources);
    m_catalog = Graphics::Catalog::load(m_resources);
    m_view.setViewport(config.framebufferWidth, config.framebufferHeight);
    m_index = 0;
    m_mode = config.mode;
    if (!config.mapName.empty()) {
        bool found_ = false;
        for (std::size_t i_ = 0; i_ < m_maps.maps().size(); ++i_) {
            if (m_maps.find(config.mapName) == &m_maps.maps()[i_]) {
                m_index = static_cast<int>(i_);
                found_ = true;
                break;
            }
        }
        if (!found_) {
            error = std::format("unknown map: {}", config.mapName);
            return false;
        }
    } else if (config.index < 0 ||
               (!m_maps.maps().empty() &&
                static_cast<std::size_t>(config.index) >= m_maps.maps().size()) ||
               (m_maps.maps().empty() && config.index != 0)) {
        error = std::format("map index {} is out of range", config.index);
        return false;
    } else {
        m_index = config.index;
    }
    fitCurrent();
    spawnCamera();
    rebuildCollisionWorld();
    if (config.overrideCamera) {
        m_camera.x = config.cameraX;
        m_camera.y = config.cameraY;
        m_camera.z = config.cameraZ;
    }
    if (config.overrideYaw) {
        m_camera.yaw = View::normalizeYaw(config.yaw);
    }
    refreshWalk();
    setMouseSensitivity(config.mouseSensitivity);
    Simulation::SimulationConfig simConfig_ = m_simulator.config();
    simConfig_.useReach = config.useReach;
    m_simulator.setConfig(simConfig_);
    m_tick = config.tick;
    m_tickLocked = config.headless || config.tick != 0;
    m_spritesPath = config.spritesPath;
    m_animsPath = config.animsPath;
    loadViewerData();
    m_entityDefinitions = std::move(stagedDefs_);
    m_doomEntityThings = std::move(stagedThings_);
    m_weapons = std::move(stagedWeapons_);
    m_damageTypes = std::move(stagedTypes_);
    m_ammoTypes = std::move(stagedAmmo_);
    m_simulator.setDamageTypes(m_damageTypes);
    m_simulator.setAmmoTypes(m_ammoTypes);
    m_simulator.setWeapons(m_weapons);
    m_simulator.setDefinitions(m_entityDefinitions);
    m_simulator.setPlayerWeapon("test_pistol");
    spawnPlayer();
    prepareScene();
    spawnWorldEntities();
    return true;
}

std::filesystem::path MapViewerSession::resolveDataFile(const std::filesystem::path& requested,
                                                        std::string_view fallback) const
{
    if (!requested.empty()) {
        return requested;
    }
    if (!m_dataDir.empty()) {
        const std::filesystem::path rooted_ = m_dataDir / std::string(fallback);
        if (std::filesystem::exists(rooted_)) {
            return rooted_;
        }
    }
    const std::filesystem::path candidates_[] = {
        std::filesystem::path("data") / std::string(fallback),
        std::filesystem::path("bin") / "data" / std::string(fallback),
        std::filesystem::path("..") / "bin" / "data" / std::string(fallback),
        std::filesystem::path("..") / "data" / std::string(fallback),
    };
    for (const std::filesystem::path& candidate_ : candidates_) {
        if (std::filesystem::exists(candidate_)) {
            return candidate_;
        }
    }
    return {};
}

void MapViewerSession::loadViewerData()
{
    std::string error_;
    const std::filesystem::path things_ = resolveDataFile(m_spritesPath, "doom-things.txt");
    const std::filesystem::path anims_ = resolveDataFile(m_animsPath, "doom-anims.txt");
    if (!loadViewerSpriteData(things_, anims_, m_spriteData, error_)) {
        std::cerr << error_ << '\n';
        m_spriteData = ViewerSpriteData{};
    }
}

void MapViewerSession::prepareScene()
{
    m_sceneReady = false;
    m_sceneError.clear();
    if (m_maps.maps().empty()) {
        m_sceneError = "no maps";
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    if (!level_.usable()) {
        m_sceneError = "map geometry is unusable";
        return;
    }
    if (!level_.bspUsable()) {
        m_sceneError = "BSP data is unusable; textured view needs a valid tree";
        return;
    }
    if (!m_scene.prepare(level_, m_catalog, m_sceneError, skyTextureForMap(level_.name()))) {
        return;
    }
    m_scene.setAnimations(m_spriteData.animations);
    std::vector<Render::SpriteInstance> sprites_;
    std::vector<std::string> notes_;
    buildMapSprites(level_, m_catalog, m_spriteData, m_spriteDefs, sprites_, notes_,
                    &m_staticThingTypes);
    m_scene.setSpriteDefs(m_spriteDefs);
    m_sprites = sprites_;
    m_staticSprites = sprites_;
    m_spriteIndex.clear();
    m_scene.setSprites(m_sprites);
    m_appliedHeightVersion = 0;
    m_scene.setTick(m_tick);
    m_sceneReady = true;
    for (const std::string& name_ : m_scene.missingTextures()) {
        std::cerr << std::format("missing texture {}\n", name_);
    }
    for (const std::string& name_ : m_scene.missingFlats()) {
        std::cerr << std::format("missing flat {}\n", name_);
    }
    for (const std::string& name_ : m_scene.missingSprites()) {
        std::cerr << std::format("missing sprite {}\n", name_);
    }
    // Missing animation pictures are normal for a partial WAD and for the
    // synthetic map. Doom skips those entries without a per-name warning.
    for (const std::string& note_ : m_spriteData.notes) {
        std::cerr << note_ << '\n';
    }
    for (const std::string& note_ : notes_) {
        std::cerr << note_ << '\n';
    }
    if (!m_scene.skyNote().empty()) {
        std::cerr << m_scene.skyNote() << '\n';
    }
}

void MapViewerSession::boundsOfCurrent(double& minX, double& minY, double& maxX, double& maxY) const
{
    minX = 0.0;
    minY = 0.0;
    maxX = 1.0;
    maxY = 1.0;
    if (m_maps.maps().empty()) {
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    if (level_.vertices().empty()) {
        return;
    }
    minX = maxX = level_.vertices()[0].x;
    minY = maxY = level_.vertices()[0].y;
    for (const Map::Vertex& vertex_ : level_.vertices()) {
        minX = std::min(minX, static_cast<double>(vertex_.x));
        minY = std::min(minY, static_cast<double>(vertex_.y));
        maxX = std::max(maxX, static_cast<double>(vertex_.x));
        maxY = std::max(maxY, static_cast<double>(vertex_.y));
    }
}

void MapViewerSession::fitCurrent()
{
    double minX_ = 0.0;
    double minY_ = 0.0;
    double maxX_ = 1.0;
    double maxY_ = 1.0;
    boundsOfCurrent(minX_, minY_, maxX_, maxY_);
    m_view.fit(minX_, minY_, maxX_, maxY_);
}

void MapViewerSession::spawnCamera()
{
    m_spawn = View::Camera{};
    if (!m_maps.maps().empty()) {
        const Map::SpawnPose pose_ =
            Map::selectSpawn(m_maps.maps()[static_cast<std::size_t>(m_index)]);
        m_spawn.x = pose_.x;
        m_spawn.y = pose_.y;
        m_spawn.z = pose_.z;
        m_spawn.yaw = View::normalizeYaw(pose_.yaw);
    }
    m_camera = m_spawn;
}

void MapViewerSession::rebuildCollisionWorld()
{
    m_collisionWorld = Simulation::World{};
    if (m_maps.maps().empty()) {
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    if (!level_.usable()) {
        return;
    }
    m_collisionWorld = collisionWorldFromLevel(level_);
    m_simulator.setWorld(m_collisionWorld);
    m_entityWorld = false;
    m_entitiesSpawned = false;
}

void MapViewerSession::spawnPlayer()
{
    m_pendingYaw = 0.0;
    if (!Simulation::worldValid(m_collisionWorld)) {
        return;
    }
    const double yaw_ = m_spawn.yaw;
    (void)m_simulator.spawn(m_spawn.x, m_spawn.y, yaw_);
}

void MapViewerSession::syncCameraFromPlayer(double alpha)
{
    const Simulation::CameraPose pose_ = m_simulator.interpolatedCamera(alpha);
    m_camera.x = pose_.x;
    m_camera.y = pose_.y;
    m_camera.z = pose_.z;
    m_camera.yaw = View::normalizeYaw(pose_.yaw);
}

void MapViewerSession::refreshWalk()
{
    m_walk.clear();
    if (m_maps.maps().empty()) {
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    Map::traverseFrontToBack(level_, m_camera.x, m_camera.y, m_walk);
    if (m_inspectIndex < 0) {
        m_inspectIndex = 0;
    }
    if (!m_walk.subsectors().empty() &&
        m_inspectIndex >= static_cast<int>(m_walk.subsectors().size())) {
        m_inspectIndex = static_cast<int>(m_walk.subsectors().size()) - 1;
    }
}

void MapViewerSession::selectMap(int index)
{
    if (m_maps.maps().empty()) {
        m_index = 0;
        return;
    }
    const int count_ = static_cast<int>(m_maps.maps().size());
    m_index = (index % count_ + count_) % count_;
    fitCurrent();
    spawnCamera();
    rebuildCollisionWorld();
    spawnPlayer();
    m_inspectIndex = 0;
    refreshWalk();
    prepareScene();
    spawnWorldEntities();
}

void MapViewerSession::handle(MapViewerKey key)
{
    constexpr double kPan = 32.0;
    switch (key) {
    case MapViewerKey::PrevMap:
        selectMap(m_index - 1);
        break;
    case MapViewerKey::NextMap:
        selectMap(m_index + 1);
        break;
    case MapViewerKey::PanLeft:
        m_view.panPixels(-kPan, 0.0);
        break;
    case MapViewerKey::PanRight:
        m_view.panPixels(kPan, 0.0);
        break;
    case MapViewerKey::PanUp:
        m_view.panPixels(0.0, -kPan);
        break;
    case MapViewerKey::PanDown:
        m_view.panPixels(0.0, kPan);
        break;
    case MapViewerKey::ZoomIn:
        m_view.zoomBy(1.25);
        break;
    case MapViewerKey::ZoomOut:
        m_view.zoomBy(0.8);
        break;
    case MapViewerKey::Fit:
    case MapViewerKey::ResetMap:
        fitCurrent();
        break;
    case MapViewerKey::ResetCamera:
        View::resetCamera(m_camera, m_spawn);
        spawnPlayer();
        if (m_playerMode) {
            syncCameraFromPlayer(1.0);
        }
        refreshWalk();
        break;
    case MapViewerKey::TogglePlayer:
        setPlayerMode(!m_playerMode);
        break;
    case MapViewerKey::Use:
        break;
    case MapViewerKey::ToggleView:
        if (m_mode == ViewerMode::Map) {
            m_mode = ViewerMode::Perspective;
        } else if (m_mode == ViewerMode::Perspective) {
            m_mode = ViewerMode::Textured;
        } else {
            m_mode = ViewerMode::Map;
        }
        break;
    case MapViewerKey::ToggleStats:
        m_showStats = !m_showStats;
        break;
    case MapViewerKey::ToggleHitscanRays:
        m_showHitscanRays = !m_showHitscanRays;
        break;
    case MapViewerKey::ToggleAiDebug:
        m_showAiDebug = !m_showAiDebug;
        break;
    case MapViewerKey::SelectWeapon1:
        m_pendingWeaponSlot = 1;
        break;
    case MapViewerKey::SelectWeapon2:
        m_pendingWeaponSlot = 2;
        break;
    case MapViewerKey::SelectWeapon3:
        m_pendingWeaponSlot = 3;
        break;
    case MapViewerKey::SelectWeapon4:
        m_pendingWeaponSlot = 4;
        break;
    case MapViewerKey::SelectWeapon5:
        m_pendingWeaponSlot = 5;
        break;
    case MapViewerKey::SelectWeapon6:
        m_pendingWeaponSlot = 6;
        break;
    case MapViewerKey::SelectWeapon7:
        m_pendingWeaponSlot = 7;
        break;
    case MapViewerKey::SelectWeapon8:
        m_pendingWeaponSlot = 8;
        break;
    case MapViewerKey::SelectWeapon9:
        m_pendingWeaponSlot = 9;
        break;
    case MapViewerKey::CycleWeapon:
        m_pendingCycleWeapon = true;
        break;
    case MapViewerKey::TogglePartitions:
        m_showPartitions = !m_showPartitions;
        break;
    case MapViewerKey::ToggleBoxes:
        m_showBoxes = !m_showBoxes;
        break;
    case MapViewerKey::ToggleTraversal:
        m_inspectTraversal = !m_inspectTraversal;
        m_inspectIndex = 0;
        break;
    case MapViewerKey::StepTraversalPrev:
        if (m_inspectTraversal && !m_walk.subsectors().empty()) {
            m_inspectIndex = (m_inspectIndex + static_cast<int>(m_walk.subsectors().size()) - 1) %
                             static_cast<int>(m_walk.subsectors().size());
        }
        break;
    case MapViewerKey::StepTraversalNext:
        if (m_inspectTraversal && !m_walk.subsectors().empty()) {
            m_inspectIndex = (m_inspectIndex + 1) % static_cast<int>(m_walk.subsectors().size());
        }
        break;
    }
}

void MapViewerSession::panPixels(double dx, double dy)
{
    m_view.panPixels(dx, dy);
}

void MapViewerSession::zoomAt(double screenX, double screenY, double factor)
{
    m_view.zoomAt(screenX, screenY, factor);
}

void MapViewerSession::tick(double dtSeconds, bool forward, bool back, bool strafeLeft,
                            bool strafeRight, bool turnLeft, bool turnRight, bool up, bool down)
{
    if (!std::isfinite(dtSeconds) || dtSeconds <= 0.0) {
        return;
    }
    const double move_ = View::kDefaultMoveSpeed * dtSeconds;
    const double turn_ = View::kDefaultTurnSpeed * dtSeconds;
    const double height_ = View::kDefaultHeightSpeed * dtSeconds;
    bool moved_ = false;
    if (forward) {
        View::moveForward(m_camera, move_);
        moved_ = true;
    }
    if (back) {
        View::moveForward(m_camera, -move_);
        moved_ = true;
    }
    if (strafeRight) {
        View::strafeRight(m_camera, move_);
        moved_ = true;
    }
    if (strafeLeft) {
        View::strafeRight(m_camera, -move_);
        moved_ = true;
    }
    if (turnLeft) {
        View::rotateYaw(m_camera, turn_);
        moved_ = true;
    }
    if (turnRight) {
        View::rotateYaw(m_camera, -turn_);
        moved_ = true;
    }
    if (up) {
        View::adjustHeight(m_camera, height_);
        moved_ = true;
    }
    if (down) {
        View::adjustHeight(m_camera, -height_);
        moved_ = true;
    }
    if (moved_) {
        refreshWalk();
    }
}

void MapViewerSession::addLookDelta(double mouseDx)
{
    if (!std::isfinite(mouseDx) || !m_playerMode) {
        return;
    }
    // Mouse right turns right. Yaw is counter-clockwise positive, so a
    // rightward delta subtracts from yaw. The delta is consumed on the next
    // simulation tick so it stays part of the command stream.
    m_pendingYaw -= mouseDx * m_mouseSensitivity;
}

void MapViewerSession::setMouseSensitivity(double sensitivity)
{
    if (!std::isfinite(sensitivity) || sensitivity <= 0.0) {
        m_mouseSensitivity = 0.15;
        return;
    }
    m_mouseSensitivity = sensitivity;
}

void MapViewerSession::setPlayerMode(bool enabled)
{
    if (enabled == m_playerMode) {
        return;
    }
    m_pendingYaw = 0.0;
    m_playerModeNote.clear();
    if (!enabled) {
        m_playerMode = false;
        if (m_entityWorld && !m_maps.maps().empty() &&
            m_maps.maps()[static_cast<std::size_t>(m_index)].name() != "ENTITIES" &&
            m_maps.maps()[static_cast<std::size_t>(m_index)].name() != "COMBAT" &&
            m_maps.maps()[static_cast<std::size_t>(m_index)].name() != "AI" &&
            m_maps.maps()[static_cast<std::size_t>(m_index)].name() != "ARSENAL") {
            m_sprites = m_staticSprites;
            m_scene.setSprites(m_sprites);
        }
        return;
    }
    if (!Simulation::worldValid(m_collisionWorld)) {
        m_playerMode = false;
        m_playerModeNote = "player mode unavailable";
        return;
    }
    if (m_simulator.registry().alive(m_simulator.playerId())) {
        m_playerMode = true;
        if (!Simulation::pointInsideWorld(m_collisionWorld, m_camera.x, m_camera.y)) {
            m_playerModeNote = "player spawned at map start";
        }
        spawnWorldEntities();
        syncCameraFromPlayer(1.0);
        refreshWalk();
        return;
    }
    if (m_simulator.spawn(m_camera.x, m_camera.y, m_camera.yaw)) {
        m_playerMode = true;
        spawnWorldEntities();
        syncCameraFromPlayer(1.0);
        refreshWalk();
        return;
    }
    if (m_simulator.spawn(m_spawn.x, m_spawn.y, m_spawn.yaw)) {
        m_playerMode = true;
        m_playerModeNote = "player spawned at map start";
        spawnWorldEntities();
        syncCameraFromPlayer(1.0);
        refreshWalk();
        return;
    }
    m_playerMode = false;
    m_playerModeNote = "player spawn failed";
}

void MapViewerSession::applyDynamicHeights()
{
    if (!m_sceneReady) {
        return;
    }
    const Simulation::HeightSnapshot& snapshot_ = m_simulator.snapshot();
    if (snapshot_.floor.size() != m_simulator.world().sectors.size()) {
        return;
    }
    std::vector<Render::SectorHeight> heights_(snapshot_.floor.size());
    for (std::size_t i_ = 0; i_ < heights_.size(); ++i_) {
        heights_[i_].floor = snapshot_.floor[i_];
        heights_[i_].ceiling = snapshot_.ceiling[i_];
    }
    m_scene.setSectorHeights(heights_);
    if (m_scene.heightVersion() != m_appliedHeightVersion) {
        reanchorSprites();
        m_appliedHeightVersion = m_scene.heightVersion();
    }
}

void MapViewerSession::reanchorSprites()
{
    if (m_entityWorld) {
        applyEntitySprites();
        return;
    }
    if (m_maps.maps().empty()) {
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    for (Render::SpriteInstance& sprite_ : m_sprites) {
        if (const auto sector_ = Map::findSector(level_, sprite_.x, sprite_.y)) {
            sprite_.z = m_scene.floorHeight(*sector_);
        }
    }
    m_scene.setSprites(m_sprites);
}

bool MapViewerSession::loadEntityDefinitions(Simulation::DefinitionTable& definitions,
                                             std::unordered_map<int, std::string>& things,
                                             std::string& error)
{
    Simulation::DefinitionTable stagedDefs_;
    std::unordered_map<int, std::string> stagedThings_;
    const std::filesystem::path dir_ = resolveDataFile({}, "entities");
    if (!dir_.empty() && std::filesystem::is_directory(dir_)) {
        const Content::LoadResult loaded_ = Content::loadDefinitionsDirectory(dir_);
        if (!loaded_.ok) {
            error = "entity definitions failed to load";
            for (const Content::Diagnostic& diagnostic_ : loaded_.diagnostics) {
                std::cerr << std::format("{}:{}: {}\n", diagnostic_.file, diagnostic_.path,
                                         diagnostic_.reason);
            }
            return false;
        }
        stagedDefs_ = loaded_.definitions;
    }
    const std::filesystem::path doomDefs_ = resolveDataFile({}, "doom-entities.json");
    if (!doomDefs_.empty()) {
        Content::LoadResult loaded_ = Content::loadDefinitionsFile(doomDefs_);
        if (!loaded_.ok) {
            error = "doom entity definitions failed to load";
            return false;
        }
        for (const Simulation::EntityDefinition& definition_ : loaded_.definitions.definitions()) {
            std::string addError_;
            if (!stagedDefs_.add(definition_, addError_)) {
                error = addError_.empty() ? "duplicate entity definition" : addError_;
                return false;
            }
        }
    }
    const std::filesystem::path things_ = resolveDataFile({}, "doom-entity-things.txt");
    if (!things_.empty()) {
        std::ifstream in_(things_);
        std::string line_;
        while (std::getline(in_, line_)) {
            if (line_.empty() || line_[0] == '#') {
                continue;
            }
            std::istringstream row_(line_);
            int type_ = 0;
            std::string id_;
            if (row_ >> type_ >> id_) {
                if (!stagedDefs_.findId(id_)) {
                    error =
                        std::format("doom entity mapping references unknown definition '{}'", id_);
                    std::cerr << error << '\n';
                    return false;
                }
                stagedThings_[type_] = id_;
            }
        }
    }
    definitions = std::move(stagedDefs_);
    things = std::move(stagedThings_);
    return true;
}

bool MapViewerSession::loadCombatDefinitions(const Simulation::DefinitionTable& definitions,
                                             Simulation::WeaponTable& weapons,
                                             Simulation::DamageTypeTable& damageTypes,
                                             Simulation::AmmoTypeTable& ammoTypes,
                                             std::string& error)
{
    Simulation::WeaponTable stagedWeapons_;
    Simulation::DamageTypeTable stagedTypes_;
    Simulation::AmmoTypeTable stagedAmmo_;
    const std::filesystem::path types_ = resolveDataFile({}, "damage-types.json");
    if (!types_.empty()) {
        const Content::DamageTypeLoadResult loaded_ = Content::loadDamageTypesFile(types_);
        if (!loaded_.ok) {
            error = "damage types failed to load";
            for (const Content::Diagnostic& diagnostic_ : loaded_.diagnostics) {
                std::cerr << std::format("{}:{}: {}\n", diagnostic_.file, diagnostic_.path,
                                         diagnostic_.reason);
            }
            return false;
        }
        stagedTypes_ = loaded_.types;
    }
    const std::filesystem::path weapons_ = resolveDataFile({}, "weapons");
    if (!weapons_.empty() && std::filesystem::is_directory(weapons_)) {
        const Content::WeaponLoadResult loaded_ = Content::loadWeaponsDirectory(weapons_);
        if (!loaded_.ok) {
            error = "weapon definitions failed to load";
            for (const Content::Diagnostic& diagnostic_ : loaded_.diagnostics) {
                std::cerr << std::format("{}:{}: {}\n", diagnostic_.file, diagnostic_.path,
                                         diagnostic_.reason);
            }
            return false;
        }
        stagedWeapons_ = loaded_.weapons;
    }
    const std::filesystem::path ammo_ = resolveDataFile({}, "ammo-types.json");
    if (!ammo_.empty()) {
        const Content::AmmoTypeLoadResult loaded_ = Content::loadAmmoTypesFile(ammo_);
        if (!loaded_.ok) {
            error = "ammo types failed to load";
            for (const Content::Diagnostic& diagnostic_ : loaded_.diagnostics) {
                std::cerr << std::format("{}:{}: {}\n", diagnostic_.file, diagnostic_.path,
                                         diagnostic_.reason);
            }
            return false;
        }
        stagedAmmo_ = loaded_.types;
    }
    stagedWeapons_.resolveDamageTypes(stagedTypes_);
    stagedWeapons_.resolveAmmoTypes(stagedAmmo_);
    std::vector<Content::Diagnostic> references_;
    if (!Content::validateCombatReferences(definitions, stagedWeapons_, stagedTypes_, stagedAmmo_,
                                           references_)) {
        error = "combat content references are unresolved";
        for (const Content::Diagnostic& diagnostic_ : references_) {
            std::cerr << std::format("{}:{}: {}\n", diagnostic_.file, diagnostic_.path,
                                     diagnostic_.reason);
        }
        return false;
    }
    weapons = std::move(stagedWeapons_);
    damageTypes = std::move(stagedTypes_);
    ammoTypes = std::move(stagedAmmo_);
    return true;
}

void MapViewerSession::spawnWorldEntities()
{
    m_simulator.setDefinitions(m_entityDefinitions);
    if (m_maps.maps().empty()) {
        return;
    }
    if (m_entitiesSpawned) {
        applyEntitySprites();
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    if (level_.name() == "ENTITIES") {
        m_entityWorld = true;
        m_entitiesSpawned = true;
        auto spawn_ = [&](std::string_view id, double x, double y, double yaw) {
            Simulation::Transform transform_;
            transform_.x = x;
            transform_.y = y;
            transform_.yaw = yaw;
            if (const auto sector_ = Map::findSector(level_, x, y)) {
                if (*sector_ < level_.sectors().size()) {
                    transform_.z = static_cast<double>(level_.sectors()[*sector_].floorHeight);
                }
            }
            (void)m_simulator.spawnDefinition(id, transform_);
        };
        spawn_("industrial_lamp", 180.0, 72.0, 0.0);
        spawn_("fern_tuft", 96.0, 188.0, 0.0);
        spawn_("patrol_drone", 96.0, 64.0, 0.0);
        spawn_("overlap_pad", 140.0, 128.0, 0.0);
        spawn_("solid_crate", 272.0, 128.0, 0.0);
        spawn_("solid_crate", 400.0, 128.0, 0.0);
        Simulation::Transform spark_;
        spark_.x = 80.0;
        spark_.y = 80.0;
        m_simulator.queueEffect("spark_burst", spark_, 90);
        m_simulator.publishEntities();
        applyEntitySprites();
        return;
    }
    if (level_.name() == "COMBAT") {
        m_entityWorld = true;
        m_entitiesSpawned = true;
        auto spawn_ = [&](std::string_view id, double x, double y, double z, double yaw) {
            Simulation::Transform transform_;
            transform_.x = x;
            transform_.y = y;
            transform_.z = z;
            transform_.yaw = yaw;
            if (z == 0.0) {
                if (const auto sector_ = Map::findSector(level_, x, y)) {
                    if (*sector_ < level_.sectors().size()) {
                        transform_.z = static_cast<double>(level_.sectors()[*sector_].floorHeight);
                    }
                }
            }
            (void)m_simulator.spawnDefinition(id, transform_);
        };
        spawn_("combat_short", 160.0, 80.0, 0.0, 180.0);
        spawn_("combat_dummy", 160.0, 176.0, 0.0, 180.0);
        spawn_("combat_float", 200.0, 128.0, 52.0, 180.0);
        spawn_("combat_dummy", 16.0, 128.0, 0.0, 0.0);
        spawn_("combat_dummy", 188.0, 120.0, 0.0, 180.0);
        spawn_("combat_dummy", 196.0, 136.0, 0.0, 180.0);
        spawn_("combat_dummy", 400.0, 128.0, 0.0, 180.0);
        spawn_("combat_dummy", 128.0, 320.0, 0.0, 270.0);
        m_simulator.publishEntities();
        applyEntitySprites();
        return;
    }
    if (level_.name() == "AI") {
        m_entityWorld = true;
        m_entitiesSpawned = true;
        auto spawn_ = [&](std::string_view id, double x, double y, double yaw) {
            Simulation::Transform transform_;
            transform_.x = x;
            transform_.y = y;
            transform_.yaw = yaw;
            if (const auto sector_ = Map::findSector(level_, x, y)) {
                if (*sector_ < level_.sectors().size()) {
                    transform_.z = static_cast<double>(level_.sectors()[*sector_].floorHeight);
                }
            }
            (void)m_simulator.spawnDefinition(id, transform_);
        };
        spawn_("ai_guard", 180.0, 80.0, 180.0);
        spawn_("ai_guard", 180.0, 176.0, 180.0);
        spawn_("ai_guard", 400.0, 128.0, 180.0);
        spawn_("ai_pillar", 128.0, 192.0, 0.0);
        m_simulator.publishEntities();
        applyEntitySprites();
        return;
    }
    if (level_.name() == "ARSENAL") {
        m_entityWorld = true;
        m_entitiesSpawned = true;
        m_simulator.setPlayerWeapon("arsenal_pistol");
        auto spawn_ = [&](std::string_view id, double x, double y, double yaw) {
            Simulation::Transform transform_;
            transform_.x = x;
            transform_.y = y;
            transform_.yaw = yaw;
            if (const auto sector_ = Map::findSector(level_, x, y)) {
                if (*sector_ < level_.sectors().size()) {
                    transform_.z = static_cast<double>(level_.sectors()[*sector_].floorHeight);
                }
            }
            (void)m_simulator.spawnDefinition(id, transform_);
        };
        spawn_("health_pack", 96.0, 80.0, 0.0);
        spawn_("ammo_pack", 96.0, 176.0, 0.0);
        spawn_("rocket_pickup", 140.0, 128.0, 0.0);
        spawn_("arsenal_guard", 400.0, 80.0, 180.0);
        spawn_("arsenal_guard", 400.0, 176.0, 180.0);
        spawn_("ai_pillar", 180.0, 192.0, 0.0);
        m_simulator.publishEntities();
        applyEntitySprites();
        return;
    }
    if (!m_playerMode) {
        return;
    }
    m_entityWorld = true;
    m_entitiesSpawned = true;
    for (const Map::Thing& thing_ : level_.things()) {
        const auto found_ = m_doomEntityThings.find(static_cast<int>(thing_.type));
        if (found_ == m_doomEntityThings.end()) {
            continue;
        }
        Simulation::Transform transform_;
        transform_.x = static_cast<double>(thing_.x);
        transform_.y = static_cast<double>(thing_.y);
        transform_.yaw = static_cast<double>(thing_.angle);
        if (const auto sector_ = Map::findSector(level_, transform_.x, transform_.y)) {
            if (*sector_ < level_.sectors().size()) {
                transform_.z = static_cast<double>(level_.sectors()[*sector_].floorHeight);
            }
        }
        if (!m_simulator.spawnDefinition(found_->second, transform_).valid()) {
            std::cerr << std::format("failed to spawn mapped entity '{}'\n", found_->second);
        }
    }
    m_simulator.publishEntities();
    applyEntitySprites();
}

void MapViewerSession::applyEntitySprites()
{
    if (!m_sceneReady) {
        return;
    }
    m_sprites.clear();
    if (m_staticSprites.size() == m_staticThingTypes.size()) {
        for (std::size_t i_ = 0; i_ < m_staticSprites.size(); ++i_) {
            if (m_doomEntityThings.find(m_staticThingTypes[i_]) != m_doomEntityThings.end()) {
                continue;
            }
            m_sprites.push_back(m_staticSprites[i_]);
        }
    }
    const Simulation::EntitySnapshot& snapshot_ = m_simulator.entitySnapshot();
    bool defsChanged_ = false;
    for (const Simulation::EntityVisualState& visual_ : snapshot_.visuals) {
        int defIndex_ = -1;
        const auto existing_ = m_spriteIndex.find(visual_.sprite);
        if (existing_ != m_spriteIndex.end()) {
            defIndex_ = existing_->second;
        } else {
            Render::SpriteDef def_;
            def_.name = visual_.sprite;
            int frames_ = 1;
            for (const Simulation::EntityDefinition& definition_ :
                 m_entityDefinitions.definitions()) {
                if (definition_.visual && definition_.visual->sprite == visual_.sprite) {
                    frames_ = definition_.visual->frameCount;
                    break;
                }
            }
            std::vector<std::string> notes_;
            for (int frameIndex_ = 0; frameIndex_ < frames_; ++frameIndex_) {
                discoverSpriteFrames(m_catalog, visual_.sprite,
                                     static_cast<char>('A' + frameIndex_), frameIndex_, def_,
                                     notes_);
            }
            if (def_.frames.empty()) {
                m_spriteIndex[visual_.sprite] = -1;
                continue;
            }
            defIndex_ = static_cast<int>(m_spriteDefs.size());
            m_spriteIndex[visual_.sprite] = defIndex_;
            m_spriteDefs.push_back(std::move(def_));
            defsChanged_ = true;
        }
        if (defIndex_ < 0) {
            continue;
        }
        Render::SpriteInstance sprite_;
        sprite_.x = visual_.x;
        sprite_.y = visual_.y;
        sprite_.z = visual_.z;
        sprite_.angle = visual_.yaw;
        sprite_.def = defIndex_;
        sprite_.frame = visual_.frame;
        sprite_.fullBright = visual_.fullBright;
        m_sprites.push_back(sprite_);
    }
    if (defsChanged_) {
        m_scene.setSpriteDefs(m_spriteDefs);
    }
    m_overlapEnters = 0;
    m_overlapExits = 0;
    m_overlapEvents = 0;
    for (const Simulation::OverlapEvent& event_ : snapshot_.overlaps) {
        if (event_.kind == Simulation::OverlapKind::Enter) {
            ++m_overlapEnters;
            ++m_overlapEvents;
        } else if (event_.kind == Simulation::OverlapKind::Exit) {
            ++m_overlapExits;
        }
    }
    m_scene.setSprites(m_sprites);
}

void MapViewerSession::tickPlayer(double dtSeconds, bool forward, bool back, bool strafeLeft,
                                  bool strafeRight, bool turnLeft, bool turnRight, bool run,
                                  bool use, bool fire)
{
    if (!m_playerMode) {
        return;
    }
    Simulation::MoveCommand command_;
    if (forward) {
        command_.forward += 1.0;
    }
    if (back) {
        command_.forward -= 1.0;
    }
    if (strafeRight) {
        command_.strafe += 1.0;
    }
    if (strafeLeft) {
        command_.strafe -= 1.0;
    }
    command_.run = run;
    command_.use = use;
    command_.fire = fire;
    command_.weaponSlot = m_pendingWeaponSlot;
    command_.cycleWeapon = m_pendingCycleWeapon;
    m_pendingWeaponSlot = 0;
    m_pendingCycleWeapon = false;
    const double tickTurn_ =
        View::kDefaultTurnSpeed * Simulation::tickDuration(m_simulator.config());
    double keyYaw_ = 0.0;
    if (turnLeft) {
        keyYaw_ += tickTurn_;
    }
    if (turnRight) {
        keyYaw_ -= tickTurn_;
    }

    const int ticks_ = m_simulator.clock().consume(dtSeconds);
    if (ticks_ <= 0) {
        syncCameraFromPlayer(m_simulator.clock().interpolationAlpha());
        applyDynamicHeights();
        refreshWalk();
        return;
    }
    for (int i_ = 0; i_ < ticks_; ++i_) {
        command_.yawDelta = m_pendingYaw + keyYaw_;
        m_pendingYaw = 0.0;
        m_simulator.tick(command_);
    }
    syncCameraFromPlayer(m_simulator.clock().interpolationAlpha());
    applyDynamicHeights();
    if (m_entityWorld) {
        applyEntitySprites();
    }
    refreshWalk();
}

bool MapViewerSession::advanceAnimation(double dtSeconds)
{
    if (m_tickLocked || !std::isfinite(dtSeconds) || dtSeconds <= 0.0) {
        return false;
    }
    m_animTime += dtSeconds;
    const int next_ = static_cast<int>(m_animTime * 35.0);
    if (next_ == m_tick) {
        return false;
    }
    m_tick = next_;
    if (m_sceneReady) {
        m_scene.setTick(m_tick);
    }
    return m_mode == ViewerMode::Textured;
}

void MapViewerSession::drawMap(RasterForge::Framebuffer& framebuffer)
{
    if (m_maps.maps().empty()) {
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    if (!level_.usable()) {
        return;
    }
    for (std::size_t i_ = 0; i_ < level_.linedefs().size(); ++i_) {
        if (!level_.linedefDrawable(i_)) {
            continue;
        }
        const Map::Linedef& line_ = level_.linedefs()[i_];
        const Map::Vertex& a_ = level_.vertices()[line_.startVertex];
        const Map::Vertex& b_ = level_.vertices()[line_.endVertex];
        const bool twoSided_ = line_.backSidedef != Map::kNoSidedef;
        drawWorldLine(framebuffer, m_view, a_.x, a_.y, b_.x, b_.y,
                      twoSided_ ? kTwoSided : kOneSided);
    }

    if (level_.bspUsable()) {
        const auto current_ = Map::findSubsector(level_, m_camera.x, m_camera.y);
        if (current_ && *current_ < level_.subsectors().size()) {
            const Map::Subsector& sub_ = level_.subsectors()[*current_];
            for (std::uint16_t s_ = 0; s_ < sub_.segCount; ++s_) {
                const std::size_t index_ = static_cast<std::size_t>(sub_.firstSeg) + s_;
                if (!level_.segDrawable(index_)) {
                    continue;
                }
                const Map::Seg& seg_ = level_.segs()[index_];
                const Map::Vertex& a_ = level_.vertices()[seg_.startVertex];
                const Map::Vertex& b_ = level_.vertices()[seg_.endVertex];
                drawWorldLine(framebuffer, m_view, a_.x, a_.y, b_.x, b_.y, kHighlight);
            }
        }
        if (m_inspectTraversal && m_inspectIndex >= 0 &&
            static_cast<std::size_t>(m_inspectIndex) < m_walk.subsectors().size()) {
            const std::uint16_t inspect_ =
                m_walk.subsectors()[static_cast<std::size_t>(m_inspectIndex)];
            if (inspect_ < level_.subsectors().size()) {
                const Map::Subsector& sub_ = level_.subsectors()[inspect_];
                for (std::uint16_t s_ = 0; s_ < sub_.segCount; ++s_) {
                    const std::size_t index_ = static_cast<std::size_t>(sub_.firstSeg) + s_;
                    if (!level_.segDrawable(index_)) {
                        continue;
                    }
                    const Map::Seg& seg_ = level_.segs()[index_];
                    const Map::Vertex& a_ = level_.vertices()[seg_.startVertex];
                    const Map::Vertex& b_ = level_.vertices()[seg_.endVertex];
                    drawWorldLine(framebuffer, m_view, a_.x, a_.y, b_.x, b_.y, kInspect);
                }
            }
        }
        if (m_showPartitions) {
            for (const Map::Node& node_ : level_.nodes()) {
                drawWorldLine(framebuffer, m_view, node_.x, node_.y, node_.x + node_.dx,
                              node_.y + node_.dy, kPartition);
            }
        }
        if (m_showBoxes) {
            for (const Map::Node& node_ : level_.nodes()) {
                const Map::BoundingBox* boxes_[2] = {&node_.rightBox, &node_.leftBox};
                for (const Map::BoundingBox* box_ : boxes_) {
                    drawWorldLine(framebuffer, m_view, box_->left, box_->bottom, box_->right,
                                  box_->bottom, kBox);
                    drawWorldLine(framebuffer, m_view, box_->right, box_->bottom, box_->right,
                                  box_->top, kBox);
                    drawWorldLine(framebuffer, m_view, box_->right, box_->top, box_->left,
                                  box_->top, kBox);
                    drawWorldLine(framebuffer, m_view, box_->left, box_->top, box_->left,
                                  box_->bottom, kBox);
                }
            }
        }
    }

    const ScreenPoint origin_ = m_view.worldToScreen(m_camera.x, m_camera.y);
    const double yawRad_ = m_camera.yaw * 0.017453292519943295;
    const double fovRad_ = m_camera.horizontalFov * 0.017453292519943295;
    // Screen Y grows downward, while map Y grows north.
    const double headingX_ = std::cos(yawRad_);
    const double headingY_ = -std::sin(yawRad_);
    constexpr double kMarker = 4.0;
    constexpr double kHeading = 22.0;
    constexpr double kFovReach = 46.0;

    auto drawScreen = [&](double x0, double y0, double x1, double y1, RasterForge::Color color) {
        (void)RasterForge::drawLine(framebuffer, toScreenCoord(x0), toScreenCoord(y0),
                                    toScreenCoord(x1), toScreenCoord(y1), color);
    };

    drawScreen(origin_.x - kMarker, origin_.y, origin_.x + kMarker, origin_.y, kCamera);
    drawScreen(origin_.x, origin_.y - kMarker, origin_.x, origin_.y + kMarker, kCamera);

    const double tipX_ = origin_.x + headingX_ * kHeading;
    const double tipY_ = origin_.y + headingY_ * kHeading;
    drawScreen(origin_.x, origin_.y, tipX_, tipY_, kCamera);
    const double leftX_ = -headingY_;
    const double leftY_ = headingX_;
    drawScreen(tipX_, tipY_, tipX_ - headingX_ * 6.0 + leftX_ * 4.0,
               tipY_ - headingY_ * 6.0 + leftY_ * 4.0, kCamera);
    drawScreen(tipX_, tipY_, tipX_ - headingX_ * 6.0 - leftX_ * 4.0,
               tipY_ - headingY_ * 6.0 - leftY_ * 4.0, kCamera);

    const double fovLeftX_ = std::cos(yawRad_ + fovRad_ * 0.5);
    const double fovLeftY_ = -std::sin(yawRad_ + fovRad_ * 0.5);
    const double fovRightX_ = std::cos(yawRad_ - fovRad_ * 0.5);
    const double fovRightY_ = -std::sin(yawRad_ - fovRad_ * 0.5);
    drawScreen(origin_.x, origin_.y, origin_.x + fovLeftX_ * kFovReach,
               origin_.y + fovLeftY_ * kFovReach, kFov);
    drawScreen(origin_.x, origin_.y, origin_.x + fovRightX_ * kFovReach,
               origin_.y + fovRightY_ * kFovReach, kFov);
}

void MapViewerSession::drawPerspective(RasterForge::Framebuffer& framebuffer)
{
    if (m_maps.maps().empty()) {
        drawText(framebuffer, 8, 40, "no maps", kWarn);
        return;
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    if (!level_.usable()) {
        drawText(framebuffer, 8, 40, "map geometry is unusable", kWarn);
        return;
    }
    if (!level_.bspUsable()) {
        drawText(framebuffer, 8, 40, "BSP data is unusable; perspective view needs a valid tree",
                 kWarn);
        return;
    }
    if (!View::cameraParamsValid(m_camera)) {
        drawText(framebuffer, 8, 40, "camera parameters are invalid", kWarn);
        return;
    }

    refreshWalk();
    for (std::uint16_t subIndex_ : m_walk.subsectors()) {
        if (subIndex_ >= level_.subsectors().size()) {
            continue;
        }
        const Map::Subsector& sub_ = level_.subsectors()[subIndex_];
        for (std::uint16_t s_ = 0; s_ < sub_.segCount; ++s_) {
            const std::size_t index_ = static_cast<std::size_t>(sub_.firstSeg) + s_;
            if (!level_.segDrawable(index_)) {
                continue;
            }
            const Map::Seg& seg_ = level_.segs()[index_];
            const Map::Linedef& line_ = level_.linedefs()[seg_.linedef];
            const Map::Vertex& va_ = level_.vertices()[seg_.startVertex];
            const Map::Vertex& vb_ = level_.vertices()[seg_.endVertex];
            const std::uint16_t sideIndex_ =
                seg_.direction == 0 ? line_.frontSidedef : line_.backSidedef;
            if (sideIndex_ >= level_.sidedefs().size()) {
                continue;
            }
            const std::uint16_t sectorIndex_ = level_.sidedefs()[sideIndex_].sector;
            if (sectorIndex_ >= level_.sectors().size()) {
                continue;
            }
            const Map::Sector& sector_ = level_.sectors()[sectorIndex_];
            const bool twoSided_ = line_.backSidedef != Map::kNoSidedef;
            const RasterForge::Color color_ = twoSided_ ? kTwoSided : kOneSided;
            const double floor_ = static_cast<double>(sector_.floorHeight);
            const double ceil_ = static_cast<double>(sector_.ceilingHeight);
            const ClippedDraw floorEdge_ = drawProjectedEdge(framebuffer, m_camera, va_.x, va_.y,
                                                             floor_, vb_.x, vb_.y, floor_, color_);
            (void)drawProjectedEdge(framebuffer, m_camera, va_.x, va_.y, ceil_, vb_.x, vb_.y, ceil_,
                                    color_);
            if (!floorEdge_.clippedA) {
                drawProjectedVertical(framebuffer, m_camera, va_.x, va_.y, floor_, ceil_, color_);
            }
            if (!floorEdge_.clippedB) {
                drawProjectedVertical(framebuffer, m_camera, vb_.x, vb_.y, floor_, ceil_, color_);
            }
            if (twoSided_) {
                const std::uint16_t otherIndex_ =
                    seg_.direction == 0 ? line_.backSidedef : line_.frontSidedef;
                if (otherIndex_ < level_.sidedefs().size()) {
                    const std::uint16_t otherSector_ = level_.sidedefs()[otherIndex_].sector;
                    if (otherSector_ < level_.sectors().size()) {
                        const Map::Sector& back_ = level_.sectors()[otherSector_];
                        if (back_.floorHeight != sector_.floorHeight) {
                            const double z_ = static_cast<double>(back_.floorHeight);
                            (void)drawProjectedEdge(framebuffer, m_camera, va_.x, va_.y, z_, vb_.x,
                                                    vb_.y, z_, color_);
                        }
                        if (back_.ceilingHeight != sector_.ceilingHeight) {
                            const double z_ = static_cast<double>(back_.ceilingHeight);
                            (void)drawProjectedEdge(framebuffer, m_camera, va_.x, va_.y, z_, vb_.x,
                                                    vb_.y, z_, color_);
                        }
                    }
                }
            }
        }
    }
}

void MapViewerSession::drawTextured(RasterForge::Framebuffer& framebuffer)
{
    if (!m_sceneReady) {
        const std::string message_ =
            m_sceneError.empty() ? "textured view is unavailable" : m_sceneError;
        drawText(framebuffer, 8, 40, message_, kWarn);
        if (message_.size() > 38 && framebuffer.width() < 400) {
            drawText(framebuffer, 8, 52, "PLAYPAL and COLORMAP are required", kWarn);
        }
        return;
    }
    if (!View::cameraParamsValid(m_camera)) {
        drawText(framebuffer, 8, 40, "camera parameters are invalid", kWarn);
        return;
    }
    const auto start_ = std::chrono::steady_clock::now();
    // Spectator sees the current simulated heights. Headless spectator never
    // ticks the world, so the snapshot stays at the original map heights.
    applyDynamicHeights();
    if (m_entityWorld) {
        applyEntitySprites();
    }
    m_renderer.render(framebuffer, m_scene, m_camera, &m_stats);
    const auto end_ = std::chrono::steady_clock::now();
    m_lastRenderMs = std::chrono::duration<double, std::milli>(end_ - start_).count();
}

void MapViewerSession::draw(RasterForge::Framebuffer& framebuffer, bool overlayRuntime)
{
    m_view.setViewport(framebuffer.width(), framebuffer.height());
    framebuffer.clear(kBackground);
    if (m_mode == ViewerMode::Perspective) {
        drawPerspective(framebuffer);
    } else if (m_mode == ViewerMode::Textured) {
        drawTextured(framebuffer);
    } else {
        drawMap(framebuffer);
    }

    drawText(framebuffer, 8, 8, statusLine(), kText);
    drawText(framebuffer, 8, 20, std::format("diagnostics {}", m_maps.diagnostics().size()), kWarn);
    if (m_inspectTraversal) {
        drawText(framebuffer, 8, 32,
                 std::format("traversal {}/{}",
                             m_walk.subsectors().empty() ? 0 : m_inspectIndex + 1,
                             m_walk.subsectors().size()),
                 kInspect);
    }
    if (m_showStats && m_mode == ViewerMode::Textured) {
        const int statsY_ = m_inspectTraversal ? 44 : 32;
        drawText(framebuffer, 8, statsY_,
                 std::format("ss {} segs {} cols {} px {} skip {}", m_stats.subsectorsVisited,
                             m_stats.segmentsConsidered, m_stats.columnsRasterized,
                             m_stats.pixelsWritten, m_stats.occludedColumnsSkipped),
                 kText);
        drawText(framebuffer, 8, statsY_ + 12,
                 std::format("wall {} plane {} sky {} spans {} over {}", m_stats.wallPixels,
                             m_stats.planePixels, m_stats.skyPixels, m_stats.spanCount,
                             m_stats.overdraw),
                 kText);
        drawText(framebuffer, 8, statsY_ + 24,
                 std::format("masked {} sprite {} mover {} sover {}", m_stats.maskedPixels,
                             m_stats.spritePixels, m_stats.maskedOverdraw, m_stats.spriteOverdraw),
                 kText);
        if (overlayRuntime) {
            drawText(framebuffer, 8, statsY_ + 36, std::format("cpu {:.2f} ms", m_lastRenderMs),
                     kText);
        }
    }
    if (m_showHitscanRays) {
        drawHitscanRays(framebuffer);
    }
    if (m_showAiDebug) {
        drawAiDebug(framebuffer);
    }
    if (m_playerMode) {
        drawCombatOverlay(framebuffer);
    }
    if (m_showStats && m_playerMode) {
        const Simulation::PlayerState& player_ = m_simulator.player();
        const int playerY_ = (m_showStats && m_mode == ViewerMode::Textured)
                                 ? (m_inspectTraversal ? 92 : 80)
                                 : (m_inspectTraversal ? 44 : 32);
        drawText(framebuffer, 8, playerY_,
                 std::format("ply {:.1f},{:.1f},{:.1f} fl {:.1f} ceil {:.1f} {} sec {} drop {}",
                             player_.x, player_.y, player_.z, player_.floorHeight,
                             player_.ceilingHeight, player_.grounded ? "ground" : "air",
                             player_.sector, m_simulator.clock().droppedTicks()),
                 kText);
        int doorsOpen_ = 0;
        int doorsMoving_ = 0;
        for (const Simulation::Door& door_ : m_simulator.world().doors) {
            if (door_.phase == Simulation::DoorPhase::Open) {
                ++doorsOpen_;
            } else if (door_.phase == Simulation::DoorPhase::Opening ||
                       door_.phase == Simulation::DoorPhase::Closing) {
                ++doorsMoving_;
            }
        }
        int liftsMoving_ = 0;
        for (const Simulation::Lift& lift_ : m_simulator.world().lifts) {
            if (lift_.phase == Simulation::LiftPhase::Lowering ||
                lift_.phase == Simulation::LiftPhase::Raising) {
                ++liftsMoving_;
            }
        }
        drawText(framebuffer, 8, playerY_ + 12,
                 std::format("doors open {} moving {}  lifts moving {}  use E  enter {} exit {}",
                             doorsOpen_, doorsMoving_, liftsMoving_, m_overlapEnters,
                             m_overlapExits),
                 kText);
        const Simulation::CombatSnapshot& combat_ = m_simulator.combatSnapshot();
        drawText(framebuffer, 8, playerY_ + 24,
                 std::format(
                     "hp {:.0f}/{:.0f} ammo {} cd {} flash {} aimed {} {:.0f}/{:.0f}",
                     combat_.playerHealth, combat_.playerMaxHealth, combat_.ammo,
                     combat_.cooldownTicks, combat_.damageFlashTicks,
                     combat_.aimedTarget.valid() ? static_cast<int>(combat_.aimedTarget.index) : -1,
                     combat_.aimedHealth, combat_.aimedMaxHealth),
                 kText);
        if (combat_.lastRay.valid) {
            drawText(framebuffer, 8, playerY_ + 36,
                     std::format("ray {:.1f},{:.1f},{:.1f} -> {:.1f},{:.1f},{:.1f} hit {}",
                                 combat_.lastRay.originX, combat_.lastRay.originY,
                                 combat_.lastRay.originZ, combat_.lastRay.impactX,
                                 combat_.lastRay.impactY, combat_.lastRay.impactZ,
                                 combat_.lastRay.hit ? 1 : 0),
                     kText);
        }
        int eventY_ = playerY_ + 48;
        const std::size_t eventCount_ = combat_.recentEvents.size();
        const std::size_t start_ = eventCount_ > 4 ? eventCount_ - 4 : 0;
        for (std::size_t i_ = start_; i_ < eventCount_; ++i_) {
            const Simulation::CombatEvent& event_ = combat_.recentEvents[i_];
            drawText(framebuffer, 8, eventY_,
                     std::format("evt {} src {} tgt {} amt {:.0f}", static_cast<int>(event_.kind),
                                 event_.source.index, event_.target.index, event_.amount),
                     kText);
            eventY_ += 12;
        }
    }
}

void MapViewerSession::drawHitscanRays(RasterForge::Framebuffer& framebuffer)
{
    const Simulation::HitscanDebug& ray_ = m_simulator.combatSnapshot().lastRay;
    if (!ray_.valid) {
        return;
    }
    constexpr RasterForge::Color kRay{240, 80, 80, 255};
    constexpr RasterForge::Color kImpact{250, 220, 70, 255};
    if (m_mode == ViewerMode::Map) {
        const ScreenPoint a_ = m_view.worldToScreen(ray_.originX, ray_.originY);
        const ScreenPoint b_ = m_view.worldToScreen(ray_.impactX, ray_.impactY);
        (void)RasterForge::drawLine(framebuffer, toScreenCoord(a_.x), toScreenCoord(a_.y),
                                    toScreenCoord(b_.x), toScreenCoord(b_.y), kRay);
        framebuffer.setPixel(toScreenCoord(b_.x), toScreenCoord(b_.y), kImpact);
        return;
    }
    if (m_mode == ViewerMode::Perspective) {
        (void)drawProjectedEdge(framebuffer, m_camera, ray_.originX, ray_.originY, ray_.originZ,
                                ray_.impactX, ray_.impactY, ray_.impactZ, kRay);
    }
}

void MapViewerSession::drawAiDebug(RasterForge::Framebuffer& framebuffer)
{
    constexpr RasterForge::Color kCone{90, 200, 240, 255};
    constexpr RasterForge::Color kKnown{240, 180, 70, 255};
    constexpr RasterForge::Color kLabel{220, 230, 240, 255};
    const Simulation::AiSnapshot& snapshot_ = m_simulator.aiSnapshot();
    int labelY_ = 32;
    for (const Simulation::AiDebugAgent& agent_ : snapshot_.agents) {
        const double half_ = agent_.fovDegrees * 0.5;
        const double leftYaw_ = (agent_.yaw + half_) * 0.017453292519943295;
        const double rightYaw_ = (agent_.yaw - half_) * 0.017453292519943295;
        const double leftX_ = agent_.x + std::cos(leftYaw_) * agent_.sightRange;
        const double leftY_ = agent_.y + std::sin(leftYaw_) * agent_.sightRange;
        const double rightX_ = agent_.x + std::cos(rightYaw_) * agent_.sightRange;
        const double rightY_ = agent_.y + std::sin(rightYaw_) * agent_.sightRange;
        if (m_mode == ViewerMode::Map) {
            const ScreenPoint origin_ = m_view.worldToScreen(agent_.x, agent_.y);
            const ScreenPoint left_ = m_view.worldToScreen(leftX_, leftY_);
            const ScreenPoint right_ = m_view.worldToScreen(rightX_, rightY_);
            (void)RasterForge::drawLine(framebuffer, toScreenCoord(origin_.x),
                                        toScreenCoord(origin_.y), toScreenCoord(left_.x),
                                        toScreenCoord(left_.y), kCone);
            (void)RasterForge::drawLine(framebuffer, toScreenCoord(origin_.x),
                                        toScreenCoord(origin_.y), toScreenCoord(right_.x),
                                        toScreenCoord(right_.y), kCone);
            (void)RasterForge::drawLine(framebuffer, toScreenCoord(left_.x), toScreenCoord(left_.y),
                                        toScreenCoord(right_.x), toScreenCoord(right_.y), kCone);
            if (agent_.hasLastKnown) {
                const ScreenPoint known_ =
                    m_view.worldToScreen(agent_.lastKnownX, agent_.lastKnownY);
                framebuffer.setPixel(toScreenCoord(known_.x), toScreenCoord(known_.y), kKnown);
            }
        } else if (m_mode == ViewerMode::Perspective) {
            const double eyeZ_ = agent_.z + agent_.eyeHeight;
            (void)drawProjectedEdge(framebuffer, m_camera, agent_.x, agent_.y, eyeZ_, leftX_,
                                    leftY_, eyeZ_, kCone);
            (void)drawProjectedEdge(framebuffer, m_camera, agent_.x, agent_.y, eyeZ_, rightX_,
                                    rightY_, eyeZ_, kCone);
        }
        drawText(framebuffer, 8, labelY_,
                 std::format("ai {} {} see {} last {}", agent_.id.index,
                             Simulation::aiStateName(agent_.state), agent_.seesTarget ? 1 : 0,
                             agent_.hasLastKnown ? 1 : 0),
                 kLabel);
        labelY_ += 12;
    }
}

void MapViewerSession::drawCombatOverlay(RasterForge::Framebuffer& framebuffer)
{
    if (m_mode != ViewerMode::Textured) {
        return;
    }
    const Simulation::CombatSnapshot& combat_ = m_simulator.combatSnapshot();
    if (combat_.damageFlashTicks > 0 && m_simulator.config().damageFlashTicks > 0) {
        const int strength_ =
            (combat_.damageFlashTicks * 96) / m_simulator.config().damageFlashTicks;
        for (int y_ = 0; y_ < framebuffer.height(); ++y_) {
            for (int x_ = 0; x_ < framebuffer.width(); ++x_) {
                RasterForge::Color pixel_ = framebuffer.pixel(x_, y_);
                pixel_.r = static_cast<std::uint8_t>(
                    std::min(255, static_cast<int>(pixel_.r) + strength_));
                pixel_.g = static_cast<std::uint8_t>(
                    std::max(0, static_cast<int>(pixel_.g) - strength_ / 2));
                framebuffer.setPixel(x_, y_, pixel_);
            }
        }
    }
    const int gunW_ = 48;
    const int gunH_ = 28;
    const int gunX_ = framebuffer.width() / 2 - gunW_ / 2;
    int gunY_ = framebuffer.height() - gunH_ - 8;
    if (combat_.weaponAnim == Simulation::WeaponAnim::Fire) {
        gunY_ -= 6;
    } else if (combat_.weaponAnim == Simulation::WeaponAnim::Cooldown) {
        gunY_ -= 2;
    }
    const RasterForge::Color body_{70, 74, 82, 255};
    const RasterForge::Color barrel_{40, 42, 48, 255};
    const RasterForge::Color flash_{240, 200, 70, 255};
    for (int y_ = 0; y_ < gunH_; ++y_) {
        for (int x_ = 0; x_ < gunW_; ++x_) {
            framebuffer.setPixel(gunX_ + x_, gunY_ + y_, body_);
        }
    }
    for (int y_ = 8; y_ < 16; ++y_) {
        for (int x_ = gunW_ - 18; x_ < gunW_; ++x_) {
            framebuffer.setPixel(gunX_ + x_, gunY_ + y_, barrel_);
        }
    }
    if (combat_.weaponAnim == Simulation::WeaponAnim::Fire) {
        for (int y_ = 6; y_ < 18; ++y_) {
            for (int x_ = gunW_; x_ < gunW_ + 8; ++x_) {
                framebuffer.setPixel(gunX_ + x_, gunY_ + y_, flash_);
            }
        }
    }
    drawText(framebuffer, 8, framebuffer.height() - 16,
             std::format("hp {:.0f}  {}  ammo {}/{}  slot {}{}", combat_.playerHealth,
                         combat_.weaponId.empty() ? "weapon" : combat_.weaponId, combat_.ammo,
                         combat_.reserve, combat_.weaponSlot,
                         combat_.switchTicks > 0 ? "  switching" : ""),
             kText);
}

std::vector<Simulation::EntityId> MapViewerSession::liveEntityIds() const
{
    std::vector<Simulation::EntityId> ids_;
    ids_.reserve(m_simulator.registry().liveCount());
    for (std::uint32_t index_ : m_simulator.registry().liveIndices()) {
        ids_.push_back(m_simulator.registry().idAt(index_));
    }
    return ids_;
}

std::string MapViewerSession::statusLine() const
{
    if (m_maps.maps().empty()) {
        return std::format("no maps  zoom {:.3f}", m_view.scale());
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    const auto sub_ = Map::findSubsector(level_, m_camera.x, m_camera.y);
    const auto sector_ = Map::findSector(level_, m_camera.x, m_camera.y);
    return std::format(
        "{} {}/{}  {}  cam {:.1f},{:.1f},{:.1f} yaw {:.1f}  ss {} sec {}  zoom {:.3f}{}{}{}{}",
        level_.name(), m_index + 1, m_maps.maps().size(),
        m_mode == ViewerMode::Perspective ? "view"
                                          : (m_mode == ViewerMode::Textured ? "tex" : "map"),
        m_camera.x, m_camera.y, m_camera.z, m_camera.yaw, sub_ ? static_cast<int>(*sub_) : -1,
        sector_ ? static_cast<int>(*sector_) : -1, m_view.scale(),
        m_playerMode ? "  player" : "  spectator",
        m_playerModeNote.empty() ? "" : std::format("  {}", m_playerModeNote),
        level_.usable() ? "" : "  unusable", level_.bspUsable() ? "" : "  no-bsp");
}

void MapViewerSession::writeDiagnostics() const
{
    if (m_maps.maps().empty() || m_index < 0 ||
        static_cast<std::size_t>(m_index) >= m_maps.maps().size()) {
        return;
    }
    const std::string& current_ = m_maps.maps()[static_cast<std::size_t>(m_index)].name();
    for (const Map::Diagnostic& diagnostic_ : m_maps.diagnostics()) {
        if (diagnostic_.map != current_) {
            continue;
        }
        std::cerr << Map::formatDiagnostic(diagnostic_) << '\n';
    }
}

bool parseMapViewerArgs(int argc, char** argv, MapViewerConfig& config, std::string& error)
{
    for (int i_ = 1; i_ < argc; ++i_) {
        const std::string arg_ = argv[i_];
        auto needValue_ = [&](const char* name) -> const char* {
            if (i_ + 1 >= argc) {
                error = std::format("missing value for {}", name);
                return nullptr;
            }
            return argv[++i_];
        };

        if (arg_ == "--headless") {
            config.headless = true;
        } else if (arg_ == "--wad") {
            const char* value_ = needValue_("--wad");
            if (value_ == nullptr) {
                return false;
            }
            if (config.wadPath.empty()) {
                config.wadPath = value_;
            } else {
                config.extraWads.emplace_back(value_);
            }
        } else if (arg_ == "--output") {
            const char* value_ = needValue_("--output");
            if (value_ == nullptr) {
                return false;
            }
            config.outputPath = value_;
        } else if (arg_ == "--frames") {
            const char* value_ = needValue_("--frames");
            if (value_ == nullptr || !parseInt(value_, config.frames) || config.frames < 0) {
                error = "invalid --frames";
                return false;
            }
        } else if (arg_ == "--index") {
            const char* value_ = needValue_("--index");
            if (value_ == nullptr || !parseInt(value_, config.index) || config.index < 0) {
                error = "invalid --index";
                return false;
            }
        } else if (arg_ == "--map") {
            const char* value_ = needValue_("--map");
            if (value_ == nullptr) {
                return false;
            }
            config.mapName = value_;
        } else if (arg_ == "--width") {
            const char* value_ = needValue_("--width");
            if (value_ == nullptr || !parseInt(value_, config.framebufferWidth) ||
                config.framebufferWidth <= 0) {
                error = "invalid --width";
                return false;
            }
        } else if (arg_ == "--height") {
            const char* value_ = needValue_("--height");
            if (value_ == nullptr || !parseInt(value_, config.framebufferHeight) ||
                config.framebufferHeight <= 0) {
                error = "invalid --height";
                return false;
            }
        } else if (arg_ == "--view") {
            const char* value_ = needValue_("--view");
            if (value_ == nullptr) {
                return false;
            }
            const std::string_view view_(value_);
            if (view_ == "map") {
                config.mode = ViewerMode::Map;
            } else if (view_ == "perspective") {
                config.mode = ViewerMode::Perspective;
            } else if (view_ == "textured") {
                config.mode = ViewerMode::Textured;
            } else {
                error = "invalid --view";
                return false;
            }
        } else if (arg_ == "--camera") {
            const char* xs_ = needValue_("--camera");
            const char* ys_ = needValue_("--camera");
            const char* zs_ = needValue_("--camera");
            if (xs_ == nullptr || ys_ == nullptr || zs_ == nullptr ||
                !parseDouble(xs_, config.cameraX) || !parseDouble(ys_, config.cameraY) ||
                !parseDouble(zs_, config.cameraZ)) {
                error = "invalid --camera";
                return false;
            }
            config.overrideCamera = true;
        } else if (arg_ == "--tick") {
            const char* value_ = needValue_("--tick");
            if (value_ == nullptr || !parseInt(value_, config.tick) || config.tick < 0) {
                error = "invalid --tick";
                return false;
            }
        } else if (arg_ == "--sprites") {
            const char* value_ = needValue_("--sprites");
            if (value_ == nullptr) {
                return false;
            }
            config.spritesPath = value_;
        } else if (arg_ == "--anims") {
            const char* value_ = needValue_("--anims");
            if (value_ == nullptr) {
                return false;
            }
            config.animsPath = value_;
        } else if (arg_ == "--synthetic") {
            const char* value_ = needValue_("--synthetic");
            if (value_ == nullptr) {
                return false;
            }
            if (std::string_view(value_) == "interactive") {
                config.synthetic = true;
            } else if (std::string_view(value_) == "entities") {
                config.syntheticEntities = true;
            } else if (std::string_view(value_) == "combat") {
                config.syntheticCombat = true;
            } else if (std::string_view(value_) == "ai") {
                config.syntheticAi = true;
            } else if (std::string_view(value_) == "arsenal") {
                config.syntheticArsenal = true;
            } else {
                error = "invalid --synthetic";
                return false;
            }
        } else if (arg_ == "--use-reach") {
            const char* value_ = needValue_("--use-reach");
            if (value_ == nullptr || !parseDouble(value_, config.useReach) ||
                config.useReach <= 0.0) {
                error = "invalid --use-reach";
                return false;
            }
        } else if (arg_ == "--mouse-sensitivity") {
            const char* value_ = needValue_("--mouse-sensitivity");
            if (value_ == nullptr || !parseDouble(value_, config.mouseSensitivity) ||
                config.mouseSensitivity <= 0.0) {
                error = "invalid --mouse-sensitivity";
                return false;
            }
        } else if (arg_ == "--yaw") {
            const char* value_ = needValue_("--yaw");
            if (value_ == nullptr || !parseDouble(value_, config.yaw)) {
                error = "invalid --yaw";
                return false;
            }
            config.overrideYaw = true;
        } else if (arg_ == "--present-bench") {
            config.presentBench = true;
            config.mode = ViewerMode::Textured;
        } else if (arg_ == "--warmup") {
            const char* value_ = needValue_("--warmup");
            if (value_ == nullptr || !parseInt(value_, config.warmup) || config.warmup < 0) {
                error = "invalid --warmup";
                return false;
            }
        } else if (arg_ == "--help") {
            error = "help";
            return false;
        } else if (!arg_.empty() && arg_[0] != '-') {
            if (config.wadPath.empty()) {
                config.wadPath = arg_;
            } else {
                config.extraWads.emplace_back(arg_);
            }
        } else {
            error = std::format("unknown argument: {}", arg_);
            return false;
        }
    }
    if (config.wadPath.empty() && !config.synthetic && !config.syntheticEntities &&
        !config.syntheticCombat && !config.syntheticAi && !config.syntheticArsenal) {
        error = "missing WAD path";
        return false;
    }
    return true;
}

} // namespace Obsidian
