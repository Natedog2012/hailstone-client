#pragma once

#include <chrono>
#include <optional>

struct ImDrawList;
struct ImVec2;

namespace hailstone::game { struct Accessibility; }

namespace hailstone::ui {

// Drawn above the cached HUD. The pointer can move and a pulse can end without another ImGui frame.
class CursorLocator {
public:
    using Time = std::chrono::steady_clock::time_point;
    void update(bool visible, bool check_shortcut, Time now);
    static ImVec2 position();
    void draw(ImDrawList& list, ImVec2 pos, const game::Accessibility& options, float display_scale, Time now) const;

private:
    bool visible_ = false;
    std::optional<Time> started_;
};

} // namespace hailstone::ui
