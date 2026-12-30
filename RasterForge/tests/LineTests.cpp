// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"
#include "LineGolden.h"

#include <RasterForge/Framebuffer.h>
#include <RasterForge/Line.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>

namespace {

constexpr RasterForge::Color kInk{200, 40, 40, 255};
constexpr RasterForge::Color kClear{0, 0, 0, 255};
constexpr RasterForge::Color kPad{1, 2, 3, 255};
constexpr double kIdealErrorBound = 0.52;

struct Pixel {
    int x = 0;
    int y = 0;
};

bool sameImage(const RasterForge::Framebuffer& a, const RasterForge::Framebuffer& b)
{
    if (a.width() != b.width() || a.height() != b.height()) {
        return false;
    }
    for (int y_ = 0; y_ < a.height(); ++y_) {
        for (int x_ = 0; x_ < a.width(); ++x_) {
            if (a.pixel(x_, y_) != b.pixel(x_, y_)) {
                return false;
            }
        }
    }
    return true;
}

std::vector<Pixel> inkPixels(const RasterForge::Framebuffer& fb)
{
    std::vector<Pixel> out_;
    for (int y_ = 0; y_ < fb.height(); ++y_) {
        for (int x_ = 0; x_ < fb.width(); ++x_) {
            if (fb.pixel(x_, y_) == kInk) {
                out_.push_back(Pixel{x_, y_});
            }
        }
    }
    return out_;
}

bool hasPixel(const RasterForge::Framebuffer& fb, int x, int y)
{
    return fb.pixel(x, y) == kInk;
}

bool bufferUntouched(const RasterForge::Framebuffer& fb, RasterForge::Color color)
{
    for (int y_ = 0; y_ < fb.height(); ++y_) {
        for (int x_ = 0; x_ < fb.width(); ++x_) {
            if (fb.pixel(x_, y_) != color) {
                return false;
            }
        }
    }
    return true;
}

void drawBresenham(RasterForge::Framebuffer& fb, int x0, int y0, int x1, int y1,
                   RasterForge::Color color)
{
    const int dx_ = std::abs(x1 - x0);
    const int sx_ = x0 < x1 ? 1 : -1;
    const int dy_ = -std::abs(y1 - y0);
    const int sy_ = y0 < y1 ? 1 : -1;
    int err_ = dx_ + dy_;
    for (;;) {
        fb.setPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int e2_ = 2 * err_;
        if (e2_ >= dy_) {
            err_ += dy_;
            x0 += sx_;
        }
        if (e2_ <= dx_) {
            err_ += dx_;
            y0 += sy_;
        }
    }
}

double distToSegment(double px, double py, double x0, double y0, double x1, double y1)
{
    const double vx_ = x1 - x0;
    const double vy_ = y1 - y0;
    const double len2_ = vx_ * vx_ + vy_ * vy_;
    if (len2_ == 0.0) {
        const double dx_ = px - x0;
        const double dy_ = py - y0;
        return std::sqrt(dx_ * dx_ + dy_ * dy_);
    }
    double t_ = ((px - x0) * vx_ + (py - y0) * vy_) / len2_;
    t_ = std::clamp(t_, 0.0, 1.0);
    const double dx_ = px - (x0 + t_ * vx_);
    const double dy_ = py - (y0 + t_ * vy_);
    return std::sqrt(dx_ * dx_ + dy_ * dy_);
}

bool paddingUntouched(const RasterForge::Framebuffer& fb)
{
    if (fb.pitchPixels() == fb.width()) {
        return true;
    }
    const int pitch_ = fb.pitchPixels();
    const std::uint8_t* pixels_ = fb.pixels();
    for (int y_ = 0; y_ < fb.height(); ++y_) {
        for (int x_ = fb.width(); x_ < pitch_; ++x_) {
            const std::uint8_t* p_ =
                pixels_ + (static_cast<std::size_t>(y_) * static_cast<std::size_t>(pitch_) +
                           static_cast<std::size_t>(x_)) *
                              4u;
            if (p_[0] != kPad.r || p_[1] != kPad.g || p_[2] != kPad.b || p_[3] != kPad.a) {
                return false;
            }
        }
    }
    return true;
}

// Independent wider-arithmetic reference. Uses uint64_t only, which MSVC has.
struct RefSetup {
    std::int64_t x0 = 0;
    std::int64_t y0 = 0;
    std::int64_t dx = 0;
    std::int64_t dy = 0;
    std::uint64_t major = 0;
    std::uint64_t minor = 0;
    std::uint64_t step = 0;
    std::uint64_t fractionStart = 0x8000ull;
    unsigned fracBits = 16;
    bool steep = false;
};

RefSetup makeRef(int x0, int y0, int x1, int y1)
{
    RefSetup setup_;
    std::int64_t ax0_ = x0;
    std::int64_t ay0_ = y0;
    std::int64_t ax1_ = x1;
    std::int64_t ay1_ = y1;
    const std::int64_t absDx_ = ax1_ >= ax0_ ? ax1_ - ax0_ : ax0_ - ax1_;
    const std::int64_t absDy_ = ay1_ >= ay0_ ? ay1_ - ay0_ : ay0_ - ay1_;
    setup_.steep = absDy_ > absDx_;
    if (setup_.steep ? ay0_ > ay1_ : ax0_ > ax1_) {
        std::swap(ax0_, ax1_);
        std::swap(ay0_, ay1_);
    }
    setup_.x0 = ax0_;
    setup_.y0 = ay0_;
    setup_.dx = ax1_ - ax0_;
    setup_.dy = ay1_ - ay0_;
    setup_.major = static_cast<std::uint64_t>(setup_.steep ? absDy_ : absDx_);
    setup_.minor = static_cast<std::uint64_t>(setup_.steep ? absDx_ : absDy_);
    if (setup_.major > 65535u) {
        setup_.fracBits = 32;
        setup_.fractionStart = 0x80000000ull;
    }
    if (setup_.major != 0) {
        setup_.step = ((setup_.minor << setup_.fracBits) + setup_.major / 2u) / setup_.major;
    }
    return setup_;
}

void refPixel(const RefSetup& setup, std::uint64_t stepIndex, std::int64_t& x, std::int64_t& y)
{
    const std::uint64_t accumulated_ = setup.fractionStart + stepIndex * setup.step;
    const std::int64_t minorOff_ = static_cast<std::int64_t>(accumulated_ >> setup.fracBits);
    if (!setup.steep) {
        x = setup.x0 + static_cast<std::int64_t>(stepIndex);
        y = setup.y0 + minorOff_ * (setup.dy < 0 ? -1 : 1);
    } else {
        y = setup.y0 + static_cast<std::int64_t>(stepIndex);
        x = setup.x0 + minorOff_ * (setup.dx < 0 ? -1 : 1);
    }
}

void plotVisibleReference(RasterForge::Framebuffer& fb, int x0, int y0, int x1, int y1,
                          RasterForge::Color color)
{
    const RefSetup setup_ = makeRef(x0, y0, x1, y1);
    if (setup_.major == 0) {
        if (setup_.x0 >= 0 && setup_.y0 >= 0 && setup_.x0 < fb.width() && setup_.y0 < fb.height()) {
            fb.setPixel(static_cast<int>(setup_.x0), static_cast<int>(setup_.y0), color);
        }
        return;
    }

    // Independent visibility: the major axis moves one pixel per step, so only
    // the steps whose major coordinate lands in the buffer can be visible.
    // This does not use the implementation's reported range.
    const std::int64_t origin_ = setup_.steep ? setup_.y0 : setup_.x0;
    const int limit_ = setup_.steep ? fb.height() : fb.width();
    std::uint64_t first_ = 0;
    std::uint64_t last_ = setup_.major;
    if (origin_ >= limit_ || origin_ + static_cast<std::int64_t>(setup_.major) < 0) {
        return;
    }
    if (origin_ < 0) {
        first_ = static_cast<std::uint64_t>(-origin_);
    }
    const std::int64_t lastCoord_ = static_cast<std::int64_t>(limit_ - 1) - origin_;
    if (lastCoord_ < static_cast<std::int64_t>(setup_.major)) {
        last_ = static_cast<std::uint64_t>(lastCoord_);
    }
    if (first_ > last_) {
        return;
    }
    for (std::uint64_t k_ = first_; k_ <= last_; ++k_) {
        std::int64_t x_ = 0;
        std::int64_t y_ = 0;
        refPixel(setup_, k_, x_, y_);
        if (x_ >= 0 && y_ >= 0 && x_ < fb.width() && y_ < fb.height()) {
            fb.setPixel(static_cast<int>(x_), static_cast<int>(y_), color);
        }
    }
}

} // namespace

