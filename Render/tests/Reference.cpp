// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Reference.h"

#include <Render/Scene.h>

#include <Graphics/Patch.h>
#include <Graphics/Texture.h>
#include <Map/Types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>
#include <string_view>

namespace RenderTest {
namespace {

constexpr double kEps = 1.0e-8;
constexpr double kEdgeTol = 0.005;
constexpr double kTexelTol = 0.005;
constexpr std::uint16_t kUpperUnpegged = 0x0008u;
constexpr std::uint16_t kLowerUnpegged = 0x0010u;

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

[[nodiscard]] bool namesEqual(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i_ = 0; i_ < a.size(); ++i_) {
        char ca_ = a[i_];
        char cb_ = b[i_];
        if (ca_ >= 'A' && ca_ <= 'Z') {
            ca_ = static_cast<char>(ca_ + 32);
        }
        if (cb_ >= 'A' && cb_ <= 'Z') {
            cb_ = static_cast<char>(cb_ + 32);
        }
        if (ca_ != cb_) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] int wrapTexel(double value, int size)
{
    if (size <= 0) {
        return 0;
    }
    double wrapped_ = std::fmod(value, static_cast<double>(size));
    if (wrapped_ < 0.0) {
        wrapped_ += static_cast<double>(size);
    }
    int index_ = static_cast<int>(std::floor(wrapped_));
    if (index_ < 0) {
        index_ = 0;
    }
    if (index_ >= size) {
        index_ = size - 1;
    }
    return index_;
}

[[nodiscard]] bool nearTexelBoundary(double value)
{
    const double frac_ = value - std::floor(value);
    return frac_ < kTexelTol || frac_ > 1.0 - kTexelTol;
}

struct Hit {
    double t = 0.0;
    int linedef = -1;
    double u = 0.0;
    bool fromFront = true;
};

[[nodiscard]] bool sectorContains(const Map::Level& level, int sector, double x, double y)
{
    bool saw_ = false;
    for (const Map::Linedef& line_ : level.linedefs()) {
        int side_ = -1;
        if (line_.frontSidedef != Map::kNoSidedef && line_.frontSidedef < level.sidedefs().size() &&
            level.sidedefs()[line_.frontSidedef].sector == static_cast<std::uint16_t>(sector)) {
            side_ = 0;
        } else if (line_.backSidedef != Map::kNoSidedef &&
                   line_.backSidedef < level.sidedefs().size() &&
                   level.sidedefs()[line_.backSidedef].sector ==
                       static_cast<std::uint16_t>(sector)) {
            side_ = 1;
        }
        if (side_ < 0) {
            continue;
        }
        saw_ = true;
        const Map::Vertex& a_ = level.vertices()[line_.startVertex];
        const Map::Vertex& b_ = level.vertices()[line_.endVertex];
        const double ax_ = side_ == 0 ? a_.x : b_.x;
        const double ay_ = side_ == 0 ? a_.y : b_.y;
        const double bx_ = side_ == 0 ? b_.x : a_.x;
        const double by_ = side_ == 0 ? b_.y : a_.y;
        const double cross_ = (bx_ - ax_) * (y - ay_) - (by_ - ay_) * (x - ax_);
        if (cross_ > 1.0e-6) {
            return false;
        }
    }
    return saw_;
}

[[nodiscard]] int findSector(const Map::Level& level, double x, double y)
{
    for (std::size_t i_ = 0; i_ < level.sectors().size(); ++i_) {
        if (sectorContains(level, static_cast<int>(i_), x, y)) {
            return static_cast<int>(i_);
        }
    }
    return -1;
}

void collectHits(const Map::Level& level, double ox, double oy, double dx, double dy,
                 std::vector<Hit>& hits)
{
    hits.clear();
    for (std::size_t i_ = 0; i_ < level.linedefs().size(); ++i_) {
        const Map::Linedef& line_ = level.linedefs()[i_];
        if (line_.startVertex >= level.vertices().size() ||
            line_.endVertex >= level.vertices().size()) {
            continue;
        }
        const Map::Vertex& a_ = level.vertices()[line_.startVertex];
        const Map::Vertex& b_ = level.vertices()[line_.endVertex];
        const double sx_ = static_cast<double>(b_.x - a_.x);
        const double sy_ = static_cast<double>(b_.y - a_.y);
        const double denom_ = dx * sy_ - dy * sx_;
        if (std::abs(denom_) < kEps) {
            continue;
        }
        const double qx_ = static_cast<double>(a_.x) - ox;
        const double qy_ = static_cast<double>(a_.y) - oy;
        const double t_ = (qx_ * sy_ - qy_ * sx_) / denom_;
        const double u_ = (qx_ * dy - qy_ * dx) / denom_;
        if (t_ <= 1.0e-6 || u_ < -1.0e-8 || u_ > 1.0 + 1.0e-8) {
            continue;
        }
        Hit hit_;
        hit_.t = t_;
        hit_.linedef = static_cast<int>(i_);
        hit_.u = std::clamp(u_, 0.0, 1.0);
        const double cross_ =
            sx_ * (oy - static_cast<double>(a_.y)) - sy_ * (ox - static_cast<double>(a_.x));
        hit_.fromFront = cross_ < 0.0;
        hits.push_back(hit_);
    }
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.t < b.t; });
}

