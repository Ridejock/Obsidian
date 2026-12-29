// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WadBytes.h"

#include <Resources/WadArchive.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

std::optional<Resources::WadArchive> loadMem(const std::vector<std::byte>& data,
                                             Resources::WadError& error,
                                             Resources::WadLimits limits = {})
{
    return Resources::WadArchive::loadFromMemory(data, error, limits);
}

std::vector<std::byte> oneLumpWad(std::string_view magic = "IWAD")
{
    WadBytes::LumpSpec lump_;
    lump_.name = "PLAYPAL";
    lump_.size = 4;
    lump_.payload = WadBytes::payloadOf("ABCD");
    return WadBytes::build(magic, {lump_});
}

void checkEmptyArchive(Resources::WadArchive& archive)
{
    CHECK(archive.empty());
    CHECK_EQ(archive.fileSize(), static_cast<std::size_t>(0));
    CHECK_EQ(archive.lumpCount(), static_cast<std::size_t>(0));
    CHECK(!archive.lumpInfo(0).has_value());
    CHECK(archive.lumpData(0).empty());
    std::size_t index_ = 99;
    CHECK(archive.findLump("PLAYPAL", index_) == Resources::NameLookup::NotFound);
    CHECK_EQ(index_, static_cast<std::size_t>(99));
}

} // namespace

TEST(LoadValidIwadAndPwad)
{
    Resources::WadError error_;
    auto iwad_ = loadMem(oneLumpWad("IWAD"), error_);
    CHECK(iwad_.has_value());
    CHECK(iwad_->type() == Resources::WadType::IWAD);
    CHECK_EQ(iwad_->lumpCount(), static_cast<std::size_t>(1));
    CHECK_EQ(iwad_->lumps()[0].name, std::string("PLAYPAL"));
    CHECK_EQ(iwad_->lumpData(0).size(), static_cast<std::size_t>(4));
    CHECK_EQ(static_cast<char>(iwad_->lumpData(0)[0]), 'A');

    auto pwad_ = loadMem(oneLumpWad("PWAD"), error_);
    CHECK(pwad_.has_value());
    CHECK(pwad_->type() == Resources::WadType::PWAD);
}

TEST(LoadFromFilesystemPath)
{
    const std::vector<std::byte> bytes_ = oneLumpWad("PWAD");
    const std::filesystem::path path_ = WadBytes::uniqueTempPath("obsidian-wad-ok");
    CHECK(WadBytes::writeFile(path_, bytes_));
    Resources::WadError error_;
    auto archive_ = Resources::WadArchive::loadFromFile(path_, error_);
    CHECK(archive_.has_value());
    CHECK_EQ(archive_->fileSize(), bytes_.size());
    CHECK_EQ(archive_->lumps()[0].name, std::string("PLAYPAL"));
    std::filesystem::remove(path_);
}

TEST(RejectInvalidSignature)
{
    Resources::WadError error_;
    auto archive_ = loadMem(oneLumpWad("XWAD"), error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::InvalidSignature);
    CHECK_EQ(error_.offset, static_cast<std::size_t>(0));
}

TEST(RejectTruncatedHeader)
{
    Resources::WadError error_;
    std::vector<std::byte> data_ = oneLumpWad();
    data_.resize(11);
    auto archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::TruncatedHeader);
}

TEST(RejectNegativeLumpCount)
{
    std::vector<std::byte> data_ = oneLumpWad();
    data_[4] = std::byte{0xff};
    data_[5] = std::byte{0xff};
    data_[6] = std::byte{0xff};
    data_[7] = std::byte{0xff};
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::NegativeLumpCount);
    CHECK_EQ(error_.offset, static_cast<std::size_t>(4));
}

TEST(RejectInvalidDirectoryRange)
{
    std::vector<std::byte> data_ = oneLumpWad();
    data_[8] = std::byte{0xff};
    data_[9] = std::byte{0xff};
    data_[10] = std::byte{0xff};
    data_[11] = std::byte{0x7f};
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::InvalidDirectoryRange);

    data_ = oneLumpWad();
    data_[8] = std::byte{0xff};
    data_[9] = std::byte{0xff};
    data_[10] = std::byte{0xff};
    data_[11] = std::byte{0xff};
    archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::InvalidDirectoryRange);
}

