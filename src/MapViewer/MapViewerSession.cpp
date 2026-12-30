// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "MapViewerSession.h"

#include "../Viewer/Font.h"

#include <RasterForge/Line.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <iostream>
#include <limits>
#include <string_view>
#include <system_error>

namespace Obsidian {
namespace {

constexpr RasterForge::Color kBackground{12, 14, 18, 255};
constexpr RasterForge::Color kOneSided{230, 230, 230, 255};
constexpr RasterForge::Color kTwoSided{80, 170, 210, 255};
constexpr RasterForge::Color kText{220, 220, 220, 255};
constexpr RasterForge::Color kWarn{220, 160, 80, 255};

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

} // namespace

bool MapViewerSession::load(const MapViewerConfig& config, std::string& error)
{
    m_resources = Resources::ResourceManager{};
    Resources::WadError wadError_;
    if (!m_resources.loadFile(config.wadPath, wadError_)) {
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
    m_view.setViewport(config.framebufferWidth, config.framebufferHeight);
    m_index = 0;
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
    return true;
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

void MapViewerSession::selectMap(int index)
{
    if (m_maps.maps().empty()) {
        m_index = 0;
        return;
    }
    const int count_ = static_cast<int>(m_maps.maps().size());
    m_index = (index % count_ + count_) % count_;
    fitCurrent();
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
    case MapViewerKey::Reset:
        fitCurrent();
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

void MapViewerSession::draw(RasterForge::Framebuffer& framebuffer)
{
    m_view.setViewport(framebuffer.width(), framebuffer.height());
    framebuffer.clear(kBackground);
    if (!m_maps.maps().empty()) {
        const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
        if (level_.usable()) {
            for (std::size_t i_ = 0; i_ < level_.linedefs().size(); ++i_) {
                if (!level_.linedefDrawable(i_)) {
                    continue;
                }
                const Map::Linedef& line_ = level_.linedefs()[i_];
                const Map::Vertex& a_ = level_.vertices()[line_.startVertex];
                const Map::Vertex& b_ = level_.vertices()[line_.endVertex];
                const ScreenPoint sa_ = m_view.worldToScreen(a_.x, a_.y);
                const ScreenPoint sb_ = m_view.worldToScreen(b_.x, b_.y);
                const bool twoSided_ = line_.backSidedef != Map::kNoSidedef;
                (void)RasterForge::drawLine(framebuffer, toScreenCoord(sa_.x), toScreenCoord(sa_.y),
                                            toScreenCoord(sb_.x), toScreenCoord(sb_.y),
                                            twoSided_ ? kTwoSided : kOneSided);
            }
        }
    }

    drawText(framebuffer, 8, 8, statusLine(), kText);
    drawText(framebuffer, 8, 20, std::format("diagnostics {}", m_maps.diagnostics().size()), kWarn);
}

std::string MapViewerSession::statusLine() const
{
    if (m_maps.maps().empty()) {
        return std::format("no maps  zoom {:.3f}", m_view.scale());
    }
    const Map::Level& level_ = m_maps.maps()[static_cast<std::size_t>(m_index)];
    return std::format("{} {}/{}  v{} l{} s{} sec{}  zoom {:.3f}{}", level_.name(), m_index + 1,
                       m_maps.maps().size(), level_.vertices().size(), level_.linedefs().size(),
                       level_.sidedefs().size(), level_.sectors().size(), m_view.scale(),
                       level_.usable() ? "" : "  unusable");
}

void MapViewerSession::writeDiagnostics() const
{
    for (const Map::Diagnostic& diagnostic_ : m_maps.diagnostics()) {
        std::cerr << Map::formatDiagnostic(diagnostic_) << '\n';
    }
}

bool parseMapViewerArgs(int argc, char** argv, MapViewerConfig& config, std::string& error)
{
    for (int i_ = 1; i_ < argc; ++i_) {
        const std::string arg_ = argv[i_];
        auto needValue = [&](const char* name) -> const char* {
            if (i_ + 1 >= argc) {
                error = std::format("missing value for {}", name);
                return nullptr;
            }
            return argv[++i_];
        };

        if (arg_ == "--headless") {
            config.headless = true;
        } else if (arg_ == "--wad") {
            const char* value_ = needValue("--wad");
            if (value_ == nullptr) {
                return false;
            }
            if (config.wadPath.empty()) {
                config.wadPath = value_;
            } else {
                config.extraWads.emplace_back(value_);
            }
        } else if (arg_ == "--output") {
            const char* value_ = needValue("--output");
            if (value_ == nullptr) {
                return false;
            }
            config.outputPath = value_;
        } else if (arg_ == "--frames") {
            const char* value_ = needValue("--frames");
            if (value_ == nullptr || !parseInt(value_, config.frames) || config.frames < 0) {
                error = "invalid --frames";
                return false;
            }
        } else if (arg_ == "--index") {
            const char* value_ = needValue("--index");
            if (value_ == nullptr || !parseInt(value_, config.index) || config.index < 0) {
                error = "invalid --index";
                return false;
            }
        } else if (arg_ == "--map") {
            const char* value_ = needValue("--map");
            if (value_ == nullptr) {
                return false;
            }
            config.mapName = value_;
        } else if (arg_ == "--width") {
            const char* value_ = needValue("--width");
            if (value_ == nullptr || !parseInt(value_, config.framebufferWidth) ||
                config.framebufferWidth <= 0) {
                error = "invalid --width";
                return false;
            }
        } else if (arg_ == "--height") {
            const char* value_ = needValue("--height");
            if (value_ == nullptr || !parseInt(value_, config.framebufferHeight) ||
                config.framebufferHeight <= 0) {
                error = "invalid --height";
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
    if (config.wadPath.empty()) {
        error = "missing WAD path";
        return false;
    }
    return true;
}

} // namespace Obsidian
