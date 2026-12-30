// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <Obsidian/Platform.h>

#include <cstdlib>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

namespace {

void forceDummySoftware()
{
#ifdef _WIN32
    _putenv_s("SDL_VIDEODRIVER", "dummy");
    _putenv_s("SDL_RENDER_DRIVER", "software");
#else
    setenv("SDL_VIDEODRIVER", "dummy", 1);
    setenv("SDL_RENDER_DRIVER", "software", 1);
#endif
}

void pushKey(SDL_EventType type, SDL_Keycode key, bool repeat)
{
    SDL_Event event_{};
    event_.type = type;
    event_.key.key = key;
    event_.key.repeat = repeat;
    event_.key.down = type == SDL_EVENT_KEY_DOWN;
    CHECK(SDL_PushEvent(&event_));
}

} // namespace

TEST(KeyRepeatDoesNotReleaseHeldMovementOrRetoggle)
{
    forceDummySoftware();
    Obsidian::Platform platform_;
    Obsidian::WindowConfig config_;
    config_.width = 64;
    config_.height = 48;
    Obsidian::Window window_(config_);

    pushKey(SDL_EVENT_KEY_DOWN, SDLK_W, false);
    pushKey(SDL_EVENT_KEY_DOWN, SDLK_W, true);
    pushKey(SDL_EVENT_KEY_DOWN, SDLK_W, true);
    window_.pollEvents();
    const std::vector<Obsidian::KeyEvent> held_ = window_.takeKeyEvents();
    CHECK_EQ(held_.size(), static_cast<std::size_t>(1));
    CHECK(held_[0].key == Obsidian::Key::W);
    CHECK(held_[0].pressed);

    bool forward_ = false;
    for (const Obsidian::KeyEvent& event_ : held_) {
        if (event_.key == Obsidian::Key::W) {
            forward_ = event_.pressed;
        }
    }
    CHECK(forward_);

    pushKey(SDL_EVENT_KEY_UP, SDLK_W, false);
    window_.pollEvents();
    const std::vector<Obsidian::KeyEvent> released_ = window_.takeKeyEvents();
    CHECK_EQ(released_.size(), static_cast<std::size_t>(1));
    CHECK(released_[0].key == Obsidian::Key::W);
    CHECK(!released_[0].pressed);

    pushKey(SDL_EVENT_KEY_DOWN, SDLK_TAB, false);
    pushKey(SDL_EVENT_KEY_DOWN, SDLK_TAB, true);
    pushKey(SDL_EVENT_KEY_DOWN, SDLK_TAB, true);
    window_.pollEvents();
    const std::vector<Obsidian::KeyEvent> toggles_ = window_.takeKeyEvents();
    int presses_ = 0;
    for (const Obsidian::KeyEvent& event_ : toggles_) {
        CHECK(event_.key == Obsidian::Key::Tab);
        if (event_.pressed) {
            ++presses_;
        }
    }
    CHECK_EQ(presses_, 1);

    pushKey(SDL_EVENT_KEY_UP, SDLK_TAB, false);
    window_.pollEvents();
    const std::vector<Obsidian::KeyEvent> tabUp_ = window_.takeKeyEvents();
    CHECK_EQ(tabUp_.size(), static_cast<std::size_t>(1));
    CHECK(!tabUp_[0].pressed);
}
