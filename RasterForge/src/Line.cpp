// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Line.h>

#include <cstddef>
#include <cstdint>
#include <utility>

namespace RasterForge {
namespace {

// Line DDA by Ervin Ashley. Canonical direction, rounded step, fraction
// starting at half a unit, masked carry, and a final write after the loop.
//
// Changes from the supplied function, and why:
// - Differences use 64-bit math so int32 extremes cannot overflow std::abs.
// - Endpoints may lie outside the buffer. The original accumulator is advanced
//   to the first visible step; clipped endpoints are never used to rebuild the
//   slope, so the line does not shift while panning.
// - Visible steps are solved arithmetically from both axes. The loop then
//   runs only across the framebuffer, not across a huge off-screen major axis.
// - major > 65535 uses the same loop with 32.32 fixed point. For every pair of
//   int32 endpoints the 32.32 products fit in uint64_t, and the rounded step
//   still reaches the far endpoint.
// - Literal 4s are kBytesPerPixel. Locals follow the repo suffix convention.
// - The return value is true when any pixel was written, including a clipped
//   line that still intersects the buffer.

constexpr std::uint64_t kMajor16Limit = 65535u;

[[nodiscard]] std::int64_t absDiff(std::int32_t a, std::int32_t b)
{
    const std::int64_t delta_ = static_cast<std::int64_t>(a) - static_cast<std::int64_t>(b);
    return delta_ < 0 ? -delta_ : delta_;
}

struct DdaSetup {
    std::int64_t x0 = 0;
    std::int64_t y0 = 0;
    std::int64_t dx = 0;
    std::int64_t dy = 0;
    std::uint64_t major = 0;
    std::uint64_t minor = 0;
    std::uint64_t step = 0;
    std::uint64_t fractionStart = 0x8000ull;
    std::uint64_t fractionMask = 0xffffull;
    unsigned fracBits = 16;
    bool steep = false;
    int minorSign = 1;
};

[[nodiscard]] DdaSetup makeSetup(LinePoint from, LinePoint to)
{
    DdaSetup setup_;
    std::int64_t x0_ = from.x;
    std::int64_t y0_ = from.y;
    std::int64_t x1_ = to.x;
    std::int64_t y1_ = to.y;
    const std::int64_t absDx_ = absDiff(to.x, from.x);
    const std::int64_t absDy_ = absDiff(to.y, from.y);
    setup_.steep = absDy_ > absDx_;
    if (setup_.steep ? y0_ > y1_ : x0_ > x1_) {
        std::swap(x0_, x1_);
        std::swap(y0_, y1_);
    }
    setup_.x0 = x0_;
    setup_.y0 = y0_;
    setup_.dx = x1_ - x0_;
    setup_.dy = y1_ - y0_;
    setup_.major = static_cast<std::uint64_t>(setup_.steep ? absDy_ : absDx_);
    setup_.minor = static_cast<std::uint64_t>(setup_.steep ? absDx_ : absDy_);
    setup_.minorSign = setup_.steep ? (setup_.dx < 0 ? -1 : 1) : (setup_.dy < 0 ? -1 : 1);
    if (setup_.major > kMajor16Limit) {
        setup_.fracBits = 32;
        setup_.fractionStart = 0x80000000ull;
        setup_.fractionMask = 0xffffffffull;
    }
    if (setup_.major != 0) {
        // 16.16 and 32.32 numerators both fit in uint64_t for int32 endpoints.
        const std::uint64_t numerator_ =
            (setup_.minor << setup_.fracBits) + (setup_.major / 2u);
        setup_.step = numerator_ / setup_.major;
    }
    return setup_;
}

[[nodiscard]] std::uint64_t minorOffsetAt(const DdaSetup& setup, std::uint64_t stepIndex)
{
    const std::uint64_t accumulated_ = setup.fractionStart + stepIndex * setup.step;
    return accumulated_ >> setup.fracBits;
}

void pixelAt(const DdaSetup& setup, std::uint64_t stepIndex, std::int64_t& x, std::int64_t& y)
{
    const std::int64_t minorOff_ = static_cast<std::int64_t>(minorOffsetAt(setup, stepIndex));
    if (!setup.steep) {
        x = setup.x0 + static_cast<std::int64_t>(stepIndex);
        y = setup.y0 + minorOff_ * setup.minorSign;
    } else {
        y = setup.y0 + static_cast<std::int64_t>(stepIndex);
        x = setup.x0 + minorOff_ * setup.minorSign;
    }
}

[[nodiscard]] bool inBuffer(const Framebuffer& dest, std::int64_t x, std::int64_t y)
{
    return x >= 0 && y >= 0 && x < dest.width() && y < dest.height();
}

// First k with minorOffset(k) >= target. target is already clamped to the
// line's minor extent. step == 0 is handled by the caller.
[[nodiscard]] std::uint64_t firstStepForMinorAtLeast(const DdaSetup& setup, std::uint64_t target)
{
    if (target == 0 || setup.step == 0) {
        return 0;
    }
    const std::uint64_t threshold_ = target << setup.fracBits;
    if (setup.fractionStart >= threshold_) {
        return 0;
    }
    const std::uint64_t need_ = threshold_ - setup.fractionStart;
    return (need_ + setup.step - 1u) / setup.step;
}

// Last k with minorOffset(k) <= target. target is already clamped.
[[nodiscard]] std::uint64_t lastStepForMinorAtMost(const DdaSetup& setup, std::uint64_t target)
{
    if (setup.step == 0 || target >= setup.minor) {
        return setup.major;
    }
    const std::uint64_t limit_ = ((target + 1u) << setup.fracBits) - 1u;
    if (limit_ < setup.fractionStart) {
        return 0;
    }
    const std::uint64_t k_ = (limit_ - setup.fractionStart) / setup.step;
    return k_ > setup.major ? setup.major : k_;
}

[[nodiscard]] bool majorAxisRange(std::int64_t origin, std::uint64_t major, int limit,
                                  std::uint64_t& first, std::uint64_t& last)
{
    if (limit <= 0) {
        return false;
    }
    if (origin >= limit) {
        return false;
    }
    if (origin + static_cast<std::int64_t>(major) < 0) {
        return false;
    }
    first = 0;
    last = major;
    if (origin < 0) {
        first = static_cast<std::uint64_t>(-origin);
    }
    const std::int64_t lastCoord_ = static_cast<std::int64_t>(limit - 1) - origin;
    if (lastCoord_ < static_cast<std::int64_t>(major)) {
        last = static_cast<std::uint64_t>(lastCoord_);
    }
    return first <= last;
}

[[nodiscard]] bool minorAxisRange(const DdaSetup& setup, std::int64_t origin, int limit,
                                  std::uint64_t& first, std::uint64_t& last)
{
    if (limit <= 0) {
        return false;
    }
    if (setup.step == 0 || setup.minorSign == 0) {
        return origin >= 0 && origin < limit;
    }

    std::int64_t offLo_ = 0;
    std::int64_t offHi_ = static_cast<std::int64_t>(setup.minor);
    if (setup.minorSign > 0) {
        if (origin < 0) {
            offLo_ = -origin;
        }
        const std::int64_t maxOff_ = static_cast<std::int64_t>(limit - 1) - origin;
        if (maxOff_ < offHi_) {
            offHi_ = maxOff_;
        }
    } else {
        if (origin >= limit) {
            offLo_ = origin - static_cast<std::int64_t>(limit) + 1;
        }
        if (origin < offHi_) {
            offHi_ = origin;
        }
    }

    if (offLo_ < 0) {
        offLo_ = 0;
    }
    if (offHi_ > static_cast<std::int64_t>(setup.minor)) {
        offHi_ = static_cast<std::int64_t>(setup.minor);
    }
    if (offLo_ > offHi_ || offHi_ < 0 || offLo_ > static_cast<std::int64_t>(setup.minor)) {
        return false;
    }

    first = firstStepForMinorAtLeast(setup, static_cast<std::uint64_t>(offLo_));
    last = lastStepForMinorAtMost(setup, static_cast<std::uint64_t>(offHi_));
    return first <= last && first <= setup.major;
}

[[nodiscard]] bool computeVisibleRange(const Framebuffer& dest, const DdaSetup& setup,
                                       std::uint64_t& first, std::uint64_t& last)
{
    if (dest.width() <= 0 || dest.height() <= 0) {
        return false;
    }
    if (setup.major == 0) {
        if (!inBuffer(dest, setup.x0, setup.y0)) {
            return false;
        }
        first = 0;
        last = 0;
        return true;
    }

    std::uint64_t majorFirst_ = 0;
    std::uint64_t majorLast_ = 0;
    std::uint64_t minorFirst_ = 0;
    std::uint64_t minorLast_ = 0;
    const bool majorOk_ =
        setup.steep ? majorAxisRange(setup.y0, setup.major, dest.height(), majorFirst_, majorLast_)
                    : majorAxisRange(setup.x0, setup.major, dest.width(), majorFirst_, majorLast_);
    if (!majorOk_) {
        return false;
    }
    const bool minorOk_ =
        setup.steep ? minorAxisRange(setup, setup.x0, dest.width(), minorFirst_, minorLast_)
                    : minorAxisRange(setup, setup.y0, dest.height(), minorFirst_, minorLast_);
    if (!minorOk_) {
        if (setup.step == 0) {
            return false;
        }
        return false;
    }

    first = majorFirst_ > minorFirst_ ? majorFirst_ : minorFirst_;
    last = majorLast_ < minorLast_ ? majorLast_ : minorLast_;
    if (setup.step == 0) {
        first = majorFirst_;
        last = majorLast_;
    }
    return first <= last;
}

void writePixel(std::uint8_t* pixel, Color color)
{
    pixel[0] = color.r;
    pixel[1] = color.g;
    pixel[2] = color.b;
    pixel[3] = color.a;
}

bool drawFixedPointDda(Framebuffer& dest, LinePoint from, LinePoint to, Color color)
{
    if (dest.width() <= 0 || dest.height() <= 0 || dest.pixels() == nullptr) {
        return false;
    }

    const DdaSetup setup_ = makeSetup(from, to);
    std::uint64_t first_ = 0;
    std::uint64_t last_ = 0;
    if (!computeVisibleRange(dest, setup_, first_, last_)) {
        return false;
    }

    if (setup_.major == 0) {
        dest.setPixel(static_cast<int>(setup_.x0), static_cast<int>(setup_.y0), color);
        return true;
    }

    std::int64_t x_ = 0;
    std::int64_t y_ = 0;
    pixelAt(setup_, first_, x_, y_);
    if (!inBuffer(dest, x_, y_)) {
        return false;
    }

    const std::uint64_t accumulated_ = setup_.fractionStart + first_ * setup_.step;
    std::uint64_t fraction_ = accumulated_ & setup_.fractionMask;

    const std::ptrdiff_t pitch_ = dest.pitchBytes();
    const std::ptrdiff_t majorStep_ = setup_.steep ? pitch_ : kBytesPerPixel;
    const std::ptrdiff_t minorStep_ =
        setup_.steep ? (setup_.dx < 0 ? -kBytesPerPixel : kBytesPerPixel)
                     : (setup_.dy < 0 ? -pitch_ : pitch_);
    auto* pixel_ = dest.pixels() + y_ * pitch_ + x_ * kBytesPerPixel;
    bool wrote_ = false;

    // One loop, parameterised by fraction width. Entered at the first visible
    // step of the original unclipped accumulator. Advance only while another
    // visible pixel remains, then write the last visible pixel after the loop
    // so the pointer never steps past the allocation.
    for (std::uint64_t i_ = first_; i_ < last_; ++i_) {
        writePixel(pixel_, color);
        wrote_ = true;
        fraction_ += setup_.step;
        const auto carry_ = static_cast<std::ptrdiff_t>(fraction_ >> setup_.fracBits);
        fraction_ &= setup_.fractionMask;
        pixel_ += majorStep_ + (minorStep_ & -carry_);
    }
    writePixel(pixel_, color);
    wrote_ = true;
    return wrote_;
}

} // namespace

bool drawLine(Framebuffer& dest, LinePoint from, LinePoint to, Color color, LineAlgorithm algorithm)
{
    switch (algorithm) {
    case LineAlgorithm::FixedPointDda:
        return drawFixedPointDda(dest, from, to, color);
    }
    return false;
}

bool drawLine(Framebuffer& dest, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1,
              Color color, LineAlgorithm algorithm)
{
    return drawLine(dest, LinePoint{x0, y0}, LinePoint{x1, y1}, color, algorithm);
}

LineVisibleRange visibleLineRange(const Framebuffer& dest, LinePoint from, LinePoint to)
{
    LineVisibleRange range_;
    const DdaSetup setup_ = makeSetup(from, to);
    range_.major = setup_.major;
    range_.fractionBits = setup_.fracBits;
    std::uint64_t first_ = 0;
    std::uint64_t last_ = 0;
    if (computeVisibleRange(dest, setup_, first_, last_)) {
        range_.visible = true;
        range_.first = first_;
        range_.last = last_;
    }
    return range_;
}

} // namespace RasterForge
