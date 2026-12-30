# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(RasterForgeTests TestMain.cpp FramebufferTests.cpp IndexedTests.cpp LineTests.cpp
               ColumnTests.cpp SpanTests.cpp)
target_link_libraries(RasterForgeTests PRIVATE RasterForge::RasterForge)
obsidian_set_warnings(RasterForgeTests)
add_test(NAME RasterForgeTests COMMAND RasterForgeTests)