[[nodiscard]] const Graphics::WallTexture* findTex(const Graphics::Catalog& catalog,
                                                   std::string_view name)
{
    if (name.empty() || name == "-") {
        return nullptr;
    }
    return catalog.findTexture(name);
}

void skySize(const Graphics::Catalog& catalog, int& width, int& height)
{
    static constexpr std::string_view kSkyNames[] = {"SKY1", "SKY2", "SKY3", "SKY4"};
    for (std::string_view name_ : kSkyNames) {
        if (const Graphics::WallTexture* sky_ = catalog.findTexture(name_)) {
            width = sky_->width();
            height = sky_->height();
            if (width > 0 && height > 0) {
                return;
            }
        }
    }
    width = 256;
    height = 128;
}

[[nodiscard]] int lightTableFor(int light, int tables)
{
    if (tables <= 0) {
        return 0;
    }
    const int clamped_ = std::clamp(light, 0, 255);
    int table_ = ((255 - clamped_) * tables) >> 8;
    if (table_ >= tables) {
        table_ = tables - 1;
    }
    if (table_ < 0) {
        table_ = 0;
    }
    return table_;
}

[[nodiscard]] int lightTableForDistance(int light, int tables, double depth)
{
    int table_ = lightTableFor(light, tables);
    if (!std::isfinite(depth) || depth <= 0.0) {
        return table_;
    }
    const double steps_ = depth / Render::kLightDepthStep;
    if (!std::isfinite(steps_) || steps_ <= 0.0) {
        return table_;
    }
    const int room_ = (tables - 1) - table_;
    if (room_ <= 0 || steps_ >= static_cast<double>(room_)) {
        return tables - 1;
    }
    table_ += static_cast<int>(steps_);
    if (table_ < 0) {
        return 0;
    }
    if (table_ >= tables) {
        return tables - 1;
    }
    return table_;
}

[[nodiscard]] bool absentName(std::string_view name)
{
    return name.empty() || name == "-";
}

void skyTexel(const View::Camera& camera, int x, int y, int width, int height, double focal,
              int skyW, int skyH, int& texelU, int& texelV)
{
    const double offset_ = (static_cast<double>(x) + 0.5) - static_cast<double>(width) * 0.5;
    const double angle_ = camera.yaw - std::atan(offset_ / focal) * (180.0 / std::numbers::pi);
    const double u_ = angle_ * (4.0 * static_cast<double>(skyW) / 360.0);
    const double v_ =
        (static_cast<double>(y) + 0.5) * static_cast<double>(skyH) / static_cast<double>(height);
    texelU = wrapTexel(u_, skyW);
    texelV = wrapTexel(v_, skyH);
}

} // namespace

