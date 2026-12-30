// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstdint>

namespace Obsidian {

struct ScreenPoint {
    double x = 0.0;
    double y = 0.0;
};

struct WorldPoint {
    double x = 0.0;
    double y = 0.0;
};

// Top-down view. Map Y points up. Scale is framebuffer pixels per world unit.
class MapView {
public:
    void setViewport(int width, int height);
    void fit(double minX, double minY, double maxX, double maxY);
    void reset(double minX, double minY, double maxX, double maxY);
    void panPixels(double dx, double dy);
    void zoomAt(double screenX, double screenY, double factor);
    void zoomBy(double factor);

    [[nodiscard]] ScreenPoint worldToScreen(double worldX, double worldY) const;
    [[nodiscard]] WorldPoint screenToWorld(double screenX, double screenY) const;

    [[nodiscard]] double scale() const { return m_scale; }
    [[nodiscard]] double centerX() const { return m_centerX; }
    [[nodiscard]] double centerY() const { return m_centerY; }
    [[nodiscard]] int width() const { return m_width; }
    [[nodiscard]] int height() const { return m_height; }

private:
    void clampScale();

    int m_width = 1;
    int m_height = 1;
    double m_centerX = 0.0;
    double m_centerY = 0.0;
    double m_scale = 1.0;
    double m_fitMinX = 0.0;
    double m_fitMinY = 0.0;
    double m_fitMaxX = 0.0;
    double m_fitMaxY = 0.0;
};

} // namespace Obsidian
