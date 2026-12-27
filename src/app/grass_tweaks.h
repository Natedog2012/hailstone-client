#pragma once

// Hailstone's Grass presets (the Options window's Grass group; docs/graphics.md "Zone flora"): one choice that sets the
// grass sliders together, as app/light_tweaks.h does the light's. "Default" is each slider's default, "Old" the amount
// of grass there was before the sliders came. Sliders that match no preset show as Custom.

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "render/flora_rules.h"

namespace hailstone::app {

// The sliders a preset sets, as the display.grass_* keys save them. Flora Distance is not among them.
struct GrassTweaks {
    int density = 202;         // percent
    int full_distance = 40;    // units
    int slope_limit = 70;      // degrees
    int slope_thickness = 1000; // percent
    int slope_fade = 106;      // units
    int lean = -69;            // percent, uphill; under 0 downhill
    int fill = 74;             // percent
    int fill_angle = 22;       // degrees
    int face = 100;            // percent
    int moss_height = 100;     // percent
    int fade_amount = 100;     // percent
    int fade_length = 0;       // percent of Far End Distance, and of Flora Distance for the other plants
    int density_far = 62;      // percent
    int far_start = 90;        // units
    int far_end = 647;         // units
    int length = 144;          // percent
    int length_far = 200;      // percent
    // The finer ones (kGrassFineFields, lawn_tuning).
    int wide_squares = 0;      // 0 off
    int wide_start = 280;      // units
    int far_plain = 0;         // 0 off
    int plain_distance = 497;  // units
    int blade_width = 100;     // percent
    int far_widening = 101;    // percent
    int slope_start = 45;      // degrees
    int slope_fade_length = 120;// units
    int fill_size = 100;       // percent
    int fill_zoom = 16;        // units
    bool operator==(const GrassTweaks&) const = default;
};

struct GrassTweakField {
    std::string_view option; // the display option (ClientApp::set_display_option)
    int GrassTweaks::* value;
};
// Every slider, in the order grass_tweaks_text writes them: a new one goes last.
inline constexpr std::array<GrassTweakField, 27> kGrassTweakFields{{
    {"grass_density", &GrassTweaks::density},
    {"grass_full_distance", &GrassTweaks::full_distance},
    {"grass_slope_limit", &GrassTweaks::slope_limit},
    {"grass_slope_thickness", &GrassTweaks::slope_thickness},
    {"grass_slope_fade", &GrassTweaks::slope_fade},
    {"grass_lean", &GrassTweaks::lean},
    {"grass_fill", &GrassTweaks::fill},
    {"grass_fill_angle", &GrassTweaks::fill_angle},
    {"grass_face", &GrassTweaks::face},
    {"grass_moss_height", &GrassTweaks::moss_height},
    {"grass_fade_amount", &GrassTweaks::fade_amount},
    {"grass_fade_length", &GrassTweaks::fade_length},
    {"grass_density_far", &GrassTweaks::density_far},
    {"grass_far_start", &GrassTweaks::far_start},
    {"grass_far_end", &GrassTweaks::far_end},
    {"grass_length", &GrassTweaks::length},
    {"grass_length_far", &GrassTweaks::length_far},
    {"grass_wide_squares", &GrassTweaks::wide_squares},
    {"grass_wide_start", &GrassTweaks::wide_start},
    {"grass_far_plain", &GrassTweaks::far_plain},
    {"grass_plain_distance", &GrassTweaks::plain_distance},
    {"grass_blade_width", &GrassTweaks::blade_width},
    {"grass_far_widening", &GrassTweaks::far_widening},
    {"grass_slope_start", &GrassTweaks::slope_start},
    {"grass_slope_fade_length", &GrassTweaks::slope_fade_length},
    {"grass_fill_size", &GrassTweaks::fill_size},
    {"grass_fill_zoom", &GrassTweaks::fill_zoom},
}};

// The finer ones among them, which reach the renderer together (lawn_tuning), each with the least and most it takes.
struct GrassFineField {
    std::string_view option;
    int GrassTweaks::* value;
    int least, most;
};
inline constexpr std::array<GrassFineField, 10> kGrassFineFields{{
    {"grass_wide_squares", &GrassTweaks::wide_squares, 0, 1},
    {"grass_wide_start", &GrassTweaks::wide_start, 50, 1100},
    {"grass_far_plain", &GrassTweaks::far_plain, 0, 1},
    {"grass_plain_distance", &GrassTweaks::plain_distance, 60, 1700},
    {"grass_blade_width", &GrassTweaks::blade_width, 25, 300},
    {"grass_far_widening", &GrassTweaks::far_widening, 0, 200},
    {"grass_slope_start", &GrassTweaks::slope_start, 0, 80},
    {"grass_slope_fade_length", &GrassTweaks::slope_fade_length, 0, 500},
    {"grass_fill_size", &GrassTweaks::fill_size, 25, 400},
    {"grass_fill_zoom", &GrassTweaks::fill_zoom, 1, 60},
}};
// Where the far grass has turned into single flat blades unless set, for a Far Start Distance of `far_start`.
inline int usual_plain_distance(int far_start) {
    return far_start * static_cast<int>(render::kLawnMid) / static_cast<int>(render::kLawnNear);
}
// What a slider added later takes while it is not saved. With nothing saved each is the Default preset's; beside an older
// setting that did its work before, it goes by that one.
inline int unset_density_far(std::optional<int> density) { return density.value_or(GrassTweaks{}.density_far); }
// `small`: a computer found Low or Medium, which keeps the lawn as short as the other plants.
inline int unset_far_end(std::optional<int> flora_distance, bool small) {
    return flora_distance.value_or(small ? static_cast<int>(render::kFloraReach) : GrassTweaks{}.far_end);
}
inline int unset_plain_distance(int far_start) {
    return far_start == GrassTweaks{}.far_start ? GrassTweaks{}.plain_distance : usual_plain_distance(far_start);
}
// What they set in the renderer.
inline render::LawnTuning lawn_tuning(const GrassTweaks& v) {
    const auto of = [](int n) { return static_cast<float>(n); };
    return {.wide_at = v.wide_squares ? of(v.wide_start) + render::kLawnStrideBand : render::kLawnNever,
            .plain_at = v.far_plain ? of(v.plain_distance) : render::kLawnNever,
            .blade_width = of(v.blade_width) / 100.0f,
            .far_widening = of(v.far_widening) / 100.0f,
            .slope_start = glm::radians(of(v.slope_start)),
            .slope_fade_band = of(v.slope_fade_length),
            .fill_per_zoom = render::kFillPerZoom * of(v.fill_size) / 100.0f,
            .fill_zoom = of(v.fill_zoom)};
}

struct GrassTweakPreset {
    std::string_view name;
    GrassTweaks values;
};

// In the dropdown's order; the first is the defaults.
inline constexpr std::array<GrassTweakPreset, 2> kGrassTweakPresets{{
    {"Default", GrassTweaks{}},
    {"Old", GrassTweaks{100, 40, 45, 0, 130, 0, 0, 45, 0, 100, 100, 20, 100, 90, 400, 100, 100,
                        1, 280, 1, 250, 100, 100, 20, 120, 100, 16}},
}};

// The dropdown's entry for `values`: the first preset they match, else kGrassTweakPresets.size() (Custom).
inline std::size_t grass_tweak_preset(const GrassTweaks& values) {
    for (std::size_t i = 0; i < kGrassTweakPresets.size(); ++i)
        if (kGrassTweakPresets[i].values == values) return i;
    return kGrassTweakPresets.size();
}

// The player's own sliders, kept while a preset is on (display.grass_custom): kGrassTweakFields' values, spaced. A
// slider the text does not have yet takes its default; nullopt for anything else that is not such a list.
inline std::string grass_tweaks_text(const GrassTweaks& values) {
    std::string out;
    for (const auto& field : kGrassTweakFields) {
        if (!out.empty()) out += ' ';
        out += std::to_string(values.*field.value);
    }
    return out;
}
inline std::optional<GrassTweaks> parse_grass_tweaks(std::string_view text) {
    GrassTweaks out;
    std::size_t n = 0;
    while (!text.empty()) {
        if (n == kGrassTweakFields.size()) return std::nullopt;
        const std::string_view word = text.substr(0, text.find(' '));
        int value = 0;
        const auto r = std::from_chars(word.data(), word.data() + word.size(), value);
        if (r.ec != std::errc{} || r.ptr != word.data() + word.size()) return std::nullopt;
        out.*kGrassTweakFields[n++].value = value;
        text.remove_prefix(word.size() == text.size() ? word.size() : word.size() + 1);
    }
    if (n == 0) return std::nullopt;
    return out;
}

} // namespace hailstone::app
