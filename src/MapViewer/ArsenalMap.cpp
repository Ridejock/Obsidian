// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "ArsenalMap.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Obsidian {
namespace {

void appendU8(std::vector<std::byte>& out, std::uint8_t value)
{
    out.push_back(static_cast<std::byte>(value));
}

void appendU16(std::vector<std::byte>& out, std::uint16_t value)
{
    appendU8(out, static_cast<std::uint8_t>(value & 0xffu));
    appendU8(out, static_cast<std::uint8_t>((value >> 8) & 0xffu));
}

void appendI16(std::vector<std::byte>& out, std::int16_t value)
{
    appendU16(out, static_cast<std::uint16_t>(value));
}

void appendI32(std::vector<std::byte>& out, std::int32_t value)
{
    appendU16(out, static_cast<std::uint16_t>(static_cast<std::uint32_t>(value) & 0xffffu));
    appendU16(out, static_cast<std::uint16_t>((static_cast<std::uint32_t>(value) >> 16) & 0xffffu));
}

void appendName8(std::vector<std::byte>& out, std::string_view name)
{
    for (std::size_t i_ = 0; i_ < 8; ++i_) {
        appendU8(out, static_cast<std::uint8_t>(i_ < name.size() ? name[i_] : '\0'));
    }
}

struct Lump {
    std::string name;
    std::vector<std::byte> payload;
};

Lump marker(std::string_view name)
{
    return Lump{std::string(name), {}};
}

Lump lump(std::string_view name, std::vector<std::byte> payload)
{
    return Lump{std::string(name), std::move(payload)};
}

std::vector<std::byte> buildPwad(const std::vector<Lump>& lumps)
{
    std::vector<std::byte> data_;
    appendU8(data_, static_cast<std::uint8_t>('P'));
    appendU8(data_, static_cast<std::uint8_t>('W'));
    appendU8(data_, static_cast<std::uint8_t>('A'));
    appendU8(data_, static_cast<std::uint8_t>('D'));
    appendI32(data_, static_cast<std::int32_t>(lumps.size()));
    const std::size_t directoryPos_ = data_.size();
    appendI32(data_, 0);
    std::vector<std::int32_t> offsets_(lumps.size(), 0);
    std::vector<std::int32_t> sizes_(lumps.size(), 0);
    for (std::size_t i_ = 0; i_ < lumps.size(); ++i_) {
        sizes_[i_] = static_cast<std::int32_t>(lumps[i_].payload.size());
        if (sizes_[i_] > 0) {
            offsets_[i_] = static_cast<std::int32_t>(data_.size());
            data_.insert(data_.end(), lumps[i_].payload.begin(), lumps[i_].payload.end());
        }
    }
    const std::int32_t directoryOffset_ = static_cast<std::int32_t>(data_.size());
    data_[directoryPos_] = static_cast<std::byte>(directoryOffset_ & 0xff);
    data_[directoryPos_ + 1] = static_cast<std::byte>((directoryOffset_ >> 8) & 0xff);
    data_[directoryPos_ + 2] = static_cast<std::byte>((directoryOffset_ >> 16) & 0xff);
    data_[directoryPos_ + 3] = static_cast<std::byte>((directoryOffset_ >> 24) & 0xff);
    for (std::size_t i_ = 0; i_ < lumps.size(); ++i_) {
        appendI32(data_, offsets_[i_]);
        appendI32(data_, sizes_[i_]);
        appendName8(data_, lumps[i_].name);
    }
    return data_;
}

std::vector<std::byte> palette()
{
    std::vector<std::byte> data_;
    for (int i_ = 0; i_ < 256; ++i_) {
        appendU8(data_, static_cast<std::uint8_t>(i_));
        appendU8(data_, static_cast<std::uint8_t>(255 - i_));
        appendU8(data_, 80);
    }
    return data_;
}

std::vector<std::byte> colormap()
{
    std::vector<std::byte> data_;
    for (int t_ = 0; t_ < 34; ++t_) {
        for (int i_ = 0; i_ < 256; ++i_) {
            appendU8(data_, static_cast<std::uint8_t>(t_ >= 32 ? 255 : i_));
        }
    }
    return data_;
}

std::vector<std::byte> flat(std::uint8_t base)
{
    std::vector<std::byte> data_(64 * 64);
    for (int y_ = 0; y_ < 64; ++y_) {
        for (int x_ = 0; x_ < 64; ++x_) {
            data_[static_cast<std::size_t>(y_ * 64 + x_)] =
                static_cast<std::byte>(base + ((x_ ^ y_) & 15));
        }
    }
    return data_;
}

std::vector<std::byte> encodePatch(int width, int height, const std::vector<std::uint8_t>& pixels,
                                  bool sprite)
{
    std::vector<std::byte> data_;
    appendI16(data_, static_cast<std::int16_t>(width));
    appendI16(data_, static_cast<std::int16_t>(height));
    appendI16(data_, static_cast<std::int16_t>(sprite ? width / 2 : 0));
    appendI16(data_, static_cast<std::int16_t>(sprite ? height : 0));
    const std::size_t table_ = data_.size();
    for (int x_ = 0; x_ < width; ++x_) {
        appendI32(data_, 0);
    }
    for (int x_ = 0; x_ < width; ++x_) {
        const std::int32_t offset_ = static_cast<std::int32_t>(data_.size());
        data_[table_ + static_cast<std::size_t>(x_) * 4 + 0] =
            static_cast<std::byte>(offset_ & 0xff);
        data_[table_ + static_cast<std::size_t>(x_) * 4 + 1] =
            static_cast<std::byte>((offset_ >> 8) & 0xff);
        data_[table_ + static_cast<std::size_t>(x_) * 4 + 2] =
            static_cast<std::byte>((offset_ >> 16) & 0xff);
        data_[table_ + static_cast<std::size_t>(x_) * 4 + 3] =
            static_cast<std::byte>((offset_ >> 24) & 0xff);
        appendU8(data_, 0);
        appendU8(data_, static_cast<std::uint8_t>(height));
        appendU8(data_, 0);
        for (int y_ = 0; y_ < height; ++y_) {
            appendU8(data_, pixels[static_cast<std::size_t>(y_ * width + x_)]);
        }
        appendU8(data_, 0);
        appendU8(data_, 255);
    }
    return data_;
}

std::vector<std::byte> patch(int width, int height, std::uint8_t base, bool sprite = false)
{
    std::vector<std::uint8_t> pixels_(static_cast<std::size_t>(width * height));
    for (int y_ = 0; y_ < height; ++y_) {
        for (int x_ = 0; x_ < width; ++x_) {
            pixels_[static_cast<std::size_t>(y_ * width + x_)] =
                static_cast<std::uint8_t>(base + ((x_ + y_) & 31));
        }
    }
    return encodePatch(width, height, pixels_, sprite);
}

// Contrasting door: dark frame, red/gold vertical panels, and a mid rail.
std::vector<std::byte> doorPatch()
{
    constexpr int kWidth = 64;
    constexpr int kHeight = 128;
    std::vector<std::uint8_t> pixels_(static_cast<std::size_t>(kWidth * kHeight));
    for (int y_ = 0; y_ < kHeight; ++y_) {
        for (int x_ = 0; x_ < kWidth; ++x_) {
            const bool frame_ = x_ < 4 || x_ >= 60 || y_ < 4 || y_ >= 124;
            const bool rail_ = y_ >= 60 && y_ < 68;
            const bool stripe_ = ((x_ / 8) % 2) == 0;
            std::uint8_t color_ = stripe_ ? 220 : 196;
            if (rail_) {
                color_ = 248;
            }
            if (frame_) {
                color_ = 12;
            }
            pixels_[static_cast<std::size_t>(y_ * kWidth + x_)] = color_;
        }
    }
    return encodePatch(kWidth, kHeight, pixels_, false);
}

// West-wall switch: green wall field with a bright plate and a dark lever.
std::vector<std::byte> switchPatch()
{
    constexpr int kWidth = 64;
    constexpr int kHeight = 128;
    std::vector<std::uint8_t> pixels_(static_cast<std::size_t>(kWidth * kHeight));
    for (int y_ = 0; y_ < kHeight; ++y_) {
        for (int x_ = 0; x_ < kWidth; ++x_) {
            std::uint8_t color_ = static_cast<std::uint8_t>(40 + ((x_ + y_) & 31));
            const bool plate_ = x_ >= 16 && x_ < 48 && y_ >= 40 && y_ < 88;
            const bool plateFrame_ = plate_ && (x_ < 20 || x_ >= 44 || y_ < 44 || y_ >= 84);
            const bool lever_ = x_ >= 28 && x_ < 36 && y_ >= 52 && y_ < 76;
            if (plate_) {
                color_ = 250;
            }
            if (plateFrame_) {
                color_ = 8;
            }
            if (lever_) {
                color_ = 255;
            }
            pixels_[static_cast<std::size_t>(y_ * kWidth + x_)] = color_;
        }
    }
    return encodePatch(kWidth, kHeight, pixels_, false);
}

std::vector<std::byte> pnames()
{
    std::vector<std::byte> data_;
    appendI32(data_, 3);
    appendName8(data_, "WALLPAT");
    appendName8(data_, "DOORPAT");
    appendName8(data_, "SWCHPAT");
    return data_;
}

std::vector<std::byte> textures()
{
    std::vector<std::byte> data_;
    appendI32(data_, 6);
    const std::size_t table_ = data_.size();
    for (int i_ = 0; i_ < 6; ++i_) {
        appendI32(data_, 0);
    }
    const char* names_[] = {"WALLA", "UPPER1", "LOWER1", "SKY1", "DOORA", "SW1A"};
    const std::uint16_t patches_[] = {0, 0, 0, 0, 1, 2};
    for (int i_ = 0; i_ < 6; ++i_) {
        const std::int32_t offset_ = static_cast<std::int32_t>(data_.size());
        data_[table_ + static_cast<std::size_t>(i_) * 4 + 0] =
            static_cast<std::byte>(offset_ & 0xff);
        data_[table_ + static_cast<std::size_t>(i_) * 4 + 1] =
            static_cast<std::byte>((offset_ >> 8) & 0xff);
        data_[table_ + static_cast<std::size_t>(i_) * 4 + 2] =
            static_cast<std::byte>((offset_ >> 16) & 0xff);
        data_[table_ + static_cast<std::size_t>(i_) * 4 + 3] =
            static_cast<std::byte>((offset_ >> 24) & 0xff);
        appendName8(data_, names_[i_]);
        appendI32(data_, 0);
        appendI16(data_, 64);
        appendI16(data_, 128);
        appendI32(data_, 0);
        appendU16(data_, 1);
        appendI16(data_, 0);
        appendI16(data_, 0);
        appendU16(data_, patches_[i_]);
        appendU16(data_, 0);
        appendU16(data_, 0);
    }
    return data_;
}

} // namespace

