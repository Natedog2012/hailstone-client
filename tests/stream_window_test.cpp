#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <string_view>

#include <SDL3/SDL.h>

#include "platform/stream_window.h"
#include "platform/window.h"

namespace {
using namespace hailstone::platform;

SDL_Window* output_window() {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* output = nullptr;
    for (int i = 0; i < count; ++i)
        if (std::string_view(SDL_GetWindowTitle(windows[i])) == "Hailstone Stream Output") output = windows[i];
    SDL_free(windows);
    return output;
}

using RGB = std::array<Uint8, 3>;
RGB pixel(SDL_Window* window, int x, int y) {
    RGB rgb{};
    Uint8 alpha = 0;
    REQUIRE(SDL_ReadSurfacePixel(SDL_GetWindowSurface(window), x, y, &rgb[0], &rgb[1], &rgb[2], &alpha));
    return rgb;
}

TEST_CASE("Stream window: only submitted pixels, optional vitals and black letterboxing reach the output") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    Window game({.hidden = true, .surface = WindowSurface::Native});
    StreamWindow stream;
    CHECK_FALSE(stream.is_open());
    CHECK_FALSE(stream.blank());
    REQUIRE(stream.open());
    REQUIRE(stream.is_open());
    SDL_Window* output = output_window();
    REQUIRE(output);
    CHECK((SDL_GetWindowFlags(output) & SDL_WINDOW_NOT_FOCUSABLE) != 0);
    const RGB black{};
    CHECK(pixel(output, 80, 80) == black);

    // A 320x180 window leaves 70 black pixels on each side of a square source image.
    REQUIRE(SDL_SetWindowSize(output, 320, 180));
    REQUIRE(game.poll_events());
    const std::array<std::byte, 4> rgba{std::byte{13}, std::byte{27}, std::byte{81}, std::byte{0}};
    const std::array<std::byte, 4> other{std::byte{38}, std::byte{90}, std::byte{33}, std::byte{0}};
    CHECK_FALSE(stream.present(rgba, 0, 1, false));
    CHECK_FALSE(stream.present(rgba, 1, -1, false));
    CHECK_FALSE(stream.present(rgba, std::numeric_limits<int>::max(), 2, false));
    CHECK_FALSE(stream.present(rgba, 2, 1, false));
    REQUIRE(stream.present(rgba, 1, 1, false));
    CHECK(pixel(output, 69, 80) == black);
    CHECK(pixel(output, 70, 80) == RGB{13, 27, 81});
    CHECK(pixel(output, 250, 80) == black);
    REQUIRE(stream.present(other, 1, 1, false));
    CHECK(pixel(output, 100, 80) == RGB{38, 90, 33});
    REQUIRE(stream.present(rgba, 1, 1, true, {50, 100, 0}));
    CHECK(pixel(output, 100, 80) == RGB{81, 27, 13});
    CHECK(pixel(output, 80, 9) == RGB{219, 64, 79});
    CHECK(pixel(output, 120, 9) == RGB{41, 49, 65});
    CHECK(pixel(output, 120, 16) == RGB{72, 143, 255});
    CHECK(pixel(output, 80, 23) == RGB{41, 49, 65});
    REQUIRE(stream.present(rgba, 1, 1, true, {-1, -1, 100}));
    CHECK(pixel(output, 80, 9) == RGB{248, 194, 66});
    CHECK(pixel(output, 80, 16) == RGB{81, 27, 13});
    REQUIRE(stream.blank());
    CHECK(pixel(output, 80, 9) == black);
    CHECK(pixel(output, 100, 80) == black);
}

TEST_CASE("Stream window: a new or exposed surface needs a fresh frame or black even while capture is paused") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    Window game({.hidden = true, .surface = WindowSurface::Native});
    StreamWindow stream;
    REQUIRE(stream.open());
    SDL_Window* output = output_window();
    REQUIRE(output);
    REQUIRE(game.poll_events());
    REQUIRE(stream.blank());
    bool reached_ui = false;
    game.set_event_listener([&](const SDL_Event& event) {
        if (SDL_GetWindowFromEvent(&event) == output) reached_ui = true;
    });
    const auto invalidate = [&](SDL_EventType type) {
        CHECK_FALSE(stream.needs_repaint());
        SDL_Event ev{};
        ev.type = type;
        ev.window.windowID = SDL_GetWindowID(output);
        REQUIRE(SDL_PushEvent(&ev));
        REQUIRE(game.poll_events());
        CHECK(stream.needs_repaint());
        CHECK_FALSE(stream.close_requested());
    };
    invalidate(SDL_EVENT_WINDOW_RESIZED);
    const std::array<std::byte, 4> rgba{std::byte{13}, std::byte{27}, std::byte{81}, std::byte{0}};
    CHECK_FALSE(stream.present(rgba, 2, 1, false));
    CHECK(stream.needs_repaint());
    REQUIRE(stream.present(rgba, 1, 1, false));
    CHECK(pixel(output, 640, 360) == RGB{13, 27, 81});
    invalidate(SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED);
    REQUIRE(stream.blank());
    CHECK(pixel(output, 640, 360) == RGB{});
    invalidate(SDL_EVENT_WINDOW_EXPOSED);
    REQUIRE(stream.blank());
    invalidate(SDL_EVENT_WINDOW_RESTORED);
    CHECK_FALSE(reached_ui);
    game.set_event_listener({});
    stream.close();
    CHECK_FALSE(stream.needs_repaint());
}

TEST_CASE("Stream window: closing the output and interacting with it do not reach the game or UI") {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    Window game({.hidden = true, .surface = WindowSurface::Native});
    game.set_hold_close_requests(true);
    StreamWindow stream;
    REQUIRE(stream.open());
    SDL_Window* output = output_window();
    REQUIRE(output);
    const SDL_WindowID id = SDL_GetWindowID(output);
    bool reached_ui = false;
    game.set_event_listener([&](const SDL_Event& event) {
        if (SDL_GetWindowFromEvent(&event) == output) reached_ui = true;
    });
    SDL_Event ev{};
    ev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    ev.button.windowID = id;
    ev.button.button = SDL_BUTTON_LEFT;
    REQUIRE(SDL_PushEvent(&ev));
    ev = {};
    ev.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    ev.window.windowID = id;
    REQUIRE(SDL_PushEvent(&ev));
    REQUIRE(game.poll_events());
    CHECK_FALSE(reached_ui);
    CHECK_FALSE(game.input().left_clicked);
    CHECK_FALSE(game.take_close_request());
    CHECK(stream.close_requested());
    game.set_event_listener({});
    REQUIRE(SDL_PushEvent(&ev));
    game.push_key(SDL_SCANCODE_W, true);
    stream.close();
    CHECK_FALSE(stream.is_open());
    CHECK_FALSE(stream.close_requested());
    CHECK_FALSE(output_window());
    REQUIRE(game.poll_events());
    CHECK_FALSE(game.take_close_request());
    CHECK(game.input().key_events.size() == 1);
    REQUIRE(stream.open());
    CHECK_FALSE(stream.close_requested());
    game.push_close_request();
    REQUIRE(game.poll_events());
    CHECK(game.take_close_request());
    CHECK_FALSE(stream.close_requested());
}
} // namespace
