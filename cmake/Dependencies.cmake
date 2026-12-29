# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

# SDL3 is fetched only for the platform layer. RasterForge never includes this file.
include(FetchContent)

set(FETCHCONTENT_QUIET OFF)

function(obsidian_dependency_option name value)
    if(PROJECT_IS_TOP_LEVEL)
        set(${name} ${value} CACHE BOOL "" FORCE)
    elseif(NOT DEFINED ${name})
        set(${name} ${value} CACHE BOOL "")
    endif()
endfunction()

obsidian_dependency_option(SDL_SHARED OFF)
obsidian_dependency_option(SDL_STATIC ON)
obsidian_dependency_option(SDL_TEST_LIBRARY OFF)
obsidian_dependency_option(SDL_TESTS OFF)
obsidian_dependency_option(SDL_EXAMPLES OFF)
obsidian_dependency_option(SDL_INSTALL OFF)
obsidian_dependency_option(SDL_AUDIO OFF)
obsidian_dependency_option(SDL_CAMERA OFF)
obsidian_dependency_option(SDL_HAPTIC OFF)
obsidian_dependency_option(SDL_JOYSTICK OFF)
obsidian_dependency_option(SDL_HIDAPI OFF)
# D-Bus is unused in M0 and its uninstrumented system library trips TSan.
obsidian_dependency_option(SDL_DBUS OFF)

# SDL 3.4.22, release tarball pinned by SHA-256.
# Git tag release-3.4.22 peels to commit 4efb4a0d95e8187a77f2574d197e6843e483c5bf.
FetchContent_Declare(SDL3
    URL      https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(SDL3)

get_target_property(obsidian_sdl_includes SDL3::SDL3 INTERFACE_INCLUDE_DIRECTORIES)
if(obsidian_sdl_includes)
    set_target_properties(SDL3::SDL3 PROPERTIES
        INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${obsidian_sdl_includes}")
endif()
