# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(MapTests
    TestMain.cpp
    DecodeTests.cpp
    DiscoveryTests.cpp
    ValidationTests.cpp
    BspDecodeTests.cpp
    BspTreeTests.cpp
    BspTraversalTests.cpp
)
target_link_libraries(MapTests PRIVATE Obsidian::Map)
obsidian_set_warnings(MapTests)
add_test(NAME MapTests COMMAND MapTests)
