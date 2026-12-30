# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

# Fail if SDL headers or types appear outside the platform implementation.
# Also fail if Resources, Graphics, Map, View, Render, or Simulation depend on
# SDL, and if RasterForge depends on Resources, Graphics, Map, View, Render, or
# Simulation. View must stay free of SDL, RasterForge, Resources, Graphics, Map,
# and WAD parsing. Render must stay free of SDL and WAD parsing. Simulation
# must stay free of SDL, RasterForge, Render, View, Map, Resources, and Graphics.
# Usage:
#   cmake -D OBSIDIAN_SOURCE_DIR=<root> -P cmake/CheckNoSdlLeak.cmake

if(NOT OBSIDIAN_SOURCE_DIR)
    message(FATAL_ERROR "OBSIDIAN_SOURCE_DIR is required")
endif()

set(public_roots
    "${OBSIDIAN_SOURCE_DIR}/RasterForge"
    "${OBSIDIAN_SOURCE_DIR}/Resources"
    "${OBSIDIAN_SOURCE_DIR}/Graphics"
    "${OBSIDIAN_SOURCE_DIR}/Map"
    "${OBSIDIAN_SOURCE_DIR}/View"
    "${OBSIDIAN_SOURCE_DIR}/Render"
    "${OBSIDIAN_SOURCE_DIR}/Simulation"
    "${OBSIDIAN_SOURCE_DIR}/Content"
    "${OBSIDIAN_SOURCE_DIR}/include"
)

set(failed FALSE)

