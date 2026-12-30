// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstdint>

namespace BenchPerf {

struct Counters {
    bool available = false;
    std::uint64_t cycles = 0;
    std::uint64_t instructions = 0;
    std::uint64_t cacheMisses = 0;
    std::uint64_t branchMisses = 0;
};

class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void start();
    [[nodiscard]] Counters stop();
    [[nodiscard]] bool available() const { return m_available; }

private:
    bool m_available = false;
#if defined(__linux__)
    int m_cycles = -1;
    int m_instructions = -1;
    int m_cacheMisses = -1;
    int m_branchMisses = -1;
#endif
};

} // namespace BenchPerf
