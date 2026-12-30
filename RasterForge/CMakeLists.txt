# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

# Single source of truth for the RasterForge library version.
set(RASTERFORGE_VERSION_MAJOR 0)
set(RASTERFORGE_VERSION_MINOR 1)
set(RASTERFORGE_VERSION_PATCH 0)
set(RASTERFORGE_VERSION
    "${RASTERFORGE_VERSION_MAJOR}.${RASTERFORGE_VERSION_MINOR}.${RASTERFORGE_VERSION_PATCH}")

set(RASTERFORGE_IS_TOP_LEVEL OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(RASTERFORGE_IS_TOP_LEVEL ON)
endif()

# Standalone: cmake -S RasterForge -B build/rasterforge
if(RASTERFORGE_IS_TOP_LEVEL)
    project(RasterForge
        VERSION ${RASTERFORGE_VERSION}
        DESCRIPTION "CPU software rasterization library"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on RasterForge targets" OFF)
endif()

if(NOT COMMAND obsidian_set_warnings)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
    include(CompilerWarnings)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/include/RasterForge/Version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/include/RasterForge/Version.h
    @ONLY)

add_library(RasterForge STATIC
    src/Framebuffer.cpp
    src/TestPattern.cpp
    src/ImageWriter.cpp
    src/Hash.cpp
    src/Indexed.cpp
    src/Line.cpp
    src/Column.cpp
    src/Span.cpp
)
add_library(RasterForge::RasterForge ALIAS RasterForge)

target_include_directories(RasterForge
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(RasterForge PUBLIC cxx_std_20)
set_target_properties(RasterForge PROPERTIES
    VERSION ${RASTERFORGE_VERSION}
    SOVERSION ${RASTERFORGE_VERSION_MAJOR}
)
obsidian_set_warnings(RasterForge)

option(RASTERFORGE_BUILD_TESTS "Build RasterForge unit tests" ${RASTERFORGE_IS_TOP_LEVEL})
if(RASTERFORGE_BUILD_TESTS)
    # Enable testing here so a parent project registers RasterForge tests even
    # when it calls enable_testing() after add_subdirectory(RasterForge).
    enable_testing()
    add_subdirectory(tests)
endif()

option(RASTERFORGE_INSTALL "Install RasterForge" ${RASTERFORGE_IS_TOP_LEVEL})
if(RASTERFORGE_INSTALL)
    install(TARGETS RasterForge
        EXPORT RasterForgeTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/RasterForge
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        FILES_MATCHING PATTERN "*.h"
    )
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/include/RasterForge/Version.h
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/RasterForge
    )
    install(EXPORT RasterForgeTargets
        FILE RasterForgeTargets.cmake
        NAMESPACE RasterForge::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/RasterForge
    )

    configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RasterForgeConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/RasterForgeConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/RasterForge
    )
    # 0.x releases may still change API between minor versions. SameMinorVersion
    # lets a 0.1 consumer accept 0.1.z and rejects 0.2 or 1.0.
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/RasterForgeConfigVersion.cmake
        VERSION ${RASTERFORGE_VERSION}
        COMPATIBILITY SameMinorVersion
    )
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/RasterForgeConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/RasterForgeConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/RasterForge
    )
endif()
