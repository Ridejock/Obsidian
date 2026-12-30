# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(ViewTests
    TestMain.cpp
    CameraTests.cpp
    ProjectionTests.cpp
)
target_link_libraries(ViewTests PRIVATE Obsidian::View)
obsidian_set_warnings(ViewTests)
add_test(NAME ViewTests COMMAND ViewTests)
