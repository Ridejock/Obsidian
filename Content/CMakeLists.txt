# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Content
        VERSION 0.1.0
        DESCRIPTION "Entity definition loader for Obsidian"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on Content targets" OFF)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
    include(CompilerWarnings)
    if(NOT TARGET ObsidianSimulation)
        add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../Simulation" Simulation)
    endif()
    if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    endif()
endif()

add_library(ObsidianContent STATIC
    src/Json.cpp
    src/Definitions.cpp
    src/Combat.cpp
)
add_library(Obsidian::Content ALIAS ObsidianContent)

target_include_directories(ObsidianContent
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(ObsidianContent PUBLIC Obsidian::Simulation)
target_compile_features(ObsidianContent PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianContent)

option(CONTENT_BUILD_TESTS "Build Content unit tests" ${PROJECT_IS_TOP_LEVEL})
if(CONTENT_BUILD_TESTS)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()
