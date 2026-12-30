# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(ResourcesTests
    TestMain.cpp
    BinaryReaderTests.cpp
    WadArchiveTests.cpp
    ResourceManagerTests.cpp
    WadInfoTests.cpp
    CheckedSizeTests.cpp
)
target_link_libraries(ResourcesTests PRIVATE Obsidian::Resources)
target_include_directories(ResourcesTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_compile_definitions(ResourcesTests PRIVATE
    "OBSIDIAN_WADINFO_PATH=\"$<TARGET_FILE:obsidian-wadinfo>\""
)
add_dependencies(ResourcesTests obsidian-wadinfo)
obsidian_set_warnings(ResourcesTests)
add_test(NAME ResourcesTests COMMAND ResourcesTests)

add_test(NAME ObsidianWadinfoVersion COMMAND obsidian-wadinfo --version)
set_tests_properties(ObsidianWadinfoVersion PROPERTIES PASS_REGULAR_EXPRESSION "${PROJECT_VERSION}")
