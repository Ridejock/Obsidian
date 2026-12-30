# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

# Standalone: cmake -S View -B build/view
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(View
        VERSION 0.1.0
        DESCRIPTION "Camera and projection library for Obsidian"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on View targets" OFF)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
    include(CompilerWarnings)
endif()

add_library(ObsidianView STATIC
    src/Camera.cpp
    src/Projection.cpp
)
add_library(Obsidian::View ALIAS ObsidianView)

target_include_directories(ObsidianView
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(ObsidianView PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianView)

option(VIEW_BUILD_TESTS "Build View unit tests" ${PROJECT_IS_TOP_LEVEL})
if(VIEW_BUILD_TESTS)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()
