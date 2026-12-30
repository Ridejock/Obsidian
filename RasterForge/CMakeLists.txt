# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

# Standalone: cmake -S RasterForge -B build/rasterforge
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(RasterForge
        VERSION 0.1.0
        DESCRIPTION "CPU rasterization library for Obsidian"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on RasterForge targets" OFF)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
    include(CompilerWarnings)
endif()

add_library(RasterForge STATIC
    src/Framebuffer.cpp
    src/TestPattern.cpp
    src/ImageWriter.cpp
    src/Hash.cpp
    src/Indexed.cpp
    src/Line.cpp
    src/Column.cpp
    src/Span.cpp
    src/Dispatch.cpp
    src/Fixed.cpp
)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64|x86|X86|i[3-6]86")
    target_sources(RasterForge PRIVATE src/Sse2.cpp src/Avx2.cpp)
    target_compile_definitions(RasterForge PRIVATE RASTERFORGE_HAS_SSE2=1 RASTERFORGE_HAS_AVX2=1)
    if(MSVC)
        set_source_files_properties(src/Sse2.cpp PROPERTIES COMPILE_OPTIONS "/arch:SSE2")
        set_source_files_properties(src/Avx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
    else()
        set_source_files_properties(src/Sse2.cpp PROPERTIES COMPILE_OPTIONS "-msse2")
        set_source_files_properties(src/Avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2")
    endif()
endif()
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|ARM64|arm64")
    target_sources(RasterForge PRIVATE src/Neon.cpp)
    target_compile_definitions(RasterForge PRIVATE RASTERFORGE_HAS_NEON=1)
endif()
add_library(RasterForge::RasterForge ALIAS RasterForge)

target_include_directories(RasterForge
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(RasterForge PUBLIC cxx_std_20)
obsidian_set_warnings(RasterForge)

option(RASTERFORGE_BUILD_TESTS "Build RasterForge unit tests" ${PROJECT_IS_TOP_LEVEL})
if(RASTERFORGE_BUILD_TESTS)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()
