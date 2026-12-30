// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Render/Renderer.h>

#include <Map/Bsp.h>
#include <Map/Level.h>
#include <Map/Types.h>
#include <RasterForge/Column.h>
#include <RasterForge/Span.h>
#include <View/Projection.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>

namespace Render {
namespace {

constexpr RasterForge::Color kBackground{12, 14, 18, 255};
constexpr RasterForge::Color kUncovered{40, 40, 40, 255};

[[nodiscard]] int wrapIndex(double value, int size)
{
    if (size <= 0 || !std::isfinite(value)) {
        return 0;
    }
    const double sizeD_ = static_cast<double>(size);
    double wrapped_ = std::fmod(value, sizeD_);
    if (!std::isfinite(wrapped_)) {
        return 0;
    }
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

[[nodiscard]] double screenYOf(double worldZ, double cameraZ, double depth, int height,
                               double focal)
{
    return static_cast<double>(height) * 0.5 - ((worldZ - cameraZ) / depth) * focal;
}

[[nodiscard]] double worldZOf(double screenY, double cameraZ, double depth, int height,
                              double focal)
{
    return cameraZ + (static_cast<double>(height) * 0.5 - screenY) * depth / focal;
}

void writeHit(std::vector<SurfaceHit>* hits, int width, int height, int x, int y, SurfaceHit hit)
{
    if (hits == nullptr || x < 0 || y < 0 || x >= width || y >= height) {
        return;
    }
    (*hits)[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
            static_cast<std::size_t>(x)] = hit;
}

void notePixel(std::vector<std::uint8_t>& coverage, int width, int height, int x, int y,
               FrameStats& stats)
{
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return;
    }
    const std::size_t index_ =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
    if (index_ >= coverage.size()) {
        return;
    }
    if (coverage[index_] != 0) {
        ++stats.overdraw;
    } else {
        coverage[index_] = 1;
    }
}

void noteMaskedPixel(std::vector<std::uint8_t>& coverage, int width, int height, int x, int y,
                     FrameStats& stats, bool sprite)
{
    if (x < 0 || y < 0 || x >= width || y >= height) {
        return;
    }
    const std::size_t index_ =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
    if (index_ >= coverage.size()) {
        return;
    }
    if (coverage[index_] != 0) {
        if (sprite) {
            ++stats.spriteOverdraw;
        } else {
            ++stats.maskedOverdraw;
        }
    } else {
        coverage[index_] = 1;
    }
}

[[nodiscard]] double millisSince(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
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
inline constexpr double kHorizonEps = 1.0e-12;
inline constexpr double kOccludeEps = 1.0e-6;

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
        hits->assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_),
                     SurfaceHit{});
    }

    if (!scene.ready() || scene.level() == nullptr || width_ <= 0 || height_ <= 0 ||
        !View::cameraParamsValid(camera)) {
        return;
    }
    const Map::Level& level_ = *scene.level();
    if (!level_.usable() || !level_.bspUsable()) {
        return;
    }

    const auto cpuStart_ = std::chrono::steady_clock::now();
    m_clips.assign(static_cast<std::size_t>(width_), ColumnClip{0, height_});
    m_fragments.clear();
    if (m_occluders.size() != static_cast<std::size_t>(width_)) {
        m_occluders.assign(static_cast<std::size_t>(width_), {});
        m_planeOccluders.assign(static_cast<std::size_t>(width_), {});
        m_columnFragments.assign(static_cast<std::size_t>(width_), {});
    }
    for (int x_ = 0; x_ < width_; ++x_) {
        std::vector<Occluder>& occ_ = m_occluders[static_cast<std::size_t>(x_)];
        std::vector<PlaneOccluder>& planes_ = m_planeOccluders[static_cast<std::size_t>(x_)];
        std::vector<int>& column_ = m_columnFragments[static_cast<std::size_t>(x_)];
        occ_.clear();
        planes_.clear();
        column_.clear();
        if (occ_.capacity() < 32) {
            occ_.reserve(32);
        }
        if (planes_.capacity() < 16) {
            planes_.reserve(16);
        }
        if (column_.capacity() < 16) {
            column_.reserve(16);
        }
    }
    if (m_fragments.capacity() < 256) {
        m_fragments.reserve(256);
    }
    const std::size_t pixelCount_ =
        static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    if (m_coverage.size() != pixelCount_) {
        m_coverage.assign(pixelCount_, 0);
    } else {
        std::fill(m_coverage.begin(), m_coverage.end(), std::uint8_t{0});
    }

    m_planeCount = 0;
    for (VisPlane& plane_ : m_planes) {
        if (static_cast<int>(plane_.top.size()) != width_) {
            plane_.top.assign(static_cast<std::size_t>(width_), -1);
            plane_.bottom.assign(static_cast<std::size_t>(width_), 0);
        } else {
            std::fill(plane_.top.begin(), plane_.top.end(), -1);
        }
        plane_.minX = width_;
        plane_.maxX = -1;
    }

    auto findPlane_ = [&](int planeHeight, int light, int sector, const std::uint8_t* texels,
                          int texWidth, int texHeight, bool sky, bool ceiling, int x) -> VisPlane& {
        for (std::size_t i_ = 0; i_ < m_planeCount; ++i_) {
            VisPlane& plane_ = m_planes[i_];
            if (plane_.height == planeHeight && plane_.light == light && plane_.texels == texels &&
                plane_.sky == sky && plane_.ceiling == ceiling &&
                plane_.top[static_cast<std::size_t>(x)] < 0) {
                return plane_;
            }
        }
        if (m_planeCount == m_planes.size()) {
            m_planes.emplace_back();
            VisPlane& created_ = m_planes.back();
            created_.top.assign(static_cast<std::size_t>(width_), -1);
            created_.bottom.assign(static_cast<std::size_t>(width_), 0);
        }
        VisPlane& plane_ = m_planes[m_planeCount++];
        plane_.height = planeHeight;
        plane_.light = light;
        plane_.sector = sector;
        plane_.texels = texels;
        plane_.texWidth = texWidth;
        plane_.texHeight = texHeight;
        plane_.sky = sky;
        plane_.ceiling = ceiling;
        plane_.minX = width_;
        plane_.maxX = -1;
        std::fill(plane_.top.begin(), plane_.top.end(), -1);
        return plane_;
    };

    auto recordInterval_ = [&](int x, int y0, int y1, int planeHeight, int light, int sector,
                               const std::uint8_t* texels, int texWidth, int texHeight, bool sky,
                               bool ceiling, bool occlude = true) {
        if (x < 0 || x >= width_ || y0 >= y1) {
            return;
        }
        int top_ = std::max(y0, 0);
        int bot_ = std::min(y1, height_);
        if (top_ >= bot_) {
            return;
        }
        VisPlane& plane_ =
            findPlane_(planeHeight, light, sector, texels, texWidth, texHeight, sky, ceiling, x);
        plane_.top[static_cast<std::size_t>(x)] = top_;
        plane_.bottom[static_cast<std::size_t>(x)] = bot_;
        plane_.minX = std::min(plane_.minX, x);
        plane_.maxX = std::max(plane_.maxX, x);
        if (occlude) {
            PlaneOccluder occ_;
            occ_.height = planeHeight;
            occ_.y0 = top_;
            occ_.y1 = bot_;
            occ_.sky = sky;
            occ_.used = true;
            m_planeOccluders[static_cast<std::size_t>(x)].push_back(occ_);
        }
    };

    int closed_ = 0;

    const auto bspStart_ = std::chrono::steady_clock::now();
    Map::traverseFrontToBack(level_, camera.x, camera.y, m_walk);
    stats_.bspMs = millisSince(bspStart_);
    const double focal_ = View::focalLength(width_, camera.horizontalFov);
    if (focal_ <= 0.0) {
        return;
    }
    const auto wallStart_ = std::chrono::steady_clock::now();

    for (std::uint16_t subIndex_ : m_walk.subsectors()) {
        if (closed_ >= width_) {
            break;
        }
        ++stats_.subsectorsVisited;
        if (subIndex_ >= level_.subsectors().size()) {
            continue;
        }
        const auto sectorIndex_ = level_.subsectorSector(subIndex_);
        if (!sectorIndex_ || *sectorIndex_ >= level_.sectors().size() ||
            *sectorIndex_ >= scene.sectors().size()) {
            continue;
        }
        const Map::Sector& sector_ = level_.sectors()[*sectorIndex_];
        const ResolvedSector& resolvedSector_ = scene.sectors()[*sectorIndex_];
        const int light_ = static_cast<int>(sector_.lightLevel);
        const int sectorId_ = static_cast<int>(*sectorIndex_);
        const bool skyCeil_ = resolvedSector_.ceiling.sky;
        const bool skyFloor_ = resolvedSector_.floor.sky;
        const std::uint8_t* ceilTexels_ =
            skyCeil_ ? scene.skyTexels()
                     : (resolvedSector_.ceiling.texels != nullptr ? resolvedSector_.ceiling.texels
                                                                  : scene.fallbackFlat());
        const std::uint8_t* floorTexels_ =
            skyFloor_ ? scene.skyTexels()
                      : (resolvedSector_.floor.texels != nullptr ? resolvedSector_.floor.texels
                                                                 : scene.fallbackFlat());
        const int ceilTexW_ = skyCeil_ ? scene.skyWidth() : kFlatSize;
        const int ceilTexH_ = skyCeil_ ? scene.skyHeight() : kFlatSize;
        const int floorTexW_ = skyFloor_ ? scene.skyWidth() : kFlatSize;
        const int floorTexH_ = skyFloor_ ? scene.skyHeight() : kFlatSize;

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

            const bool twoSided_ =
                line_.backSidedef != Map::kNoSidedef && line_.frontSidedef != Map::kNoSidedef;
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

            // Front heights, light and clip decisions use the subsector sector.
            // Textures and offsets stay on the seg's own sidedef. The back
            // sector comes from the other side of the linedef.
            const double frontFloor_ = static_cast<double>(sector_.floorHeight);
            const double frontCeil_ = static_cast<double>(sector_.ceilingHeight);
            const double backFloor_ = backSector_ != nullptr
                                          ? static_cast<double>(backSector_->floorHeight)
                                          : frontFloor_;
            const double backCeil_ = backSector_ != nullptr
                                         ? static_cast<double>(backSector_->ceilingHeight)
                                         : frontCeil_;
            const double openingBottom_ = std::max(frontFloor_, backFloor_);
            const double openingTop_ = std::min(frontCeil_, backCeil_);
            const bool closedOpening_ =
                !twoSided_ || backSector_ == nullptr || !(openingTop_ > openingBottom_);
            bool skyUpper_ = false;
            if (twoSided_ && backSector_ != nullptr && skyCeil_) {
                const std::uint16_t backSide_ =
                    seg_.direction == 0 ? line_.backSidedef : line_.frontSidedef;
                if (backSide_ < level_.sidedefs().size()) {
                    const std::uint16_t skyBackSector_ = level_.sidedefs()[backSide_].sector;
                    if (skyBackSector_ < scene.sectors().size()) {
                        skyUpper_ = scene.sectors()[skyBackSector_].ceiling.sky;
                    }
                }
            }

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
                const int table_ = scene.lightTableForDistance(light_, depth_);
                const RasterForge::ColorTable& colors_ = scene.litColors(table_);

                const double ceilY_ = screenYOf(frontCeil_, camera.z, depth_, height_, focal_);
                const double floorY_ = screenYOf(frontFloor_, camera.z, depth_, height_, focal_);
                int wallTop_ = firstCoveredPixel(ceilY_);
                int wallBot_ = firstCoveredPixel(floorY_);
                if (wallTop_ > wallBot_) {
                    std::swap(wallTop_, wallBot_);
                }

                auto drawTextured_ = [&](int y0, int y1, const ResolvedTexture& resolved,
                                         double pegZ, bool fromBottom, SurfaceKind kind) {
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
                    column_.indices =
                        texture_.pixels().data() +
                        static_cast<std::size_t>(uIndex_) * static_cast<std::size_t>(texH_);
                    column_.coverage =
                        texture_.coverage().data() +
                        static_cast<std::size_t>(uIndex_) * static_cast<std::size_t>(texH_);
                    const double zTop_ = worldZOf(static_cast<double>(draw0_) + 0.5, camera.z,
                                                  depth_, height_, focal_);
                    const double v_ = textureV(zTop_, pegZ, static_cast<double>(sidedef_.yOffset),
                                               fromBottom, texH_);
                    const double vStep_ = depth_ / focal_;
                    const int wrote_ = RasterForge::drawTextureColumn(
                        framebuffer, x_, draw0_, draw1_, column_, v_, vStep_, colors_, kUncovered);
                    stats_.pixelsWritten += static_cast<std::size_t>(wrote_);
                    stats_.wallPixels += static_cast<std::size_t>(wrote_);
                    if (wrote_ > 0) {
                        ++stats_.columnsRasterized;
                    }
                    Occluder occ_;
                    occ_.depth = depth_;
                    occ_.y0 = std::max(draw0_, 0);
                    occ_.y1 = std::min(draw1_, height_);
                    if (occ_.y0 < occ_.y1) {
                        m_occluders[static_cast<std::size_t>(x_)].push_back(occ_);
                    }
                    for (int y_ = std::max(draw0_, 0); y_ < std::min(draw1_, height_); ++y_) {
                        notePixel(m_coverage, width_, height_, x_, y_, stats_);
                    }
                    if (hits != nullptr) {
                        for (int y_ = std::max(draw0_, 0); y_ < std::min(draw1_, height_); ++y_) {
                            const double z_ = worldZOf(static_cast<double>(y_) + 0.5, camera.z,
                                                       depth_, height_, focal_);
                            const double vPix_ = textureV(
                                z_, pegZ, static_cast<double>(sidedef_.yOffset), fromBottom, texH_);
                            SurfaceHit hit_;
                            hit_.kind = resolved.missing ? SurfaceKind::Fallback : kind;
                            hit_.linedef = static_cast<int>(seg_.linedef);
                            hit_.side = seg_.direction == 0 ? 0 : 1;
                            hit_.sector = sectorId_;
                            hit_.texelU = uIndex_;
                            hit_.texelV = wrapIndex(vPix_, texH_);
                            hit_.light = light_;
                            hit_.lightTable = table_;
                            hit_.depth = depth_;
                            if (!resolved.missing) {
                                const std::size_t offset_ = static_cast<std::size_t>(uIndex_) *
                                                                static_cast<std::size_t>(texH_) +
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

                const int ceilPix_ = firstCoveredPixel(ceilY_);
                const int floorPix_ = firstCoveredPixel(floorY_);
                const int spanTop_ = std::min(ceilPix_, floorPix_);
                const int spanBot_ = std::max(ceilPix_, floorPix_);
                const int fillCeil0_ = clip_.top;
                const int fillCeil1_ = std::min(clip_.bottom, spanTop_);
                const int fillFloor0_ = std::max(clip_.top, spanBot_);
                const int fillFloor1_ = clip_.bottom;
                if (fillCeil0_ < fillCeil1_) {
                    recordInterval_(x_, fillCeil0_, fillCeil1_, sector_.ceilingHeight, light_,
                                    sectorId_, ceilTexels_, ceilTexW_, ceilTexH_, skyCeil_, true);
                }
                if (fillFloor0_ < fillFloor1_) {
                    recordInterval_(x_, fillFloor0_, fillFloor1_, sector_.floorHeight, light_,
                                    sectorId_, floorTexels_, floorTexW_, floorTexH_, skyFloor_,
                                    false);
                }

                auto recordSkyUpper_ = [&](int y0, int y1) {
                    int draw0_ = std::max({wallTop_, clip_.top, ceilPix_});
                    int draw1_ = std::min({wallBot_, clip_.bottom, y1});
                    draw0_ = std::max(draw0_, y0);
                    if (draw0_ < draw1_) {
                        recordInterval_(x_, draw0_, draw1_, sector_.ceilingHeight, light_,
                                        sectorId_, scene.skyTexels(), scene.skyWidth(),
                                        scene.skyHeight(), true, true, false);
                        Occluder skyOcc_;
                        skyOcc_.depth = depth_;
                        skyOcc_.y0 = std::max(draw0_, 0);
                        skyOcc_.y1 = std::min(draw1_, height_);
                        if (skyOcc_.y0 < skyOcc_.y1) {
                            m_occluders[static_cast<std::size_t>(x_)].push_back(skyOcc_);
                        }
                    }
                };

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
                                recordSkyUpper_(ceilPix_, upperBot_);
                            } else {
                                const double pegZ_ = upperUnpeg_ ? frontCeil_ : backCeil_;
                                drawTextured_(ceilPix_, upperBot_, resolved_.upper, pegZ_,
                                              !upperUnpeg_, SurfaceKind::Upper);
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
                        recordSkyUpper_(ceilPix_, upperBot_);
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
                if (!resolved_.middle.absent) {
                    const int openTop_ = firstCoveredPixel(
                        screenYOf(openingTop_, camera.z, depth_, height_, focal_));
                    const int openBot_ = firstCoveredPixel(
                        screenYOf(openingBottom_, camera.z, depth_, height_, focal_));
                    int mask0_ = std::max({clip_.top, wallTop_, std::min(openTop_, openBot_)});
                    int mask1_ = std::min({clip_.bottom, wallBot_, std::max(openTop_, openBot_)});
                    if (mask0_ < mask1_) {
                        const Graphics::WallTexture& texture_ = resolved_.middle.texture != nullptr
                                                                    ? *resolved_.middle.texture
                                                                    : scene.fallbackTexture();
                        if (texture_.width() > 0 && texture_.height() > 0) {
                            const bool lowerUnpeg_ = (line_.flags & kLinedefLowerUnpegged) != 0;
                            MaskedFragment frag_;
                            frag_.depth = depth_;
                            frag_.x = x_;
                            frag_.y0 = mask0_;
                            frag_.y1 = mask1_;
                            frag_.uIndex = wrapIndex(u_, texture_.width());
                            frag_.linedef = static_cast<int>(seg_.linedef);
                            frag_.side = seg_.direction == 0 ? 0 : 1;
                            frag_.sector = sectorId_;
                            frag_.light = light_;
                            frag_.pegZ = lowerUnpeg_ ? openingBottom_ : openingTop_;
                            frag_.yOffset = static_cast<double>(sidedef_.yOffset);
                            frag_.fromBottom = lowerUnpeg_;
                            frag_.wall = &texture_;
                            frag_.kind = resolved_.middle.missing ? SurfaceKind::Fallback
                                                                  : SurfaceKind::Masked;
                            m_columnFragments[static_cast<std::size_t>(x_)].push_back(
                                static_cast<int>(m_fragments.size()));
                            m_fragments.push_back(frag_);
                        }
                    }
                }
                if (clip_.top >= clip_.bottom) {
                    ++closed_;
                }
            }
        }
    }

    stats_.wallMs = millisSince(wallStart_);
    const auto planeStart_ = std::chrono::steady_clock::now();

    const double yawRad_ = camera.yaw * (std::numbers::pi / 180.0);
    const double cosYaw_ = std::cos(yawRad_);
    const double sinYaw_ = std::sin(yawRad_);
    const RasterForge::ColorTable& skyColors_ = scene.litColors(0);

    auto skySample_ = [&](int x, int y, int& texelU, int& texelV) {
        const double offset_ = (static_cast<double>(x) + 0.5) - static_cast<double>(width_) * 0.5;
        const double angle_ = camera.yaw - std::atan(offset_ / focal_) * (180.0 / std::numbers::pi);
        const double u_ = angle_ * (static_cast<double>(kSkyRepeat) *
                                    static_cast<double>(scene.skyWidth()) / 360.0);
        const double v_ = (static_cast<double>(y) + 0.5) * static_cast<double>(scene.skyHeight()) /
                          static_cast<double>(height_);
        texelU = wrapIndex(u_, scene.skyWidth());
        texelV = wrapIndex(v_, scene.skyHeight());
    };

    for (std::size_t planeIndex_ = 0; planeIndex_ < m_planeCount; ++planeIndex_) {
        const VisPlane& plane_ = m_planes[planeIndex_];
        if (plane_.minX > plane_.maxX || plane_.texels == nullptr || plane_.texWidth <= 0 ||
            plane_.texHeight <= 0) {
            continue;
        }
        int minY_ = height_;
        int maxY_ = 0;
        for (int x_ = plane_.minX; x_ <= plane_.maxX; ++x_) {
            const int top_ = plane_.top[static_cast<std::size_t>(x_)];
            if (top_ < 0) {
                continue;
            }
            minY_ = std::min(minY_, top_);
            maxY_ = std::max(maxY_, plane_.bottom[static_cast<std::size_t>(x_)]);
        }
        for (int y_ = minY_; y_ < maxY_; ++y_) {
            int x_ = plane_.minX;
            while (x_ <= plane_.maxX) {
                const int top_ = plane_.top[static_cast<std::size_t>(x_)];
                const int bot_ = plane_.bottom[static_cast<std::size_t>(x_)];
                if (top_ < 0 || y_ < top_ || y_ >= bot_) {
                    ++x_;
                    continue;
                }
                const int startX_ = x_;
                ++x_;
                while (x_ <= plane_.maxX) {
                    const int nextTop_ = plane_.top[static_cast<std::size_t>(x_)];
                    const int nextBot_ = plane_.bottom[static_cast<std::size_t>(x_)];
                    if (nextTop_ < 0 || y_ < nextTop_ || y_ >= nextBot_) {
                        break;
                    }
                    ++x_;
                }
                const int endX_ = x_;
                ++stats_.spanCount;

                if (plane_.sky) {
                    const RasterForge::ColorTable& colors_ = skyColors_;
                    std::uint8_t* dest_ = framebuffer.pixels() +
                                          (static_cast<std::size_t>(y_) *
                                               static_cast<std::size_t>(framebuffer.pitchPixels()) +
                                           static_cast<std::size_t>(startX_)) *
                                              4u;
                    for (int sx_ = startX_; sx_ < endX_; ++sx_) {
                        int texelU_ = 0;
                        int texelV_ = 0;
                        skySample_(sx_, y_, texelU_, texelV_);
                        const std::size_t texel_ = static_cast<std::size_t>(texelV_) *
                                                       static_cast<std::size_t>(plane_.texWidth) +
                                                   static_cast<std::size_t>(texelU_);
                        const RasterForge::Color color_ = colors_[plane_.texels[texel_]];
                        dest_[0] = color_.r;
                        dest_[1] = color_.g;
                        dest_[2] = color_.b;
                        dest_[3] = color_.a;
                        notePixel(m_coverage, width_, height_, sx_, y_, stats_);
                        ++stats_.pixelsWritten;
                        ++stats_.skyPixels;
                        if (hits != nullptr) {
                            SurfaceHit hit_;
                            hit_.kind = SurfaceKind::Sky;
                            hit_.sector = plane_.sector;
                            hit_.texelU = texelU_;
                            hit_.texelV = texelV_;
                            hit_.light = plane_.light;
                            hit_.lightTable = 0;
                            const double skyDy_ = static_cast<double>(height_) * 0.5 -
                                                  (static_cast<double>(y_) + 0.5);
                            if (std::abs(skyDy_) > kHorizonEps) {
                                hit_.depth = (static_cast<double>(plane_.height) - camera.z) *
                                             focal_ / skyDy_;
                            }
                            writeHit(hits, width_, height_, sx_, y_, hit_);
                        }
                        if (sx_ + 1 < endX_) {
                            dest_ += 4;
                        }
                    }
                    continue;
                }

                const double screenY_ = static_cast<double>(y_) + 0.5;
                const double dy_ = static_cast<double>(height_) * 0.5 - screenY_;
                double depth_ = 0.0;
                if (std::abs(dy_) > kHorizonEps) {
                    depth_ = (static_cast<double>(plane_.height) - camera.z) * focal_ / dy_;
                }
                if (!(depth_ > 0.0) || !std::isfinite(depth_)) {
                    // Edge-on or horizon rows still receive a deterministic
                    // fallback so recorded coverage is never left as background.
                    depth_ = kCoverageNear;
                }
                const int table_ = scene.lightTableForDistance(plane_.light, depth_);
                const RasterForge::ColorTable& colors_ = scene.litColors(table_);
                const double camX0_ =
                    ((static_cast<double>(startX_) + 0.5) - static_cast<double>(width_) * 0.5) /
                    focal_ * depth_;
                const double worldX0_ = camera.x + depth_ * cosYaw_ + camX0_ * sinYaw_;
                const double worldY0_ = camera.y + depth_ * sinYaw_ - camX0_ * cosYaw_;
                const double camStep_ = depth_ / focal_;
                const double u_ = worldX0_;
                const double v_ = -worldY0_;
                const double uStep_ = camStep_ * sinYaw_;
                const double vStep_ = camStep_ * cosYaw_;
                RasterForge::TextureSpanView span_;
                span_.width = plane_.texWidth;
                span_.height = plane_.texHeight;
                span_.indices = plane_.texels;
                const int wrote_ =
                    RasterForge::drawTextureSpan(framebuffer, y_, startX_, endX_, span_, u_, v_,
                                                 uStep_, vStep_, colors_, kUncovered);
                stats_.pixelsWritten += static_cast<std::size_t>(wrote_);
                stats_.planePixels += static_cast<std::size_t>(wrote_);
                for (int sx_ = startX_; sx_ < endX_; ++sx_) {
                    notePixel(m_coverage, width_, height_, sx_, y_, stats_);
                    if (hits != nullptr) {
                        const double camX_ =
                            ((static_cast<double>(sx_) + 0.5) - static_cast<double>(width_) * 0.5) /
                            focal_ * depth_;
                        const double worldX_ = camera.x + depth_ * cosYaw_ + camX_ * sinYaw_;
                        const double worldY_ = camera.y + depth_ * sinYaw_ - camX_ * cosYaw_;
                        SurfaceHit hit_;
                        hit_.kind = plane_.ceiling ? SurfaceKind::Ceiling : SurfaceKind::Floor;
                        hit_.sector = plane_.sector;
                        hit_.texelU = wrapIndex(worldX_, plane_.texWidth);
                        hit_.texelV = wrapIndex(-worldY_, plane_.texHeight);
                        hit_.light = plane_.light;
                        hit_.lightTable = table_;
                        hit_.depth = depth_;
                        writeHit(hits, width_, height_, sx_, y_, hit_);
                    }
                }
            }
        }
    }

    stats_.planeMs = millisSince(planeStart_);
    const auto spriteStart_ = std::chrono::steady_clock::now();

    for (std::size_t spriteIndex_ = 0; spriteIndex_ < scene.sprites().size(); ++spriteIndex_) {
        const SpriteInstance& sprite_ = scene.sprites()[spriteIndex_];
        if (sprite_.def < 0 || sprite_.def >= static_cast<int>(scene.spriteDefs().size())) {
            continue;
        }
        const View::CameraPoint cam_ = View::worldToCamera(camera, sprite_.x, sprite_.y, sprite_.z);
        if (!(cam_.depth > kCoverageNear) || !std::isfinite(cam_.depth)) {
            continue;
        }
        const double viewAngle_ =
            std::atan2(camera.y - sprite_.y, camera.x - sprite_.x) * (180.0 / std::numbers::pi);
        const ResolvedSpriteFrame* frame_ =
            scene.selectSpriteFrame(sprite_.def, sprite_.frame, viewAngle_, sprite_.angle);
        if (frame_ == nullptr) {
            continue;
        }
        const ResolvedSpriteImage* image_ = scene.spriteImage(frame_->image);
        if (image_ == nullptr || image_->width <= 0 || image_->height <= 0) {
            continue;
        }
        const ResolvedSpriteDef& def_ = scene.spriteDefs()[static_cast<std::size_t>(sprite_.def)];
        const double worldW_ =
            def_.worldWidth > 0.0 ? def_.worldWidth : static_cast<double>(image_->width);
        const double worldH_ =
            def_.worldHeight > 0.0 ? def_.worldHeight : static_cast<double>(image_->height);
        const double scaleX_ = worldW_ / static_cast<double>(image_->width);
        const double scaleZ_ = worldH_ / static_cast<double>(image_->height);
        const double originX_ =
            frame_->mirror
                ? (static_cast<double>(image_->width) - static_cast<double>(image_->leftOffset)) *
                      scaleX_
                : static_cast<double>(image_->leftOffset) * scaleX_;
        const double originZ_ = static_cast<double>(image_->topOffset) * scaleZ_;
        const double leftCam_ = cam_.x - originX_;
        const double rightCam_ = leftCam_ + worldW_;
        const double topZ_ = sprite_.z + originZ_;
        const double botZ_ = topZ_ - worldH_;
        const double leftX_ = static_cast<double>(width_) * 0.5 + (leftCam_ / cam_.depth) * focal_;
        const double rightX_ =
            static_cast<double>(width_) * 0.5 + (rightCam_ / cam_.depth) * focal_;
        const double topY_ = screenYOf(topZ_, camera.z, cam_.depth, height_, focal_);
        const double botY_ = screenYOf(botZ_, camera.z, cam_.depth, height_, focal_);
        int firstX_ = firstCoveredPixel(std::min(leftX_, rightX_));
        int endX_ = firstCoveredPixel(std::max(leftX_, rightX_));
        int firstY_ = firstCoveredPixel(std::min(topY_, botY_));
        int endY_ = firstCoveredPixel(std::max(topY_, botY_));
        if (firstX_ < 0) {
            firstX_ = 0;
        }
        if (endX_ > width_) {
            endX_ = width_;
        }
        if (firstY_ < 0) {
            firstY_ = 0;
        }
        if (endY_ > height_) {
            endY_ = height_;
        }
        if (firstX_ >= endX_ || firstY_ >= endY_) {
            continue;
        }
        int light_ = 255;
        int sectorId_ = -1;
        if (const auto sector_ = Map::findSector(level_, sprite_.x, sprite_.y)) {
            sectorId_ = static_cast<int>(*sector_);
            if (*sector_ < level_.sectors().size()) {
                light_ = static_cast<int>(level_.sectors()[*sector_].lightLevel);
            }
        }
        const bool fullBright_ = sprite_.fullBright || frame_->fullBright;
        for (int x_ = firstX_; x_ < endX_; ++x_) {
            const double sampleX_ = static_cast<double>(x_) + 0.5;
            const double denom_ = rightX_ - leftX_;
            if (std::abs(denom_) < 1.0e-12) {
                continue;
            }
            double u_ = (sampleX_ - leftX_) / denom_ * static_cast<double>(image_->width);
            int uIndex_ = static_cast<int>(std::floor(u_));
            if (uIndex_ < 0) {
                uIndex_ = 0;
            }
            if (uIndex_ >= image_->width) {
                uIndex_ = image_->width - 1;
            }
            if (frame_->mirror) {
                uIndex_ = image_->width - 1 - uIndex_;
            }
            MaskedFragment frag_;
            frag_.depth = cam_.depth;
            frag_.x = x_;
            frag_.y0 = firstY_;
            frag_.y1 = endY_;
            frag_.uIndex = uIndex_;
            frag_.sector = sectorId_;
            frag_.light = light_;
            frag_.sprite = static_cast<int>(spriteIndex_);
            frag_.spriteFrag = true;
            frag_.fullBright = fullBright_;
            frag_.mirror = frame_->mirror;
            frag_.image = image_;
            frag_.kind = SurfaceKind::Sprite;
            const double zTop_ =
                worldZOf(static_cast<double>(firstY_) + 0.5, camera.z, cam_.depth, height_, focal_);
            frag_.v0 = ((topZ_ - zTop_) / scaleZ_);
            frag_.vStep = (cam_.depth / focal_) / scaleZ_;
            m_columnFragments[static_cast<std::size_t>(x_)].push_back(
                static_cast<int>(m_fragments.size()));
            m_fragments.push_back(frag_);
        }
    }
    stats_.spriteMs = millisSince(spriteStart_);

    const auto maskedStart_ = std::chrono::steady_clock::now();
    if (m_fragments.empty()) {
        stats_.maskedMs = millisSince(maskedStart_);
        stats_.cpuMs = millisSince(cpuStart_);
        return;
    }
    if (static_cast<int>(m_nearDepth.size()) != height_) {
        m_nearDepth.assign(static_cast<std::size_t>(height_),
                           std::numeric_limits<double>::infinity());
    }

    auto spriteTexelV_ = [](const MaskedFragment& frag, int y, int& texelV) {
        if (frag.image == nullptr || !std::isfinite(frag.v0) || !std::isfinite(frag.vStep)) {
            return false;
        }
        const double v_ = frag.v0 + static_cast<double>(y - frag.y0) * frag.vStep;
        if (!std::isfinite(v_) || v_ < 0.0 || v_ >= static_cast<double>(frag.image->height)) {
            return false;
        }
        texelV = static_cast<int>(v_);
        return texelV >= 0 && texelV < frag.image->height;
    };

    for (int x_ = 0; x_ < width_; ++x_) {
        std::vector<int>& column_ = m_columnFragments[static_cast<std::size_t>(x_)];
        if (column_.empty()) {
            continue;
        }
        std::fill(m_nearDepth.begin(), m_nearDepth.end(), std::numeric_limits<double>::infinity());
        for (const Occluder& occ_ : m_occluders[static_cast<std::size_t>(x_)]) {
            const int y0_ = std::max(occ_.y0, 0);
            const int y1_ = std::min(occ_.y1, height_);
            for (int y_ = y0_; y_ < y1_; ++y_) {
                m_nearDepth[static_cast<std::size_t>(y_)] =
                    std::min(m_nearDepth[static_cast<std::size_t>(y_)], occ_.depth);
            }
        }
        for (const PlaneOccluder& plane_ : m_planeOccluders[static_cast<std::size_t>(x_)]) {
            if (!plane_.used) {
                continue;
            }
            const int y0_ = std::max(plane_.y0, 0);
            const int y1_ = std::min(plane_.y1, height_);
            for (int y_ = y0_; y_ < y1_; ++y_) {
                const double screenY_ = static_cast<double>(y_) + 0.5;
                const double dy_ = static_cast<double>(height_) * 0.5 - screenY_;
                if (std::abs(dy_) <= kHorizonEps) {
                    continue;
                }
                const double planeDepth_ =
                    (static_cast<double>(plane_.height) - camera.z) * focal_ / dy_;
                if (planeDepth_ > 0.0 && std::isfinite(planeDepth_)) {
                    m_nearDepth[static_cast<std::size_t>(y_)] =
                        std::min(m_nearDepth[static_cast<std::size_t>(y_)], planeDepth_);
                }
            }
        }
        std::sort(column_.begin(), column_.end(), [&](int a, int b) {
            const MaskedFragment& fa_ = m_fragments[static_cast<std::size_t>(a)];
            const MaskedFragment& fb_ = m_fragments[static_cast<std::size_t>(b)];
            if (fa_.depth != fb_.depth) {
                return fa_.depth > fb_.depth;
            }
            if (fa_.spriteFrag != fb_.spriteFrag) {
                return !fa_.spriteFrag && fb_.spriteFrag;
            }
            return a < b;
        });
        for (int index_ : column_) {
            const MaskedFragment& frag_ = m_fragments[static_cast<std::size_t>(index_)];
            const int table_ =
                frag_.fullBright ? 0 : scene.lightTableForDistance(frag_.light, frag_.depth);
            const RasterForge::ColorTable& colors_ = scene.litColors(table_);
            int y0_ = std::max(frag_.y0, 0);
            int y1_ = std::min(frag_.y1, height_);
            int y_ = y0_;
            while (y_ < y1_) {
                if (m_nearDepth[static_cast<std::size_t>(y_)] + kOccludeEps < frag_.depth) {
                    ++y_;
                    continue;
                }
                const int run0_ = y_;
                ++y_;
                while (y_ < y1_ &&
                       !(m_nearDepth[static_cast<std::size_t>(y_)] + kOccludeEps < frag_.depth)) {
                    ++y_;
                }
                const int run1_ = y_;
                RasterForge::TextureColumnView columnView_;
                double v_ = 0.0;
                double vStep_ = 0.0;
                int draw0_ = run0_;
                int draw1_ = run1_;
                if (frag_.spriteFrag && frag_.image != nullptr) {
                    while (draw0_ < draw1_) {
                        int texelV_ = 0;
                        if (spriteTexelV_(frag_, draw0_, texelV_)) {
                            break;
                        }
                        ++draw0_;
                    }
                    while (draw1_ > draw0_) {
                        int texelV_ = 0;
                        if (spriteTexelV_(frag_, draw1_ - 1, texelV_)) {
                            break;
                        }
                        --draw1_;
                    }
                    if (draw0_ >= draw1_) {
                        continue;
                    }
                    columnView_.height = frag_.image->height;
                    columnView_.indices = frag_.image->pixels.data() +
                                          static_cast<std::size_t>(frag_.uIndex) *
                                              static_cast<std::size_t>(frag_.image->height);
                    columnView_.coverage = frag_.image->coverage.data() +
                                           static_cast<std::size_t>(frag_.uIndex) *
                                               static_cast<std::size_t>(frag_.image->height);
                    v_ = frag_.v0 + static_cast<double>(draw0_ - frag_.y0) * frag_.vStep;
                    vStep_ = frag_.vStep;
                } else if (frag_.wall != nullptr && frag_.wall->height() > 0) {
                    const int texH_ = frag_.wall->height();
                    columnView_.height = texH_;
                    columnView_.indices =
                        frag_.wall->pixels().data() +
                        static_cast<std::size_t>(frag_.uIndex) * static_cast<std::size_t>(texH_);
                    columnView_.coverage =
                        frag_.wall->coverage().data() +
                        static_cast<std::size_t>(frag_.uIndex) * static_cast<std::size_t>(texH_);
                    const double zTop_ = worldZOf(static_cast<double>(draw0_) + 0.5, camera.z,
                                                  frag_.depth, height_, focal_);
                    v_ = textureV(zTop_, frag_.pegZ, frag_.yOffset, frag_.fromBottom, texH_);
                    vStep_ = frag_.depth / focal_;
                } else {
                    continue;
                }
                const int wrote_ = RasterForge::drawMaskedTextureColumn(
                    framebuffer, x_, draw0_, draw1_, columnView_, v_, vStep_, colors_);
                stats_.pixelsWritten += static_cast<std::size_t>(wrote_);
                if (frag_.spriteFrag) {
                    stats_.spritePixels += static_cast<std::size_t>(wrote_);
                } else {
                    stats_.maskedPixels += static_cast<std::size_t>(wrote_);
                }
                for (int py_ = draw0_; py_ < draw1_; ++py_) {
                    int texelV_ = 0;
                    bool covered_ = false;
                    if (frag_.spriteFrag) {
                        if (!spriteTexelV_(frag_, py_, texelV_)) {
                            continue;
                        }
                        const std::size_t offset_ =
                            static_cast<std::size_t>(frag_.uIndex) *
                                static_cast<std::size_t>(frag_.image->height) +
                            static_cast<std::size_t>(texelV_);
                        covered_ = offset_ < frag_.image->coverage.size() &&
                                   frag_.image->coverage[offset_] != 0;
                    } else if (frag_.wall != nullptr) {
                        const int texH_ = frag_.wall->height();
                        texelV_ = wrapIndex(v_ + static_cast<double>(py_ - draw0_) * vStep_, texH_);
                        const std::size_t offset_ = static_cast<std::size_t>(frag_.uIndex) *
                                                        static_cast<std::size_t>(texH_) +
                                                    static_cast<std::size_t>(texelV_);
                        covered_ = offset_ < frag_.wall->coverage().size() &&
                                   frag_.wall->coverage()[offset_] != 0;
                    }
                    if (!covered_) {
                        continue;
                    }
                    noteMaskedPixel(m_coverage, width_, height_, x_, py_, stats_, frag_.spriteFrag);
                    if (hits != nullptr) {
                        SurfaceHit hit_;
                        hit_.kind = frag_.kind;
                        hit_.linedef = frag_.linedef;
                        hit_.side = frag_.side;
                        hit_.sector = frag_.sector;
                        hit_.texelU = frag_.uIndex;
                        hit_.texelV = texelV_;
                        hit_.light = frag_.light;
                        hit_.lightTable = table_;
                        hit_.sprite = frag_.sprite;
                        hit_.depth = frag_.depth;
                        writeHit(hits, width_, height_, x_, py_, hit_);
                    }
                }
            }
        }
    }
    stats_.maskedMs = millisSince(maskedStart_);
    stats_.cpuMs = millisSince(cpuStart_);
}

} // namespace Render