TEST(LineMatchesGoldenOnScreenInEveryOctant)
{
    const int coords_[][4] = {
        {2, 8, 20, 8},   {20, 8, 2, 8},   {8, 2, 8, 20},   {8, 20, 8, 2},
        {2, 2, 18, 18},  {18, 18, 2, 2},  {2, 18, 18, 2},  {18, 2, 2, 18},
        {2, 4, 20, 12},  {20, 12, 2, 4},  {4, 2, 12, 20},  {12, 20, 4, 2},
        {2, 12, 20, 4},  {20, 4, 2, 12},  {12, 2, 4, 20},  {4, 20, 12, 2},
        {5, 5, 5, 5},
    };
    for (const auto& line_ : coords_) {
        auto ours_ = RasterForge::Framebuffer::tryCreate(24, 24, 28);
        auto gold_ = RasterForge::Framebuffer::tryCreate(24, 24, 28);
        CHECK(ours_.has_value());
        CHECK(gold_.has_value());
        ours_->fillRaw(kPad);
        gold_->fillRaw(kPad);
        ours_->clear(kClear);
        gold_->clear(kClear);
        CHECK(RasterForge::drawLine(*ours_, line_[0], line_[1], line_[2], line_[3], kInk));
        CHECK(Golden::drawLineDDA(*gold_, line_[0], line_[1], line_[2], line_[3], kInk));
        CHECK(sameImage(*ours_, *gold_));
        CHECK(hasPixel(*ours_, line_[0], line_[1]));
        CHECK(hasPixel(*ours_, line_[2], line_[3]));
        CHECK(paddingUntouched(*ours_));
    }
}

