// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <cstdio>
#include <exception>

#ifdef _WIN32
#include <cstdlib>
#endif

namespace {

void prepareTestProcess()
{
#ifdef _WIN32
    // Debug CRT abort dialogs block a non-interactive CI runner until CTest times out.
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
}

} // namespace

int main()
{
    prepareTestProcess();
    try {
        int failed_ = 0;
        for (const Test::Case& test_ : Test::registry()) {
            Test::currentFailures() = 0;
            test_.function();
            if (Test::currentFailures() == 0) {
                std::printf("PASS %s\n", test_.name);
            } else {
                std::printf("FAIL %s (%d checks)\n", test_.name, Test::currentFailures());
                ++failed_;
            }
        }
        std::printf("%d/%zu tests passed\n", static_cast<int>(Test::registry().size()) - failed_,
                    Test::registry().size());
        return failed_ == 0 ? 0 : 1;
    } catch (const std::exception& ex_) {
        std::fprintf(stderr, "uncaught exception: %s\n", ex_.what());
        return 1;
    } catch (...) {
        std::fprintf(stderr, "uncaught exception\n");
        return 1;
    }
}
