// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Reference.h"

#include <Map/Types.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <numbers>
#include <string_view>

namespace RenderTest {
namespace {

constexpr double kEps = 1.0e-8;
constexpr double kEdgeTol = 0.05;
constexpr double kTexelTol = 0.02;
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
        if (line_.frontSidedef != Map::kNoSidedef &&
            line_.frontSidedef < level.sidedefs().size() &&
            level.sidedefs()[line_.frontSidedef].sector == static_cast<std::uint16_t>(sector)) {
            side_ = 0;
        } else if (line_.backSidedef != Map::kNoSidedef &&
                   line_.backSidedef < level.sidedefs().size() &&
                   level.sidedefs()[line_.backSidedef].sector == static_cast<std::uint16_t>(sector)) {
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
        const double cross_ = sx_ * (oy - static_cast<double>(a_.y)) - sy_ * (ox - static_cast<double>(a_.x));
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

} // namespace

void renderReference(const Map::Level& level, const Graphics::Catalog& catalog,
                     const View::Camera& camera, int width, int height,
                     std::vector<Render::SurfaceHit>& hits)
{
    hits.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
                Render::SurfaceHit{});
    if (width <= 0 || height <= 0) {
        return;
    }
    const double yaw_ = camera.yaw * (std::numbers::pi / 180.0);
    const double cy_ = std::cos(yaw_);
    const double sy_ = std::sin(yaw_);
    const double focal_ =
        (static_cast<double>(width) * 0.5) / std::tan((camera.horizontalFov * 0.5) * std::numbers::pi / 180.0);