TEST(RejectOutOfBoundsNonemptyLump)
{
    std::vector<std::byte> data_;
    WadBytes::appendU8(data_, 'P');
    WadBytes::appendU8(data_, 'W');
    WadBytes::appendU8(data_, 'A');
    WadBytes::appendU8(data_, 'D');
    WadBytes::appendI32LE(data_, 1);
    WadBytes::appendI32LE(data_, 12);
    WadBytes::appendI32LE(data_, 12);
    WadBytes::appendI32LE(data_, 400);
    WadBytes::appendName(data_, "BAD");
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::LumpOutOfBounds);
    CHECK_EQ(error_.offset, static_cast<std::size_t>(12));
    CHECK(error_.reason.find("lump 0") != std::string::npos);
    CHECK(error_.reason.find("\"BAD\"") != std::string::npos);
    CHECK(error_.reason.find("offset 12") != std::string::npos);
    CHECK(error_.reason.find("size 400") != std::string::npos);
    CHECK(error_.reason.find("archive size 28") != std::string::npos);
}

TEST(RejectNegativeNonemptyLumpOffset)
{
    std::vector<std::byte> data_;
    WadBytes::appendU8(data_, 'P');
    WadBytes::appendU8(data_, 'W');
    WadBytes::appendU8(data_, 'A');
    WadBytes::appendU8(data_, 'D');
    WadBytes::appendI32LE(data_, 1);
    WadBytes::appendI32LE(data_, 16);
    WadBytes::appendU32LE(data_, 0xaabbccddu);
    WadBytes::appendI32LE(data_, -4);
    WadBytes::appendI32LE(data_, 4);
    WadBytes::appendName(data_, "NEG");
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::LumpOutOfBounds);
    CHECK_EQ(error_.offset, static_cast<std::size_t>(16));
    CHECK(error_.reason.find("lump 0") != std::string::npos);
    CHECK(error_.reason.find("\"NEG\"") != std::string::npos);
    CHECK(error_.reason.find("offset -4") != std::string::npos);
    CHECK(error_.reason.find("size 4") != std::string::npos);
    CHECK(error_.reason.find("archive size 32") != std::string::npos);
}

TEST(RejectNegativeLumpSize)
{
    WadBytes::LumpSpec lump_;
    lump_.name = "BAD";
    lump_.offset = 12;
    lump_.size = -1;
    std::vector<std::byte> data_ = WadBytes::build("PWAD", {lump_});
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::NegativeLumpSize);
    CHECK(error_.reason.find("lump 0") != std::string::npos);
    CHECK(error_.reason.find("\"BAD\"") != std::string::npos);
    CHECK(error_.reason.find("size -1") != std::string::npos);
}

TEST(RejectLumpWithNonPrintableNameEscapesDiagnostic)
{
    std::vector<std::byte> data_;
    WadBytes::appendU8(data_, 'P');
    WadBytes::appendU8(data_, 'W');
    WadBytes::appendU8(data_, 'A');
    WadBytes::appendU8(data_, 'D');
    WadBytes::appendI32LE(data_, 1);
    WadBytes::appendI32LE(data_, 12);
    WadBytes::appendI32LE(data_, 12);
    WadBytes::appendI32LE(data_, 400);
    const char raw_[8] = {'A', '\x01', 'B', '\0', '\0', '\0', '\0', '\0'};
    WadBytes::appendRawName(data_, raw_);
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(!archive_.has_value());
    CHECK(error_.code == Resources::WadErrorCode::LumpOutOfBounds);
    CHECK(error_.reason.find("\"A\\x01B\"") != std::string::npos);
    CHECK(error_.reason.find('\x01') == std::string::npos);
}

TEST(RejectArithmeticOverflowDirectory)
{
    std::vector<std::byte> data_(12, std::byte{0});
    data_[0] = std::byte{'P'};
    data_[1] = std::byte{'W'};
    data_[2] = std::byte{'A'};
    data_[3] = std::byte{'D'};
    data_[4] = std::byte{0xff};
    data_[5] = std::byte{0xff};
    data_[6] = std::byte{0xff};
    data_[7] = std::byte{0x7f};
    data_[8] = std::byte{0xf0};
    data_[9] = std::byte{0xff};
    data_[10] = std::byte{0xff};
    data_[11] = std::byte{0x7f};
    Resources::WadLimits limits_;
    limits_.maxDirectoryEntries = 0x7fffffffu;
    limits_.maxArchiveBytes = 64;
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_, limits_);
    CHECK(!archive_.has_value());
    // 32-bit WAD fields cannot overflow 64-bit size_t arithmetic. The directory
    // range check rejects this 12-byte file. Overflow guards are tested at the
    // size_t limits in CheckedSizeAddAndMulAtLimits.
    CHECK(error_.code == Resources::WadErrorCode::InvalidDirectoryRange);
    CHECK_EQ(error_.offset, static_cast<std::size_t>(8));
}

