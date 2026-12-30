// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Simulation/Clock.h>

#include <cmath>

namespace Simulation {

FixedClock::FixedClock(SimulationConfig config) : m_config(config)
{
}

void FixedClock::reset()
{
    m_accumulator = 0.0;
    m_lastTickCount = 0;
}

void FixedClock::setConfig(const SimulationConfig& config)
{
    m_config = config;
    reset();
}

double FixedClock::tickSeconds() const
{
    return tickDuration(m_config);
}

int FixedClock::consume(double frameSeconds)
{
    m_lastTickCount = 0;
    if (!std::isfinite(frameSeconds) || frameSeconds <= 0.0) {
        return 0;
    }
    const double tick_ = tickSeconds();
    if (tick_ <= 0.0) {
        return 0;
    }
    m_accumulator += frameSeconds;
    const int maxTicks_ = m_config.maxTicksPerFrame > 0 ? m_config.maxTicksPerFrame : 1;
    while (m_accumulator >= tick_ && m_lastTickCount < maxTicks_) {
        m_accumulator -= tick_;
        ++m_lastTickCount;
    }
    if (m_lastTickCount == maxTicks_ && m_accumulator >= tick_) {
        // Drop leftover whole ticks after a stall so the next frames catch up
        // without simulating an unbounded backlog.
        m_accumulator = std::fmod(m_accumulator, tick_);
        if (m_accumulator < 0.0) {
            m_accumulator = 0.0;
        }
    }
    return m_lastTickCount;
}

double FixedClock::interpolationAlpha() const
{
    const double tick_ = tickSeconds();
    if (tick_ <= 0.0) {
        return 1.0;
    }
    double alpha_ = m_accumulator / tick_;
    if (alpha_ < 0.0) {
        return 0.0;
    }
    if (alpha_ >= 1.0) {
        return 0.0;
    }
    return alpha_;
}

} // namespace Simulation
