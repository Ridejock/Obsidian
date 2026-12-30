# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

# Standalone: cmake -S Resources -B build/resources
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Resources
        VERSION 0.1.0
        DESCRIPTION "WAD archive library for Obsidian"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on Resources targets" OFF)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
    include(CompilerWarnings)
    if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    endif()
endif()

add_library(ObsidianResources STATIC
    src/BinaryReader.cpp
    src/Text.cpp
    src/WadArchive.cpp
    src/ResourceManager.cpp
)
add_library(Obsidian::Resources ALIAS ObsidianResources)

target_include_directories(ObsidianResources
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(ObsidianResources PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianResources)

add_executable(obsidian-wadinfo tools/wadinfo.cpp)
target_link_libraries(obsidian-wadinfo PRIVATE Obsidian::Resources)
target_compile_definitions(obsidian-wadinfo PRIVATE "OBSIDIAN_VERSION=\"${PROJECT_VERSION}\"")
obsidian_set_warnings(obsidian-wadinfo)

option(RESOURCES_BUILD_TESTS "Build Resources unit tests" ${PROJECT_IS_TOP_LEVEL})
if(RESOURCES_BUILD_TESTS)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()
