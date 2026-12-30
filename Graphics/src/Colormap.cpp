// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Graphics/Colormap.h>

#include <format>

namespace Graphics {

std::optional<ColormapSet> ColormapSet::decode(std::span<const std::byte> data, GraphicsError& error,
                                               GraphicsLimits limits)
{
    error = GraphicsError{};
    if (data.empty() || data.size() % kColormapBytes != 0) {
        error.code = data.size() < kColormapBytes ? GraphicsErrorCode::Truncated
                                                  : GraphicsErrorCode::Malformed;
        error.reason = std::format("COLORMAP size {} is not a positive multiple of {}", data.size(),
                                   kColormapBytes);
        return std::nullopt;
    }

    const std::size_t count_ = data.size() / kColormapBytes;
    if (count_ > limits.maxColormaps) {
        error.code = GraphicsErrorCode::LimitExceeded;
        error.reason = "colormap count exceeds the configured limit";
        return std::nullopt;
    }

    ColormapSet set_;
    set_.m_tables.resize(count_);
    for (std::size_t t_ = 0; t_ < count_; ++t_) {
        for (std::size_t i_ = 0; i_ < 256; ++i_) {
            set_.m_tables[t_][i_] = static_cast<std::uint8_t>(data[t_ * kColormapBytes + i_]);
        }
    }
    return set_;
}

const ColormapTable* ColormapSet::table(std::size_t index) const
{
    if (index >= m_tables.size()) {
        return nullptr;
    }
    return &m_tables[index];
}

bool ColormapSet::select(std::size_t index)
{
    if (index >= m_tables.size()) {
        return false;
    }
    m_selected = index;
    return true;
}

void ColormapSet::selectNext()
{
    if (m_tables.empty()) {
        return;
    }
    m_selected = (m_selected + 1) % m_tables.size();
}

void ColormapSet::selectPrevious()
{
    if (m_tables.empty()) {
        return;
    }
    m_selected = (m_selected + m_tables.size() - 1) % m_tables.size();
}

std::optional<std::uint8_t> ColormapSet::map(std::size_t level, std::uint8_t index) const
{
    if (level >= m_tables.size()) {
        return std::nullopt;
    }
    return m_tables[level][index];
}

} // namespace Graphics
