// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <RasterForge/Dispatch.h>

#include <cstdlib>
#include <cstring>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#elif defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

namespace RasterForge {
namespace {

RasterPath g_requested = RasterPath::Auto;
bool g_environmentApplied = false;

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
void cpuid(int leaf, int subleaf, int regs[4])
{
    __cpuidex(regs, leaf, subleaf);
}
#elif defined(__x86_64__) || defined(__i386__)
void cpuid(int leaf, int subleaf, int regs[4])
{
    unsigned eax_ = 0;
    unsigned ebx_ = 0;
    unsigned ecx_ = 0;
    unsigned edx_ = 0;
    __cpuid_count(static_cast<unsigned>(leaf), static_cast<unsigned>(subleaf), eax_, ebx_, ecx_,
                  edx_);
    regs[0] = static_cast<int>(eax_);
    regs[1] = static_cast<int>(ebx_);
    regs[2] = static_cast<int>(ecx_);
    regs[3] = static_cast<int>(edx_);
}
#endif

[[nodiscard]] bool envFlag(const char* name)
{
    const char* value_ = std::getenv(name);
    if (value_ == nullptr || value_[0] == '\0') {
        return false;
    }
    return std::strcmp(value_, "0") != 0 && std::strcmp(value_, "false") != 0 &&
           std::strcmp(value_, "FALSE") != 0;
}

} // namespace

CpuFeatures detectCpuFeatures()
{
    CpuFeatures features_;
#if defined(__aarch64__) || defined(_M_ARM64)
    features_.neon = true;
#elif defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
    int regs_[4] = {};
    cpuid(0, 0, regs_);
    const int maxLeaf_ = regs_[0];
    if (maxLeaf_ >= 1) {
        cpuid(1, 0, regs_);
        features_.sse2 = (regs_[3] & (1 << 26)) != 0;
    }
    if (maxLeaf_ >= 7) {
        cpuid(7, 0, regs_);
        features_.avx2 = (regs_[1] & (1 << 5)) != 0;
    }
#endif
    return features_;
}

void applyRasterPathFromEnvironment()
{
    if (g_environmentApplied) {
        return;
    }
    g_environmentApplied = true;
    if (envFlag("OBSIDIAN_FORCE_SCALAR") || envFlag("RASTERFORGE_FORCE_SCALAR")) {
        g_requested = RasterPath::Scalar;
        return;
    }
    const char* path_ = std::getenv("OBSIDIAN_RASTER_PATH");
    if (path_ == nullptr || path_[0] == '\0') {
        path_ = std::getenv("RASTERFORGE_PATH");
    }
    if (path_ == nullptr || path_[0] == '\0') {
        return;
    }
    if (std::strcmp(path_, "scalar") == 0) {
        g_requested = RasterPath::Scalar;
    } else if (std::strcmp(path_, "fixed16") == 0) {
        g_requested = RasterPath::Fixed16;
    } else if (std::strcmp(path_, "fixed32") == 0) {
        g_requested = RasterPath::Fixed32;
    } else if (std::strcmp(path_, "sse2") == 0) {
        g_requested = RasterPath::Sse2;
    } else if (std::strcmp(path_, "avx2") == 0) {
        g_requested = RasterPath::Avx2;
    } else if (std::strcmp(path_, "neon") == 0) {
        g_requested = RasterPath::Neon;
    } else if (std::strcmp(path_, "auto") == 0) {
        g_requested = RasterPath::Auto;
    }
}

void setRasterPath(RasterPath path)
{
    g_environmentApplied = true;
    g_requested = path;
}

RasterPath requestedRasterPath()
{
    applyRasterPathFromEnvironment();
    return g_requested;
}

bool rasterPathAvailable(RasterPath path)
{
    const CpuFeatures features_ = detectCpuFeatures();
    switch (path) {
    case RasterPath::Auto:
    case RasterPath::Scalar:
        return true;
    case RasterPath::Fixed16:
    case RasterPath::Fixed32:
        return true;
    case RasterPath::Sse2:
        return features_.sse2;
    case RasterPath::Avx2:
        return features_.avx2;
    case RasterPath::Neon:
        return features_.neon;
    }
    return false;
}

RasterPath activeRasterPath()
{
    applyRasterPathFromEnvironment();
    static RasterPath cached_ = RasterPath::Auto;
    static RasterPath cachedRequested_ = RasterPath::Auto;
    static bool cachedValid_ = false;
    if (cachedValid_ && cachedRequested_ == g_requested) {
        return cached_;
    }
    const RasterPath requested_ = g_requested;
    RasterPath active_ = RasterPath::Scalar;
    if (requested_ != RasterPath::Auto && rasterPathAvailable(requested_)) {
        active_ = requested_;
    }
    cached_ = active_;
    cachedRequested_ = requested_;
    cachedValid_ = true;
    return active_;
}

const char* rasterPathName(RasterPath path)
{
    switch (path) {
    case RasterPath::Auto:
        return "auto";
    case RasterPath::Scalar:
        return "scalar";
    case RasterPath::Fixed16:
        return "fixed16";
    case RasterPath::Fixed32:
        return "fixed32";
    case RasterPath::Sse2:
        return "sse2";
    case RasterPath::Avx2:
        return "avx2";
    case RasterPath::Neon:
        return "neon";
    }
    return "scalar";
}

} // namespace RasterForge
