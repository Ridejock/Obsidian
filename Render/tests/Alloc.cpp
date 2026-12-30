// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Alloc.h"

#include <cstdlib>
#include <new>

namespace {
std::size_t g_allocations = 0;
bool g_count = false;
} // namespace

namespace RenderTest {

void beginAllocCount()
{
    g_allocations = 0;
    g_count = true;
}

std::size_t endAllocCount()
{
    g_count = false;
    return g_allocations;
}

} // namespace RenderTest

void* operator new(std::size_t size)
{
    if (g_count) {
        ++g_allocations;
    }
    if (void* ptr_ = std::malloc(size == 0 ? 1 : size)) {
        return ptr_;
    }
    throw std::bad_alloc();
}

void* operator new[](std::size_t size)
{
    return operator new(size);
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}
