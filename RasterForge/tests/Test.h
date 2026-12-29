// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace Test {

struct Case {
    const char* name;
    void (*function)();
};

inline std::vector<Case>& registry()
{
    static std::vector<Case> cases;
    return cases;
}

inline bool registerCase(const char* name, void (*function)())
{
    registry().push_back({name, function});
    return true;
}

inline int& currentFailures()
{
    static int failures = 0;
    return failures;
}

inline void fail(const char* file, int line, const std::string& message)
{
    std::printf("    %s:%d: %s\n", file, line, message.c_str());
    ++currentFailures();
}

inline std::string toString(std::uint64_t value)
{
    char buffer_[32];
    std::snprintf(buffer_, sizeof(buffer_), "0x%016llx",
                  static_cast<unsigned long long>(value));
    return buffer_;
}

} // namespace Test

#define TEST(name)                                                                                 \
    static void name();                                                                            \
    [[maybe_unused]] static const bool name##Registered = ::Test::registerCase(#name, &name);      \
    static void name()

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond))                                                                               \
            ::Test::fail(__FILE__, __LINE__, "CHECK(" #cond ") failed");                           \
    } while (false)

#define CHECK_EQ(a, b)                                                                             \
    do {                                                                                           \
        const auto lhs_ = (a);                                                                     \
        const auto rhs_ = (b);                                                                     \
        if (!(lhs_ == rhs_))                                                                       \
            ::Test::fail(__FILE__, __LINE__, "CHECK_EQ(" #a ", " #b ") failed");                   \
    } while (false)
