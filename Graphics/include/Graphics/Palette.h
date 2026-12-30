// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Types.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace Graphics {

// PLAYPAL: one or more 768-byte palettes. Indexed pixels stay indexed; this
// type only stores RGB triples and the currently selected palette.
class PaletteSet {
public:
    [[nodiscard]] static std::optional<PaletteSet> decode(std::span<const std::byte> data,
                                                          GraphicsError& error,
                                                          GraphicsLimits limits = {});

    [[nodiscard]] std::size_t count() const { return m_palettes.size(); }
    [[nodiscard]] std::size_t selectedIndex() const { return m_selected; }
    [[nodiscard]] const Palette& selected() const { return m_palettes[m_selected]; }
    [[nodiscard]] const Palette* palette(std::size_t index) const;

    // Returns false when index is out of range. Selection is unchanged.
    bool select(std::size_t index);
    void selectNext();
    void selectPrevious();

    [[nodiscard]] RGB8 color(std::uint8_t index) const { return selected()[index]; }

private:
    std::vector<Palette> m_palettes;
    std::size_t m_selected = 0;
};

} // namespace Graphics
