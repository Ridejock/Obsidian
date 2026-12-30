// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Graphics/Types.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace Graphics {

// Classic 64x64 flat. Pixels are stored row-major and stay indexed.
class Flat {
public:
    [[nodiscard]] static std::optional<Flat> decode(std::span<const std::byte> data,
                                                    GraphicsError& error, std::string name = {});

    [[nodiscard]] const std::string& name() const { return m_name; }
    [[nodiscard]] int width() const { return kFlatSize; }
    [[nodiscard]] int height() const { return kFlatSize; }
    [[nodiscard]] std::span<const std::uint8_t> pixels() const { return m_pixels; }
    [[nodiscard]] std::span<const std::uint8_t> row(int y) const;
    [[nodiscard]] std::optional<std::uint8_t> pixel(int x, int y) const;

private:
    std::string m_name;
    std::array<std::uint8_t, kFlatBytes> m_pixels{};
};

} // namespace Graphics
