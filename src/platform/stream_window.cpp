#include "platform/stream_window.h"

#include <algorithm>
#include <cstdint>
#include <limits>

#include <SDL3/SDL.h>

#include "core/server_profile.h"

namespace hailstone::platform {
namespace {
constexpr char kOutput[] = "hailstone.stream_window";

bool SDLCALL keep_other_events(void* window, SDL_Event* event) {
    return SDL_GetWindowFromEvent(event) != window;
}

SDL_Rect fit_image(const SDL_Surface& dst, int width, int height) {
    const auto w = static_cast<std::int64_t>(dst.w) * height;
    const auto h = static_cast<std::int64_t>(dst.h) * width;
    const int fit_w = w <= h ? dst.w : std::max(1, static_cast<int>(h / height));
    const int fit_h = h <= w ? dst.h : std::max(1, static_cast<int>(w / width));
    return {(dst.w - fit_w) / 2, (dst.h - fit_h) / 2, fit_w, fit_h};
}

bool draw_vitals(SDL_Surface* dst, SDL_Rect image, const std::array<int, 3>& vitals) {
    if (image.w < 120 || image.h < 80) return true;
    constexpr SDL_Color colors[] = {{219, 64, 79, 255}, {72, 143, 255, 255}, {248, 194, 66, 255}};
    const int height = std::max(4, std::min(image.h / 80, image.w / 140));
    const int width = std::clamp(image.w / 6, 60, 1200);
    const int x = image.x + height * 2;
    int y = image.y + height * 2;
    for (std::size_t i = 0; i < vitals.size(); ++i) {
        if (vitals[i] < 0) continue;
        SDL_Rect border{x - 1, y - 1, width + 2, height + 2};
        SDL_Rect bar{x, y, width, height};
        if (!SDL_FillSurfaceRect(dst, &border, SDL_MapSurfaceRGB(dst, 9, 12, 18)) ||
            !SDL_FillSurfaceRect(dst, &bar, SDL_MapSurfaceRGB(dst, 41, 49, 65))) return false;
        bar.w = (width * std::min(100, vitals[i]) + 50) / 100;
        const auto color = colors[i];
        if (bar.w && !SDL_FillSurfaceRect(dst, &bar, SDL_MapSurfaceRGB(dst, color.r, color.g, color.b))) return false;
        y += height + std::max(3, height / 2);
    }
    return true;
}
} // namespace

StreamWindow::~StreamWindow() { close(); }

bool StreamWindow::open() {
    if (window_) return true;
    window_ = SDL_CreateWindow(kStreamWindowTitle, 1280, 720,
                               SDL_WINDOW_RESIZABLE | SDL_WINDOW_NOT_FOCUSABLE | SDL_WINDOW_HIDDEN);
    if (!window_) return false;
    if (!SDL_SetPointerProperty(SDL_GetWindowProperties(window_), kOutput, this) || !blank() ||
        !SDL_ShowWindow(window_)) {
        close();
        return false;
    }
    return true;
}

void StreamWindow::handle_event(SDL_Window* window, const SDL_Event& event) {
    if (event.type < SDL_EVENT_WINDOW_FIRST || event.type > SDL_EVENT_WINDOW_LAST) return;
    auto* stream = static_cast<StreamWindow*>(SDL_GetPointerProperty(SDL_GetWindowProperties(window), kOutput, nullptr));
    if (!stream) return;
    switch (event.type) {
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: stream->close_requested_ = true; break;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_EXPOSED:
    case SDL_EVENT_WINDOW_RESTORED: stream->needs_repaint_ = true; break;
    default: break;
    }
}

void StreamWindow::close() {
    if (!window_) return;
    // Once the window is destroyed SDL can no longer route its queued input by window ID.
    SDL_FilterEvents(keep_other_events, window_);
    SDL_DestroySurface(source_);
    source_ = nullptr;
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    close_requested_ = false;
    needs_repaint_ = false;
}

bool StreamWindow::update_surface() {
    if (!SDL_UpdateWindowSurface(window_)) return false;
    needs_repaint_ = false;
    return true;
}

bool StreamWindow::blank() {
    SDL_Surface* dst = window_ ? SDL_GetWindowSurface(window_) : nullptr;
    return dst && SDL_FillSurfaceRect(dst, nullptr, SDL_MapSurfaceRGB(dst, 0, 0, 0)) && update_surface();
}

bool StreamWindow::present(std::span<const std::byte> pixels, int width, int height, bool bgra, std::array<int, 3> vitals) {
    if (!window_ || close_requested_ || width <= 0 || height <= 0 || width > std::numeric_limits<int>::max() / 4 ||
        static_cast<std::uint64_t>(width) * height * 4 != pixels.size()) return false;
    // A resize invalidates the window surface. SDL owns it and returns the current one here.
    SDL_Surface* dst = SDL_GetWindowSurface(window_);
    if (!dst || dst->w <= 0 || dst->h <= 0) return false;
    const auto image = fit_image(*dst, width, height);
    if ((image.w != dst->w || image.h != dst->h) &&
        !SDL_FillSurfaceRect(dst, nullptr, SDL_MapSurfaceRGB(dst, 0, 0, 0))) return false;

    // Treat the fourth byte as unused so an alpha channel cannot blend an earlier frame into this one.
    // Reuse the SDL descriptor, borrowing the readback buffer only during the blit.
    const auto format = bgra ? SDL_PIXELFORMAT_BGRX32 : SDL_PIXELFORMAT_RGBX32;
    if (!source_ || source_->w != width || source_->h != height || source_->format != format) {
        SDL_DestroySurface(source_);
        source_ = SDL_CreateSurfaceFrom(width, height, format, nullptr, 0);
        if (!source_) return false;
        source_->pitch = width * 4;
    }
    source_->pixels = const_cast<std::byte*>(pixels.data());
    const bool copied = SDL_BlitSurfaceScaled(source_, nullptr, dst, &image, SDL_SCALEMODE_NEAREST);
    source_->pixels = nullptr;
    return copied && draw_vitals(dst, image, vitals) && update_surface();
}

} // namespace hailstone::platform
