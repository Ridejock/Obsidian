// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace WadBytes {

inline void appendU8(std::vector<std::byte>& out, std::uint8_t value)
{
    out.push_back(static_cast<std::byte>(value));
}

inline void appendU16LE(std::vector<std::byte>& out, std::uint16_t value)
{
    appendU8(out, static_cast<std::uint8_t>(value & 0xffu));
    appendU8(out, static_cast<std::uint8_t>((value >> 8) & 0xffu));
}

inline void appendU32LE(std::vector<std::byte>& out, std::uint32_t value)
{
    appendU8(out, static_cast<std::uint8_t>(value & 0xffu));
    appendU8(out, static_cast<std::uint8_t>((value >> 8) & 0xffu));
    appendU8(out, static_cast<std::uint8_t>((value >> 16) & 0xffu));
    appendU8(out, static_cast<std::uint8_t>((value >> 24) & 0xffu));
}

inline void appendI32LE(std::vector<std::byte>& out, std::int32_t value)
{
    appendU32LE(out, static_cast<std::uint32_t>(value));
}

inline void appendName(std::vector<std::byte>& out, std::string_view name)
{
    for (std::size_t i_ = 0; i_ < 8; ++i_) {
        const char ch_ = i_ < name.size() ? name[i_] : '\0';
        appendU8(out, static_cast<std::uint8_t>(ch_));
    }
}

inline void appendRawName(std::vector<std::byte>& out, const char* bytes8)
{
    for (std::size_t i_ = 0; i_ < 8; ++i_) {
        appendU8(out, static_cast<std::uint8_t>(bytes8[i_]));
    }
}

struct LumpSpec {
    std::int32_t offset = 0;
    std::int32_t size = 0;
    std::string name;
    std::vector<std::byte> payload;
    bool rawName = false;
    char rawNameBytes[8] = {};
};

inline std::vector<std::byte> build(std::string_view magic, const std::vector<LumpSpec>& lumps,
                                    std::int32_t directoryOffset = -1)
{
    std::vector<std::byte> data_;
    for (char ch_ : magic) {
        appendU8(data_, static_cast<std::uint8_t>(ch_));
    }
    appendI32LE(data_, static_cast<std::int32_t>(lumps.size()));
    const std::size_t directoryOffsetPos_ = data_.size();
    appendI32LE(data_, 0);

    std::vector<LumpSpec> placed_ = lumps;
    for (LumpSpec& lump_ : placed_) {
        if (lump_.size > 0 && lump_.offset == 0 && !lump_.payload.empty()) {
            lump_.offset = static_cast<std::int32_t>(data_.size());
        }
        if (lump_.size > 0) {
            data_.insert(data_.end(), lump_.payload.begin(), lump_.payload.end());
            if (lump_.payload.size() < static_cast<std::size_t>(lump_.size)) {
                data_.insert(data_.end(),
                             static_cast<std::size_t>(lump_.size) - lump_.payload.size(),
                             std::byte{0});
            }
        }
    }

    const std::int32_t dir_ =
        directoryOffset >= 0 ? directoryOffset : static_cast<std::int32_t>(data_.size());
    data_[directoryOffsetPos_] = static_cast<std::byte>(static_cast<std::uint8_t>(dir_ & 0xff));
    data_[directoryOffsetPos_ + 1] =
        static_cast<std::byte>(static_cast<std::uint8_t>((dir_ >> 8) & 0xff));
    data_[directoryOffsetPos_ + 2] =
        static_cast<std::byte>(static_cast<std::uint8_t>((dir_ >> 16) & 0xff));
    data_[directoryOffsetPos_ + 3] =
        static_cast<std::byte>(static_cast<std::uint8_t>((dir_ >> 24) & 0xff));

    if (directoryOffset >= 0 && static_cast<std::size_t>(directoryOffset) > data_.size()) {
        data_.resize(static_cast<std::size_t>(directoryOffset), std::byte{0});
    }

    for (const LumpSpec& lump_ : placed_) {
        appendI32LE(data_, lump_.offset);
        appendI32LE(data_, lump_.size);
        if (lump_.rawName) {
            appendRawName(data_, lump_.rawNameBytes);
        } else {
            appendName(data_, lump_.name);
        }
    }
    return data_;
}

inline std::vector<std::byte> payloadOf(std::string_view text)
{
    std::vector<std::byte> out_;
    out_.reserve(text.size());
    for (char ch_ : text) {
        out_.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch_)));
    }
    return out_;
}

inline std::vector<std::byte> filled(std::size_t size, std::uint8_t value)
{
    return std::vector<std::byte>(size, static_cast<std::byte>(value));
}

// 12-byte header + 64-byte SAMPLE + 4-byte CONFIG + 3 directory entries = 128.
inline std::vector<std::byte> inspectorExample()
{
    LumpSpec sample_;
    sample_.name = "SAMPLE";
    sample_.size = 64;
    sample_.payload = filled(64, 0x11);
    LumpSpec marker_;
    marker_.name = "MARKER";
    marker_.offset = 0;
    marker_.size = 0;
    LumpSpec config_;
    config_.name = "CONFIG";
    config_.size = 4;
    config_.payload = filled(4, 0x22);
    return build("PWAD", {sample_, marker_, config_});
}

inline std::filesystem::path uniqueTempPath(std::string_view stem)
{
    static int counter_ = 0;
    ++counter_;
    const std::filesystem::path dir_ = std::filesystem::temp_directory_path();
    return dir_ / (std::string(stem) + "-" + std::to_string(counter_) + ".bin");
}

inline bool writeFile(const std::filesystem::path& path, const std::vector<std::byte>& data)
{
    std::ofstream out_(path, std::ios::binary);
    if (!out_) {
        return false;
    }
    if (!data.empty()) {
        out_.write(reinterpret_cast<const char*>(data.data()),
                   static_cast<std::streamsize>(data.size()));
    }
    out_.flush();
    return static_cast<bool>(out_);
}

} // namespace WadBytes
