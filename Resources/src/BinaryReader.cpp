// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Resources/BinaryReader.h>

namespace Resources {
namespace {

[[nodiscard]] std::int16_t decodeI16(std::uint16_t bits)
{
    if (bits <= 0x7fffu) {
        return static_cast<std::int16_t>(bits);
    }
    return static_cast<std::int16_t>(static_cast<std::int32_t>(bits) - 0x10000);
}

[[nodiscard]] std::int32_t decodeI32(std::uint32_t bits)
{
    if (bits <= 0x7fffffffu) {
        return static_cast<std::int32_t>(bits);
    }
    return static_cast<std::int32_t>(static_cast<std::int64_t>(bits) - 0x100000000ll);
}

} // namespace

BinaryReader::BinaryReader(std::span<const std::byte> data)
    : m_data(data)
{
}

std::size_t BinaryReader::position() const
{
    return m_position;
}

std::size_t BinaryReader::remaining() const
{
    return m_data.size() - m_position;
}

bool BinaryReader::canRead(std::size_t count) const
{
    return count <= remaining();
}

bool BinaryReader::seek(std::size_t offset)
{
    if (offset > m_data.size()) {
        return false;
    }
    m_position = offset;
    return true;
}

bool BinaryReader::skip(std::size_t count)
{
    if (count > remaining()) {
        return false;
    }
    m_position += count;
    return true;
}

bool BinaryReader::readU8(std::uint8_t& value)
{
    if (!canRead(1)) {
        return false;
    }
    value = static_cast<std::uint8_t>(m_data[m_position]);
    ++m_position;
    return true;
}

bool BinaryReader::readU16LE(std::uint16_t& value)
{
    if (!canRead(2)) {
        return false;
    }
    const auto b0_ = static_cast<std::uint16_t>(static_cast<std::uint8_t>(m_data[m_position]));
    const auto b1_ = static_cast<std::uint16_t>(static_cast<std::uint8_t>(m_data[m_position + 1]));
    value = static_cast<std::uint16_t>(b0_ | static_cast<std::uint16_t>(b1_ << 8));
    m_position += 2;
    return true;
}

bool BinaryReader::readU32LE(std::uint32_t& value)
{
    if (!canRead(4)) {
        return false;
    }
    const auto b0_ = static_cast<std::uint32_t>(static_cast<std::uint8_t>(m_data[m_position]));
    const auto b1_ = static_cast<std::uint32_t>(static_cast<std::uint8_t>(m_data[m_position + 1]));
    const auto b2_ = static_cast<std::uint32_t>(static_cast<std::uint8_t>(m_data[m_position + 2]));
    const auto b3_ = static_cast<std::uint32_t>(static_cast<std::uint8_t>(m_data[m_position + 3]));
    value = b0_ | (b1_ << 8) | (b2_ << 16) | (b3_ << 24);
    m_position += 4;
    return true;
}

bool BinaryReader::readI16LE(std::int16_t& value)
{
    std::uint16_t bits_ = 0;
    if (!readU16LE(bits_)) {
        return false;
    }
    value = decodeI16(bits_);
    return true;
}

bool BinaryReader::readI32LE(std::int32_t& value)
{
    std::uint32_t bits_ = 0;
    if (!readU32LE(bits_)) {
        return false;
    }
    value = decodeI32(bits_);
    return true;
}

bool BinaryReader::readBytes(std::span<std::byte> destination)
{
    if (!canRead(destination.size())) {
        return false;
    }
    for (std::size_t i_ = 0; i_ < destination.size(); ++i_) {
        destination[i_] = m_data[m_position + i_];
    }
    m_position += destination.size();
    return true;
}

} // namespace Resources
