// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Scenes.h"

#include "WadBuild.h"

#include <cmath>
#include <numbers>

namespace BenchScenes {
namespace {

using BenchWad::Linedef;
using BenchWad::Node;
using BenchWad::Sector;
using BenchWad::Seg;
using BenchWad::Sidedef;
using BenchWad::Subsector;
using BenchWad::Thing;
using BenchWad::Vertex;

Linedef line(std::uint16_t start, std::uint16_t end, std::uint16_t front,
             std::uint16_t back = 0xffffu, std::uint16_t flags = 0)
{
    Linedef spec_;
    spec_.start = start;
    spec_.end = end;
    spec_.front = front;
    spec_.back = back;
    spec_.flags = flags;
    return spec_;
}

Sidedef wall(std::uint16_t sector, std::string middle)
{
    Sidedef side_;
    side_.middle = std::move(middle);
    side_.upper = "-";
    side_.lower = "-";
    side_.sector = sector;
    return side_;
}

Sidedef portal(std::uint16_t sector, std::string middle = "-")
{
    Sidedef side_;
    side_.middle = std::move(middle);
    side_.upper = "UPPER1";
    side_.lower = "LOWER1";
    side_.sector = sector;
    return side_;
}

Vertex v(int x, int y)
{
    return Vertex{static_cast<std::int16_t>(x), static_cast<std::int16_t>(y)};
}

View::Camera look(double x, double y, double z, double yaw)
{
    View::Camera camera_;
    camera_.x = x;
    camera_.y = y;
    camera_.z = z;
    camera_.yaw = yaw;
    camera_.horizontalFov = 90.0;
    camera_.nearPlane = 1.0;
    return camera_;
}

Render::SpriteDef benchSprite()
{
    Render::SpriteDef def_;
    def_.name = "BENCH";
    def_.worldWidth = 16.0;
    def_.worldHeight = 32.0;
    Render::SpriteFrameDef frame_;
    frame_.patch = "BENCHA1";
    frame_.frame = 0;
    frame_.rotation = 0;
    def_.frames.push_back(frame_);
    return def_;
}

std::vector<std::byte> squareRoom(int size, std::string middle, std::int16_t floor, std::int16_t ceiling,
                                  std::string floorTex, std::string ceilTex)
{
    std::vector<BenchWad::Lump> lumps_;
    BenchWad::appendGraphics(lumps_);
    const int mid_ = size / 2;
    Sector sector_;
    sector_.floor = floor;
    sector_.ceiling = ceiling;
    sector_.floorTex = std::move(floorTex);
    sector_.ceilTex = std::move(ceilTex);
    sector_.light = 176;
    BenchWad::appendMap(
        lumps_, "MAP01", {Thing{static_cast<std::int16_t>(mid_), static_cast<std::int16_t>(mid_), 0, 1, 7}},
        {line(0, 1, 0), line(1, 2, 1), line(2, 3, 2), line(3, 0, 3)},
        {wall(0, middle), wall(0, "WALLB"), wall(0, "WALLC"), wall(0, "WALLD")},
        {v(0, 0), v(0, size), v(size, size), v(size, 0)},
        {Seg{0, 1, 16384, 0, 0, 0}, Seg{1, 2, 0, 1, 0, 0}, Seg{2, 3, static_cast<std::int16_t>(-16384), 2, 0, 0},
         Seg{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0}},
        {Subsector{4, 0}}, {}, {sector_});
    return BenchWad::buildPwad(lumps_);
}

std::vector<std::byte> portalRooms()
{
    std::vector<BenchWad::Lump> lumps_;
    BenchWad::appendGraphics(lumps_);
    Sector west_;
    west_.floor = 0;
    west_.ceiling = 128;
    west_.light = 176;
    Sector mid_ = west_;
    mid_.floor = 16;
    mid_.ceiling = 96;
    mid_.light = 144;
    Sector east_ = west_;
    east_.floor = 32;
    east_.ceiling = 80;
    east_.light = 112;
    Node root_;
    root_.x = 168;
    root_.dx = 0;
    root_.dy = 128;
    root_.rightTop = 128;
    root_.rightLeft = 168;
    root_.rightRight = 256;
    root_.leftTop = 128;
    root_.leftRight = 168;
    root_.rightChild = static_cast<std::uint16_t>(BenchWad::kLeaf | 2);
    root_.leftChild = 0;
    Node inner_;
    inner_.x = 84;
    inner_.dx = 0;
    inner_.dy = 128;
    inner_.rightTop = 128;
    inner_.rightLeft = 84;
    inner_.rightRight = 168;
    inner_.leftTop = 128;
    inner_.leftRight = 84;
    inner_.rightChild = static_cast<std::uint16_t>(BenchWad::kLeaf | 1);
    inner_.leftChild = static_cast<std::uint16_t>(BenchWad::kLeaf | 0);
    BenchWad::appendMap(
        lumps_, "MAP01", {Thing{32, 64, 0, 1, 7}},
        {line(0, 1, 0), line(1, 2, 1), line(2, 3, 2, 4, 4), line(3, 0, 3), line(2, 4, 5),
         line(4, 5, 6, 8, 4), line(5, 3, 7), line(4, 6, 9), line(6, 7, 10), line(7, 5, 11)},
        {wall(0, "WALLA"), wall(0, "WALLA"), portal(0), wall(0, "WALLA"), portal(1), wall(1, "WALLB"),
         portal(1), wall(1, "WALLB"), portal(2), wall(2, "WALLC"), wall(2, "WALLC"), wall(2, "WALLC")},
        {v(0, 0), v(0, 128), v(84, 128), v(84, 0), v(168, 128), v(168, 0), v(256, 128), v(256, 0)},
        {Seg{0, 1, 16384, 0, 0, 0}, Seg{1, 2, 0, 1, 0, 0},
         Seg{2, 3, static_cast<std::int16_t>(-16384), 2, 0, 0},
         Seg{3, 0, static_cast<std::int16_t>(-32768), 3, 0, 0}, Seg{3, 2, 16384, 2, 1, 0},
         Seg{2, 4, 0, 4, 0, 0}, Seg{4, 5, static_cast<std::int16_t>(-16384), 5, 0, 0},
         Seg{5, 3, static_cast<std::int16_t>(-32768), 6, 0, 0}, Seg{5, 4, 16384, 5, 1, 0},
         Seg{4, 6, 0, 7, 0, 0}, Seg{6, 7, static_cast<std::int16_t>(-16384), 8, 0, 0},
         Seg{7, 5, static_cast<std::int16_t>(-32768), 9, 0, 0}},
        {Subsector{4, 0}, Subsector{4, 4}, Subsector{4, 8}}, {inner_, root_}, {west_, mid_, east_});
    return BenchWad::buildPwad(lumps_);
}

std::vector<std::byte> gratedCorridor()
{
    std::vector<BenchWad::Lump> lumps_;
    BenchWad::appendGraphics(lumps_);
    std::vector<Sidedef> sides_;
    std::vector<Linedef> lines_;
    std::vector<Seg> segs_;
    std::vector<Subsector> subs_;
    std::vector<Sector> sectors_;
    std::vector<Vertex> verts_ = {v(0, 0), v(0, 128)};
    std::uint16_t portalLine_ = 0;
    for (int room_ = 0; room_ < 4; ++room_) {
        const int x1_ = (room_ + 1) * 64;
        verts_.push_back(v(x1_, 128));
        verts_.push_back(v(x1_, 0));
        Sector sector_;
        sector_.floor = 0;
        sector_.ceiling = 128;
        sector_.light = static_cast<std::int16_t>(176 - room_ * 16);
        sectors_.push_back(sector_);
        const std::uint16_t west0_ = static_cast<std::uint16_t>(room_ == 0 ? 0 : room_ * 2 + 1);
        const std::uint16_t west1_ = static_cast<std::uint16_t>(room_ == 0 ? 1 : room_ * 2);
        const std::uint16_t east1_ = static_cast<std::uint16_t>(room_ * 2 + 2);
        const std::uint16_t east0_ = static_cast<std::uint16_t>(room_ * 2 + 3);
        const std::uint16_t firstSeg_ = static_cast<std::uint16_t>(segs_.size());
        if (room_ == 0) {
            sides_.push_back(wall(0, "WALLA"));
            lines_.push_back(line(west0_, west1_, static_cast<std::uint16_t>(sides_.size() - 1)));
            segs_.push_back(Seg{west0_, west1_, 16384, static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        } else {
            sides_.push_back(portal(static_cast<std::uint16_t>(room_), "GRATE"));
            segs_.push_back(Seg{west0_, west1_, 16384, portalLine_, 1, 0});
        }
        sides_.push_back(wall(static_cast<std::uint16_t>(room_), "WALLB"));
        lines_.push_back(line(west1_, east1_, static_cast<std::uint16_t>(sides_.size() - 1)));
        segs_.push_back(Seg{west1_, east1_, 0, static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        if (room_ < 3) {
            sides_.push_back(portal(static_cast<std::uint16_t>(room_), "GRATE"));
            const std::uint16_t frontSide_ = static_cast<std::uint16_t>(sides_.size() - 1);
            sides_.push_back(portal(static_cast<std::uint16_t>(room_ + 1), "GRATE"));
            const std::uint16_t backSide_ = static_cast<std::uint16_t>(sides_.size() - 1);
            lines_.push_back(line(east1_, east0_, frontSide_, backSide_, 4));
            portalLine_ = static_cast<std::uint16_t>(lines_.size() - 1);
            segs_.push_back(
                Seg{east1_, east0_, static_cast<std::int16_t>(-16384), portalLine_, 0, 0});
        } else {
            sides_.push_back(wall(static_cast<std::uint16_t>(room_), "WALLC"));
            lines_.push_back(line(east1_, east0_, static_cast<std::uint16_t>(sides_.size() - 1)));
            segs_.push_back(Seg{east1_, east0_, static_cast<std::int16_t>(-16384),
                                static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        }
        sides_.push_back(wall(static_cast<std::uint16_t>(room_), "WALLD"));
        lines_.push_back(line(east0_, west0_, static_cast<std::uint16_t>(sides_.size() - 1)));
        segs_.push_back(Seg{east0_, west0_, static_cast<std::int16_t>(-32768),
                            static_cast<std::uint16_t>(lines_.size() - 1), 0, 0});
        subs_.push_back(Subsector{4, firstSeg_});
    }
    std::vector<Node> nodes_;
    for (int split_ = 0; split_ < 3; ++split_) {
        const int x_ = (split_ + 1) * 64;
        Node node_;
        node_.x = static_cast<std::int16_t>(x_);
        node_.dy = 128;
        node_.rightTop = 128;
        node_.rightLeft = static_cast<std::int16_t>(x_);
        node_.rightRight = 256;
        node_.leftTop = 128;
        node_.leftRight = static_cast<std::int16_t>(x_);
        node_.rightChild = static_cast<std::uint16_t>(BenchWad::kLeaf | (split_ + 1));
        node_.leftChild = split_ == 0 ? static_cast<std::uint16_t>(BenchWad::kLeaf | 0)
                                      : static_cast<std::uint16_t>(split_ - 1);
        nodes_.push_back(node_);
    }
    BenchWad::appendMap(lumps_, "MAP01", {Thing{16, 64, 0, 1, 7}}, lines_, sides_, verts_, segs_,
                        subs_, nodes_, sectors_);
    return BenchWad::buildPwad(lumps_);
}

} // namespace

std::vector<std::string> sceneNames()
{
    return {"room", "portals", "planes", "sprites", "masked", "clip"};
}

bool loadScene(std::string_view name, SceneSpec& scene, std::string& error)
{
    scene = SceneSpec{};
    scene.mapName = "MAP01";
    if (name == "room") {
        scene.name = "room";
        scene.description = "simple enclosed room";
        scene.wad = squareRoom(256, "WALLA", 0, 128, "FLOOR0_1", "CEIL1_1");
        scene.origin = look(128.0, 128.0, 41.0, 0.0);
        scene.yawStep = 11.25;
        return true;
    }
    if (name == "portals") {
        scene.name = "portals";
        scene.description = "complex portal geometry";
        scene.wad = portalRooms();
        scene.origin = look(40.0, 64.0, 41.0, 0.0);
        scene.yawStep = 3.0;
        scene.moveX = 4.0;
        return true;
    }
    if (name == "planes") {
        scene.name = "planes";
        scene.description = "large textured floors and ceilings";
        scene.wad = squareRoom(512, "NPOT", 0, 192, "FLOOR1", "CEIL2");
        scene.origin = look(256.0, 256.0, 24.0, 20.0);
        scene.yawStep = 7.5;
        scene.moveY = 2.0;
        return true;
    }
    if (name == "sprites") {
        scene.name = "sprites";
        scene.description = "dense overlapping sprites";
        scene.wad = squareRoom(256, "WALLA", 0, 128, "FLOOR0_1", "CEIL1_1");
        scene.spriteDefs.push_back(benchSprite());
        for (int i_ = 0; i_ < 48; ++i_) {
            Render::SpriteInstance sprite_;
            sprite_.x = 48.0 + static_cast<double>((i_ % 8) * 20);
            sprite_.y = 48.0 + static_cast<double>((i_ / 8) * 20);
            sprite_.z = 0.0;
            sprite_.def = 0;
            scene.sprites.push_back(sprite_);
        }
        scene.origin = look(32.0, 128.0, 41.0, 0.0);
        scene.yawStep = 2.5;
        scene.moveX = 1.5;
        return true;
    }
    if (name == "masked") {
        scene.name = "masked";
        scene.description = "masked walls and fences";
        scene.wad = gratedCorridor();
        scene.spriteDefs.push_back(benchSprite());
        for (int i_ = 0; i_ < 12; ++i_) {
            Render::SpriteInstance sprite_;
            sprite_.x = 40.0 + static_cast<double>(i_ * 16);
            sprite_.y = 48.0 + static_cast<double>((i_ % 3) * 16);
            sprite_.z = 0.0;
            sprite_.def = 0;
            scene.sprites.push_back(sprite_);
        }
        scene.origin = look(24.0, 64.0, 41.0, 0.0);
        scene.yawStep = 1.5;
        scene.moveX = 3.0;
        return true;
    }
    if (name == "clip") {
        scene.name = "clip";
        scene.description = "extreme clipping and projection";
        scene.wad = squareRoom(128, "NPOT", -8, 72, "FLOOR0_1", "CEIL1_1");
        scene.origin = look(2.5, 2.5, 20.0, 45.0);
        scene.yawStep = 15.0;
        scene.moveX = 0.15;
        scene.moveY = 0.12;
        return true;
    }
    error = std::string("unknown scene: ") + std::string(name);
    return false;
}

View::Camera cameraAt(const SceneSpec& scene, int frame, int frames)
{
    (void)frames;
    View::Camera camera_ = scene.origin;
    camera_.x += scene.moveX * static_cast<double>(frame);
    camera_.y += scene.moveY * static_cast<double>(frame);
    camera_.yaw = View::normalizeYaw(scene.origin.yaw + scene.yawStep * static_cast<double>(frame));
    return camera_;
}

} // namespace BenchScenes
