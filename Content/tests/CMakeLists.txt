# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(ContentTests
    TestMain.cpp
    DefinitionTests.cpp
)
target_include_directories(ContentTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ContentTests PRIVATE Obsidian::Content)
obsidian_set_warnings(ContentTests)
add_test(NAME ContentTests COMMAND ContentTests)
