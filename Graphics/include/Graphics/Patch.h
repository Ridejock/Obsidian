// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Types.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Graphics {

// One opaque vertical run. topDelta is the first covered row. Pixels stay
// indexed. Transparency is the absence of a post, not a reserved index.
struct PatchPost {
    std::uint8_t topDelta = 0;
    std::vector<std::uint8_t> pixels;
};

struct PatchColumn {
    std::vector<PatchPost> posts;
};

// Classic Doom picture. Column-oriented storage is preserved for vertical
// sampling. Tall-patch wrap encoding is rejected as unsupported.
class Patch {
public:
    [[nodiscard]] static std::optional<Patch> decode(std::span<const std::byte> data,
                                                     GraphicsError& error, GraphicsLimits limits = {},
                                                     std::string name = {});

    [[nodiscard]] const std::string& name() const { return m_name; }
    [[nodiscard]] int width() const { return m_width; }
    [[nodiscard]] int height() const { return m_height; }
    [[nodiscard]] std::int16_t leftOffset() const { return m_leftOffset; }
    [[nodiscard]] std::int16_t topOffset() const { return m_topOffset; }
    [[nodiscard]] const std::vector<PatchColumn>& columns() const { return m_columns; }
    [[nodiscard]] const PatchColumn* column(int x) const;

    // Covered sample. nullopt when (x,y) is out of range or transparent.
    [[nodiscard]] std::optional<std::uint8_t> pixel(int x, int y) const;

    // Rasterize into row-major buffers for display. coverage[i] is 0 or 1.
    void rasterize(std::vector<std::uint8_t>& indices, std::vector<std::uint8_t>& coverage) const;

private:
    std::string m_name;
    int m_width = 0;
    int m_height = 0;
    std::int16_t m_leftOffset = 0;
    std::int16_t m_topOffset = 0;
    std::vector<PatchColumn> m_columns;
};

} // namespace Graphics