function(obsidian_scan_file path forbid_sdl_headers)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(forbid_sdl_headers AND contents MATCHES "SDL_")
        message(SEND_ERROR "SDL_ identifier found in public header ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

function(obsidian_scan_resources_file path)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]RasterForge")
        message(SEND_ERROR "RasterForge include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Graphics")
        message(SEND_ERROR "Graphics include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

function(obsidian_scan_graphics_file path)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]RasterForge")
        message(SEND_ERROR "RasterForge include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

function(obsidian_scan_map_file path)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]RasterForge")
        message(SEND_ERROR "RasterForge include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Graphics")
        message(SEND_ERROR "Graphics include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]View")
        message(SEND_ERROR "View include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

function(obsidian_scan_view_file path)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]RasterForge")
        message(SEND_ERROR "RasterForge include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Graphics")
        message(SEND_ERROR "Graphics include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Resources")
        message(SEND_ERROR "Resources include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Map")
        message(SEND_ERROR "Map include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

foreach(root IN LISTS public_roots)
    if(EXISTS "${root}")
        file(GLOB_RECURSE headers
            "${root}/*.h"
            "${root}/*.hpp"
            "${root}/*.hh"
        )
        foreach(header IN LISTS headers)
            obsidian_scan_file("${header}" TRUE)
        endforeach()
    endif()
endforeach()

file(GLOB_RECURSE rasterforge_sources
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.c"
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.h"
    "${OBSIDIAN_SOURCE_DIR}/RasterForge/*.hpp"
)
foreach(src IN LISTS rasterforge_sources)
    obsidian_scan_file("${src}" FALSE)
    file(READ "${src}" raster_contents)
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]Resources")
        message(SEND_ERROR "Resources include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]Graphics")
        message(SEND_ERROR "Graphics include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]Map")
        message(SEND_ERROR "Map include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]View")
        message(SEND_ERROR "View include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]Render")
        message(SEND_ERROR "Render include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]Obsidian")
        message(SEND_ERROR "Obsidian include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]Platform")
        message(SEND_ERROR "Platform include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "#[ \t]*include[ \t]*[<\"]Simulation")
        message(SEND_ERROR "Simulation include found in ${src}")
        set(failed TRUE)
    endif()
    if(raster_contents MATCHES "SDL")
        message(SEND_ERROR "SDL name found in ${src}")
        set(failed TRUE)
    endif()
endforeach()

set(RASTERFORGE_SOURCE_DIR "${OBSIDIAN_SOURCE_DIR}/RasterForge")
include("${RASTERFORGE_SOURCE_DIR}/cmake/CheckBoundary.cmake")

file(GLOB_RECURSE resources_sources
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.c"
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.h"
    "${OBSIDIAN_SOURCE_DIR}/Resources/*.hpp"
)
foreach(src IN LISTS resources_sources)
    obsidian_scan_resources_file("${src}")
endforeach()

file(GLOB_RECURSE graphics_sources
    "${OBSIDIAN_SOURCE_DIR}/Graphics/*.c"
    "${OBSIDIAN_SOURCE_DIR}/Graphics/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/Graphics/*.h"
    "${OBSIDIAN_SOURCE_DIR}/Graphics/*.hpp"
)
foreach(src IN LISTS graphics_sources)
    obsidian_scan_graphics_file("${src}")
endforeach()

file(GLOB_RECURSE map_sources
    "${OBSIDIAN_SOURCE_DIR}/Map/*.c"
    "${OBSIDIAN_SOURCE_DIR}/Map/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/Map/*.h"
    "${OBSIDIAN_SOURCE_DIR}/Map/*.hpp"
)
foreach(src IN LISTS map_sources)
    obsidian_scan_map_file("${src}")
endforeach()

file(GLOB_RECURSE view_sources
    "${OBSIDIAN_SOURCE_DIR}/View/*.c"
    "${OBSIDIAN_SOURCE_DIR}/View/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/View/*.h"
    "${OBSIDIAN_SOURCE_DIR}/View/*.hpp"
)
foreach(src IN LISTS view_sources)
    obsidian_scan_view_file("${src}")
endforeach()

function(obsidian_scan_render_file path)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Resources")
        message(SEND_ERROR "Resources include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

file(GLOB_RECURSE render_sources
    "${OBSIDIAN_SOURCE_DIR}/Render/*.c"
    "${OBSIDIAN_SOURCE_DIR}/Render/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/Render/*.h"
    "${OBSIDIAN_SOURCE_DIR}/Render/*.hpp"
)
foreach(src IN LISTS render_sources)
    # Tests may load synthetic WADs through Resources. The library itself must not.
    if(src MATCHES "/tests/")
        file(READ "${src}" contents)
        if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
            message(SEND_ERROR "SDL include found in ${src}")
            set(failed TRUE)
        endif()
    else()
        obsidian_scan_render_file("${src}")
    endif()
endforeach()

function(obsidian_scan_simulation_file path)
    file(READ "${path}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]SDL")
        message(SEND_ERROR "SDL include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]RasterForge")
        message(SEND_ERROR "RasterForge include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Render")
        message(SEND_ERROR "Render include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]View")
        message(SEND_ERROR "View include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Map")
        message(SEND_ERROR "Map include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Resources")
        message(SEND_ERROR "Resources include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Graphics")
        message(SEND_ERROR "Graphics include found in ${path}")
        set(failed TRUE PARENT_SCOPE)
    endif()
endfunction()

file(GLOB_RECURSE simulation_sources
    "${OBSIDIAN_SOURCE_DIR}/Simulation/*.c"
    "${OBSIDIAN_SOURCE_DIR}/Simulation/*.cpp"
    "${OBSIDIAN_SOURCE_DIR}/Simulation/*.h"
    "${OBSIDIAN_SOURCE_DIR}/Simulation/*.hpp"
)
foreach(src IN LISTS simulation_sources)
    obsidian_scan_simulation_file("${src}")
    file(READ "${src}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"]Content")
        message(SEND_ERROR "Content include found in ${src}")
        set(failed TRUE)
    endif()
endforeach()

file(GLOB_RECURSE content_headers
    "${OBSIDIAN_SOURCE_DIR}/Content/include/*.h"
    "${OBSIDIAN_SOURCE_DIR}/Content/include/*.hpp"
)
foreach(header IN LISTS content_headers)
    file(READ "${header}" contents)
    if(contents MATCHES "#[ \t]*include[ \t]*[<\"][^>\"]*[Jj]son" OR contents MATCHES "nlohmann")
        message(SEND_ERROR "JSON type leaked into public Content header ${header}")
        set(failed TRUE)
    endif()
endforeach()

file(GLOB platform_headers "${OBSIDIAN_SOURCE_DIR}/include/Obsidian/*.h")
foreach(header IN LISTS platform_headers)
    obsidian_scan_file("${header}" TRUE)
endforeach()

if(failed)
    message(FATAL_ERROR "SDL leaked outside the platform implementation")
endif()

message(STATUS "No SDL headers or types in public headers, RasterForge, Resources, Graphics, Map, View, Render, or Simulation")
