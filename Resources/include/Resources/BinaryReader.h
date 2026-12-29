// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace Resources {

// Sequential reader over a caller-owned byte span. Decoding is little-endian
// and does not use unaligned pointer casts or packed-struct overlays.
// Failed reads, seeks, and skips leave the cursor unchanged. Integer reads
// leave the destination unchanged on failure; readBytes does not write any
// destination byte on failure.
class BinaryReader {
public:
    explicit BinaryReader(std::span<const std::byte> data);

    [[nodiscard]] std::size_t position() const;
    [[nodiscard]] std::size_t remaining() const;

    bool seek(std::size_t offset);
    bool skip(std::size_t count);

    bool readU8(std::uint8_t& value);
    bool readU16LE(std::uint16_t& value);
    bool readU32LE(std::uint32_t& value);
    bool readI16LE(std::int16_t& value);
    bool readI32LE(std::int32_t& value);
    bool readBytes(std::span<std::byte> destination);

private:
    [[nodiscard]] bool canRead(std::size_t count) const;

    std::span<const std::byte> m_data;
    std::size_t m_position = 0;
};

} // namespace Resources
