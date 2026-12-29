// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Obsidian/Platform.h>

#include <format>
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
        throw std::runtime_error(std::format("SDL_Init failed: {}", SDL_GetError()));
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

} // namespace Obsidian