void renderReference(const Map::Level& level, const Graphics::Catalog& catalog,
                     const View::Camera& camera, int width, int height,
                     std::vector<Render::SurfaceHit>& hits,
                     std::span<const Render::SpriteInstance> sprites,
                     std::span<const Render::SpriteDef> defs,
                     std::span<const Render::SectorHeight> heights)
{
    auto floorOf_ = [&](std::size_t sector) {
        if (sector < heights.size()) {
            return heights[sector].floor;
        }
        return static_cast<double>(level.sectors()[sector].floorHeight);
    };
    auto ceilOf_ = [&](std::size_t sector) {
        if (sector < heights.size()) {
            return heights[sector].ceiling;
        }
        return static_cast<double>(level.sectors()[sector].ceilingHeight);
    };
    hits.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
                Render::SurfaceHit{});
    if (width <= 0 || height <= 0) {
        return;
    }
    const double yaw_ = camera.yaw * (std::numbers::pi / 180.0);
    const double cy_ = std::cos(yaw_);
    const double sy_ = std::sin(yaw_);
    const double focal_ = (static_cast<double>(width) * 0.5) /
                          std::tan((camera.horizontalFov * 0.5) * std::numbers::pi / 180.0);
    int skyW_ = 256;
    int skyH_ = 128;
    skySize(catalog, skyW_, skyH_);
    const int tables_ =
        catalog.colormaps() != nullptr
            ? static_cast<int>(std::min(catalog.colormaps()->count(),
                                        static_cast<std::size_t>(Render::kMaxLightTables)))
            : 0;

    std::vector<Hit> rayHits_;
    for (int y_ = 0; y_ < height; ++y_) {
        for (int x_ = 0; x_ < width; ++x_) {
            const double camX_ =
                (static_cast<double>(x_) + 0.5 - static_cast<double>(width) * 0.5) / focal_;
            const double camZ_ =
                (static_cast<double>(height) * 0.5 - (static_cast<double>(y_) + 0.5)) / focal_;
            const double dirX_ = cy_ + camX_ * sy_;
            const double dirY_ = sy_ - camX_ * cy_;
            const double dirZ_ = camZ_;

            collectHits(level, camera.x, camera.y, dirX_, dirY_, rayHits_);
            int sector_ = findSector(level, camera.x, camera.y);
            Render::SurfaceHit result_;
            double prevT_ = 0.0;
            bool found_ = false;
            bool nearEdge_ = false;

            auto considerPlane_ = [&](int sectorIndex, double tLimit) {
                if (sectorIndex < 0 || sectorIndex >= static_cast<int>(level.sectors().size())) {
                    return false;
                }
                const Map::Sector& planeSector_ =
                    level.sectors()[static_cast<std::size_t>(sectorIndex)];
                if (std::abs(dirZ_) < kEps) {
                    return false;
                }
                const double tFloor_ = (floorOf_(static_cast<std::size_t>(sectorIndex)) - camera.z) / dirZ_;
                const double tCeil_ = (ceilOf_(static_cast<std::size_t>(sectorIndex)) - camera.z) / dirZ_;
                double best_ = tLimit;
                Render::SurfaceKind kind_ = Render::SurfaceKind::None;
                if (tFloor_ > prevT_ + 1.0e-6 && tFloor_ < best_) {
                    best_ = tFloor_;
                    kind_ = namesEqual(planeSector_.floorTexture, "F_SKY1")
                                ? Render::SurfaceKind::Sky
                                : Render::SurfaceKind::Floor;
                }
                if (tCeil_ > prevT_ + 1.0e-6 && tCeil_ < best_) {
                    best_ = tCeil_;
                    kind_ = namesEqual(planeSector_.ceilingTexture, "F_SKY1")
                                ? Render::SurfaceKind::Sky
                                : Render::SurfaceKind::Ceiling;
                }
                if (kind_ == Render::SurfaceKind::None) {
                    return false;
                }
                result_.kind = kind_;
                result_.linedef = -1;
                result_.side = -1;
                result_.sector = sectorIndex;
                result_.light = planeSector_.lightLevel;
                result_.depth = best_;
                result_.lightTable = kind_ == Render::SurfaceKind::Sky
                                         ? 0
                                         : lightTableForDistance(result_.light, tables_, best_);
                if (kind_ == Render::SurfaceKind::Sky) {
                    skyTexel(camera, x_, y_, width, height, focal_, skyW_, skyH_, result_.texelU,
                             result_.texelV);
                    const double uSky_ =
                        (camera.yaw - std::atan(((static_cast<double>(x_) + 0.5) -
                                                 static_cast<double>(width) * 0.5) /
                                                focal_) *
                                          (180.0 / std::numbers::pi)) *
                        (4.0 * static_cast<double>(skyW_) / 360.0);
                    const double vSky_ = (static_cast<double>(y_) + 0.5) *
                                         static_cast<double>(skyH_) / static_cast<double>(height);
                    if (nearTexelBoundary(uSky_) || nearTexelBoundary(vSky_)) {
                        nearEdge_ = true;
                    }
                } else {
                    const double worldX_ = camera.x + best_ * dirX_;
                    const double worldY_ = camera.y + best_ * dirY_;
                    result_.texelU = wrapTexel(worldX_, 64);
                    result_.texelV = wrapTexel(-worldY_, 64);
                    if (nearTexelBoundary(worldX_) || nearTexelBoundary(-worldY_)) {
                        nearEdge_ = true;
                    }
                    if (std::abs((static_cast<double>(y_) + 0.5) -
                                 static_cast<double>(height) * 0.5) < 1.0) {
                        nearEdge_ = true;
                    }
                }
                found_ = true;
                return true;
            };

            for (const Hit& hit_ : rayHits_) {
                if (considerPlane_(sector_, hit_.t)) {
                    break;
                }
                const Map::Linedef& line_ =
                    level.linedefs()[static_cast<std::size_t>(hit_.linedef)];
                const double z_ = camera.z + hit_.t * dirZ_;
                const bool twoSided_ = line_.backSidedef != Map::kNoSidedef;
                const std::uint16_t sideIndex_ =
                    hit_.fromFront ? line_.frontSidedef : line_.backSidedef;
                const std::uint16_t otherIndex_ =
                    hit_.fromFront ? line_.backSidedef : line_.frontSidedef;
                if (sideIndex_ >= level.sidedefs().size()) {
                    prevT_ = hit_.t;
                    continue;
                }
                const Map::Sidedef& side_ = level.sidedefs()[sideIndex_];
                if (side_.sector >= level.sectors().size()) {
                    prevT_ = hit_.t;
                    continue;
                }
                const Map::Sector& front_ = level.sectors()[side_.sector];
                const Map::Vertex& a_ = level.vertices()[line_.startVertex];
                const Map::Vertex& b_ = level.vertices()[line_.endVertex];
                const double length_ =
                    std::hypot(static_cast<double>(b_.x - a_.x), static_cast<double>(b_.y - a_.y));
                const double along_ = hit_.fromFront ? hit_.u * length_ : (1.0 - hit_.u) * length_;
                const double texU_ = along_ + static_cast<double>(side_.xOffset);
                if (hit_.u < kEdgeTol / std::max(length_, 1.0) ||
                    hit_.u > 1.0 - kEdgeTol / std::max(length_, 1.0)) {
                    nearEdge_ = true;
                }

                auto wallHit_ = [&](Render::SurfaceKind kind, std::string_view texName, double pegZ,
                                    bool fromBottom) {
                    const Graphics::WallTexture* texture_ = findTex(catalog, texName);
                    int texW_ = 16;
                    int texH_ = 16;
                    if (texture_ != nullptr) {
                        texW_ = texture_->width();
                        texH_ = texture_->height();
                    }
                    const double v_ = fromBottom
                                          ? (pegZ + static_cast<double>(texH_) - z_) + side_.yOffset
                                          : (pegZ - z_) + side_.yOffset;
                    if (nearTexelBoundary(texU_) || nearTexelBoundary(v_)) {
                        nearEdge_ = true;
                    }
                    result_.kind = texture_ == nullptr ? Render::SurfaceKind::Fallback : kind;
                    result_.linedef = hit_.linedef;
                    result_.side = hit_.fromFront ? 0 : 1;
                    result_.sector = static_cast<int>(side_.sector);
                    result_.texelU = wrapTexel(texU_, texW_);
                    result_.texelV = wrapTexel(v_, texH_);
                    result_.light = front_.lightLevel;
                    result_.depth = hit_.t;
                    result_.lightTable = lightTableForDistance(result_.light, tables_, hit_.t);
                    found_ = true;
                };

                if (!twoSided_ || otherIndex_ >= level.sidedefs().size()) {
                    if (z_ >= floorOf_(side_.sector) - 1.0e-6 &&
                        z_ <= ceilOf_(side_.sector) + 1.0e-6) {
                        const bool lowerUnpeg_ = (line_.flags & kLowerUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Middle, side_.middleTexture,
                                 lowerUnpeg_ ? floorOf_(side_.sector) : ceilOf_(side_.sector),
                                 lowerUnpeg_);
                        break;
                    }
                    prevT_ = hit_.t;
                    continue;
                }

                const Map::Sidedef& other_ = level.sidedefs()[otherIndex_];
                if (other_.sector >= level.sectors().size()) {
                    prevT_ = hit_.t;
                    continue;
                }
                const Map::Sector& back_ = level.sectors()[other_.sector];
                const double openingBottom_ =
                    std::max(floorOf_(side_.sector), floorOf_(other_.sector));
                const double openingTop_ = std::min(ceilOf_(side_.sector), ceilOf_(other_.sector));
                const bool sky_ = namesEqual(front_.ceilingTexture, "F_SKY1") &&
                                  namesEqual(back_.ceilingTexture, "F_SKY1");

                if (z_ > openingTop_ && z_ <= ceilOf_(side_.sector) + 1.0e-6) {
                    if (sky_) {
                        result_.kind = Render::SurfaceKind::Sky;
                        result_.linedef = -1;
                        result_.side = -1;
                        result_.sector = static_cast<int>(side_.sector);
                        result_.light = front_.lightLevel;
                        result_.depth = hit_.t;
                        result_.lightTable = 0;
                        skyTexel(camera, x_, y_, width, height, focal_, skyW_, skyH_,
                                 result_.texelU, result_.texelV);
                        found_ = true;
                    } else {
                        const bool upperUnpeg_ = (line_.flags & kUpperUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Upper, side_.upperTexture,
                                 upperUnpeg_ ? ceilOf_(side_.sector) : ceilOf_(other_.sector),
                                 !upperUnpeg_);
                    }
                    break;
                }
                if (z_ < openingBottom_ && z_ >= floorOf_(side_.sector) - 1.0e-6) {
                    const bool lowerUnpeg_ = (line_.flags & kLowerUnpegged) != 0;
                    wallHit_(Render::SurfaceKind::Lower, side_.lowerTexture,
                             lowerUnpeg_ ? ceilOf_(side_.sector) : floorOf_(other_.sector), false);
                    break;
                }
                if (z_ >= openingBottom_ - 1.0e-6 && z_ <= openingTop_ + 1.0e-6 &&
                    openingTop_ > openingBottom_ && !absentName(side_.middleTexture)) {
                    const Graphics::WallTexture* texture_ = findTex(catalog, side_.middleTexture);
                    int texW_ = 16;
                    int texH_ = 16;
                    bool covered_ = true;
                    int texelU_ = wrapTexel(texU_, texW_);
                    const bool lowerUnpeg_ = (line_.flags & kLowerUnpegged) != 0;
                    const double pegZ_ = lowerUnpeg_ ? openingBottom_ : openingTop_;
                    const double v_ =
                        lowerUnpeg_ ? (pegZ_ + static_cast<double>(texH_) - z_) + side_.yOffset
                                    : (pegZ_ - z_) + side_.yOffset;
                    int texelV_ = wrapTexel(v_, texH_);
                    if (texture_ != nullptr) {
                        texW_ = texture_->width();
                        texH_ = texture_->height();
                        texelU_ = wrapTexel(texU_, texW_);
                        const double vTex_ =
                            lowerUnpeg_ ? (pegZ_ + static_cast<double>(texH_) - z_) + side_.yOffset
                                        : (pegZ_ - z_) + side_.yOffset;
                        texelV_ = wrapTexel(vTex_, texH_);
                        covered_ = texture_->covered(texelU_, texelV_);
                        if (nearTexelBoundary(texU_) || nearTexelBoundary(vTex_)) {
                            nearEdge_ = true;
                        }
                    }
                    if (covered_) {
                        result_.kind = texture_ == nullptr ? Render::SurfaceKind::Fallback
                                                           : Render::SurfaceKind::Masked;
                        result_.linedef = hit_.linedef;
                        result_.side = hit_.fromFront ? 0 : 1;
                        result_.sector = static_cast<int>(side_.sector);
                        result_.texelU = texelU_;
                        result_.texelV = texelV_;
                        result_.light = front_.lightLevel;
                        result_.depth = hit_.t;
                        result_.lightTable = lightTableForDistance(result_.light, tables_, hit_.t);
                        found_ = true;
                        break;
                    }
                }

                if (!(openingTop_ > openingBottom_) &&
                    z_ >= floorOf_(side_.sector) - 1.0e-6 &&
                    z_ <= ceilOf_(side_.sector) + 1.0e-6) {
                    if (z_ > ceilOf_(other_.sector)) {
                        const bool upperUnpeg_ = (line_.flags & kUpperUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Upper, side_.upperTexture,
                                 upperUnpeg_ ? ceilOf_(side_.sector) : ceilOf_(other_.sector),
                                 !upperUnpeg_);
                    } else {
                        const bool lowerUnpeg_ = (line_.flags & kLowerUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Lower, side_.lowerTexture,
                                 lowerUnpeg_ ? ceilOf_(side_.sector) : floorOf_(other_.sector),
                                 false);
                    }
                    break;
                }

                sector_ = static_cast<int>(other_.sector);
                prevT_ = hit_.t;
            }
            if (!found_) {
                (void)considerPlane_(sector_, std::numeric_limits<double>::infinity());
            }

            const double opaqueDepth_ = found_ && result_.depth > 0.0
                                            ? result_.depth
                                            : std::numeric_limits<double>::infinity();
            double bestSprite_ = opaqueDepth_;
            Render::SurfaceHit spriteHit_;
            bool spriteFound_ = false;
            for (std::size_t s_ = 0; s_ < sprites.size(); ++s_) {
                const Render::SpriteInstance& sprite_ = sprites[s_];
                if (sprite_.def < 0 || sprite_.def >= static_cast<int>(defs.size())) {
                    continue;
                }
                const double dx_ = sprite_.x - camera.x;
                const double dy_ = sprite_.y - camera.y;
                const double depth_ = dx_ * cy_ + dy_ * sy_;
                if (!(depth_ > 1.0e-4) || !(depth_ < bestSprite_ + 1.0e-6)) {
                    continue;
                }
                const Render::SpriteDef& def_ = defs[static_cast<std::size_t>(sprite_.def)];
                double relative_ = std::atan2(camera.y - sprite_.y, camera.x - sprite_.x) *
                                       (180.0 / std::numbers::pi) -
                                   sprite_.angle;
                if (!std::isfinite(relative_)) {
                    relative_ = 0.0;
                }
                while (relative_ < -180.0) {
                    relative_ += 360.0;
                }
                while (relative_ >= 180.0) {
                    relative_ -= 360.0;
                }
                double shifted_ = relative_ + 22.5;
                while (shifted_ < 0.0) {
                    shifted_ += 360.0;
                }
                while (shifted_ >= 360.0) {
                    shifted_ -= 360.0;
                }
                int rotation_ = 1;
                for (int step_ = 1; step_ < 8; ++step_) {
                    if (shifted_ >= 45.0 * static_cast<double>(step_)) {
                        rotation_ = step_ + 1;
                    }
                }
                const Render::SpriteFrameDef* frame_ = nullptr;
                const Render::SpriteFrameDef* any_ = nullptr;
                for (const Render::SpriteFrameDef& candidate_ : def_.frames) {
                    if (candidate_.frame != sprite_.frame) {
                        continue;
                    }
                    if (candidate_.rotation == 0) {
                        any_ = &candidate_;
                    }
                    if (candidate_.rotation == rotation_) {
                        frame_ = &candidate_;
                    }
                }
                if (frame_ == nullptr) {
                    frame_ = any_;
                }
                if (frame_ == nullptr) {
                    continue;
                }
                const Graphics::Patch* patch_ = catalog.findSprite(frame_->patch);
                if (patch_ == nullptr) {
                    patch_ = catalog.findPatch(frame_->patch);
                }
                int imageW_ = 8;
                int imageH_ = 8;
                int leftOff_ = 4;
                int topOff_ = 8;
                if (patch_ != nullptr) {
                    imageW_ = patch_->width();
                    imageH_ = patch_->height();
                    leftOff_ = patch_->leftOffset();
                    topOff_ = patch_->topOffset();
                }
                const double worldW_ =
                    def_.worldWidth > 0.0 ? def_.worldWidth : static_cast<double>(imageW_);
                const double worldH_ =
                    def_.worldHeight > 0.0 ? def_.worldHeight : static_cast<double>(imageH_);
                const double scaleX_ = worldW_ / static_cast<double>(imageW_);
                const double scaleZ_ = worldH_ / static_cast<double>(imageH_);
                const double camRight_ = dx_ * sy_ - dy_ * cy_;
                const double originX_ =
                    frame_->mirror
                        ? (static_cast<double>(imageW_) - static_cast<double>(leftOff_)) * scaleX_
                        : static_cast<double>(leftOff_) * scaleX_;
                const double left_ = camRight_ - originX_;
                const double right_ = left_ + worldW_;
                const double topZ_ = sprite_.z + static_cast<double>(topOff_) * scaleZ_;
                const double botZ_ = topZ_ - worldH_;
                const double rayX_ = camX_ * depth_;
                const double rayZ_ = camera.z + depth_ * dirZ_;
                if (rayX_ < left_ || rayX_ >= right_ || rayZ_ < botZ_ || rayZ_ >= topZ_) {
                    continue;
                }
                double u_ = (rayX_ - left_) / scaleX_;
                int texelU_ = static_cast<int>(std::floor(u_));
                if (texelU_ < 0) {
                    texelU_ = 0;
                }
                if (texelU_ >= imageW_) {
                    texelU_ = imageW_ - 1;
                }
                if (frame_->mirror) {
                    texelU_ = imageW_ - 1 - texelU_;
                }
                const double v_ = (topZ_ - rayZ_) / scaleZ_;
                int texelV_ = static_cast<int>(std::floor(v_));
                if (texelV_ < 0 || texelV_ >= imageH_) {
                    continue;
                }
                bool covered_ = true;
                if (patch_ != nullptr) {
                    covered_ = patch_->pixel(texelU_, texelV_).has_value();
                }
                if (!covered_) {
                    continue;
                }
                if (nearTexelBoundary(u_) || nearTexelBoundary(v_)) {
                    nearEdge_ = true;
                }
                spriteHit_ = Render::SurfaceHit{};
                spriteHit_.kind = Render::SurfaceKind::Sprite;
                spriteHit_.sprite = static_cast<int>(s_);
                spriteHit_.texelU = texelU_;
                spriteHit_.texelV = texelV_;
                spriteHit_.depth = depth_;
                const int spriteSector_ = findSector(level, sprite_.x, sprite_.y);
                spriteHit_.sector = spriteSector_;
                spriteHit_.light = 255;
                if (spriteSector_ >= 0 &&
                    spriteSector_ < static_cast<int>(level.sectors().size())) {
                    spriteHit_.light =
                        level.sectors()[static_cast<std::size_t>(spriteSector_)].lightLevel;
                }
                const bool fullBright_ = sprite_.fullBright || frame_->fullBright;
                spriteHit_.lightTable =
                    fullBright_ ? 0 : lightTableForDistance(spriteHit_.light, tables_, depth_);
                bestSprite_ = depth_;
                spriteFound_ = true;
            }
            if (spriteFound_) {
                result_ = spriteHit_;
                found_ = true;
            }

            if (nearEdge_) {
                result_.kind = Render::SurfaceKind::None;
                result_.linedef = -2;
            }
            hits[static_cast<std::size_t>(y_) * static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(x_)] = result_;
        }
    }
}