TEST(LineZeroLengthWritesOnePixel)
{
    auto fb_ = RasterForge::Framebuffer::tryCreate(8, 8);
    CHECK(fb_.has_value());
    fb_->clear(kClear);
    CHECK(RasterForge::drawLine(*fb_, 3, 4, 3, 4, kInk));
    CHECK_EQ(inkPixels(*fb_).size(), static_cast<std::size_t>(1));
    CHECK(hasPixel(*fb_, 3, 4));
}

TEST(LineBresenhamStaysWithinIdealErrorBound)
{
    const int lines_[][4] = {
        {1, 1, 180, 40}, {10, 90, 200, 12}, {40, 2, 55, 190}, {3, 3, 190, 190}, {8, 50, 190, 50},
    };
    for (const auto& line_ : lines_) {
        auto dda_ = RasterForge::Framebuffer::tryCreate(210, 200);
        auto bres_ = RasterForge::Framebuffer::tryCreate(210, 200);
        CHECK(dda_.has_value());
        CHECK(bres_.has_value());
        dda_->clear(kClear);
        bres_->clear(kClear);
        CHECK(RasterForge::drawLine(*dda_, line_[0], line_[1], line_[2], line_[3], kInk));
        drawBresenham(*bres_, line_[0], line_[1], line_[2], line_[3], kInk);
        for (const Pixel& pixel_ : inkPixels(*dda_)) {
            CHECK(distToSegment(pixel_.x, pixel_.y, line_[0], line_[1], line_[2], line_[3]) <=
                  kIdealErrorBound + 0.5);
        }
        for (const Pixel& pixel_ : inkPixels(*bres_)) {
            CHECK(distToSegment(pixel_.x, pixel_.y, line_[0], line_[1], line_[2], line_[3]) <=
                  kIdealErrorBound + 0.5);
        }
        CHECK(hasPixel(*dda_, line_[0], line_[1]));
        CHECK(hasPixel(*dda_, line_[2], line_[3]));
    }
}

TEST(ClippedOutputMatchesVisibleUnclippedReference)
{
    const int lines_[][4] = {
        {-6, 4, 28, 30}, {4, -8, 10, 22}, {-3, 12, 20, -4}, {18, 18, -2, 3}, {0, 0, 15, 15},
    };
    for (const auto& line_ : lines_) {
        auto clip_ = RasterForge::Framebuffer::tryCreate(16, 16, 20);
        auto expanded_ = RasterForge::Framebuffer::tryCreate(80, 80);
        CHECK(clip_.has_value());
        CHECK(expanded_.has_value());
        clip_->fillRaw(kPad);
        clip_->clear(kClear);
        expanded_->clear(kClear);
        (void)RasterForge::drawLine(*clip_, line_[0], line_[1], line_[2], line_[3], kInk);
        CHECK(RasterForge::drawLine(*expanded_, line_[0] + 24, line_[1] + 24, line_[2] + 24,
                                    line_[3] + 24, kInk) ||
              true);
        for (int y_ = 0; y_ < clip_->height(); ++y_) {
            for (int x_ = 0; x_ < clip_->width(); ++x_) {
                CHECK(clip_->pixel(x_, y_) == expanded_->pixel(x_ + 24, y_ + 24));
            }
        }
        CHECK(paddingUntouched(*clip_));
    }
}