std::vector<std::byte> buildArsenalWad()
{
    std::vector<Lump> lumps_;
    lumps_.push_back(lump("PLAYPAL", palette()));
    lumps_.push_back(lump("COLORMAP", colormap()));
    lumps_.push_back(lump("PNAMES", pnames()));
    lumps_.push_back(marker("P_START"));
    lumps_.push_back(lump("WALLPAT", patch(64, 128, 40)));
    lumps_.push_back(lump("DOORPAT", doorPatch()));
    lumps_.push_back(lump("SWCHPAT", switchPatch()));
    lumps_.push_back(marker("P_END"));
    lumps_.push_back(lump("TEXTURE1", textures()));
    lumps_.push_back(marker("F_START"));
    lumps_.push_back(lump("FLOOR0_1", flat(24)));
    lumps_.push_back(lump("CEIL1_1", flat(96)));
    lumps_.push_back(marker("F_END"));
    lumps_.push_back(marker("S_START"));
    lumps_.push_back(lump("GRDA0", patch(24, 56, 160, true)));
    lumps_.push_back(lump("PILRA0", patch(28, 96, 90, true)));
    lumps_.push_back(lump("IMPKA0", patch(12, 12, 210, true)));
    lumps_.push_back(lump("IMPKB0", patch(12, 12, 230, true)));
    lumps_.push_back(lump("HLTHA0", patch(16, 20, 48, true)));
    lumps_.push_back(lump("AMMOA0", patch(16, 16, 90, true)));
    lumps_.push_back(lump("LAUNA0", patch(20, 18, 30, true)));
    lumps_.push_back(lump("PROJA0", patch(10, 10, 200, true)));
    lumps_.push_back(marker("S_END"));

    // ARSENAL: same original rooms as the AI arena, reused as a playtest
    // space for pickups, a moving door, projectile guards and wall shots.
    lumps_.push_back(marker("ARSENAL"));
    std::vector<std::byte> things_;
    appendI16(things_, 64);
    appendI16(things_, 128);
    appendI16(things_, 0);
    appendI16(things_, 1);
    appendI16(things_, 7);
    lumps_.push_back(lump("THINGS", std::move(things_)));

    auto addLine_ = [](std::vector<std::byte>& out, std::uint16_t start, std::uint16_t end,
                       std::uint16_t flags, std::uint16_t special, std::uint16_t tag,
                       std::uint16_t front, std::uint16_t back) {
        appendU16(out, start);
        appendU16(out, end);
        appendU16(out, flags);
        appendU16(out, special);
        appendU16(out, tag);
        appendU16(out, front);
        appendU16(out, back);
    };
    std::vector<std::byte> lines_;
    addLine_(lines_, 1, 0, 1, 0, 0, 0, 0xffffu);
    addLine_(lines_, 2, 1, 1, 0, 0, 1, 0xffffu); // east wall south of the door
    addLine_(lines_, 3, 2, 4, 1, 0, 2, 3); // DR door, tag 0 uses back sector
    addLine_(lines_, 4, 3, 1, 0, 0, 4, 0xffffu); // east wall north of the door
    addLine_(lines_, 5, 4, 4, 0, 0, 5, 6); // portal to the raised ledge
    addLine_(lines_, 0, 5, 1, 63, 1, 7, 0xffffu); // SR tagged door
    addLine_(lines_, 6, 2, 1, 0, 0, 8, 0xffffu); // south jamb
    addLine_(lines_, 7, 6, 4, 88, 2, 9, 10); // WR lift on the east door face
    addLine_(lines_, 3, 7, 1, 0, 0, 11, 0xffffu); // north jamb
    addLine_(lines_, 9, 8, 1, 0, 0, 12, 0xffffu);
    addLine_(lines_, 10, 9, 1, 0, 0, 13, 0xffffu);
    addLine_(lines_, 11, 10, 1, 0, 0, 14, 0xffffu);
    addLine_(lines_, 8, 6, 1, 0, 0, 15, 0xffffu); // east room west wall, south of door
    addLine_(lines_, 7, 11, 1, 0, 0, 16, 0xffffu); // east room west wall, north of door
    addLine_(lines_, 13, 4, 1, 0, 0, 17, 0xffffu);
    addLine_(lines_, 12, 13, 1, 0, 0, 18, 0xffffu);
    addLine_(lines_, 5, 12, 1, 0, 0, 19, 0xffffu);
    lumps_.push_back(lump("LINEDEFS", std::move(lines_)));

    auto addSide_ = [](std::vector<std::byte>& out, std::uint16_t sector, std::string_view upper,
                       std::string_view lower, std::string_view middle) {
        appendI16(out, 0);
        appendI16(out, 0);
        appendName8(out, upper);
        appendName8(out, lower);
        appendName8(out, middle);
        appendU16(out, sector);
    };
    std::vector<std::byte> sides_;
    addSide_(sides_, 0, "-", "-", "WALLA");
    addSide_(sides_, 0, "-", "-", "WALLA");
    addSide_(sides_, 0, "DOORA", "LOWER1", "-");
    addSide_(sides_, 1, "DOORA", "LOWER1", "-");
    addSide_(sides_, 0, "-", "-", "WALLA");
    addSide_(sides_, 0, "UPPER1", "LOWER1", "-");
    addSide_(sides_, 3, "UPPER1", "LOWER1", "-");
    addSide_(sides_, 0, "-", "-", "SW1A");
    addSide_(sides_, 1, "-", "-", "WALLA");
    addSide_(sides_, 2, "DOORA", "LOWER1", "-");
    addSide_(sides_, 1, "DOORA", "LOWER1", "-");
    addSide_(sides_, 1, "-", "-", "WALLA");
    addSide_(sides_, 2, "-", "-", "WALLA");
    addSide_(sides_, 2, "-", "-", "WALLA");
    addSide_(sides_, 2, "-", "-", "WALLA");
    addSide_(sides_, 2, "-", "-", "WALLA");
    addSide_(sides_, 2, "-", "-", "WALLA");
    addSide_(sides_, 3, "-", "-", "WALLA");
    addSide_(sides_, 3, "-", "-", "WALLA");
    addSide_(sides_, 3, "-", "-", "WALLA");
    lumps_.push_back(lump("SIDEDEFS", std::move(sides_)));

    std::vector<std::byte> verts_;
    const std::int16_t xy_[][2] = {{0, 0},     {256, 0},   {256, 96},  {256, 160}, {256, 256},
                                   {0, 256},   {288, 96},  {288, 160}, {288, 0},   {544, 0},
                                   {544, 256}, {288, 256}, {0, 384},   {256, 384}};
    for (const auto& v_ : xy_) {
        appendI16(verts_, v_[0]);
        appendI16(verts_, v_[1]);
    }
    lumps_.push_back(lump("VERTEXES", std::move(verts_)));

    auto addSeg_ = [](std::vector<std::byte>& out, std::uint16_t start, std::uint16_t end,
                      std::int16_t angle, std::uint16_t linedef, std::uint16_t direction) {
        appendU16(out, start);
        appendU16(out, end);
        appendI16(out, angle);
        appendU16(out, linedef);
        appendU16(out, direction);
        appendI16(out, 0);
    };
    constexpr std::int16_t kEast = 0;
    constexpr std::int16_t kNorth = 16384;
    constexpr std::int16_t kWest = static_cast<std::int16_t>(-32768);
    constexpr std::int16_t kSouth = static_cast<std::int16_t>(-16384);
    std::vector<std::byte> segs_;
    // Subsector 0: start room.
    addSeg_(segs_, 1, 0, kWest, 0, 0);
    addSeg_(segs_, 2, 1, kSouth, 1, 0);
    addSeg_(segs_, 3, 2, kSouth, 2, 0);
    addSeg_(segs_, 4, 3, kSouth, 3, 0);
    addSeg_(segs_, 5, 4, kEast, 4, 0);
    addSeg_(segs_, 0, 5, kNorth, 5, 0);
    // Subsector 1: door.
    addSeg_(segs_, 6, 2, kWest, 6, 0);
    addSeg_(segs_, 7, 6, kSouth, 7, 1);
    addSeg_(segs_, 3, 7, kEast, 8, 0);
    addSeg_(segs_, 2, 3, kNorth, 2, 1);
    // Subsector 2: east room.
    addSeg_(segs_, 9, 8, kWest, 9, 0);
    addSeg_(segs_, 10, 9, kSouth, 10, 0);
    addSeg_(segs_, 11, 10, kEast, 11, 0);
    addSeg_(segs_, 7, 11, kNorth, 13, 0);
    addSeg_(segs_, 6, 7, kNorth, 7, 0);
    addSeg_(segs_, 8, 6, kNorth, 12, 0);
    // Subsector 3: north ledge. Segs run with the interior on the right so
    // the textured renderer keeps them when the camera is inside the ledge.
    addSeg_(segs_, 4, 5, kWest, 4, 1);
    addSeg_(segs_, 13, 4, kSouth, 14, 0);
    addSeg_(segs_, 12, 13, kEast, 15, 0);
    addSeg_(segs_, 5, 12, kNorth, 16, 0);
    lumps_.push_back(lump("SEGS", std::move(segs_)));

    std::vector<std::byte> subs_;
    appendU16(subs_, 6);
    appendU16(subs_, 0);
    appendU16(subs_, 4);
    appendU16(subs_, 6);
    appendU16(subs_, 6);
    appendU16(subs_, 10);
    appendU16(subs_, 4);
    appendU16(subs_, 16);
    lumps_.push_back(lump("SSECTORS", std::move(subs_)));

    auto addNode_ = [](std::vector<std::byte>& out, std::int16_t x, std::int16_t y, std::int16_t dx,
                       std::int16_t dy, std::int16_t rTop, std::int16_t rBot, std::int16_t rLeft,
                       std::int16_t rRight, std::int16_t lTop, std::int16_t lBot, std::int16_t lLeft,
                       std::int16_t lRight, std::uint16_t right, std::uint16_t left) {
        appendI16(out, x);
        appendI16(out, y);
        appendI16(out, dx);
        appendI16(out, dy);
        appendI16(out, rTop);
        appendI16(out, rBot);
        appendI16(out, rLeft);
        appendI16(out, rRight);
        appendI16(out, lTop);
        appendI16(out, lBot);
        appendI16(out, lLeft);
        appendI16(out, lRight);
        appendU16(out, right);
        appendU16(out, left);
    };
    std::vector<std::byte> nodes_;
    // Partition x=256, dy>0: x<=256 takes the left child (start room).
    addNode_(nodes_, 256, 0, 0, 256, 160, 96, 256, 288, 256, 0, 0, 256,
             static_cast<std::uint16_t>(0x8000u | 1), static_cast<std::uint16_t>(0x8000u | 0));
    // Partition x=288, dy>0: x>288 takes the right child (east room).
    addNode_(nodes_, 288, 0, 0, 256, 256, 0, 288, 544, 256, 0, 0, 288,
             static_cast<std::uint16_t>(0x8000u | 2), 0);
    // Root partition y=256, dx>0. Points with y>256 take the left child (ledge).
    addNode_(nodes_, 0, 256, 256, 0, 256, 0, 0, 544, 384, 256, 0, 256, 1,
             static_cast<std::uint16_t>(0x8000u | 3));
    lumps_.push_back(lump("NODES", std::move(nodes_)));

    std::vector<std::byte> sectors_;
    auto addSector_ = [&](std::int16_t floor, std::int16_t ceil, std::uint16_t tag) {
        appendI16(sectors_, floor);
        appendI16(sectors_, ceil);
        appendName8(sectors_, "FLOOR0_1");
        appendName8(sectors_, "CEIL1_1");
        appendI16(sectors_, 176);
        appendU16(sectors_, 0);
        appendU16(sectors_, tag);
    };
    addSector_(0, 128, 0);
    addSector_(0, 0, 1);
    addSector_(24, 192, 2);
    addSector_(32, 160, 0);
    lumps_.push_back(lump("SECTORS", std::move(sectors_)));
    lumps_.push_back(lump("REJECT", {}));
    lumps_.push_back(lump("BLOCKMAP", {}));
    return buildPwad(lumps_);
}

} // namespace Obsidian
