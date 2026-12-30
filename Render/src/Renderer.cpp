// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Render/Renderer.h>

#include <Map/Bsp.h>
#include <Map/Level.h>
#include <Map/Types.h>
#include <RasterForge/Column.h>
#include <View/Projection.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace Render {
namespace {

constexpr RasterForge::Color kBackground{12, 14, 18, 255};
constexpr RasterForge::Color kFloorBase{48, 92, 48, 255};
constexpr RasterForge::Color kCeilingBase{48, 64, 110, 255};
constexpr RasterForge::Color kSkyBase{96, 148, 210, 255};
constexpr RasterForge::Color kUncovered{40, 40, 40, 255};

[[nodiscard]] bool namesEqualIgnoreCase(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i_ = 0; i_ < a.size(); ++i_) {
        const unsigned char ca_ = static_cast<unsigned char>(a[i_]);
        const unsigned char cb_ = static_cast<unsigned char>(b[i_]);
        const unsigned char la_ = ca_ >= 'A' && ca_ <= 'Z' ? static_cast<unsigned char>(ca_ + 32) : ca_;
        const unsigned char lb_ = cb_ >= 'A' && cb_ <= 'Z' ? static_cast<unsigned char>(cb_ + 32) : cb_;
        if (la_ != lb_) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool isSkyFlat(std::string_view name)
{
    return namesEqualIgnoreCase(name, "F_SKY1");
}

[[nodiscard]] int wrapIndex(double value, int size)
{
    if (size <= 0 || !std::isfinite(value)) {
        return 0;
    }
    const double sizeD_ = static_cast<double>(size);
    double wrapped_ = std::fmod(value, sizeD_);
    if (wrapped_ < 0.0) {
        wrapped_ += sizeD_;
    }
    if (wrapped_ >= sizeD_) {
        wrapped_ = 0.0;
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

[[nodiscard]] double screenXOf(const View::CameraPoint& point, int width, double focal)
{
    return static_cast<double>(width) * 0.5 + (point.x / point.depth) * focal;
}

[[nodiscard]] double screenYOf(double worldZ, double cameraZ, double depth, int height, double focal)
{
    return static_cast<double>(height) * 0.5 - ((worldZ - cameraZ) / depth) * focal;
}

[[nodiscard]] double worldZOf(double screenY, double cameraZ, double depth, int height, double focal)
{
    return cameraZ + (static_cast<double>(height) * 0.5 - screenY) * depth / focal;
}

void writeHit(std::vector<SurfaceHit>* hits, int width, int height, int x, int y, SurfaceHit hit)
{
    if (hits == nullptr || x < 0 || y < 0 || x >= width || y >= height) {
        return;
    }
    (*hits)[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] =
        hit;
}

int fillSpan(RasterForge::Framebuffer& framebuffer, int x, int firstY, int endY, RasterForge::Color color,
             std::vector<SurfaceHit>* hits, SurfaceHit hit)
{
    if (x < 0 || x >= framebuffer.width() || firstY >= endY) {
        return 0;
    }
    int y0_ = std::max(firstY, 0);
    int y1_ = std::min(endY, framebuffer.height());
    int written_ = 0;
    for (int y_ = y0_; y_ < y1_; ++y_) {
        framebuffer.setPixel(x, y_, color);
        writeHit(hits, framebuffer.width(), framebuffer.height(), x, y_, hit);
        ++written_;
    }
    return written_;
}

struct WallEnds {
    View::CameraPoint a;
    View::CameraPoint b;
    double uA = 0.0;
    double uB = 0.0;
};

// Coverage uses a tiny near distance so columns whose rays hit the line
// closer than the camera near plane are still processed. The reference
// walker has no near plane; both agree that a front-facing hit with
// positive depth owns the column.
inline constexpr double kCoverageNear = 1.0e-4;

[[nodiscard]] bool clipWall(WallEnds& wall, double nearPlane)
{
    const double coverageNear_ = std::min(nearPlane, kCoverageNear);
    const View::ClippedSegment clipped_ = View::clipToNearPlane(wall.a, wall.b, coverageNear_);
    if (!clipped_.visible) {
        return false;
    }
    if (clipped_.clippedA || clipped_.clippedB) {
        const double denom_ = wall.b.depth - wall.a.depth;
        if (denom_ == 0.0) {
            return false;
        }
        const double t_ = (coverageNear_ - wall.a.depth) / denom_;
        const double uHit_ = wall.uA + (wall.uB - wall.uA) * t_;
        if (clipped_.clippedA) {
            wall.uA = uHit_;
        }
        if (clipped_.clippedB) {
            wall.uB = uHit_;
        }
    }
    wall.a = clipped_.a;
    wall.b = clipped_.b;
    return wall.a.depth > 0.0 && wall.b.depth > 0.0;
}

[[nodiscard]] double textureV(double worldZ, double pegZ, double yOffset, bool fromBottom,
                              int textureHeight)
{
    if (fromBottom) {
        return (pegZ + static_cast<double>(textureHeight) - worldZ) + yOffset;
    }
    return (pegZ - worldZ) + yOffset;
}

} // namespace

void Renderer::render(RasterForge::Framebuffer& framebuffer, const Scene& scene,
                      const View::Camera& camera, FrameStats* stats, std::vector<SurfaceHit>* hits)
{
    FrameStats localStats_;
    FrameStats& stats_ = stats != nullptr ? *stats : localStats_;
    stats_ = FrameStats{};

    const int width_ = framebuffer.width();
    const int height_ = framebuffer.height();
    framebuffer.clear(kBackground);

    if (hits != nullptr) {
        hits->assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), SurfaceHit{});
    }

    if (!scene.ready() || scene.level() == nullptr || width_ <= 0 || height_ <= 0 ||
        !View::cameraParamsValid(camera)) {
        return;
    }
    const Map::Level& level_ = *scene.level();
    if (!level_.usable() || !level_.bspUsable()) {
        return;
    }

    m_clips.assign(static_cast<std::size_t>(width_), ColumnClip{0, height_});
    int closed_ = 0;

    Map::traverseFrontToBack(level_, camera.x, camera.y, m_walk);
    const double focal_ = View::focalLength(width_, camera.horizontalFov);
    if (focal_ <= 0.0) {
        return;
    }

    for (std::uint16_t subIndex_ : m_walk.subsectors()) {
        if (closed_ >= width_) {
            break;
        }
        ++stats_.subsectorsVisited;
        if (subIndex_ >= level_.subsectors().size()) {
            continue;
        }
        const auto sectorIndex_ = level_.subsectorSector(subIndex_);
        if (!sectorIndex_ || *sectorIndex_ >= level_.sectors().size()) {
            continue;
        }
        const Map::Sector& sector_ = level_.sectors()[*sectorIndex_];
        const int light_ = static_cast<int>(sector_.lightLevel);
        const int table_ = scene.lightTableFor(light_);
        const RasterForge::ColorTable& colors_ = scene.litColors(table_);
        const RasterForge::Color floorColor_ = dimColor(kFloorBase, light_);
        const RasterForge::Color ceilingColor_ = dimColor(kCeilingBase, light_);
        const RasterForge::Color skyColor_ = dimColor(kSkyBase, light_);

        const Map::Subsector& sub_ = level_.subsectors()[subIndex_];
        for (std::uint16_t s_ = 0; s_ < sub_.segCount; ++s_) {
            const std::size_t segIndex_ = static_cast<std::size_t>(sub_.firstSeg) + s_;
            ++stats_.segmentsConsidered;
            if (!level_.segDrawable(segIndex_)) {
                continue;
            }
            const Map::Seg& seg_ = level_.segs()[segIndex_];
            if (seg_.linedef >= level_.linedefs().size() ||
                seg_.startVertex >= level_.vertices().size() ||
                seg_.endVertex >= level_.vertices().size()) {
                continue;
            }
            const Map::Linedef& line_ = level_.linedefs()[seg_.linedef];
            const std::uint16_t sideIndex_ =
                seg_.direction == 0 ? line_.frontSidedef : line_.backSidedef;
            if (sideIndex_ >= level_.sidedefs().size() || sideIndex_ >= scene.sides().size()) {
                continue;
            }
            const Map::Sidedef& sidedef_ = level_.sidedefs()[sideIndex_];
            const ResolvedSide& resolved_ = scene.sides()[sideIndex_];
            const Map::Vertex& va_ = level_.vertices()[seg_.startVertex];
            const Map::Vertex& vb_ = level_.vertices()[seg_.endVertex];

            const double ax_ = static_cast<double>(va_.x);
            const double ay_ = static_cast<double>(va_.y);
            const double bx_ = static_cast<double>(vb_.x);
            const double by_ = static_cast<double>(vb_.y);
            const double cross_ = (bx_ - ax_) * (camera.y - ay_) - (by_ - ay_) * (camera.x - ax_);
            if (!(cross_ < 0.0)) {
                continue;
            }

            const double length_ = std::hypot(bx_ - ax_, by_ - ay_);
            WallEnds wall_;
            wall_.a = View::worldToCamera(camera, ax_, ay_, camera.z);
            wall_.b = View::worldToCamera(camera, bx_, by_, camera.z);
            wall_.uA = static_cast<double>(seg_.offset) + static_cast<double>(sidedef_.xOffset);
            wall_.uB = wall_.uA + length_;
            if (!clipWall(wall_, camera.nearPlane)) {
                continue;
            }

            const double xA_ = screenXOf(wall_.a, width_, focal_);
            const double xB_ = screenXOf(wall_.b, width_, focal_);
            if (!std::isfinite(xA_) || !std::isfinite(xB_) || xA_ == xB_) {
                continue;
            }

            const bool startIsLeft_ = xA_ < xB_;
            const double leftX_ = startIsLeft_ ? xA_ : xB_;
            const double rightX_ = startIsLeft_ ? xB_ : xA_;
            int firstX_ = firstCoveredPixel(leftX_);
            int endX_ = firstCoveredPixel(rightX_);
            if (firstX_ < 0) {
                firstX_ = 0;
            }
            if (endX_ > width_) {
                endX_ = width_;
            }
            if (firstX_ >= endX_) {
                continue;
            }

            const bool twoSided_ = line_.backSidedef != Map::kNoSidedef &&
                                   line_.frontSidedef != Map::kNoSidedef;
            const Map::Sector* backSector_ = nullptr;
            if (twoSided_) {
                const std::uint16_t backIndex_ =
                    seg_.direction == 0 ? line_.backSidedef : line_.frontSidedef;
                if (backIndex_ < level_.sidedefs().size()) {
                    const std::uint16_t backSectorIndex_ = level_.sidedefs()[backIndex_].sector;
                    if (backSectorIndex_ < level_.sectors().size()) {
                        backSector_ = &level_.sectors()[backSectorIndex_];
                    }
                }
            }

            const double frontFloor_ = static_cast<double>(sector_.floorHeight);
            const double frontCeil_ = static_cast<double>(sector_.ceilingHeight);
            const double backFloor_ =
                backSector_ != nullptr ? static_cast<double>(backSector_->floorHeight) : frontFloor_;
            const double backCeil_ =
                backSector_ != nullptr ? static_cast<double>(backSector_->ceilingHeight) : frontCeil_;
            const double openingBottom_ = std::max(frontFloor_, backFloor_);
            const double openingTop_ = std::min(frontCeil_, backCeil_);
            const bool closedOpening_ = !twoSided_ || backSector_ == nullptr ||
                                        !(openingTop_ > openingBottom_);
            const bool skyUpper_ = twoSided_ && backSector_ != nullptr &&
                                   isSkyFlat(sector_.ceilingTexture) &&
                                   isSkyFlat(backSector_->ceilingTexture);

            const double qA_ = 1.0 / wall_.a.depth;
            const double qB_ = 1.0 / wall_.b.depth;
            const double uOverA_ = wall_.uA * qA_;
            const double uOverB_ = wall_.uB * qB_;

            for (int x_ = firstX_; x_ < endX_; ++x_) {
                ColumnClip& clip_ = m_clips[static_cast<std::size_t>(x_)];
                if (clip_.top >= clip_.bottom) {
                    ++stats_.occludedColumnsSkipped;
                    continue;
                }

                const double sampleX_ = static_cast<double>(x_) + 0.5;
                const double denomX_ = xB_ - xA_;
                const double t_ = (sampleX_ - xA_) / denomX_;
                const double q_ = qA_ + (qB_ - qA_) * t_;
                if (!(q_ > 0.0) || !std::isfinite(q_)) {
                    continue;
                }
                const double u_ = (uOverA_ + (uOverB_ - uOverA_) * t_) / q_;
                const double depth_ = 1.0 / q_;

                const double ceilY_ = screenYOf(frontCeil_, camera.z, depth_, height_, focal_);
                const double floorY_ = screenYOf(frontFloor_, camera.z, depth_, height_, focal_);
                int wallTop_ = firstCoveredPixel(ceilY_);
                int wallBot_ = firstCoveredPixel(floorY_);
                if (wallTop_ > wallBot_) {
                    std::swap(wallTop_, wallBot_);
                }

                auto drawTextured_ = [&](int y0, int y1, const ResolvedTexture& resolved, double pegZ,
                                         bool fromBottom, SurfaceKind kind) {
                    int draw0_ = std::max(y0, clip_.top);
                    int draw1_ = std::min(y1, clip_.bottom);
                    draw0_ = std::max(draw0_, wallTop_);
                    draw1_ = std::min(draw1_, wallBot_);
                    if (draw0_ >= draw1_) {
                        return;
                    }
                    const Graphics::WallTexture& texture_ =
                        resolved.texture != nullptr ? *resolved.texture : scene.fallbackTexture();
                    const int texW_ = texture_.width();
                    const int texH_ = texture_.height();
                    if (texW_ <= 0 || texH_ <= 0) {
                        return;
                    }
                    const int uIndex_ = wrapIndex(u_, texW_);
                    RasterForge::TextureColumnView column_;
                    column_.height = texH_;
                    column_.indices = texture_.pixels().data() +
                                      static_cast<std::size_t>(uIndex_) * static_cast<std::size_t>(texH_);
                    column_.coverage = texture_.coverage().data() +
                                       static_cast<std::size_t>(uIndex_) * static_cast<std::size_t>(texH_);
                    const double zTop_ =
                        worldZOf(static_cast<double>(draw0_) + 0.5, camera.z, depth_, height_, focal_);
                    const double v_ = textureV(zTop_, pegZ, static_cast<double>(sidedef_.yOffset),
                                               fromBottom, texH_);
                    const double vStep_ = depth_ / focal_;
                    const int wrote_ = RasterForge::drawTextureColumn(
                        framebuffer, x_, draw0_, draw1_, column_, v_, vStep_, colors_, kUncovered);
                    stats_.pixelsWritten += static_cast<std::size_t>(wrote_);
                    if (wrote_ > 0) {
                        ++stats_.columnsRasterized;
                    }
                    if (hits != nullptr) {
                        for (int y_ = std::max(draw0_, 0); y_ < std::min(draw1_, height_); ++y_) {
                            const double z_ = worldZOf(static_cast<double>(y_) + 0.5, camera.z, depth_,
                                                       height_, focal_);
                            const double vPix_ =
                                textureV(z_, pegZ, static_cast<double>(sidedef_.yOffset), fromBottom,
                                         texH_);
                            SurfaceHit hit_;
                            hit_.kind = resolved.missing ? SurfaceKind::Fallback : kind;
                            hit_.linedef = static_cast<int>(seg_.linedef);
                            hit_.side = seg_.direction == 0 ? 0 : 1;
                            hit_.texelU = uIndex_;
                            hit_.texelV = wrapIndex(vPix_, texH_);
                            hit_.light = light_;
                            if (!resolved.missing) {
                                const std::size_t offset_ =
                                    static_cast<std::size_t>(uIndex_) * static_cast<std::size_t>(texH_) +
                                    static_cast<std::size_t>(hit_.texelV);
                                if (offset_ < texture_.coverage().size() &&
                                    texture_.coverage()[offset_] == 0) {
                                    hit_.kind = SurfaceKind::Uncovered;
                                }
                            }
                            writeHit(hits, width_, height_, x_, y_, hit_);
                        }
                    }
                };

                SurfaceHit planeHit_;
                planeHit_.light = light_;
                planeHit_.linedef = -1;
                planeHit_.side = -1;

                const int ceilPix_ = firstCoveredPixel(ceilY_);
                const int floorPix_ = firstCoveredPixel(floorY_);
                const int spanTop_ = std::min(ceilPix_, floorPix_);
                const int spanBot_ = std::max(ceilPix_, floorPix_);
                const bool skyCeil_ = isSkyFlat(sector_.ceilingTexture);
                const int fillCeil0_ = clip_.top;
                const int fillCeil1_ = std::min(clip_.bottom, spanTop_);
                const int fillFloor0_ = std::max(clip_.top, spanBot_);
                const int fillFloor1_ = clip_.bottom;
                if (fillCeil0_ < fillCeil1_) {
                    planeHit_.kind = skyCeil_ ? SurfaceKind::Sky : SurfaceKind::Ceiling;
                    planeHit_.linedef = -1;
                    planeHit_.side = -1;
                    stats_.pixelsWritten += static_cast<std::size_t>(fillSpan(
                        framebuffer, x_, fillCeil0_, fillCeil1_,
                        skyCeil_ ? skyColor_ : ceilingColor_, hits, planeHit_));
                }
                if (fillFloor0_ < fillFloor1_) {
                    planeHit_.kind = SurfaceKind::Floor;
                    planeHit_.linedef = -1;
                    planeHit_.side = -1;
                    stats_.pixelsWritten += static_cast<std::size_t>(
                        fillSpan(framebuffer, x_, fillFloor0_, fillFloor1_, floorColor_, hits, planeHit_));
                }

                if (!twoSided_ || closedOpening_) {
                    if (!twoSided_) {
                        const bool lowerUnpeg_ = (line_.flags & kLinedefLowerUnpegged) != 0;
                        const double pegZ_ = lowerUnpeg_ ? frontFloor_ : frontCeil_;
                        drawTextured_(wallTop_, wallBot_, resolved_.middle, pegZ_, lowerUnpeg_,
                                      SurfaceKind::Middle);
                    } else {
                        if (backCeil_ < frontCeil_) {
                            const bool upperUnpeg_ = (line_.flags & kLinedefUpperUnpegged) != 0;
                            const int upperBot_ = firstCoveredPixel(
                                screenYOf(backCeil_, camera.z, depth_, height_, focal_));
                            if (skyUpper_) {
                                int draw0_ = std::max({wallTop_, clip_.top, ceilPix_});
                                int draw1_ = std::min({wallBot_, clip_.bottom, upperBot_});
                                planeHit_.kind = SurfaceKind::Sky;
                                planeHit_.linedef = static_cast<int>(seg_.linedef);
                                planeHit_.side = seg_.direction == 0 ? 0 : 1;
                                stats_.pixelsWritten += static_cast<std::size_t>(fillSpan(
                                    framebuffer, x_, draw0_, draw1_, skyColor_, hits, planeHit_));
                            } else {
                                const double pegZ_ = upperUnpeg_ ? frontCeil_ : backCeil_;
                                drawTextured_(ceilPix_, upperBot_, resolved_.upper, pegZ_, !upperUnpeg_,
                                              SurfaceKind::Upper);
                            }
                        }
                        if (backFloor_ > frontFloor_) {
                            const bool lowerUnpeg_ = (line_.flags & kLinedefLowerUnpegged) != 0;
                            const int lowerTop_ = firstCoveredPixel(
                                screenYOf(backFloor_, camera.z, depth_, height_, focal_));
                            const double pegZ_ = lowerUnpeg_ ? frontCeil_ : backFloor_;
                            drawTextured_(lowerTop_, floorPix_, resolved_.lower, pegZ_, false,
                                          SurfaceKind::Lower);
                        }
                    }
                    clip_.top = clip_.bottom;
                    ++closed_;
                    continue;
                }

                if (backCeil_ < frontCeil_) {
                    const bool upperUnpeg_ = (line_.flags & kLinedefUpperUnpegged) != 0;
                    const int upperBot_ =
                        firstCoveredPixel(screenYOf(backCeil_, camera.z, depth_, height_, focal_));
                    if (skyUpper_) {
                        int draw0_ = std::max({wallTop_, clip_.top, ceilPix_});
                        int draw1_ = std::min({wallBot_, clip_.bottom, upperBot_});
                        planeHit_.kind = SurfaceKind::Sky;
                        planeHit_.linedef = static_cast<int>(seg_.linedef);
                        planeHit_.side = seg_.direction == 0 ? 0 : 1;
                        stats_.pixelsWritten += static_cast<std::size_t>(
                            fillSpan(framebuffer, x_, draw0_, draw1_, skyColor_, hits, planeHit_));
                    } else {
                        const double pegZ_ = upperUnpeg_ ? frontCeil_ : backCeil_;
                        drawTextured_(ceilPix_, upperBot_, resolved_.upper, pegZ_, !upperUnpeg_,
                                      SurfaceKind::Upper);
                    }
                    clip_.top = std::max(clip_.top, upperBot_);
                } else {
                    // A higher back ceiling still cannot open the column above
                    // the nearer front ceiling.
                    clip_.top = std::max(clip_.top, ceilPix_);
                }

                if (backFloor_ > frontFloor_) {
                    const bool lowerUnpeg_ = (line_.flags & kLinedefLowerUnpegged) != 0;
                    const int lowerTop_ =
                        firstCoveredPixel(screenYOf(backFloor_, camera.z, depth_, height_, focal_));
                    const double pegZ_ = lowerUnpeg_ ? frontCeil_ : backFloor_;
                    drawTextured_(lowerTop_, floorPix_, resolved_.lower, pegZ_, false,
                                  SurfaceKind::Lower);
                    clip_.bottom = std::min(clip_.bottom, lowerTop_);
                } else {
                    clip_.bottom = std::min(clip_.bottom, floorPix_);
                }

                clip_.bottom = std::min(clip_.bottom, floorPix_);
                if (clip_.top >= clip_.bottom) {
                    ++closed_;
                }
            }
        }
    }

}

} // namespace Render
