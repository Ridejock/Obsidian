// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Resources/WadArchive.h>

#include "CheckedSize.h"

#include <Resources/BinaryReader.h>
#include <Resources/Text.h>

#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>
#include <utility>

namespace Resources {
namespace {

constexpr std::size_t kHeaderSize = 12;
constexpr std::size_t kDirectoryEntrySize = 16;
constexpr std::size_t kLumpNameSize = 8;

void setError(WadError& error, WadErrorCode code, std::size_t offset, std::string reason)
{
    error.code = code;
    error.offset = offset;
    error.reason = std::move(reason);
}

[[nodiscard]] char asciiLower(char ch)
{
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch - 'A' + 'a');
    }
    return ch;
}

[[nodiscard]] bool namesEqualIgnoreCase(std::string_view lhs, std::string_view rhs)
{
    if (lhs.size() != rhs.size()) {
        return false;
    }
    for (std::size_t i_ = 0; i_ < lhs.size(); ++i_) {
        if (asciiLower(lhs[i_]) != asciiLower(rhs[i_])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] std::string decodeLumpName(const std::byte* bytes)
{
    std::string name_;
    name_.reserve(kLumpNameSize);
    for (std::size_t i_ = 0; i_ < kLumpNameSize; ++i_) {
        const char ch_ = static_cast<char>(bytes[i_]);
        if (ch_ == '\0') {
            break;
        }
        name_.push_back(ch_);
    }
    return name_;
}

[[nodiscard]] std::string lumpRejectReason(std::size_t index, std::string_view name,
                                           std::int32_t offset, std::int32_t size,
                                           std::size_t archiveSize, std::string_view detail)
{
    std::ostringstream out_;
    out_ << "lump " << index << " \"" << escapeLumpName(name) << "\" offset " << offset << " size "
         << size << " archive size " << archiveSize << ": " << detail;
    return out_.str();
}

} // namespace

std::optional<WadArchive> WadArchive::parse(std::vector<std::byte> data, WadError& error,
                                           WadLimits limits)
{
    error = WadError{};
    if (data.size() > limits.maxArchiveBytes) {
        setError(error, WadErrorCode::ArchiveTooLarge, 0, "archive exceeds the configured size limit");
        return std::nullopt;
    }
    if (data.size() < kHeaderSize) {
        setError(error, WadErrorCode::TruncatedHeader, data.size(), "truncated WAD header");
        return std::nullopt;
    }

    BinaryReader reader_(data);
    std::byte signature_[4] = {};
    if (!reader_.readBytes(signature_)) {
        setError(error, WadErrorCode::TruncatedHeader, 0, "truncated WAD header");
        return std::nullopt;
    }

    WadType type_ = WadType::IWAD;
    const char s0_ = static_cast<char>(signature_[0]);
    const char s1_ = static_cast<char>(signature_[1]);
    const char s2_ = static_cast<char>(signature_[2]);
    const char s3_ = static_cast<char>(signature_[3]);
    if (s0_ == 'I' && s1_ == 'W' && s2_ == 'A' && s3_ == 'D') {
        type_ = WadType::IWAD;
    } else if (s0_ == 'P' && s1_ == 'W' && s2_ == 'A' && s3_ == 'D') {
        type_ = WadType::PWAD;
    } else {
        setError(error, WadErrorCode::InvalidSignature, 0, "invalid WAD signature");
        return std::nullopt;
    }

    std::int32_t lumpCount_ = 0;
    std::int32_t directoryOffset_ = 0;
    if (!reader_.readI32LE(lumpCount_) || !reader_.readI32LE(directoryOffset_)) {
        setError(error, WadErrorCode::TruncatedHeader, reader_.position(), "truncated WAD header");
        return std::nullopt;
    }
    if (lumpCount_ < 0) {
        setError(error, WadErrorCode::NegativeLumpCount, 4, "negative lump count");
        return std::nullopt;
    }

    const auto lumpCountSize_ = static_cast<std::size_t>(lumpCount_);
    if (lumpCountSize_ > limits.maxDirectoryEntries) {
        setError(error, WadErrorCode::TooManyLumps, 4, "lump count exceeds the configured limit");
        return std::nullopt;
    }
    if (directoryOffset_ < 0) {
        setError(error, WadErrorCode::InvalidDirectoryRange, 8, "negative directory offset");
        return std::nullopt;
    }

    const auto directoryOffsetSize_ = static_cast<std::size_t>(directoryOffset_);
    if (mulWouldOverflow(lumpCountSize_, kDirectoryEntrySize)) {
        setError(error, WadErrorCode::Overflow, 4, "directory size overflow");
        return std::nullopt;
    }
    const std::size_t directoryBytes_ = lumpCountSize_ * kDirectoryEntrySize;
    if (addWouldOverflow(directoryOffsetSize_, directoryBytes_)) {
        setError(error, WadErrorCode::Overflow, 8, "directory range overflow");
        return std::nullopt;
    }
    const std::size_t directoryEnd_ = directoryOffsetSize_ + directoryBytes_;
    if (directoryOffsetSize_ > data.size() || directoryEnd_ > data.size()) {
        setError(error, WadErrorCode::InvalidDirectoryRange, 8, "directory is outside the archive");
        return std::nullopt;
    }
    if (lumpCountSize_ > 0 && directoryBytes_ > data.size()) {
        setError(error, WadErrorCode::InvalidDirectoryRange, 8,
                 "directory entry count exceeds the bytes available");
        return std::nullopt;
    }

    WadArchive archive_;
    archive_.m_type = type_;
    archive_.m_data = std::move(data);
    archive_.m_lumps.reserve(lumpCountSize_);

    if (!reader_.seek(directoryOffsetSize_)) {
        setError(error, WadErrorCode::InvalidDirectoryRange, 8, "directory is outside the archive");
        return std::nullopt;
    }

    for (std::size_t i_ = 0; i_ < lumpCountSize_; ++i_) {
        const std::size_t entryOffset_ = reader_.position();
        std::int32_t lumpOffset_ = 0;
        std::int32_t lumpSize_ = 0;
        std::byte nameBytes_[kLumpNameSize] = {};
        if (!reader_.readI32LE(lumpOffset_) || !reader_.readI32LE(lumpSize_) ||
            !reader_.readBytes(nameBytes_)) {
            setError(error, WadErrorCode::InvalidDirectoryRange, entryOffset_,
                     "truncated directory entry");
            return std::nullopt;
        }
        const std::string lumpName_ = decodeLumpName(nameBytes_);
        if (lumpSize_ < 0) {
            setError(error, WadErrorCode::NegativeLumpSize, entryOffset_ + 4,
                     lumpRejectReason(i_, lumpName_, lumpOffset_, lumpSize_, archive_.m_data.size(),
                                      "negative lump size"));
            return std::nullopt;
        }

        LumpInfo info_;
        info_.name = lumpName_;
        info_.offset = static_cast<std::uint32_t>(lumpOffset_);
        info_.size = static_cast<std::uint32_t>(lumpSize_);

        if (lumpSize_ > 0) {
            if (lumpOffset_ < 0) {
                setError(error, WadErrorCode::LumpOutOfBounds, entryOffset_,
                         lumpRejectReason(i_, lumpName_, lumpOffset_, lumpSize_,
                                          archive_.m_data.size(),
                                          "nonempty lump has a negative offset"));
                return std::nullopt;
            }
            const auto offsetSize_ = static_cast<std::size_t>(lumpOffset_);
            const auto sizeSize_ = static_cast<std::size_t>(lumpSize_);
            if (addWouldOverflow(offsetSize_, sizeSize_)) {
                setError(error, WadErrorCode::Overflow, entryOffset_,
                         lumpRejectReason(i_, lumpName_, lumpOffset_, lumpSize_,
                                          archive_.m_data.size(), "lump range overflow"));
                return std::nullopt;
            }
            const std::size_t lumpEnd_ = offsetSize_ + sizeSize_;
            if (offsetSize_ > archive_.m_data.size() || lumpEnd_ > archive_.m_data.size()) {
                setError(error, WadErrorCode::LumpOutOfBounds, entryOffset_,
                         lumpRejectReason(i_, lumpName_, lumpOffset_, lumpSize_,
                                          archive_.m_data.size(),
                                          "nonempty lump is outside the archive"));
                return std::nullopt;
            }
        }

        archive_.m_lumps.push_back(std::move(info_));
    }

    return archive_;
}

namespace {

[[nodiscard]] bool readFileBytes(const std::filesystem::path& path, WadLimits limits,
                                 std::vector<std::byte>& data, WadError& error)
{
    std::error_code ec_;
    const std::filesystem::file_status status_ = std::filesystem::status(path, ec_);
    if (ec_ || !std::filesystem::exists(status_)) {
        setError(error, WadErrorCode::FileNotFound, 0, "file not found");
        return false;
    }
    if (!std::filesystem::is_regular_file(status_)) {
        setError(error, WadErrorCode::NotAFile, 0, "path is not a regular file");
        return false;
    }

    const std::uintmax_t sizeBefore_ = std::filesystem::file_size(path, ec_);
    if (ec_) {
        setError(error, WadErrorCode::IoError, 0, "could not read file size");
        return false;
    }
    if (sizeBefore_ > static_cast<std::uintmax_t>(limits.maxArchiveBytes)) {
        setError(error, WadErrorCode::ArchiveTooLarge, 0, "archive exceeds the configured size limit");
        return false;
    }
    if (sizeBefore_ > static_cast<std::uintmax_t>(std::numeric_limits<std::size_t>::max())) {
        setError(error, WadErrorCode::Overflow, 0, "file size overflow");
        return false;
    }

    const auto size_ = static_cast<std::size_t>(sizeBefore_);
    std::ifstream in_(path, std::ios::binary);
    if (!in_) {
        setError(error, WadErrorCode::IoError, 0, "could not open file");
        return false;
    }

    data.assign(size_, std::byte{0});
    if (size_ > 0) {
        in_.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size_));
        const auto got_ = in_.gcount();
        if (got_ < 0 || static_cast<std::size_t>(got_) != size_) {
            setError(error, WadErrorCode::ShortRead, 0, "short read");
            return false;
        }
        if (!in_ && !in_.eof()) {
            setError(error, WadErrorCode::IoError, 0, "file read failed");
            return false;
        }
    }

    const std::uintmax_t sizeAfter_ = std::filesystem::file_size(path, ec_);
    if (ec_) {
        setError(error, WadErrorCode::IoError, 0, "could not re-read file size");
        return false;
    }
    if (sizeAfter_ != sizeBefore_) {
        setError(error, WadErrorCode::FileSizeChanged, 0, "file size changed while reading");
        return false;
    }
    return true;
}

} // namespace

