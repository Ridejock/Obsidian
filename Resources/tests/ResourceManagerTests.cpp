// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "WadBytes.h"

#include <Resources/ResourceManager.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace {

std::vector<std::byte> stoneWad(std::string_view magic, std::string_view payload)
{
    WadBytes::LumpSpec lump_;
    lump_.name = "STONE";
    lump_.size = static_cast<std::int32_t>(payload.size());
    lump_.payload = WadBytes::payloadOf(payload);
    return WadBytes::build(magic, {lump_});
}

std::vector<std::byte> namedWad(std::string_view name, std::string_view payload)
{
    WadBytes::LumpSpec lump_;
    lump_.name = std::string(name);
    lump_.size = static_cast<std::int32_t>(payload.size());
    lump_.payload = WadBytes::payloadOf(payload);
    return WadBytes::build("PWAD", {lump_});
}

} // namespace

TEST(ResourceLookupPrecedenceLastWins)
{
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(stoneWad("IWAD", "BASE"), error_));
    CHECK(manager_.loadMemory(stoneWad("PWAD", "AAAA"), error_));
    CHECK(manager_.loadMemory(stoneWad("PWAD", "BBBB"), error_));
    CHECK_EQ(manager_.archiveCount(), static_cast<std::size_t>(3));

    Resources::ResourceView view_;
    CHECK(manager_.find("STONE", view_) == Resources::NameLookup::Found);
    CHECK_EQ(view_.archiveIndex(), static_cast<std::size_t>(2));
    CHECK_EQ(view_.bytes().size(), static_cast<std::size_t>(4));
    CHECK_EQ(static_cast<char>(view_.bytes()[0]), 'B');
    CHECK(manager_.find("stone", view_) == Resources::NameLookup::Found);
    CHECK_EQ(static_cast<char>(view_.bytes()[0]), 'B');
}

TEST(ResourceLookupIsAsciiCaseInsensitiveAndRejectsLongNames)
{
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(namedWad("Sky1", "XYZ"), error_));

    Resources::ResourceView view_;
    CHECK(manager_.find("SKY1", view_) == Resources::NameLookup::Found);
    CHECK_EQ(std::string(view_.name()), std::string("Sky1"));
    CHECK(manager_.find("sky1", view_) == Resources::NameLookup::Found);

    Resources::ResourceView unchanged_;
    CHECK(manager_.find("TOOLONGNAME", unchanged_) == Resources::NameLookup::NameTooLong);
    CHECK(!unchanged_.valid());
    CHECK(manager_.find("NOSUCH", unchanged_) == Resources::NameLookup::NotFound);
    CHECK(!unchanged_.valid());
    CHECK(manager_.find("", unchanged_) == Resources::NameLookup::NotFound);
}

TEST(DuplicateEntriesRemainReachableByIndex)
{
    WadBytes::LumpSpec first_;
    first_.name = "STONE";
    first_.size = 1;
    first_.payload = WadBytes::payloadOf("1");
    WadBytes::LumpSpec second_;
    second_.name = "STONE";
    second_.size = 1;
    second_.payload = WadBytes::payloadOf("2");
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(WadBytes::build("PWAD", {first_, second_}), error_));

    auto firstView_ = manager_.lump(0, 0);
    auto secondView_ = manager_.lump(0, 1);
    CHECK(firstView_.has_value());
    CHECK(secondView_.has_value());
    CHECK_EQ(static_cast<char>(firstView_->bytes()[0]), '1');
    CHECK_EQ(static_cast<char>(secondView_->bytes()[0]), '2');

    Resources::ResourceView found_;
    CHECK(manager_.find("STONE", found_) == Resources::NameLookup::Found);
    CHECK_EQ(found_.lumpIndex(), static_cast<std::size_t>(1));
    CHECK(!manager_.lump(0, 2).has_value());
    CHECK(!manager_.lump(1, 0).has_value());
}

TEST(FailedLoadLeavesManagerAndViewsUnchanged)
{
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(namedWad("KEEP", "KEEP"), error_));
    Resources::ResourceView view_;
    CHECK(manager_.find("KEEP", view_) == Resources::NameLookup::Found);
    const std::byte* ptr_ = view_.bytes().data();

    std::vector<std::byte> bad_ = namedWad("NEW", "NEW!");
    bad_[0] = std::byte{'Z'};
    CHECK(!manager_.loadMemory(bad_, error_));
    CHECK(error_.code == Resources::WadErrorCode::InvalidSignature);
    CHECK_EQ(manager_.archiveCount(), static_cast<std::size_t>(1));
    CHECK(manager_.archive(0) != nullptr);
    CHECK_EQ(manager_.archive(0)->lumps()[0].name, std::string("KEEP"));

    Resources::ResourceView again_;
    CHECK(manager_.find("KEEP", again_) == Resources::NameLookup::Found);
    CHECK(again_.bytes().data() == ptr_);
    CHECK(manager_.find("NEW", again_) == Resources::NameLookup::NotFound);
    CHECK_EQ(static_cast<char>(view_.bytes()[0]), 'K');
}

TEST(ViewsSurviveAddingArchiveAndMovingManager)
{
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadMemory(namedWad("FIRST", "1111"), error_));
    Resources::ResourceView first_;
    CHECK(manager_.find("FIRST", first_) == Resources::NameLookup::Found);
    const std::byte* ptr_ = first_.bytes().data();

    CHECK(manager_.loadMemory(namedWad("SECOND", "2222"), error_));
    CHECK_EQ(manager_.archiveCount(), static_cast<std::size_t>(2));
    CHECK(first_.valid());
    CHECK(first_.bytes().data() == ptr_);
    CHECK_EQ(static_cast<char>(first_.bytes()[0]), '1');

    Resources::ResourceManager moved_(std::move(manager_));
    CHECK_EQ(manager_.archiveCount(), static_cast<std::size_t>(0));
    CHECK(manager_.archive(0) == nullptr);
    Resources::ResourceView gone_;
    CHECK(manager_.find("FIRST", gone_) == Resources::NameLookup::NotFound);
    CHECK(first_.valid());
    CHECK(first_.bytes().data() == ptr_);
    CHECK_EQ(std::string(first_.name()), std::string("FIRST"));

    Resources::ResourceView second_;
    CHECK(moved_.find("SECOND", second_) == Resources::NameLookup::Found);
    CHECK_EQ(static_cast<char>(second_.bytes()[0]), '2');

    Resources::ResourceManager assigned_;
    CHECK(assigned_.loadMemory(namedWad("OLD", "OLD!"), error_));
    assigned_ = std::move(moved_);
    CHECK_EQ(moved_.archiveCount(), static_cast<std::size_t>(0));
    CHECK(first_.bytes().data() == ptr_);
    CHECK_EQ(assigned_.archiveCount(), static_cast<std::size_t>(2));

    Resources::ResourceManager& alias_ = assigned_;
    alias_ = std::move(assigned_);
    CHECK_EQ(assigned_.archiveCount(), static_cast<std::size_t>(2));
}

TEST(LoadFileThroughManager)
{
    const auto bytes_ = namedWad("FILE", "DATA");
    const auto path_ = WadBytes::uniqueTempPath("obsidian-mgr");
    CHECK(WadBytes::writeFile(path_, bytes_));
    Resources::ResourceManager manager_;
    Resources::WadError error_;
    CHECK(manager_.loadFile(path_, error_));
    Resources::ResourceView view_;
    CHECK(manager_.find("FILE", view_) == Resources::NameLookup::Found);
    CHECK_EQ(view_.size(), 4u);
    std::filesystem::remove(path_);
}