ReferenceStats compareHits(const std::vector<Render::SurfaceHit>& rendered,
                           const std::vector<Render::SurfaceHit>& reference, int width, int height)
{
    ReferenceStats stats_;
    const std::size_t count_ = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (rendered.size() != count_ || reference.size() != count_) {
        stats_.mismatches = static_cast<int>(count_);
        return stats_;
    }
    for (std::size_t i_ = 0; i_ < count_; ++i_) {
        if (reference[i_].linedef == -2) {
            ++stats_.excluded;
            continue;
        }
        ++stats_.compared;
        const Render::SurfaceHit& a_ = rendered[i_];
        const Render::SurfaceHit& b_ = reference[i_];
        if (a_.kind != b_.kind || a_.linedef != b_.linedef || a_.side != b_.side ||
            a_.light != b_.light || a_.lightTable != b_.lightTable) {
            ++stats_.mismatches;
            continue;
        }
        if (b_.kind == Render::SurfaceKind::Floor || b_.kind == Render::SurfaceKind::Ceiling ||
            b_.kind == Render::SurfaceKind::Sky) {
            if (a_.sector != b_.sector || a_.texelU != b_.texelU || a_.texelV != b_.texelV) {
                ++stats_.mismatches;
            }
            continue;
        }
        if (b_.kind == Render::SurfaceKind::Middle || b_.kind == Render::SurfaceKind::Upper ||
            b_.kind == Render::SurfaceKind::Lower || b_.kind == Render::SurfaceKind::Fallback ||
            b_.kind == Render::SurfaceKind::Masked) {
            if (a_.texelU != b_.texelU || a_.texelV != b_.texelV) {
                ++stats_.mismatches;
            }
            continue;
        }
        if (b_.kind == Render::SurfaceKind::Sprite) {
            if (a_.sprite != b_.sprite || a_.texelU != b_.texelU || a_.texelV != b_.texelV) {
                ++stats_.mismatches;
            }
        }
    }
    return stats_;
}

} // namespace RenderTest
