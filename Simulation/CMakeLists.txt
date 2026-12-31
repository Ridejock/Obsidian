# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

cmake_minimum_required(VERSION 3.24)

# Standalone: cmake -S Simulation -B build/simulation
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(Simulation
        VERSION 0.1.0
        DESCRIPTION "Player movement and collision library for Obsidian"
        LANGUAGES CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
        set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
    endif()
    option(OBSIDIAN_WARNINGS_AS_ERRORS "Treat warnings as errors on Simulation targets" OFF)
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
    include(CompilerWarnings)
    if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
        set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    endif()
endif()

add_library(ObsidianSimulation STATIC
    src/Config.cpp
    src/Player.cpp
    src/Clock.cpp
    src/World.cpp
    src/Collision.cpp
    src/Mover.cpp
    src/Activate.cpp
    src/Entity.cpp
    src/Registry.cpp
    src/Query.cpp
    src/Systems.cpp
    src/Combat.cpp
    src/Hitscan.cpp
    src/Ai.cpp
    src/Inventory.cpp
    src/Pickup.cpp
    src/Projectile.cpp
    src/Simulator.cpp
)
add_library(Obsidian::Simulation ALIAS ObsidianSimulation)

target_include_directories(ObsidianSimulation
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(ObsidianSimulation PUBLIC cxx_std_20)
obsidian_set_warnings(ObsidianSimulation)

option(SIMULATION_BUILD_TESTS "Build Simulation unit tests" ${PROJECT_IS_TOP_LEVEL})
if(SIMULATION_BUILD_TESTS)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    add_subdirectory(tests)
endif()
