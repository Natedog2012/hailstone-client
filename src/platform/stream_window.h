#pragma once

#include <array>
#include <cstddef>
#include <span>

union SDL_Event;
struct SDL_Surface;
struct SDL_Window;

namespace hailstone::platform {

// Main thread only. The game's Window owns SDL and polls both windows' events.
// Only the Vulkan renderer supplies a separate image for this window.
class StreamWindow {
public:
    StreamWindow() = default;
    ~StreamWindow();
    StreamWindow(const StreamWindow&) = delete;
    StreamWindow& operator=(const StreamWindow&) = delete;

    bool open();
    void close();
    bool is_open() const { return window_ != nullptr; }
    bool close_requested() const { return close_requested_; }
    // The window surface can be lost even while the output should stay black.
    bool needs_repaint() const { return needs_repaint_; }
    bool blank();
    // A complete, tightly packed image, top row first. Optional HP, mana and endurance percentages (-1 hides a bar).
    bool present(std::span<const std::byte> pixels, int width, int height, bool bgra,
                 std::array<int, 3> vitals = {-1, -1, -1});

private:
    friend class Window;
    static void handle_event(SDL_Window* window, const SDL_Event& event);
    bool update_surface();
    SDL_Window* window_ = nullptr;
    SDL_Surface* source_ = nullptr;
    bool close_requested_ = false;
    bool needs_repaint_ = false;
};

} // namespace hailstone::platform