    std::vector<Hit> rayHits_;
    for (int y_ = 0; y_ < height; ++y_) {
        for (int x_ = 0; x_ < width; ++x_) {
            const double camX_ = (static_cast<double>(x_) + 0.5 - static_cast<double>(width) * 0.5) / focal_;
            const double camZ_ = (static_cast<double>(height) * 0.5 - (static_cast<double>(y_) + 0.5)) / focal_;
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
                const double tFloor_ =
                    (static_cast<double>(planeSector_.floorHeight) - camera.z) / dirZ_;
                const double tCeil_ =
                    (static_cast<double>(planeSector_.ceilingHeight) - camera.z) / dirZ_;
                double best_ = tLimit;
                Render::SurfaceKind kind_ = Render::SurfaceKind::None;
                if (tFloor_ > prevT_ + 1.0e-6 && tFloor_ < best_) {
                    best_ = tFloor_;
                    kind_ = Render::SurfaceKind::Floor;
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
                result_.light = planeSector_.lightLevel;
                found_ = true;
                return true;
            };

            for (const Hit& hit_ : rayHits_) {
                if (considerPlane_(sector_, hit_.t)) {
                    break;
                }
                const Map::Linedef& line_ = level.linedefs()[static_cast<std::size_t>(hit_.linedef)];
                const double z_ = camera.z + hit_.t * dirZ_;
                const bool twoSided_ = line_.backSidedef != Map::kNoSidedef;
                const std::uint16_t sideIndex_ = hit_.fromFront ? line_.frontSidedef : line_.backSidedef;
                const std::uint16_t otherIndex_ = hit_.fromFront ? line_.backSidedef : line_.frontSidedef;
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
                const double length_ = std::hypot(static_cast<double>(b_.x - a_.x),
                                                  static_cast<double>(b_.y - a_.y));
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
                    result_.texelU = wrapTexel(texU_, texW_);
                    result_.texelV = wrapTexel(v_, texH_);
                    result_.light = front_.lightLevel;
                    found_ = true;
                };

                if (!twoSided_ || otherIndex_ >= level.sidedefs().size()) {
                    if (z_ >= static_cast<double>(front_.floorHeight) - 1.0e-6 &&
                        z_ <= static_cast<double>(front_.ceilingHeight) + 1.0e-6) {
                        const bool lowerUnpeg_ = (line_.flags & kLowerUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Middle, side_.middleTexture,
                                 lowerUnpeg_ ? front_.floorHeight : front_.ceilingHeight, lowerUnpeg_);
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
                    std::max(static_cast<double>(front_.floorHeight), static_cast<double>(back_.floorHeight));
                const double openingTop_ =
                    std::min(static_cast<double>(front_.ceilingHeight), static_cast<double>(back_.ceilingHeight));
                const bool sky_ = namesEqual(front_.ceilingTexture, "F_SKY1") &&
                                  namesEqual(back_.ceilingTexture, "F_SKY1");

                if (z_ > openingTop_ && z_ <= static_cast<double>(front_.ceilingHeight) + 1.0e-6) {
                    if (sky_) {
                        result_.kind = Render::SurfaceKind::Sky;
                        result_.linedef = hit_.linedef;
                        result_.side = hit_.fromFront ? 0 : 1;
                        result_.light = front_.lightLevel;
                        found_ = true;
                    } else {
                        const bool upperUnpeg_ = (line_.flags & kUpperUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Upper, side_.upperTexture,
                                 upperUnpeg_ ? front_.ceilingHeight : back_.ceilingHeight, !upperUnpeg_);
                    }
                    break;
                }
                if (z_ < openingBottom_ && z_ >= static_cast<double>(front_.floorHeight) - 1.0e-6) {
                    const bool lowerUnpeg_ = (line_.flags & kLowerUnpegged) != 0;
                    wallHit_(Render::SurfaceKind::Lower, side_.lowerTexture,
                             lowerUnpeg_ ? front_.ceilingHeight : back_.floorHeight, false);
                    break;
                }
                if (!(openingTop_ > openingBottom_) &&
                    z_ >= static_cast<double>(front_.floorHeight) - 1.0e-6 &&
                    z_ <= static_cast<double>(front_.ceilingHeight) + 1.0e-6) {
                    if (z_ > static_cast<double>(back_.ceilingHeight)) {
                        const bool upperUnpeg_ = (line_.flags & kUpperUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Upper, side_.upperTexture,
                                 upperUnpeg_ ? front_.ceilingHeight : back_.ceilingHeight, !upperUnpeg_);
                    } else {
                        const bool lowerUnpeg_ = (line_.flags & kLowerUnpegged) != 0;
                        wallHit_(Render::SurfaceKind::Lower, side_.lowerTexture,
                                 lowerUnpeg_ ? front_.ceilingHeight : back_.floorHeight, false);
                    }
                    break;
                }

                sector_ = static_cast<int>(other_.sector);
                prevT_ = hit_.t;
            }
            if (!found_) {
                (void)considerPlane_(sector_, std::numeric_limits<double>::infinity());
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
    int printed_ = 0;
    for (std::size_t i_ = 0; i_ < count_; ++i_) {
        if (reference[i_].linedef == -2) {
            ++stats_.excluded;
            continue;
        }
        ++stats_.compared;
        const Render::SurfaceHit& a_ = rendered[i_];
        const Render::SurfaceHit& b_ = reference[i_];
        const int before_ = stats_.mismatches;
        const bool wallA_ = a_.kind == Render::SurfaceKind::Middle ||
                            a_.kind == Render::SurfaceKind::Upper ||
                            a_.kind == Render::SurfaceKind::Lower ||
                            a_.kind == Render::SurfaceKind::Fallback;
        const bool wallB_ = b_.kind == Render::SurfaceKind::Middle ||
                            b_.kind == Render::SurfaceKind::Upper ||
                            b_.kind == Render::SurfaceKind::Lower ||
                            b_.kind == Render::SurfaceKind::Fallback;
        if (wallA_ && wallB_) {
            if (a_.linedef != b_.linedef || a_.side != b_.side || a_.light != b_.light) {
                ++stats_.mismatches;
                continue;
            }
        } else if (a_.kind != b_.kind || a_.linedef != b_.linedef || a_.side != b_.side ||
                   a_.light != b_.light) {
            ++stats_.mismatches;
            continue;
        }
        if (b_.kind == Render::SurfaceKind::Middle || b_.kind == Render::SurfaceKind::Upper ||
            b_.kind == Render::SurfaceKind::Lower || b_.kind == Render::SurfaceKind::Fallback) {
            const int du_ = a_.texelU - b_.texelU;
            const int dv_ = a_.texelV - b_.texelV;
            if (du_ < -1 || du_ > 1 || dv_ < -1 || dv_ > 1) {
                ++stats_.mismatches;
            }
        }
        if (stats_.mismatches != before_ && printed_ < 8) {
            const int x_ = static_cast<int>(i_ % static_cast<std::size_t>(width));
            const int y_ = static_cast<int>(i_ / static_cast<std::size_t>(width));
            std::printf("    mismatch %d,%d rend k%d ld%d s%d u%d v%d L%d ref k%d ld%d s%d u%d v%d L%d\n",
                        x_, y_, static_cast<int>(a_.kind), a_.linedef, a_.side, a_.texelU, a_.texelV,
                        a_.light, static_cast<int>(b_.kind), b_.linedef, b_.side, b_.texelU, b_.texelV,
                        b_.light);
            ++printed_;
        }
    }
    return stats_;
}

} // namespace RenderTest
