# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

# Strict warnings for Obsidian / RasterForge / Resources / Graphics / Map / View / Render / Simulation targets only.
# Third-party code (SDL) is not passed through this function.

function(obsidian_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4
            /permissive-
            /utf-8
            /Zc:__cplusplus
            /Zc:preprocessor
            $<$<BOOL:${OBSIDIAN_WARNINGS_AS_ERRORS}>:/WX>
        )
        if(OBSIDIAN_WARNINGS_AS_ERRORS)
            get_target_property(type ${target} TYPE)
            if(type STREQUAL "STATIC_LIBRARY")
                set_property(TARGET ${target} APPEND PROPERTY STATIC_LIBRARY_OPTIONS /WX)
            else()
                target_link_options(${target} PRIVATE /WX)
            endif()
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wshadow
            -Wconversion
            -Wsign-conversion
            -Wdouble-promotion
            -Wnon-virtual-dtor
            -Wold-style-cast
            -Woverloaded-virtual
            $<$<BOOL:${OBSIDIAN_WARNINGS_AS_ERRORS}>:-Werror>
        )
    endif()
endfunction()
