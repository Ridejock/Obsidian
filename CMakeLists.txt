# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

project(Obsidian
    VERSION 0.1.0
    DESCRIPTION "Software-rendered 2.5D game engine"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()
if(NOT DEFINED CMAKE_LIBRARY_OUTPUT_DIRECTORY)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
endif()
if(NOT DEFINED CMAKE_ARCHIVE_OUTPUT_DIRECTORY)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
endif()

option(OBSIDIAN_BUILD_TESTS "Build unit tests (run with ctest)" ${PROJECT_IS_TOP_LEVEL})
option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on Obsidian/RasterForge/Resources/Graphics/Map/View/Render/Simulation targets" OFF)
option(OBSIDIAN_ASAN "Build with AddressSanitizer" OFF)
option(OBSIDIAN_UBSAN "Build with UndefinedBehaviorSanitizer (GCC/Clang)" OFF)
option(OBSIDIAN_TSAN "Build with ThreadSanitizer (GCC/Clang)" OFF)

include(cmake/CompilerWarnings.cmake)
include(cmake/Sanitizers.cmake)

if(OBSIDIAN_BUILD_TESTS)
    enable_testing()
endif()

set(RASTERFORGE_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(RasterForge)

set(RESOURCES_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(Resources)

set(GRAPHICS_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(Graphics)

set(MAP_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(Map)

set(VIEW_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(View)

set(RENDER_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(Render)

set(SIMULATION_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(Simulation)

set(CONTENT_BUILD_TESTS ${OBSIDIAN_BUILD_TESTS} CACHE BOOL "" FORCE)
add_subdirectory(Content)

include(cmake/Dependencies.cmake)
add_subdirectory(src)

if(OBSIDIAN_BUILD_TESTS)
    add_subdirectory(tests)
endif()
