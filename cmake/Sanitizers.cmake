# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Ervin Ashley

# AddressSanitizer + UndefinedBehaviorSanitizer, and ThreadSanitizer.
# Flags are applied globally so FetchContent SDL is instrumented too.
# TSan cannot be combined with ASan.

if((OBSIDIAN_UBSAN OR OBSIDIAN_TSAN) AND MSVC)
    message(FATAL_ERROR "OBSIDIAN_UBSAN / OBSIDIAN_TSAN require GCC or Clang")
endif()
if(OBSIDIAN_TSAN AND OBSIDIAN_ASAN)
    message(FATAL_ERROR "OBSIDIAN_TSAN cannot be combined with OBSIDIAN_ASAN")
endif()

if(OBSIDIAN_ASAN)
    if(MSVC)
        add_compile_options(/fsanitize=address)
        foreach(lang C CXX)
            string(REGEX REPLACE "/RTC[1csu]+" "" CMAKE_${lang}_FLAGS_DEBUG
                "${CMAKE_${lang}_FLAGS_DEBUG}")
        endforeach()
        foreach(kind EXE SHARED MODULE)
            string(REGEX REPLACE "/INCREMENTAL(:YES)?( |$)" "/INCREMENTAL:NO "
                CMAKE_${kind}_LINKER_FLAGS_DEBUG "${CMAKE_${kind}_LINKER_FLAGS_DEBUG}")
        endforeach()
        add_link_options(/INCREMENTAL:NO)
        get_filename_component(obsidian_cl_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        file(GLOB obsidian_asan_dlls "${obsidian_cl_dir}/clang_rt.asan*_dynamic-x86_64.dll")
        if(obsidian_asan_dlls)
            file(COPY ${obsidian_asan_dlls} DESTINATION "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
        endif()
    else()
        add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address)
    endif()
endif()

if(OBSIDIAN_UBSAN)
    add_compile_options(-fsanitize=undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=undefined)
endif()

if(OBSIDIAN_TSAN)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()
