# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

# Standalone: cmake -S Graphics -B build/graphics
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Graphics
        VERSION 0.1.0
        DESCRIPTION "Indexed graphics library for Obsidian"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on Graphics targets" OFF)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
    include(CompilerWarnings)
    if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    endif()
    set(RESOURCES_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../Resources" "${CMAKE_BINARY_DIR}/resources")
endif()

add_library(ObsidianGraphics STATIC
    src/Error.cpp
    src/Palette.cpp
    src/Colormap.cpp
    src/Flat.cpp
    src/Patch.cpp
    src/Texture.cpp
    src/Catalog.cpp
)
add_library(Obsidian::Graphics ALIAS ObsidianGraphics)

target_include_directories(ObsidianGraphics
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(ObsidianGraphics PUBLIC Obsidian::Resources)
target_compile_features(ObsidianGraphics PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianGraphics)

option(GRAPHICS_BUILD_TESTS "Build Graphics unit tests" ${PROJECT_IS_TOP_LEVEL})
if(GRAPHICS_BUILD_TESTS)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()
