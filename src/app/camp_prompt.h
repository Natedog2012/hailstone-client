#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "game/camp_warning.h"

namespace hailstone::ui { class UiTextures; }

namespace hailstone::app {

// One client-owned question for every interface, including packs without a confirmation window.
class CampPrompt {
public:
    struct Destination {
        std::uint32_t kind = 0;
        bool window_close = false;
    };

    // True holds the request before sitting or sending OP_Camp. A repeated request cannot
    // change the destination behind the question the player is answering.
    bool request(const game::Inventory& inventory, std::uint32_t kind, bool enabled);
    bool open() const { return !items_.empty(); }
    void mark_window_close() { destination_.window_close = true; }
    void dismiss() { items_.clear(); }

    // Only Camp anyway returns a destination. Both checkboxes edit the same character option.
    std::optional<Destination> draw(const game::Inventory& inventory, ui::UiTextures* textures, bool& enabled);

private:
    Destination destination_;
    std::vector<game::TemporaryItem> items_;
    std::uint64_t revision_ = 0;
    bool options_ = false;
    bool focus_ = false;
};

} // namespace hailstone::app
