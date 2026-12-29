// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <Resources/BinaryReader.h>

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <span>
#include <vector>

namespace {

std::vector<std::byte> bytesOf(std::initializer_list<std::uint8_t> values)
{
    std::vector<std::byte> out_;
    for (std::uint8_t value_ : values) {
        out_.push_back(static_cast<std::byte>(value_));
    }
    return out_;
}

} // namespace

TEST(BinaryReaderEndiannessAndPosition)
{
    const std::vector<std::byte> data_ = bytesOf({0x01, 0x02, 0x03, 0x04, 0x05});
    Resources::BinaryReader reader_(data_);
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(0));
    CHECK_EQ(reader_.remaining(), static_cast<std::size_t>(5));

    std::uint8_t u8_ = 0;
    CHECK(reader_.readU8(u8_));
    CHECK_EQ(u8_, static_cast<std::uint8_t>(0x01));

    std::uint16_t u16_ = 0;
    CHECK(reader_.readU16LE(u16_));
    CHECK_EQ(u16_, static_cast<std::uint16_t>(0x0302));

    CHECK(reader_.seek(1));
    std::uint32_t u32_ = 0;
    CHECK(reader_.readU32LE(u32_));
    CHECK_EQ(u32_, 0x05040302u);
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(5));
    CHECK_EQ(reader_.remaining(), static_cast<std::size_t>(0));
}

TEST(BinaryReaderSignedValues)
{
    const std::vector<std::byte> data_ =
        bytesOf({0xff, 0xff, 0x00, 0x80, 0xff, 0x7f, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x80,
                 0xff, 0xff, 0xff, 0x7f});
    Resources::BinaryReader reader_(data_);

    std::int16_t i16_ = 0;
    CHECK(reader_.readI16LE(i16_));
    CHECK_EQ(i16_, static_cast<std::int16_t>(-1));
    CHECK(reader_.readI16LE(i16_));
    CHECK_EQ(i16_, static_cast<std::int16_t>(-32768));
    CHECK(reader_.readI16LE(i16_));
    CHECK_EQ(i16_, static_cast<std::int16_t>(32767));

    std::int32_t i32_ = 0;
    CHECK(reader_.readI32LE(i32_));
    CHECK_EQ(i32_, -1);
    CHECK(reader_.readI32LE(i32_));
    CHECK_EQ(i32_, static_cast<std::int32_t>(-2147483647 - 1));
    CHECK(reader_.readI32LE(i32_));
    CHECK_EQ(i32_, 2147483647);
}

TEST(BinaryReaderSeekSkipAndBytes)
{
    const std::vector<std::byte> data_ = bytesOf({9, 8, 7, 6, 5});
    Resources::BinaryReader reader_(data_);
    CHECK(reader_.skip(2));
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(2));
    CHECK(reader_.seek(5));
    CHECK_EQ(reader_.remaining(), static_cast<std::size_t>(0));
    CHECK(!reader_.seek(6));
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(5));
    CHECK(!reader_.skip(1));
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(5));

    CHECK(reader_.seek(1));
    std::byte dest_[3] = {std::byte{1}, std::byte{2}, std::byte{3}};
    CHECK(reader_.readBytes(dest_));
    CHECK_EQ(static_cast<std::uint8_t>(dest_[0]), static_cast<std::uint8_t>(8));
    CHECK_EQ(static_cast<std::uint8_t>(dest_[1]), static_cast<std::uint8_t>(7));
    CHECK_EQ(static_cast<std::uint8_t>(dest_[2]), static_cast<std::uint8_t>(6));
}

TEST(BinaryReaderFailedReadsLeaveStateUnchanged)
{
    const std::vector<std::byte> data_ = bytesOf({0xaa, 0xbb, 0xcc});
    Resources::BinaryReader reader_(data_);
    CHECK(reader_.seek(1));

    std::uint8_t u8_ = 0x11;
    std::uint16_t u16_ = 0x2222;
    std::uint32_t u32_ = 0x33333333u;
    std::int16_t i16_ = 1234;
    std::int32_t i32_ = 5678;
    std::byte dest_[4] = {std::byte{0x44}, std::byte{0x45}, std::byte{0x46}, std::byte{0x47}};

    CHECK(!reader_.readU32LE(u32_));
    CHECK_EQ(u32_, 0x33333333u);
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(1));

    CHECK(!reader_.readI32LE(i32_));
    CHECK_EQ(i32_, 5678);
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(1));

    CHECK(!reader_.readBytes(dest_));
    CHECK_EQ(static_cast<std::uint8_t>(dest_[0]), static_cast<std::uint8_t>(0x44));
    CHECK_EQ(static_cast<std::uint8_t>(dest_[3]), static_cast<std::uint8_t>(0x47));
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(1));

    CHECK(reader_.seek(2));
    CHECK(!reader_.readU16LE(u16_));
    CHECK_EQ(u16_, static_cast<std::uint16_t>(0x2222));
    CHECK(!reader_.readI16LE(i16_));
    CHECK_EQ(i16_, static_cast<std::int16_t>(1234));
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(2));

    CHECK(reader_.seek(3));
    CHECK(!reader_.readU8(u8_));
    CHECK_EQ(u8_, static_cast<std::uint8_t>(0x11));
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(3));
}

TEST(BinaryReaderOverflowSafeSkipAndSeek)
{
    const std::vector<std::byte> data_ = bytesOf({1, 2, 3});
    Resources::BinaryReader reader_(data_);
    CHECK(reader_.skip(1));
    const std::size_t before_ = reader_.position();
    CHECK(!reader_.skip(std::numeric_limits<std::size_t>::max()));
    CHECK_EQ(reader_.position(), before_);
    CHECK(!reader_.seek(std::numeric_limits<std::size_t>::max()));
    CHECK_EQ(reader_.position(), before_);
}

TEST(BinaryReaderEmptySpanAndZeroReads)
{
    Resources::BinaryReader reader_(std::span<const std::byte>{});
    CHECK_EQ(reader_.position(), static_cast<std::size_t>(0));
    CHECK_EQ(reader_.remaining(), static_cast<std::size_t>(0));
    CHECK(reader_.seek(0));
    CHECK(reader_.skip(0));
    std::byte dest_[1] = {std::byte{0x5a}};
    CHECK(reader_.readBytes(std::span<std::byte>{}));
    CHECK(!reader_.readBytes(dest_));
    CHECK_EQ(static_cast<std::uint8_t>(dest_[0]), static_cast<std::uint8_t>(0x5a));
}
