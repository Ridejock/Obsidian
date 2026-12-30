// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Render/Types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace Render {

int firstCoveredPixel(double edge)
{
    if (!std::isfinite(edge)) {
        return 0;
    }
    const double shifted_ = edge - 0.5;
    if (shifted_ >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (shifted_ <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::ceil(shifted_));
}

RasterForge::Color dimColor(RasterForge::Color color, int light)
{
    const int clamped_ = std::clamp(light, 0, 255);
    const auto scale_ = [clamped_](std::uint8_t channel) {
        return static_cast<std::uint8_t>((static_cast<int>(channel) * clamped_) / 255);
    };
    return RasterForge::Color{scale_(color.r), scale_(color.g), scale_(color.b), color.a};
}

int lightTableForDistance(int sectorTable, int tableCount, double depth)
{
    if (tableCount <= 0) {
        return 0;
    }
    int table_ = sectorTable;
    if (table_ < 0) {
        table_ = 0;
    }
    if (table_ >= tableCount) {
        table_ = tableCount - 1;
    }
    if (!std::isfinite(depth) || depth <= 0.0) {
        return table_;
    }
    const double steps_ = depth / kLightDepthStep;
    if (!std::isfinite(steps_) || steps_ <= 0.0) {
        return table_;
    }
    const int room_ = (tableCount - 1) - table_;
    if (room_ <= 0 || steps_ >= static_cast<double>(room_)) {
        return tableCount - 1;
    }
    table_ += static_cast<int>(steps_);
    if (table_ < 0) {
        return 0;
    }
    if (table_ >= tableCount) {
        return tableCount - 1;
    }
    return table_;
}

} // namespace Render