WadArchive::WadArchive(WadArchive&& other) noexcept
    : m_type(other.m_type)
    , m_data(std::move(other.m_data))
    , m_lumps(std::move(other.m_lumps))
{
    other.resetEmpty();
}

WadArchive& WadArchive::operator=(WadArchive&& other) noexcept
{
    if (this != &other) {
        m_type = other.m_type;
        m_data = std::move(other.m_data);
        m_lumps = std::move(other.m_lumps);
        other.resetEmpty();
    }
    return *this;
}

void WadArchive::resetEmpty() noexcept
{
    m_type = WadType::IWAD;
    m_data.clear();
    m_lumps.clear();
}

std::optional<WadArchive> WadArchive::loadFromFile(const std::filesystem::path& path, WadError& error,
                                                  WadLimits limits)
{
    std::vector<std::byte> data_;
    if (!readFileBytes(path, limits, data_, error)) {
        return std::nullopt;
    }
    return parse(std::move(data_), error, limits);
}

std::optional<WadArchive> WadArchive::loadFromMemory(std::vector<std::byte> data, WadError& error,
                                                    WadLimits limits)
{
    return parse(std::move(data), error, limits);
}

std::optional<LumpInfo> WadArchive::lumpInfo(std::size_t index) const
{
    if (index >= m_lumps.size()) {
        return std::nullopt;
    }
    return m_lumps[index];
}

