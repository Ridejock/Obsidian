// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include <Obsidian/Platform.h>

#include <format>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

namespace Obsidian {
namespace {

[[noreturn]] void throwSdl(const char* what)
{
    throw std::runtime_error(std::format("{}: {}", what, SDL_GetError()));
}

void checkSdl(bool ok, const char* what)
{
    if (!ok) {
        throwSdl(what);
    }
}

} // namespace

struct Window::Impl {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    int textureWidth = 0;
    int textureHeight = 0;
    bool closeRequested = false;
    std::vector<KeyEvent> keyEvents;

    ~Impl()
    {
        if (texture != nullptr) {
            SDL_DestroyTexture(texture);
        }
        if (renderer != nullptr) {
            SDL_DestroyRenderer(renderer);
        }
        if (window != nullptr) {
            SDL_DestroyWindow(window);
        }
    }

    void handleEvent(const SDL_Event& event)
    {
        if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            closeRequested = true;
        }
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
            closeRequested = true;
        }
        if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
            Key mapped_ = Key::Unknown;
            switch (event.key.key) {
            case SDLK_LEFT:
                mapped_ = Key::Left;
                break;
            case SDLK_RIGHT:
                mapped_ = Key::Right;
                break;
            case SDLK_UP:
                mapped_ = Key::Up;
                break;
            case SDLK_DOWN:
                mapped_ = Key::Down;
                break;
            case SDLK_P:
                mapped_ = Key::P;
                break;
            case SDLK_L:
                mapped_ = Key::L;
                break;
            case SDLK_T:
                mapped_ = Key::T;
                break;
            case SDLK_MINUS:
                mapped_ = Key::Minus;
                break;
            case SDLK_EQUALS:
                mapped_ = Key::Equals;
                break;
            case SDLK_PLUS:
                mapped_ = Key::Plus;
                break;
            default:
                break;
            }
            if (mapped_ != Key::Unknown) {
                KeyEvent keyEvent_;
                keyEvent_.key = mapped_;
                keyEvent_.pressed = event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat;
                keyEvent_.shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;
                if (event.type == SDL_EVENT_KEY_UP) {
                    keyEvent_.pressed = false;
                }
                keyEvents.push_back(keyEvent_);
            }
        }
    }

    void ensureTexture(int width, int height)
    {
        if (texture != nullptr && textureWidth == width && textureHeight == height) {
            return;
        }
        if (texture != nullptr) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                    width, height);
        if (texture == nullptr) {
            throwSdl("SDL_CreateTexture failed");
        }
        checkSdl(SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST),
                 "SDL_SetTextureScaleMode failed");
        textureWidth = width;
        textureHeight = height;
        checkSdl(SDL_SetRenderLogicalPresentation(renderer, width, height,
                                                  SDL_LOGICAL_PRESENTATION_LETTERBOX),
                 "SDL_SetRenderLogicalPresentation failed");
    }
};

Window::Window(const WindowConfig& config)
    : m_impl(std::make_unique<Impl>())
{
    if (config.width <= 0 || config.height <= 0) {
        throw std::runtime_error("Window size must be positive");
    }

    SDL_WindowFlags flags_ = 0;
    if (config.resizable) {
        flags_ |= SDL_WINDOW_RESIZABLE;
    }
    if (config.highPixelDensity) {
        flags_ |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    }

    m_impl->window = SDL_CreateWindow(config.title.c_str(), config.width, config.height, flags_);
    if (m_impl->window == nullptr) {
        throwSdl("SDL_CreateWindow failed");
    }

    m_impl->renderer = SDL_CreateRenderer(m_impl->window, nullptr);
    if (m_impl->renderer == nullptr) {
        throwSdl("SDL_CreateRenderer failed");
    }
    checkSdl(SDL_SetDefaultTextureScaleMode(m_impl->renderer, SDL_SCALEMODE_NEAREST),
             "SDL_SetDefaultTextureScaleMode failed");
}

Window::~Window() = default;

void Window::pollEvents()
{
    SDL_Event event_;
    while (SDL_PollEvent(&event_)) {
        m_impl->handleEvent(event_);
    }
}

void Window::waitEvents(int timeoutMs)
{
    SDL_Event event_;
    if (SDL_WaitEventTimeout(&event_, timeoutMs)) {
        m_impl->handleEvent(event_);
    }
    pollEvents();
}

std::vector<KeyEvent> Window::takeKeyEvents()
{
    std::vector<KeyEvent> events_ = std::move(m_impl->keyEvents);
    m_impl->keyEvents.clear();
    return events_;
}

bool Window::shouldClose() const
{
    return m_impl->closeRequested;
}

bool Window::isMinimized() const
{
    const SDL_WindowFlags flags_ = SDL_GetWindowFlags(m_impl->window);
    return (flags_ & SDL_WINDOW_MINIMIZED) != 0;
}

