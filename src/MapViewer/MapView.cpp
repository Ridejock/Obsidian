// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "MapView.h"

#include <algorithm>
#include <cmath>

namespace Obsidian {
namespace {

constexpr double kMinScale = 1.0 / 1024.0;
constexpr double kMaxScale = 256.0;
constexpr double kFitMargin = 16.0;

} // namespace

void MapView::setViewport(int width, int height)
{
    m_width = width > 0 ? width : 1;
    m_height = height > 0 ? height : 1;
}

void MapView::clampScale()
{
    m_scale = std::clamp(m_scale, kMinScale, kMaxScale);
}

void MapView::fit(double minX, double minY, double maxX, double maxY)
{
    m_fitMinX = minX;
    m_fitMinY = minY;
    m_fitMaxX = maxX;
    m_fitMaxY = maxY;
    const double worldW_ = std::max(maxX - minX, 1.0);
    const double worldH_ = std::max(maxY - minY, 1.0);
    const double availW_ = std::max(static_cast<double>(m_width) - 2.0 * kFitMargin, 1.0);
    const double availH_ = std::max(static_cast<double>(m_height) - 2.0 * kFitMargin, 1.0);
    m_scale = std::min(availW_ / worldW_, availH_ / worldH_);
    clampScale();
    m_centerX = (minX + maxX) * 0.5;
    m_centerY = (minY + maxY) * 0.5;
}

void MapView::reset(double minX, double minY, double maxX, double maxY)
{
    fit(minX, minY, maxX, maxY);
}

void MapView::panPixels(double dx, double dy)
{
    m_centerX -= dx / m_scale;
    m_centerY += dy / m_scale;
}

void MapView::zoomAt(double screenX, double screenY, double factor)
{
    const WorldPoint before_ = screenToWorld(screenX, screenY);
    m_scale *= factor;
    clampScale();
    const WorldPoint after_ = screenToWorld(screenX, screenY);
    m_centerX += before_.x - after_.x;
    m_centerY += before_.y - after_.y;
}

void MapView::zoomBy(double factor)
{
    zoomAt(static_cast<double>(m_width) * 0.5, static_cast<double>(m_height) * 0.5, factor);
}

ScreenPoint MapView::worldToScreen(double worldX, double worldY) const
{
    ScreenPoint point_;
    point_.x = (worldX - m_centerX) * m_scale + static_cast<double>(m_width) * 0.5;
    point_.y = static_cast<double>(m_height) * 0.5 - (worldY - m_centerY) * m_scale;
    return point_;
}

WorldPoint MapView::screenToWorld(double screenX, double screenY) const
{
    WorldPoint point_;
    point_.x = (screenX - static_cast<double>(m_width) * 0.5) / m_scale + m_centerX;
    point_.y = (static_cast<double>(m_height) * 0.5 - screenY) / m_scale + m_centerY;
    return point_;
}

} // namespace Obsidian
