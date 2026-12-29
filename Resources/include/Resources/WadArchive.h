// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <Resources/Text.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Resources {

enum class WadType { IWAD, PWAD };

struct LumpInfo {
    std::string name;
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
};

// Defaults reject archives that would request unreasonable allocations.
struct WadLimits {
    std::size_t maxArchiveBytes = 256ull * 1024ull * 1024ull;
    std::size_t maxDirectoryEntries = 1000000;
};

enum class WadErrorCode {
    None,
    FileNotFound,
    NotAFile,
    IoError,
    ShortRead,
    FileSizeChanged,
    ArchiveTooLarge,
    TruncatedHeader,
    InvalidSignature,
    NegativeLumpCount,
    TooManyLumps,
    InvalidDirectoryRange,
    NegativeLumpSize,
    LumpOutOfBounds,
    Overflow,
};

struct WadError {
    WadErrorCode code = WadErrorCode::None;
    std::size_t offset = 0;
    std::string reason;
};

enum class NameLookup {
    Found,
    NotFound,
    NameTooLong,
};

// Immutable IWAD/PWAD archive. Lump bytes live in storage owned by this object.
//
// Lifetime:
// - A byte view from lumpData() stays valid until this archive is destroyed or
//   assigned a new value. Moving the archive transfers that storage; views
//   obtained before the move remain valid and refer to the destination.
// - A moved-from archive is empty: zero lumps, no storage, and every accessor
//   is safe.
class WadArchive {
public:
    WadArchive(WadArchive&& other) noexcept;
    WadArchive& operator=(WadArchive&& other) noexcept;
    WadArchive(const WadArchive&) = delete;
    WadArchive& operator=(const WadArchive&) = delete;
    ~WadArchive() = default;

    [[nodiscard]] static std::optional<WadArchive> loadFromFile(
        const std::filesystem::path& path, WadError& error, WadLimits limits = {});
    [[nodiscard]] static std::optional<WadArchive> loadFromMemory(
        std::vector<std::byte> data, WadError& error, WadLimits limits = {});

    [[nodiscard]] bool empty() const { return m_data.empty() && m_lumps.empty(); }
    [[nodiscard]] WadType type() const { return m_type; }
    [[nodiscard]] std::size_t fileSize() const { return m_data.size(); }
    [[nodiscard]] std::size_t lumpCount() const { return m_lumps.size(); }

    // Directory order is the order stored in the file, including duplicates.
    [[nodiscard]] const std::vector<LumpInfo>& lumps() const { return m_lumps; }
    [[nodiscard]] std::optional<LumpInfo> lumpInfo(std::size_t index) const;

    // Empty span when index is out of range or the lump size is zero.
    // Zero-length markers never dereference their stored offset.
    [[nodiscard]] std::span<const std::byte> lumpData(std::size_t index) const;

    // ASCII case-insensitive. The last matching directory entry wins.
    // Names longer than eight characters return NameTooLong. An empty name is
    // a valid lookup and matches a lump whose decoded name is empty.
    [[nodiscard]] NameLookup findLump(std::string_view name, std::size_t& index) const;

private:
    WadArchive() = default;

    void resetEmpty() noexcept;

    [[nodiscard]] static std::optional<WadArchive> parse(std::vector<std::byte> data, WadError& error,
                                                        WadLimits limits);

    WadType m_type = WadType::IWAD;
    std::vector<std::byte> m_data;
    std::vector<LumpInfo> m_lumps;
};

[[nodiscard]] const char* wadErrorCodeName(WadErrorCode code);

} // namespace Resources