int Window::windowWidth() const
{
    int width_ = 0;
    int height_ = 0;
    checkSdl(SDL_GetWindowSize(m_impl->window, &width_, &height_), "SDL_GetWindowSize failed");
    return width_;
}

int Window::windowHeight() const
{
    int width_ = 0;
    int height_ = 0;
    checkSdl(SDL_GetWindowSize(m_impl->window, &width_, &height_), "SDL_GetWindowSize failed");
    return height_;
}

int Window::pixelWidth() const
{
    int width_ = 0;
    int height_ = 0;
    checkSdl(SDL_GetWindowSizeInPixels(m_impl->window, &width_, &height_),
             "SDL_GetWindowSizeInPixels failed");
    return width_;
}

int Window::pixelHeight() const
{
    int width_ = 0;
    int height_ = 0;
    checkSdl(SDL_GetWindowSizeInPixels(m_impl->window, &width_, &height_),
             "SDL_GetWindowSizeInPixels failed");
    return height_;
}

void Window::setSize(int width, int height)
{
    if (width <= 0 || height <= 0) {
        throw std::runtime_error("Window size must be positive");
    }
    checkSdl(SDL_SetWindowSize(m_impl->window, width, height), "SDL_SetWindowSize failed");
    SDL_SyncWindow(m_impl->window);
}

void Window::minimize()
{
    if (!SDL_MinimizeWindow(m_impl->window)) {
        return;
    }
    SDL_SyncWindow(m_impl->window);
}

void Window::restore()
{
    if (!SDL_RestoreWindow(m_impl->window)) {
        return;
    }
    SDL_SyncWindow(m_impl->window);
}

bool Window::draw(const RasterForge::Framebuffer& framebuffer)
{
    int outputW_ = 0;
    int outputH_ = 0;
    checkSdl(SDL_GetCurrentRenderOutputSize(m_impl->renderer, &outputW_, &outputH_),
             "SDL_GetCurrentRenderOutputSize failed");
    if (isMinimized() || outputW_ <= 0 || outputH_ <= 0) {
        return false;
    }

    m_impl->ensureTexture(framebuffer.width(), framebuffer.height());
    checkSdl(SDL_UpdateTexture(m_impl->texture, nullptr, framebuffer.pixels(),
                               framebuffer.pitchBytes()),
             "SDL_UpdateTexture failed");
    checkSdl(SDL_SetRenderDrawColor(m_impl->renderer, 0, 0, 0, 255),
             "SDL_SetRenderDrawColor failed");
    checkSdl(SDL_RenderClear(m_impl->renderer), "SDL_RenderClear failed");
    checkSdl(SDL_RenderTexture(m_impl->renderer, m_impl->texture, nullptr, nullptr),
             "SDL_RenderTexture failed");
    return true;
}

void Window::swap()
{
    checkSdl(SDL_RenderPresent(m_impl->renderer), "SDL_RenderPresent failed");
}

void Window::present(const RasterForge::Framebuffer& framebuffer)
{
    if (draw(framebuffer)) {
        swap();
    }
}

bool Window::readOutputRgba(std::vector<std::uint8_t>& out, int& width, int& height)
{
    SDL_Surface* surface_ = SDL_RenderReadPixels(m_impl->renderer, nullptr);
    if (surface_ == nullptr) {
        return false;
    }

    SDL_Surface* converted_ = SDL_ConvertSurface(surface_, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surface_);
    if (converted_ == nullptr) {
        return false;
    }

    if (SDL_MUSTLOCK(converted_) && !SDL_LockSurface(converted_)) {
        SDL_DestroySurface(converted_);
        return false;
    }

    width = converted_->w;
    height = converted_->h;
    out.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u, 0);
    const auto* src_ = static_cast<const std::uint8_t*>(converted_->pixels);
    for (int y_ = 0; y_ < height; ++y_) {
        const std::uint8_t* row_ =
            src_ + static_cast<std::size_t>(y_) * static_cast<std::size_t>(converted_->pitch);
        std::uint8_t* dst_ =
            out.data() + static_cast<std::size_t>(y_) * static_cast<std::size_t>(width) * 4u;
        for (int x_ = 0; x_ < width; ++x_) {
            dst_[x_ * 4 + 0] = row_[x_ * 4 + 0];
            dst_[x_ * 4 + 1] = row_[x_ * 4 + 1];
            dst_[x_ * 4 + 2] = row_[x_ * 4 + 2];
            dst_[x_ * 4 + 3] = row_[x_ * 4 + 3];
        }
    }
    if (SDL_MUSTLOCK(converted_)) {
        SDL_UnlockSurface(converted_);
    }
    SDL_DestroySurface(converted_);
    return true;
}

} // namespace Obsidian
