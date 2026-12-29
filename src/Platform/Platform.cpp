// Obsidian — software-rendered 2.5D game engine
// Copyright (C) 2026 Ridejock
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.
// See LICENSE for details.

#include <Obsidian/Platform.h>

#include <stdexcept>
#include <string>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

namespace Obsidian {

struct Platform::Impl {
    bool initialized = false;
};

Platform::Platform()
    : m_impl(std::make_unique<Impl>())
{
    SDL_SetMainReady();
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }
    m_impl->initialized = true;
}

Platform::~Platform()
{
    if (m_impl && m_impl->initialized) {
        SDL_Quit();
        m_impl->initialized = false;
    }
}

Platform::Platform(Platform&&) noexcept = default;
Platform& Platform::operator=(Platform&&) noexcept = default;

} // namespace Obsidian
