// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Types.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace Graphics {

// COLORMAP: N tables of 256 index remaps. N is the lump size divided by 256
// and is not required to be 32. Real archives commonly store 34 tables.
class ColormapSet {
public:
    [[nodiscard]] static std::optional<ColormapSet> decode(std::span<const std::byte> data,
                                                           GraphicsError& error,
                                                           GraphicsLimits limits = {});

    [[nodiscard]] std::size_t count() const { return m_tables.size(); }
    [[nodiscard]] std::size_t selectedIndex() const { return m_selected; }
    [[nodiscard]] const ColormapTable& selected() const { return m_tables[m_selected]; }
    [[nodiscard]] const ColormapTable* table(std::size_t index) const;

    bool select(std::size_t index);
    void selectNext();
    void selectPrevious();

    // Bounds-checked lookup. Returns nullopt when level or the set is empty.
    [[nodiscard]] std::optional<std::uint8_t> map(std::size_t level, std::uint8_t index) const;

private:
    std::vector<ColormapTable> m_tables;
    std::size_t m_selected = 0;
};

} // namespace Graphics
