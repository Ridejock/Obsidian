# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(RenderTests
    TestMain.cpp
    RenderTests.cpp
    M7Tests.cpp
    Reference.cpp
    Alloc.cpp
)
target_link_libraries(RenderTests PRIVATE Obsidian::Render)
obsidian_set_warnings(RenderTests)
add_test(NAME RenderTests COMMAND RenderTests)