std::span<const std::byte> WadArchive::lumpData(std::size_t index) const
{
    if (index >= m_lumps.size()) {
        return {};
    }
    const LumpInfo& info_ = m_lumps[index];
    if (info_.size == 0) {
        return {};
    }
    const auto offset_ = static_cast<std::size_t>(info_.offset);
    const auto size_ = static_cast<std::size_t>(info_.size);
    return std::span<const std::byte>(m_data.data() + offset_, size_);
}

NameLookup WadArchive::findLump(std::string_view name, std::size_t& index) const
{
    if (name.size() > kLumpNameSize) {
        return NameLookup::NameTooLong;
    }
    for (std::size_t i_ = m_lumps.size(); i_ > 0; --i_) {
        const std::size_t candidate_ = i_ - 1;
        if (namesEqualIgnoreCase(m_lumps[candidate_].name, name)) {
            index = candidate_;
            return NameLookup::Found;
        }
    }
    return NameLookup::NotFound;
}

const char* wadErrorCodeName(WadErrorCode code)
{
    switch (code) {
    case WadErrorCode::None:
        return "none";
    case WadErrorCode::FileNotFound:
        return "file not found";
    case WadErrorCode::NotAFile:
        return "not a file";
    case WadErrorCode::IoError:
        return "I/O error";
    case WadErrorCode::ShortRead:
        return "short read";
    case WadErrorCode::FileSizeChanged:
        return "file size changed";
    case WadErrorCode::ArchiveTooLarge:
        return "archive too large";
    case WadErrorCode::TruncatedHeader:
        return "truncated header";
    case WadErrorCode::InvalidSignature:
        return "invalid signature";
    case WadErrorCode::NegativeLumpCount:
        return "negative lump count";
    case WadErrorCode::TooManyLumps:
        return "too many lumps";
    case WadErrorCode::InvalidDirectoryRange:
        return "invalid directory range";
    case WadErrorCode::NegativeLumpSize:
        return "negative lump size";
    case WadErrorCode::LumpOutOfBounds:
        return "lump out of bounds";
    case WadErrorCode::Overflow:
        return "overflow";
    }
    return "unknown";
}

} // namespace Resources
