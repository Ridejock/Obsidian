// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Alloc.h"

#include <cstdlib>
#include <new>

#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define OBSIDIAN_TSAN_ALLOC 1
#endif
#endif
#if defined(__SANITIZE_THREAD__)
#define OBSIDIAN_TSAN_ALLOC 1
#endif

#if defined(OBSIDIAN_TSAN_ALLOC)
#include <malloc.h>
// ThreadSanitizer already defines operator new, so this build cannot count
// allocations that are freed again. mallinfo2 reports only net heap growth.
// Non-TSan jobs still replace operator new and count every allocation.
#endif

namespace {
std::size_t g_allocations = 0;
bool g_count = false;
#if defined(OBSIDIAN_TSAN_ALLOC)
std::size_t g_heapStart = 0;
#endif
} // namespace

namespace RenderTest {

void beginAllocCount()
{
    g_allocations = 0;
    g_count = true;
#if defined(OBSIDIAN_TSAN_ALLOC)
    g_heapStart = static_cast<std::size_t>(mallinfo2().uordblks);
#endif
}

std::size_t endAllocCount()
{
    g_count = false;
#if defined(OBSIDIAN_TSAN_ALLOC)
    const std::size_t heapEnd_ = static_cast<std::size_t>(mallinfo2().uordblks);
    return heapEnd_ > g_heapStart ? heapEnd_ - g_heapStart : 0;
#else
    return g_allocations;
#endif
}

} // namespace RenderTest

#if !defined(OBSIDIAN_TSAN_ALLOC)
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
#endif
