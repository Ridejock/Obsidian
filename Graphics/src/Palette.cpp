// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Graphics/Palette.h>

#include <format>

namespace Graphics {

std::optional<PaletteSet> PaletteSet::decode(std::span<const std::byte> data, GraphicsError& error,
                                             GraphicsLimits limits)
{
    error = GraphicsError{};
    if (data.empty() || data.size() % kPaletteBytes != 0) {
        error.code = data.size() < kPaletteBytes ? GraphicsErrorCode::Truncated
                                                 : GraphicsErrorCode::Malformed;
        error.offset = 0;
        error.reason = std::format("PLAYPAL size {} is not a positive multiple of {}", data.size(),
                                   kPaletteBytes);
        return std::nullopt;
    }

    const std::size_t count_ = data.size() / kPaletteBytes;
    if (count_ > limits.maxPalettes) {
        error.code = GraphicsErrorCode::LimitExceeded;
        error.reason = "palette count exceeds the configured limit";
        return std::nullopt;
    }

    PaletteSet set_;
    set_.m_palettes.resize(count_);
    for (std::size_t p_ = 0; p_ < count_; ++p_) {
        for (std::size_t i_ = 0; i_ < 256; ++i_) {
            const std::size_t offset_ = p_ * kPaletteBytes + i_ * 3u;
            set_.m_palettes[p_][i_].r = static_cast<std::uint8_t>(data[offset_]);
            set_.m_palettes[p_][i_].g = static_cast<std::uint8_t>(data[offset_ + 1]);
            set_.m_palettes[p_][i_].b = static_cast<std::uint8_t>(data[offset_ + 2]);
        }
    }
    return set_;
}

const Palette* PaletteSet::palette(std::size_t index) const
{
    if (index >= m_palettes.size()) {
        return nullptr;
    }
    return &m_palettes[index];
}

bool PaletteSet::select(std::size_t index)
{
    if (index >= m_palettes.size()) {
        return false;
    }
    m_selected = index;
    return true;
}

void PaletteSet::selectNext()
{
    if (m_palettes.empty()) {
        return;
    }
    m_selected = (m_selected + 1) % m_palettes.size();
}

void PaletteSet::selectPrevious()
{
    if (m_palettes.empty()) {
        return;
    }
    m_selected = (m_selected + m_palettes.size() - 1) % m_palettes.size();
}

} // namespace Graphics
