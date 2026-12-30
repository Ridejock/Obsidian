# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_executable(ObsidianPresentTests TestMain.cpp PresentTests.cpp KeyRepeatTests.cpp)
target_include_directories(ObsidianPresentTests PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(ObsidianPresentTests PRIVATE Obsidian::Platform SDL3::SDL3)
obsidian_set_warnings(ObsidianPresentTests)
add_test(NAME ObsidianPresentTests COMMAND ObsidianPresentTests)
set_property(TEST ObsidianPresentTests PROPERTY ENVIRONMENT
    "SDL_VIDEODRIVER=dummy"
    "SDL_RENDER_DRIVER=software"
)

add_executable(ObsidianCliTests TestMain.cpp CliTests.cpp ${PROJECT_SOURCE_DIR}/src/App/Application.cpp)
target_include_directories(ObsidianCliTests PRIVATE
    ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(ObsidianCliTests PRIVATE Obsidian::Platform)
obsidian_set_warnings(ObsidianCliTests)
add_test(NAME ObsidianCliTests COMMAND ObsidianCliTests)

add_test(NAME ObsidianWindowedFrames
    COMMAND obsidian --frames 2 --window-width 64 --window-height 48
)
set_property(TEST ObsidianWindowedFrames PROPERTY ENVIRONMENT
    "SDL_VIDEODRIVER=dummy"
    "SDL_RENDER_DRIVER=software"
)

add_test(NAME ObsidianHeadless
    COMMAND obsidian --headless --width 320 --height 200 --output ${CMAKE_CURRENT_BINARY_DIR}/headless.ppm
)

add_test(NAME ObsidianVersion COMMAND obsidian --version)
set_tests_properties(ObsidianVersion PROPERTIES PASS_REGULAR_EXPRESSION "${PROJECT_VERSION}")

add_executable(ObsidianViewerTests TestMain.cpp ViewerTests.cpp)
target_include_directories(ObsidianViewerTests PRIVATE
    ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/src/Viewer
)
target_link_libraries(ObsidianViewerTests PRIVATE ObsidianViewer)
target_compile_definitions(ObsidianViewerTests PRIVATE
    "OBSIDIAN_WADVIEW_PATH=\"$<TARGET_FILE:obsidian-wadview>\""
)
add_dependencies(ObsidianViewerTests obsidian-wadview)
obsidian_set_warnings(ObsidianViewerTests)
add_test(NAME ObsidianViewerTests COMMAND ObsidianViewerTests)

add_test(NAME ObsidianWadviewHeadless
    COMMAND obsidian-wadview --help
)

add_test(NAME ObsidianWadviewVersion COMMAND obsidian-wadview --version)
set_tests_properties(ObsidianWadviewVersion PROPERTIES PASS_REGULAR_EXPRESSION "${PROJECT_VERSION}")

add_executable(ObsidianMapViewerTests TestMain.cpp MapViewerTests.cpp)
target_include_directories(ObsidianMapViewerTests PRIVATE
    ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/src/MapViewer
)
target_link_libraries(ObsidianMapViewerTests PRIVATE ObsidianMapViewer)
target_compile_definitions(ObsidianMapViewerTests PRIVATE
    "OBSIDIAN_MAPVIEW_PATH=\"$<TARGET_FILE:obsidian-mapview>\""
    "OBSIDIAN_SOURCE_DIR=\"${PROJECT_SOURCE_DIR}\""
)
add_dependencies(ObsidianMapViewerTests obsidian-mapview)
obsidian_set_warnings(ObsidianMapViewerTests)
add_test(NAME ObsidianMapViewerTests COMMAND ObsidianMapViewerTests)

add_test(NAME ObsidianMapviewHeadless
    COMMAND obsidian-mapview --help
)

add_test(NAME ObsidianMapviewVersion COMMAND obsidian-mapview --version)
set_tests_properties(ObsidianMapviewVersion PROPERTIES PASS_REGULAR_EXPRESSION "${PROJECT_VERSION}")

add_test(NAME ObsidianBenchHelp
    COMMAND obsidian-bench --help
)

add_test(NAME ObsidianBenchVersion COMMAND obsidian-bench --version)
set_tests_properties(ObsidianBenchVersion PROPERTIES PASS_REGULAR_EXPRESSION "${PROJECT_VERSION}")

add_test(NAME ObsidianBenchSmoke
    COMMAND obsidian-bench --scene room --width 320 --height 200 --frames 2 --warmup 1 --hash
)

add_test(NAME ObsidianPresentBench
    COMMAND obsidian --present-bench --frames 2 --warmup 1 --width 320 --height 200
)
set_property(TEST ObsidianPresentBench PROPERTY ENVIRONMENT
    "SDL_VIDEODRIVER=dummy"
    "SDL_RENDER_DRIVER=software"
)

add_test(NAME CheckNoSdlLeak
    COMMAND ${CMAKE_COMMAND}
        -DOBSIDIAN_SOURCE_DIR=${PROJECT_SOURCE_DIR}
        -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoSdlLeak.cmake
)
