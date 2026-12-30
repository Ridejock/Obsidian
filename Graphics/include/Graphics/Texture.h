// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Patch.h>
#include <Graphics/Types.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Graphics {

struct TexturePatchRef {
    std::int16_t originX = 0;
    std::int16_t originY = 0;
    std::int16_t patchIndex = 0;
};

struct TextureDef {
    std::string name;
    int width = 0;
    int height = 0;
    std::vector<TexturePatchRef> patches;
};

// Composed wall texture. Pixels and coverage are column-major:
// index = x * height + y. Uncovered pixels have coverage 0; their index
// value is unused and is not a reserved transparent colour.
class WallTexture {
public:
    [[nodiscard]] const std::string& name() const { return m_name; }
    [[nodiscard]] int width() const { return m_width; }
    [[nodiscard]] int height() const { return m_height; }
    [[nodiscard]] const std::vector<std::uint8_t>& pixels() const { return m_pixels; }
    [[nodiscard]] const std::vector<std::uint8_t>& coverage() const { return m_coverage; }
    [[nodiscard]] const std::vector<std::string>& diagnostics() const { return m_diagnostics; }

    [[nodiscard]] std::optional<std::uint8_t> pixel(int x, int y) const;
    [[nodiscard]] bool covered(int x, int y) const;

    void rasterizeRowMajor(std::vector<std::uint8_t>& indices,
                           std::vector<std::uint8_t>& coverage) const;

    static WallTexture create(std::string name, int width, int height);
    void setCoveredPixel(int x, int y, std::uint8_t index);
    void addDiagnostic(std::string reason);

private:
    std::string m_name;
    int m_width = 0;
    int m_height = 0;
    std::vector<std::uint8_t> m_pixels;
    std::vector<std::uint8_t> m_coverage;
    std::vector<std::string> m_diagnostics;
};

} // namespace Graphics
