# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(ResourcesTests
    TestMain.cpp
    BinaryReaderTests.cpp
    WadArchiveTests.cpp
    ResourceManagerTests.cpp
    WadInfoTests.cpp
)
target_link_libraries(ResourcesTests PRIVATE Obsidian::Resources)
target_compile_definitions(ResourcesTests PRIVATE
    "OBSIDIAN_WADINFO_PATH=\"$<TARGET_FILE:obsidian-wadinfo>\""
)
add_dependencies(ResourcesTests obsidian-wadinfo)
obsidian_set_warnings(ResourcesTests)
add_test(NAME ResourcesTests COMMAND ResourcesTests)
