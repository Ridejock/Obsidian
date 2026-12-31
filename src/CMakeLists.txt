# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

add_library(ObsidianPlatform STATIC
    Platform/Platform.cpp
    Platform/Window.cpp
)
add_library(Obsidian::Platform ALIAS ObsidianPlatform)

target_include_directories(ObsidianPlatform
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    PRIVATE
        ${PROJECT_SOURCE_DIR}/src
)
target_link_libraries(ObsidianPlatform
    PUBLIC RasterForge::RasterForge
    PRIVATE SDL3::SDL3
)
target_compile_features(ObsidianPlatform PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianPlatform)

add_executable(obsidian
    App/main.cpp
    App/Application.cpp
)
target_include_directories(obsidian PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(obsidian PRIVATE Obsidian::Platform)
target_compile_definitions(obsidian PRIVATE "OBSIDIAN_VERSION=\"${PROJECT_VERSION}\"")
obsidian_set_warnings(obsidian)

add_library(ObsidianViewer STATIC
    Viewer/Font.cpp
    Viewer/ViewerSession.cpp
)
target_include_directories(ObsidianViewer
    PUBLIC
        ${PROJECT_SOURCE_DIR}/src/Viewer
)
target_link_libraries(ObsidianViewer
    PUBLIC Obsidian::Graphics RasterForge::RasterForge
)
target_compile_features(ObsidianViewer PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianViewer)

add_executable(obsidian-wadview
    Viewer/main.cpp
)
target_link_libraries(obsidian-wadview PRIVATE ObsidianViewer Obsidian::Platform)
target_compile_definitions(obsidian-wadview PRIVATE "OBSIDIAN_VERSION=\"${PROJECT_VERSION}\"")
obsidian_set_warnings(obsidian-wadview)

add_library(ObsidianMapViewer STATIC
    MapViewer/MapView.cpp
    MapViewer/MapViewerSession.cpp
    MapViewer/SpriteLoad.cpp
    MapViewer/CollisionWorld.cpp
    MapViewer/InteractiveMap.cpp
    MapViewer/EntityMap.cpp
    MapViewer/CombatMap.cpp
    MapViewer/AiMap.cpp
    MapViewer/ArsenalMap.cpp
    Viewer/Font.cpp
)
target_include_directories(ObsidianMapViewer
    PUBLIC
        ${PROJECT_SOURCE_DIR}/src/MapViewer
)
target_link_libraries(ObsidianMapViewer
    PUBLIC Obsidian::Map Obsidian::View Obsidian::Render Obsidian::Graphics Obsidian::Simulation
           Obsidian::Content RasterForge::RasterForge
)
target_compile_features(ObsidianMapViewer PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianMapViewer)

add_executable(obsidian-mapview
    MapViewer/main.cpp
)
target_link_libraries(obsidian-mapview PRIVATE ObsidianMapViewer Obsidian::Platform)
target_compile_definitions(obsidian-mapview PRIVATE "OBSIDIAN_VERSION=\"${PROJECT_VERSION}\"")
obsidian_set_warnings(obsidian-mapview)

add_executable(obsidian-bench
    Bench/main.cpp
    Bench/WadBuild.cpp
    Bench/Scenes.cpp
    Bench/Alloc.cpp
    Bench/Perf.cpp
)
target_include_directories(obsidian-bench PRIVATE ${PROJECT_SOURCE_DIR}/src/Bench)
target_link_libraries(obsidian-bench
    PRIVATE Obsidian::Render Obsidian::Map Obsidian::Graphics Obsidian::View RasterForge::RasterForge
)
target_compile_definitions(obsidian-bench PRIVATE "OBSIDIAN_VERSION=\"${PROJECT_VERSION}\"")
obsidian_set_warnings(obsidian-bench)
add_custom_command(TARGET obsidian-mapview POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:obsidian-mapview>/data
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${PROJECT_SOURCE_DIR}/data/doom-things.txt
            ${PROJECT_SOURCE_DIR}/data/doom-anims.txt
            ${PROJECT_SOURCE_DIR}/data/doom-entities.json
            ${PROJECT_SOURCE_DIR}/data/doom-entity-things.txt
            ${PROJECT_SOURCE_DIR}/data/damage-types.json
            ${PROJECT_SOURCE_DIR}/data/ammo-types.json
            $<TARGET_FILE_DIR:obsidian-mapview>/data
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${PROJECT_SOURCE_DIR}/data/entities
            $<TARGET_FILE_DIR:obsidian-mapview>/data/entities
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${PROJECT_SOURCE_DIR}/data/weapons
            $<TARGET_FILE_DIR:obsidian-mapview>/data/weapons
)