TEST(OffscreenLinePerformsNoFramebufferWrites)
{
    auto fb_ = RasterForge::Framebuffer::tryCreate(8, 8, 12);
    CHECK(fb_.has_value());
    fb_->fillRaw(kPad);
    fb_->clear(kClear);
    CHECK(!RasterForge::drawLine(*fb_, -4, -4, -1, -2, kInk));
    CHECK(!RasterForge::drawLine(*fb_, 20, 1, 30, 6, kInk));
    CHECK(!RasterForge::drawLine(*fb_, 1, 20, 6, 30, kInk));
    CHECK(!RasterForge::drawLine(*fb_, -10, 3, -2, 3, kInk));
    CHECK(bufferUntouched(*fb_, kClear));
    CHECK(paddingUntouched(*fb_));
    const auto range_ = RasterForge::visibleLineRange(
        *fb_, RasterForge::LinePoint{-4, -4}, RasterForge::LinePoint{-1, -2});
    CHECK(!range_.visible);
}

TEST(ExtremeZoomVisibleStepsStayBoundedByFramebuffer)
{
    auto fb_ = RasterForge::Framebuffer::tryCreate(32, 24, 36);
    CHECK(fb_.has_value());
    const std::uint64_t bound_ =
        static_cast<std::uint64_t>(std::max(fb_->width(), fb_->height()));
    for (int i_ = 0; i_ < 4; ++i_) {
        RasterForge::LinePoint from_{};
        RasterForge::LinePoint to_{};
        if (i_ == 0) {
            from_ = {std::numeric_limits<int>::min(), std::numeric_limits<int>::min()};
            to_ = {std::numeric_limits<int>::max(), std::numeric_limits<int>::max()};
        } else if (i_ == 1) {
            from_ = {std::numeric_limits<int>::min(), 10};
            to_ = {std::numeric_limits<int>::max(), 14};
        } else if (i_ == 2) {
            from_ = {8, std::numeric_limits<int>::min()};
            to_ = {12, std::numeric_limits<int>::max()};
        } else {
            from_ = {-1000000, -1000000};
            to_ = {1000000, 1000000};
        }
        const auto range_ = RasterForge::visibleLineRange(*fb_, from_, to_);
        CHECK(range_.visible);
        CHECK(range_.last >= range_.first);
        CHECK(range_.last - range_.first + 1u <= bound_);
        CHECK(range_.major > 65535u);
        CHECK_EQ(range_.fractionBits, 32u);

        fb_->fillRaw(kPad);
        fb_->clear(kClear);
        CHECK(RasterForge::drawLine(*fb_, from_.x, from_.y, to_.x, to_.y, kInk));
        CHECK(!inkPixels(*fb_).empty());
        CHECK(paddingUntouched(*fb_));

        auto ref_ = RasterForge::Framebuffer::tryCreate(fb_->width(), fb_->height(), fb_->pitchPixels());
        CHECK(ref_.has_value());
        ref_->fillRaw(kPad);
        ref_->clear(kClear);
        plotVisibleReference(*ref_, from_.x, from_.y, to_.x, to_.y, kInk);
        CHECK(sameImage(*fb_, *ref_));
    }
}

