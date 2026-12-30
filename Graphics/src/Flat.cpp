// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Graphics/Flat.h>

#include <format>

namespace Graphics {

std::optional<Flat> Flat::decode(std::span<const std::byte> data, GraphicsError& error,
                                 std::string name)
{
    error = GraphicsError{};
    if (data.size() != kFlatBytes) {
        error.code = data.size() < kFlatBytes ? GraphicsErrorCode::Truncated
                                              : GraphicsErrorCode::Malformed;
        error.reason = std::format("flat size {} is not exactly {}", data.size(), kFlatBytes);
        return std::nullopt;
    }

    Flat flat_;
    flat_.m_name = std::move(name);
    for (std::size_t i_ = 0; i_ < kFlatBytes; ++i_) {
        flat_.m_pixels[i_] = static_cast<std::uint8_t>(data[i_]);
    }
    return flat_;
}

std::span<const std::uint8_t> Flat::row(int y) const
{
    if (y < 0 || y >= kFlatSize) {
        return {};
    }
    return std::span<const std::uint8_t>(m_pixels.data() + static_cast<std::size_t>(y) * kFlatSize,
                                         static_cast<std::size_t>(kFlatSize));
}

std::optional<std::uint8_t> Flat::pixel(int x, int y) const
{
    if (x < 0 || y < 0 || x >= kFlatSize || y >= kFlatSize) {
        return std::nullopt;
    }
    return m_pixels[static_cast<std::size_t>(y) * kFlatSize + static_cast<std::size_t>(x)];
}

} // namespace Graphics
