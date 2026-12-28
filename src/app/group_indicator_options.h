#pragma once

#include <algorithm>
#include <optional>
#include <string_view>

#include "core/config.h"

namespace hailstone::app {

// Hailstone's per-character display options. Keep the live values beside the other display settings so the
// world overlay can read them at camera speed without looking up strings in the configuration every frame.
struct GroupIndicatorOptions {
    bool enabled = false;
    bool numbers = true;
    bool compact = false;
    int height = 4; // feet within this many world units of each other count as level
    int inset = 10; // UI pixels

    static GroupIndicatorOptions load(const Config& config) {
        GroupIndicatorOptions options;
        options.enabled = config.get_bool("display.group_indicators", options.enabled);
        options.numbers = config.get_bool("display.group_indicator_numbers", options.numbers);
        options.compact = config.get_bool("display.group_indicator_compact", options.compact);
        options.height = clamp_height(config.get_int("display.group_indicator_height", options.height));
        options.inset = clamp_inset(config.get_int("display.group_indicator_inset", options.inset));
        return options;
    }

    std::optional<int> option(std::string_view name) const {
        if (name == "group_indicators") return enabled ? 1 : 0;
        if (name == "group_indicator_numbers") return numbers ? 1 : 0;
        if (name == "group_indicator_compact") return compact ? 1 : 0;
        if (name == "group_indicator_height") return height;
        if (name == "group_indicator_inset") return inset;
        return std::nullopt;
    }

    bool set(Config& config, std::string_view name, int value) {
        if (name == "group_indicators") {
            enabled = value != 0;
            config.set_bool("display.group_indicators", enabled);
        } else if (name == "group_indicator_numbers") {
            numbers = value != 0;
            config.set_bool("display.group_indicator_numbers", numbers);
        } else if (name == "group_indicator_compact") {
            compact = value != 0;
            config.set_bool("display.group_indicator_compact", compact);
        } else if (name == "group_indicator_height") {
            height = clamp_height(value);
            config.set_int("display.group_indicator_height", height);
        } else if (name == "group_indicator_inset") {
            inset = clamp_inset(value);
            config.set_int("display.group_indicator_inset", inset);
        } else {
            return false;
        }
        return true;
    }

private:
    static int clamp_height(int value) { return std::clamp(value, 0, 30); }
    static int clamp_inset(int value) { return std::clamp(value, 4, 80); }
};

} // namespace hailstone::app
