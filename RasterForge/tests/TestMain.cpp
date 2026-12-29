// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <cstdio>

int main()
{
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
    std::printf("%d/%zu tests passed\n",
                static_cast<int>(Test::registry().size()) - failed_, Test::registry().size());
    return failed_ == 0 ? 0 : 1;
}
