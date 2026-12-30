# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

# Standalone: cmake -S Render -B build/render
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Render
        VERSION 0.1.0
        DESCRIPTION "Textured wall, plane, sky, masked and sprite renderer for Obsidian"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on Render targets" OFF)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
    include(CompilerWarnings)
    if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    endif()
    set(RASTERFORGE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../RasterForge" "${CMAKE_BINARY_DIR}/rasterforge")
    set(RESOURCES_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../Resources" "${CMAKE_BINARY_DIR}/resources")
    set(GRAPHICS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../Graphics" "${CMAKE_BINARY_DIR}/graphics")
    set(MAP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../Map" "${CMAKE_BINARY_DIR}/map")
    set(VIEW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../View" "${CMAKE_BINARY_DIR}/view")
endif()

add_library(ObsidianRender STATIC
    src/Types.cpp
    src/Scene.cpp
    src/Renderer.cpp
)
add_library(Obsidian::Render ALIAS ObsidianRender)

target_include_directories(ObsidianRender
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(ObsidianRender
    PUBLIC Obsidian::Map Obsidian::Graphics Obsidian::View RasterForge::RasterForge
)
target_compile_features(ObsidianRender PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianRender)

option(RENDER_BUILD_TESTS "Build Render unit tests" ${PROJECT_IS_TOP_LEVEL})
if(RENDER_BUILD_TESTS)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()