TEST(AcceptZeroLengthMarkerWithoutDereferencingOffset)
{
    WadBytes::LumpSpec marker_;
    marker_.name = "MARKER";
    marker_.offset = -1;
    marker_.size = 0;
    WadBytes::LumpSpec odd_;
    odd_.name = "ODD";
    odd_.offset = 1;
    odd_.size = 0;
    auto data_ = WadBytes::build("PWAD", {marker_, odd_});
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(archive_.has_value());
    CHECK_EQ(archive_->lumpCount(), static_cast<std::size_t>(2));
    CHECK(archive_->lumpData(0).empty());
    CHECK(archive_->lumpData(1).empty());
    CHECK_EQ(archive_->lumps()[0].size, 0u);
    CHECK_EQ(archive_->lumps()[0].offset, 0xffffffffu);
}

TEST(AcceptDuplicateNamesAndReachEachByIndex)
{
    WadBytes::LumpSpec first_;
    first_.name = "STONE";
    first_.size = 3;
    first_.payload = WadBytes::payloadOf("AAA");
    WadBytes::LumpSpec second_;
    second_.name = "STONE";
    second_.size = 3;
    second_.payload = WadBytes::payloadOf("BBB");
    auto data_ = WadBytes::build("PWAD", {first_, second_});
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(archive_.has_value());
    CHECK_EQ(archive_->lumpCount(), static_cast<std::size_t>(2));
    CHECK_EQ(static_cast<char>(archive_->lumpData(0)[0]), 'A');
    CHECK_EQ(static_cast<char>(archive_->lumpData(1)[0]), 'B');
    std::size_t index_ = 0;
    CHECK(archive_->findLump("stone", index_) == Resources::NameLookup::Found);
    CHECK_EQ(index_, static_cast<std::size_t>(1));
}

TEST(AcceptOverlappingAndUnsortedLumps)
{
    std::vector<std::byte> data_;
    WadBytes::appendU8(data_, 'P');
    WadBytes::appendU8(data_, 'W');
    WadBytes::appendU8(data_, 'A');
    WadBytes::appendU8(data_, 'D');
    WadBytes::appendI32LE(data_, 2);
    WadBytes::appendI32LE(data_, 20);
    for (int i_ = 0; i_ < 8; ++i_) {
        WadBytes::appendU8(data_, static_cast<std::uint8_t>(0xa0 + i_));
    }
    // Directory at 20. Lump 0 at offset 16 size 4, lump 1 at offset 12 size 6.
    WadBytes::appendI32LE(data_, 16);
    WadBytes::appendI32LE(data_, 4);
    WadBytes::appendName(data_, "LATE");
    WadBytes::appendI32LE(data_, 12);
    WadBytes::appendI32LE(data_, 6);
    WadBytes::appendName(data_, "EARLY");

    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(archive_.has_value());
    CHECK_EQ(archive_->lumpData(0).size(), static_cast<std::size_t>(4));
    CHECK_EQ(archive_->lumpData(1).size(), static_cast<std::size_t>(6));
    CHECK_EQ(static_cast<std::uint8_t>(archive_->lumpData(1)[0]), static_cast<std::uint8_t>(0xa0));
}

TEST(AcceptEightCharacterNameWithoutNul)
{
    WadBytes::LumpSpec lump_;
    lump_.rawName = true;
    const char raw_[8] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H'};
    for (int i_ = 0; i_ < 8; ++i_) {
        lump_.rawNameBytes[i_] = raw_[i_];
    }
    lump_.size = 1;
    lump_.payload = WadBytes::filled(1, 7);
    auto data_ = WadBytes::build("IWAD", {lump_});
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(archive_.has_value());
    CHECK_EQ(archive_->lumps()[0].name, std::string("ABCDEFGH"));
    std::size_t index_ = 0;
    CHECK(archive_->findLump("abcdefgh", index_) == Resources::NameLookup::Found);
}