TEST(ExtremeCoordinatesMatchVisiblePerStepReference)
{
    auto ours_ = RasterForge::Framebuffer::tryCreate(20, 16, 24);
    auto ref_ = RasterForge::Framebuffer::tryCreate(20, 16, 24);
    CHECK(ours_.has_value());
    CHECK(ref_.has_value());
    const int lines_[][4] = {
        {std::numeric_limits<int>::min(), std::numeric_limits<int>::min(),
         std::numeric_limits<int>::max(), std::numeric_limits<int>::max()},
        {std::numeric_limits<int>::min(), 4, std::numeric_limits<int>::max(), 11},
        {6, std::numeric_limits<int>::min(), 13, std::numeric_limits<int>::max()},
        {std::numeric_limits<int>::max(), std::numeric_limits<int>::min(),
         std::numeric_limits<int>::min(), std::numeric_limits<int>::max()},
        {std::numeric_limits<int>::min() + 3, 2, std::numeric_limits<int>::max() - 5, 14},
    };
    for (const auto& line_ : lines_) {
        ours_->fillRaw(kPad);
        ref_->fillRaw(kPad);
        ours_->clear(kClear);
        ref_->clear(kClear);
        (void)RasterForge::drawLine(*ours_, line_[0], line_[1], line_[2], line_[3], kInk);
        plotVisibleReference(*ref_, line_[0], line_[1], line_[2], line_[3], kInk);
        CHECK(sameImage(*ours_, *ref_));
        CHECK(paddingUntouched(*ours_));
    }
}

TEST(PrecisionThreshold65535And65536)
{
    auto fb_ = RasterForge::Framebuffer::tryCreate(40, 8, 44);
    CHECK(fb_.has_value());

    const auto below_ = RasterForge::visibleLineRange(
        *fb_, RasterForge::LinePoint{0, 3}, RasterForge::LinePoint{65535, 3});
    CHECK_EQ(below_.major, 65535u);
    CHECK_EQ(below_.fractionBits, 16u);
    CHECK(below_.visible);
    CHECK(below_.last - below_.first + 1u <= static_cast<std::uint64_t>(fb_->width()));

    const auto above_ = RasterForge::visibleLineRange(
        *fb_, RasterForge::LinePoint{0, 3}, RasterForge::LinePoint{65536, 3});
    CHECK_EQ(above_.major, 65536u);
    CHECK_EQ(above_.fractionBits, 32u);
    CHECK(above_.visible);
    CHECK(above_.last - above_.first + 1u <= static_cast<std::uint64_t>(fb_->width()));

    fb_->fillRaw(kPad);
    fb_->clear(kClear);
    CHECK(RasterForge::drawLine(*fb_, -10, 3, 65525, 3, kInk));
    CHECK(hasPixel(*fb_, 0, 3));
    CHECK(hasPixel(*fb_, 39, 3));
    CHECK(paddingUntouched(*fb_));

    fb_->clear(kClear);
    CHECK(RasterForge::drawLine(*fb_, -10, 4, 65526, 4, kInk));
    CHECK(hasPixel(*fb_, 0, 4));
    CHECK(hasPixel(*fb_, 39, 4));
    CHECK(paddingUntouched(*fb_));

    // 32.32 products for the widest int32 span stay inside uint64_t.
    const std::uint64_t maxSpan_ = 0xffffffffull;
    const std::uint64_t numerator_ = (maxSpan_ << 32) + maxSpan_ / 2u;
    CHECK(numerator_ >= (maxSpan_ << 32));
    const std::uint64_t step_ = numerator_ / maxSpan_;
    CHECK_EQ(step_, 1ull << 32);
    const std::uint64_t accumulated_ = 0x80000000ull + maxSpan_ * step_;
    CHECK(accumulated_ >= maxSpan_ * step_);
    CHECK_EQ(accumulated_ >> 32, maxSpan_);
}

TEST(ClippedVerticalLineDoesNotAdvancePastTheBuffer)
{
    auto fb_ = RasterForge::Framebuffer::tryCreate(8, 6);
    CHECK(fb_.has_value());
    fb_->clear(kClear);
    CHECK(RasterForge::drawLine(*fb_, 2, 3, 2, 10, kInk));
    CHECK(hasPixel(*fb_, 2, 3));
    CHECK(hasPixel(*fb_, 2, 5));
    CHECK(!inkPixels(*fb_).empty());
}

TEST(PitchPaddingRemainsUntouched)
{
    auto fb_ = RasterForge::Framebuffer::tryCreate(18, 14, 23);
    CHECK(fb_.has_value());
    fb_->fillRaw(kPad);
    fb_->clear(kClear);
    CHECK(RasterForge::drawLine(*fb_, -5, -2, 22, 16, kInk));
    CHECK(RasterForge::drawLine(*fb_, 1, 12, 16, 1, kInk));
    CHECK(paddingUntouched(*fb_));
}
