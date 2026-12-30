// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Decode.h"

#include "CheckedSize.h"
#include "Names.h"

#include <Resources/BinaryReader.h>

#include <format>

namespace Map {

bool decodeVertices(std::span<const std::byte> data, std::vector<Vertex>& out, MapError& error,
                    MapLimits limits)
{
    error = MapError{};
    out.clear();
    if (data.size() % kVertexBytes != 0) {
        error.code = MapErrorCode::Malformed;
        error.reason = std::format("VERTEXES size {} is not a multiple of {}", data.size(),
                                   kVertexBytes);
        return false;
    }
    const std::size_t count_ = data.size() / kVertexBytes;
    if (count_ > limits.maxVertices) {
        error.code = MapErrorCode::LimitExceeded;
        error.reason = "VERTEXES count exceeds the configured limit";
        return false;
    }
    Resources::BinaryReader reader_(data);
    out.reserve(count_);
    for (std::size_t i_ = 0; i_ < count_; ++i_) {
        Vertex vertex_;
        if (!reader_.readI16LE(vertex_.x) || !reader_.readI16LE(vertex_.y)) {
            error.code = MapErrorCode::Truncated;
            error.offset = reader_.position();
            error.reason = "truncated VERTEXES record";
            out.clear();
            return false;
        }
        out.push_back(vertex_);
    }
    return true;
}

bool decodeLinedefs(std::span<const std::byte> data, std::vector<Linedef>& out, MapError& error,
                    MapLimits limits)
{
    error = MapError{};
    out.clear();
    if (data.size() % kLinedefBytes != 0) {
        error.code = MapErrorCode::Malformed;
        error.reason = std::format("LINEDEFS size {} is not a multiple of {}", data.size(),
                                   kLinedefBytes);
        return false;
    }
    const std::size_t count_ = data.size() / kLinedefBytes;
    if (count_ > limits.maxLinedefs) {
        error.code = MapErrorCode::LimitExceeded;
        error.reason = "LINEDEFS count exceeds the configured limit";
        return false;
    }
    Resources::BinaryReader reader_(data);
    out.reserve(count_);
    for (std::size_t i_ = 0; i_ < count_; ++i_) {
        Linedef line_;
        if (!reader_.readU16LE(line_.startVertex) || !reader_.readU16LE(line_.endVertex) ||
            !reader_.readU16LE(line_.flags) || !reader_.readU16LE(line_.special) ||
            !reader_.readU16LE(line_.tag) || !reader_.readU16LE(line_.frontSidedef) ||
            !reader_.readU16LE(line_.backSidedef)) {
            error.code = MapErrorCode::Truncated;
            error.offset = reader_.position();
            error.reason = "truncated LINEDEFS record";
            out.clear();
            return false;
        }
        out.push_back(line_);
    }
    return true;
}

bool decodeSidedefs(std::span<const std::byte> data, std::vector<Sidedef>& out, MapError& error,
                    MapLimits limits)
{
    error = MapError{};
    out.clear();
    if (data.size() % kSidedefBytes != 0) {
        error.code = MapErrorCode::Malformed;
        error.reason = std::format("SIDEDEFS size {} is not a multiple of {}", data.size(),
                                   kSidedefBytes);
        return false;
    }
    const std::size_t count_ = data.size() / kSidedefBytes;
    if (count_ > limits.maxSidedefs) {
        error.code = MapErrorCode::LimitExceeded;
        error.reason = "SIDEDEFS count exceeds the configured limit";
        return false;
    }
    Resources::BinaryReader reader_(data);
    out.reserve(count_);
    for (std::size_t i_ = 0; i_ < count_; ++i_) {
        Sidedef side_;
        std::byte names_[24]{};
        std::uint16_t sector_ = 0;
        if (!reader_.readI16LE(side_.xOffset) || !reader_.readI16LE(side_.yOffset) ||
            !reader_.readBytes(names_) || !reader_.readU16LE(sector_)) {
            error.code = MapErrorCode::Truncated;
            error.offset = reader_.position();
            error.reason = "truncated SIDEDEFS record";
            out.clear();
            return false;
        }
        side_.upperTexture = decodeName8(names_);
        side_.lowerTexture = decodeName8(names_ + 8);
        side_.middleTexture = decodeName8(names_ + 16);
        side_.sector = sector_;
        out.push_back(std::move(side_));
    }
    return true;
}

bool decodeSectors(std::span<const std::byte> data, std::vector<Sector>& out, MapError& error,
                   MapLimits limits)
{
    error = MapError{};
    out.clear();
    if (data.size() % kSectorBytes != 0) {
        error.code = MapErrorCode::Malformed;
        error.reason = std::format("SECTORS size {} is not a multiple of {}", data.size(),
                                   kSectorBytes);
        return false;
    }
    const std::size_t count_ = data.size() / kSectorBytes;
    if (count_ > limits.maxSectors) {
        error.code = MapErrorCode::LimitExceeded;
        error.reason = "SECTORS count exceeds the configured limit";
        return false;
    }
    Resources::BinaryReader reader_(data);
    out.reserve(count_);
    for (std::size_t i_ = 0; i_ < count_; ++i_) {
        Sector sector_;
        std::byte names_[16]{};
        std::uint16_t special_ = 0;
        std::uint16_t tag_ = 0;
        if (!reader_.readI16LE(sector_.floorHeight) || !reader_.readI16LE(sector_.ceilingHeight) ||
            !reader_.readBytes(names_) || !reader_.readI16LE(sector_.lightLevel) ||
            !reader_.readU16LE(special_) || !reader_.readU16LE(tag_)) {
            error.code = MapErrorCode::Truncated;
            error.offset = reader_.position();
            error.reason = "truncated SECTORS record";
            out.clear();
            return false;
        }
        sector_.floorTexture = decodeName8(names_);
        sector_.ceilingTexture = decodeName8(names_ + 8);
        sector_.special = special_;
        sector_.tag = tag_;
        out.push_back(std::move(sector_));
    }
    return true;
}

} // namespace Map
