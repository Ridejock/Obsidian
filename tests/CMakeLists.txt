add_executable(ObsidianPresentTests TestMain.cpp PresentTests.cpp)
target_include_directories(ObsidianPresentTests PRIVATE ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(ObsidianPresentTests PRIVATE Obsidian::Platform)
obsidian_set_warnings(ObsidianPresentTests)
add_test(NAME ObsidianPresentTests COMMAND ObsidianPresentTests)
set_property(TEST ObsidianPresentTests PROPERTY ENVIRONMENT
    "SDL_VIDEODRIVER=dummy"
    "SDL_RENDER_DRIVER=software"
)

add_test(NAME ObsidianHeadless
    COMMAND obsidian --headless --width 320 --height 200 --output ${CMAKE_CURRENT_BINARY_DIR}/headless.ppm
)

add_test(NAME CheckNoSdlLeak
    COMMAND ${CMAKE_COMMAND}
        -DOBSIDIAN_SOURCE_DIR=${PROJECT_SOURCE_DIR}
        -P ${PROJECT_SOURCE_DIR}/cmake/CheckNoSdlLeak.cmake
)