TEST(NameStopsAtFirstNulAndIgnoresTrailingBytes)
{
    WadBytes::LumpSpec lump_;
    lump_.rawName = true;
    const char raw_[8] = {'F', 'O', 'O', '\0', 'B', 'A', 'R', '!'};
    for (int i_ = 0; i_ < 8; ++i_) {
        lump_.rawNameBytes[i_] = raw_[i_];
    }
    lump_.size = 1;
    lump_.payload = WadBytes::filled(1, 1);
    auto data_ = WadBytes::build("PWAD", {lump_});
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(archive_.has_value());
    CHECK_EQ(archive_->lumps()[0].name, std::string("FOO"));
}

TEST(EmptyWadWithZeroLumps)
{
    std::vector<std::byte> data_;
    WadBytes::appendU8(data_, 'I');
    WadBytes::appendU8(data_, 'W');
    WadBytes::appendU8(data_, 'A');
    WadBytes::appendU8(data_, 'D');
    WadBytes::appendI32LE(data_, 0);
    WadBytes::appendI32LE(data_, 12);
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(archive_.has_value());
    CHECK_EQ(archive_->lumpCount(), static_cast<std::size_t>(0));
    CHECK(!archive_->empty());
}

TEST(OutOfRangeLumpIndex)
{
    Resources::WadError error_;
    auto archive_ = loadMem(oneLumpWad(), error_);
    CHECK(archive_.has_value());
    CHECK(!archive_->lumpInfo(1).has_value());
    CHECK(archive_->lumpData(1).empty());
    CHECK(archive_->lumpData(99).empty());
}

TEST(LookupNameTooLongAndEmptyName)
{
    WadBytes::LumpSpec emptyName_;
    emptyName_.name = "";
    emptyName_.size = 1;
    emptyName_.payload = WadBytes::filled(1, 9);
    auto data_ = WadBytes::build("PWAD", {emptyName_});
    Resources::WadError error_;
    auto archive_ = loadMem(data_, error_);
    CHECK(archive_.has_value());
    std::size_t index_ = 7;
    CHECK(archive_->findLump("NAMETOOLONG", index_) == Resources::NameLookup::NameTooLong);
    CHECK_EQ(index_, static_cast<std::size_t>(7));
    CHECK(archive_->findLump("", index_) == Resources::NameLookup::Found);
    CHECK_EQ(index_, static_cast<std::size_t>(0));
    CHECK(archive_->findLump("MISSING", index_) == Resources::NameLookup::NotFound);
}

TEST(AllocationLimitsAndDirectoryFitsAvailableBytes)
{
    auto data_ = oneLumpWad();
    Resources::WadLimits limits_;
    limits_.maxArchiveBytes = data_.size() - 1;
    Resources::WadError error_;
    CHECK(!loadMem(data_, error_, limits_).has_value());
    CHECK(error_.code == Resources::WadErrorCode::ArchiveTooLarge);

    limits_.maxArchiveBytes = data_.size();
    CHECK(loadMem(data_, error_, limits_).has_value());

    WadBytes::LumpSpec a_;
    a_.name = "A";
    a_.size = 1;
    a_.payload = WadBytes::filled(1, 1);
    WadBytes::LumpSpec b_;
    b_.name = "B";
    b_.size = 1;
    b_.payload = WadBytes::filled(1, 2);
    auto two_ = WadBytes::build("PWAD", {a_, b_});
    limits_ = Resources::WadLimits{};
    limits_.maxDirectoryEntries = 1;
    CHECK(!loadMem(two_, error_, limits_).has_value());
    CHECK(error_.code == Resources::WadErrorCode::TooManyLumps);
    limits_.maxDirectoryEntries = 2;
    CHECK(loadMem(two_, error_, limits_).has_value());

    std::vector<std::byte> claimed_;
    WadBytes::appendU8(claimed_, 'P');
    WadBytes::appendU8(claimed_, 'W');
    WadBytes::appendU8(claimed_, 'A');
    WadBytes::appendU8(claimed_, 'D');
    WadBytes::appendI32LE(claimed_, 100);
    WadBytes::appendI32LE(claimed_, 12);
    Resources::WadError claimedError_;
    CHECK(!loadMem(claimed_, claimedError_).has_value());
    CHECK(claimedError_.code == Resources::WadErrorCode::InvalidDirectoryRange);
}

