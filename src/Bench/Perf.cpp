// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Perf.h"

#if defined(__linux__)
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace BenchPerf {
namespace {

#if defined(__linux__)
int openCounter(std::uint32_t type, std::uint64_t config)
{
    perf_event_attr attr_{};
    attr_.type = type;
    attr_.size = sizeof(attr_);
    attr_.config = config;
    attr_.disabled = 1;
    attr_.exclude_kernel = 1;
    attr_.exclude_hv = 1;
    const int fd_ = static_cast<int>(syscall(__NR_perf_event_open, &attr_, 0, -1, -1, 0));
    return fd_;
}

std::uint64_t readCounter(int fd)
{
    if (fd < 0) {
        return 0;
    }
    std::uint64_t value_ = 0;
    const ssize_t n_ = read(fd, &value_, sizeof(value_));
    return n_ == static_cast<ssize_t>(sizeof(value_)) ? value_ : 0;
}

void closeCounter(int& fd)
{
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}
#endif

} // namespace

Session::Session()
{
#if defined(__linux__)
    m_cycles = openCounter(PERF_TYPE_HARDWARE, PERF_COUNT_HW_CPU_CYCLES);
    m_instructions = openCounter(PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS);
    m_cacheMisses = openCounter(PERF_TYPE_HARDWARE, PERF_COUNT_HW_CACHE_MISSES);
    m_branchMisses = openCounter(PERF_TYPE_HARDWARE, PERF_COUNT_HW_BRANCH_MISSES);
    m_available = m_cycles >= 0;
#endif
}

Session::~Session()
{
#if defined(__linux__)
    closeCounter(m_cycles);
    closeCounter(m_instructions);
    closeCounter(m_cacheMisses);
    closeCounter(m_branchMisses);
#endif
}

void Session::start()
{
#if defined(__linux__)
    auto reset_ = [](int fd) {
        if (fd >= 0) {
            ioctl(fd, PERF_EVENT_IOC_RESET, 0);
            ioctl(fd, PERF_EVENT_IOC_ENABLE, 0);
        }
    };
    reset_(m_cycles);
    reset_(m_instructions);
    reset_(m_cacheMisses);
    reset_(m_branchMisses);
#endif
}

Counters Session::stop()
{
    Counters counters_;
    counters_.available = m_available;
#if defined(__linux__)
    auto halt_ = [](int fd) {
        if (fd >= 0) {
            ioctl(fd, PERF_EVENT_IOC_DISABLE, 0);
        }
    };
    halt_(m_cycles);
    halt_(m_instructions);
    halt_(m_cacheMisses);
    halt_(m_branchMisses);
    counters_.cycles = readCounter(m_cycles);
    counters_.instructions = readCounter(m_instructions);
    counters_.cacheMisses = readCounter(m_cacheMisses);
    counters_.branchMisses = readCounter(m_branchMisses);
#endif
    return counters_;
}

} // namespace BenchPerf