TEST(FilePathErrorsAndLimits)
{
    Resources::WadError error_;
    CHECK(!Resources::WadArchive::loadFromFile("no-such-obsidian-wad-path.bin", error_).has_value());
    CHECK(error_.code == Resources::WadErrorCode::FileNotFound);

    const std::filesystem::path dir_ = std::filesystem::temp_directory_path();
    CHECK(!Resources::WadArchive::loadFromFile(dir_, error_).has_value());
    CHECK(error_.code == Resources::WadErrorCode::NotAFile);

    auto data_ = oneLumpWad();
    const std::filesystem::path path_ = WadBytes::uniqueTempPath("obsidian-wad-limit");
    CHECK(WadBytes::writeFile(path_, data_));
    Resources::WadLimits limits_;
    limits_.maxArchiveBytes = data_.size() - 1;
    CHECK(!Resources::WadArchive::loadFromFile(path_, error_, limits_).has_value());
    CHECK(error_.code == Resources::WadErrorCode::ArchiveTooLarge);
    limits_.maxArchiveBytes = data_.size();
    CHECK(Resources::WadArchive::loadFromFile(path_, error_, limits_).has_value());
    std::filesystem::remove(path_);
}

TEST(TruncationAtEveryLengthOfSmallValidWad)
{
    const std::vector<std::byte> valid_ = WadBytes::inspectorExample();
    CHECK_EQ(valid_.size(), static_cast<std::size_t>(128));
    Resources::WadError error_;
    CHECK(loadMem(valid_, error_).has_value());
    for (std::size_t n_ = 0; n_ < valid_.size(); ++n_) {
        std::vector<std::byte> truncated_(valid_.begin(), valid_.begin() + static_cast<std::ptrdiff_t>(n_));
        CHECK(!loadMem(truncated_, error_).has_value());
        CHECK(error_.code != Resources::WadErrorCode::None);
    }
}

TEST(ArchiveMoveLeavesEmptySourceAndKeepsByteViews)
{
    Resources::WadError error_;
    auto loaded_ = loadMem(oneLumpWad(), error_);
    CHECK(loaded_.has_value());
    const std::span<const std::byte> view_ = loaded_->lumpData(0);
    CHECK_EQ(view_.size(), static_cast<std::size_t>(4));
    Resources::WadArchive moved_(std::move(*loaded_));
    checkEmptyArchive(*loaded_);
    CHECK_EQ(moved_.lumpCount(), static_cast<std::size_t>(1));
    CHECK_EQ(static_cast<char>(moved_.lumpData(0)[0]), 'A');
    CHECK_EQ(static_cast<char>(view_[0]), 'A');

    Resources::WadArchive assigned_ = loadMem(WadBytes::inspectorExample(), error_).value();
    assigned_ = std::move(moved_);
    checkEmptyArchive(moved_);
    CHECK_EQ(assigned_.lumps()[0].name, std::string("PLAYPAL"));

    Resources::WadArchive& alias_ = assigned_;
    alias_ = std::move(assigned_);
    CHECK_EQ(assigned_.lumpCount(), static_cast<std::size_t>(1));
}

TEST(SeededMalformedArchivesDoNotCrash)
{
    std::uint32_t state_ = 0x4D315741u;
    auto next_ = [&]() {
        state_ = state_ * 1664525u + 1013904223u;
        return state_;
    };

    Resources::WadLimits limits_;
    limits_.maxArchiveBytes = 512;
    limits_.maxDirectoryEntries = 32;
    Resources::WadError error_;

    const std::vector<std::byte> valid_ = WadBytes::inspectorExample();
    for (int i_ = 0; i_ < 512; ++i_) {
        std::vector<std::byte> data_;
        if ((next_() & 1u) != 0) {
            data_ = valid_;
            const std::size_t flips_ = 1u + (next_() % 8u);
            for (std::size_t f_ = 0; f_ < flips_ && !data_.empty(); ++f_) {
                const std::size_t at_ = next_() % data_.size();
                data_[at_] = static_cast<std::byte>(next_() & 0xffu);
            }
        } else {
            const std::size_t size_ = next_() % 257u;
            data_.resize(size_);
            for (std::byte& byte_ : data_) {
                byte_ = static_cast<std::byte>(next_() & 0xffu);
            }
        }
        auto archive_ = loadMem(data_, error_, limits_);
        if (archive_) {
            CHECK(archive_->lumpCount() <= limits_.maxDirectoryEntries);
            for (std::size_t lump_ = 0; lump_ < archive_->lumpCount(); ++lump_) {
                const auto bytes_ = archive_->lumpData(lump_);
                CHECK(bytes_.size() == archive_->lumps()[lump_].size);
            }
        } else {
            CHECK(error_.code != Resources::WadErrorCode::None);
        }
    }
}
