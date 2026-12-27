#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "assets/flora.h"
#include "render/culling.h"

namespace hailstone::render {

// How far round the camera the flora is drawn (the original's radius is not traced; docs/unknowns.md).
inline constexpr float kFloraReach = 400.0f;
// Hailstone's Flora Distance (display.flora_distance) reaches up to this far. Past kFloraReach the plants thin out
// with distance (flora_keep), so the far ring costs about what the near circle does.
inline constexpr float kMaxFloraReach = 1200.0f;

// The share of the plants kept at distance `d`: all within kFloraReach, (kFloraReach / d)^2 past it.
float flora_keep(float d);
float flora_coverage(float keep, float rank);

// The lawn's levels by distance: at most how many of a patch's blades each draws (the first ones) and the segments of
// a blade.
struct LawnLod {
    std::uint32_t blades = 0, segments = 0;
    std::uint32_t vertices() const { return blades * ((segments - 1) * 6 + 3); }
    bool shares_corners() const { return segments == 3; } // tufts, not single triangles (lawn_tuft_corners)
};
inline constexpr std::array<LawnLod, 3> kLawnLods = {{{49, 3}, {16, 3}, {9, 1}}};
// The corners of a square's tufts in the order lawn.vert numbers them, each that another triangle of its tuft already has
// (lawn_shape.glsl) under that one's number: 11 different ones of 15. A draw of them (display.grass_shared_corners) works
// each out once, and shows the same as one without. A tuft takes kTuftCorners of them.
inline constexpr std::uint32_t kTuftCorners = 15;
std::span<const std::uint16_t> lawn_tuft_corners();
// All of a patch's blades within kLawnFull; kLawnLods[1]'s count by kLawnNear, where the first draw ends, and [2]'s
// by kLawnMid, where the second ends.
inline constexpr float kLawnFull = 40.0f, kLawnNear = 90.0f, kLawnMid = 250.0f;
// Hailstone's Full Grass Distance (display.grass_full_distance, units) is kLawnFull's; the others and kLawnSteps stretch
// by the same share (FloraSelection::set_full_distance), but not for the simple layers.
inline constexpr float kMaxLawnFull = 200.0f;
inline int grass_full_distance(int units) {
    return units < static_cast<int>(kLawnFull) ? static_cast<int>(kLawnFull)
           : units > static_cast<int>(kMaxLawnFull) ? static_cast<int>(kMaxLawnFull) : units;
}
// A blade's width at its widest with all of a patch's blades, in units.
inline constexpr float kLawnBladeWidth = 0.24f;
// Hailstone's Grass Density (display.grass_density, a share): how many of kLawnLods' blades each draw has, the
// blades keeping their width, so less is sparser (and cheaper) and more is thicker.
inline constexpr float kMinGrassDensity = 0.25f, kMaxGrassDensity = 3.0f;
// The option in percent (the Options window's slider), clamped to 25 .. 300.
inline int grass_density_percent(int percent) { return percent < 25 ? 25 : percent > 300 ? 300 : percent; }
// kLawnLods[k]'s blades at `density` (clamped to the bounds above): at least one.
std::uint32_t lawn_lod_blades(std::size_t k, float density = 1.0f);
// How many of a patch's blades stand at distance `d`, smoothly fewer: kLawnLods[0]'s count to kLawnFull, [1]'s at
// kLawnNear, [2]'s from kLawnMid (each at `density`, lawn_lod_blades). Fractional: the last one is part grown.
float lawn_blades(float d, float density = 1.0f);
// A blade's width at distance `d`: wider as there are fewer than the nearest draw's (by the square root), so a patch
// keeps its cover; kLawnBladeWidth near at any density.
float lawn_blade_width(float d, float density = 1.0f);
// The level a patch at distance `d` has (an index into kLawnLods): one with at least lawn_blades(d) blades.
std::size_t lawn_lod(float d);
// The distances where one step of the lawn's draws ends and the next begins; kLawnNear and kLawnMid are among them,
// so a step has one level. Past the last, one more step.
inline constexpr std::array<float, 8> kLawnSteps = {40.0f, 52.0f, 64.0f, 76.0f, kLawnNear, 130.0f, 180.0f, kLawnMid};
inline constexpr std::size_t kLawnStepCount = kLawnSteps.size() + 1;
// The step a patch at distance `d` is drawn in (below kLawnStepCount), and where a step begins.
std::size_t lawn_step(float d);
float lawn_step_start(std::size_t step);
// The blades a step draws at `density`: those that can stand at its near end, its level's at most.
std::uint32_t lawn_step_blades(std::size_t step, float density = 1.0f);
// What a step's draw takes: lawn_step_blades while the shader measures the patch's distance from the same eye as the
// CPU (`same_eye`), else all of the level's (Vulkan's classic lighting leaves SceneLighting::camera unset).
std::uint32_t lawn_draw_blades(std::size_t step, float density, bool same_eye);
// How far before kFloraReach (and twice it) the patches a coarser stride drops fade out.
inline constexpr float kLawnStrideBand = 120.0f;
// How many patches each way one kept patch stands for at distance `d`: 1 within kFloraReach, 2 within twice it, 4
// past that (at least 1 / sqrt(flora_keep(d)), so the far lawn costs less than the near does). Powers of two, so the
// patches a coarser stride keeps are among those a finer one keeps.
std::uint32_t lawn_stride(float d);
// The coarsest stride (1, 2 or 4) that keeps the patch standing at `p`: its square's column and row are multiples of it.
std::uint32_t lawn_patch_stride(glm::vec2 p);
// A patch's height share at distance `d` by its own stride (lawn_patch_stride): 1, then down to 0 over
// kLawnStrideBand before the distance where lawn_stride drops it.
float lawn_patch_fade(std::uint32_t patch_stride, float d);
// The side of the square a patch covers at distance `d` (kLawnCell to 4 of them), growing over the same bands as the
// patches round it fade, so the cover stays whole.
float lawn_patch_side(std::uint32_t patch_stride, float d);

// With Hailstone's Simpler Far Grass (display.grass_simple, on unless turned off) the lawn further out, its slope and
// filling layers (lawn_slope_layers, lawn_fill_layers) with it, is drawn as fewer, wider, single triangles: the most a
// square's draw has of them, whatever Grass Density is (Simple Grass Thickness is theirs), and how much wider than their share they are. Together about half the cover
// of the tufts for a tenth of the corners, which is where the lawn's GPU time goes.
inline constexpr std::uint32_t kLawnSimpleBlades = 24;
inline constexpr float kSimpleBladeWiden = 1.3f;
// It keeps the whole tufts out to `start` units (Simple Grass Distance, display.grass_simple_distance) and is
// the simple blades alone from a little past it: the height share of each at distance `d`. The simple ones grow up
// among the tufts before those shrink away, so the ground is never barer between.
inline constexpr int kSimpleGrassDistance = 40, kMaxSimpleGrassDistance = 200;
inline int simple_grass_distance(int units) {
    return units < 0 ? 0 : units > kMaxSimpleGrassDistance ? kMaxSimpleGrassDistance : units;
}
struct LawnLayerMix {
    float whole = 1.0f, simple = 0.0f;
};
LawnLayerMix lawn_layer_mix(float d, float start);
// With Grass-Coloured Far Ground (display.grass_far_ground), the share of the simple layers that ground in the grass's
// colour stands in for at distance `d`, all but the first. The ground takes the colour over kFarGroundTurn units from `start` (zone.frag
// far_grass); only then do the layers go, over kFarGroundBand more, so none vanishes over ground of another colour.
inline constexpr float kFarGroundTurn = 40.0f, kFarGroundBand = 60.0f;
float lawn_ground_share(float d, float start);
// Simple Grass Thickness (display.grass_simple_thickness, percent): how many of all the simple blades' layers there are, the
// first and a slope's too.
inline constexpr int kMaxLayerThickness = 300;
inline int layer_thickness(int percent) {
    return percent < 0 ? 0 : percent > kMaxLayerThickness ? kMaxLayerThickness : percent;
}
// Simple Grass Width (display.grass_simple_width, percent): how wide the simple blades are, over kSimpleBladeWiden. It
// covers more ground with the same corners.
inline constexpr int kMinSimpleWidth = 50, kMaxSimpleWidth = 300;
inline int simple_grass_width(int percent) {
    return percent < kMinSimpleWidth ? kMinSimpleWidth : percent > kMaxSimpleWidth ? kMaxSimpleWidth : percent;
}
// Layer `n` in FloraPlant::flags: a slope's from 1, a filling one's from 0, each up to 31.
std::uint32_t lawn_layer_bits(std::uint32_t n, bool fill);
// There: drawn as simple blades (kLawnSimpleBlades).
inline constexpr std::uint32_t kLawnSimpleBit = 1u << 14;

// How the lawn looks on slopes and from above (Hailstone's own): the Options window's Grass sliders (display.grass_lean,
// grass_slope_thickness, grass_face and grass_fill, in percent). /debug_flora_look tries others, not saved.
struct LawnLook {
    // How far the blades turn downhill, as a share of the slope's angle: 0 upright whatever the ground, 1 square to the
    // ground, as on the flat, more hanging over it. Upright blades on a steep slope show an eye that faces it only
    // their tips and the ground between (lawn_slope_angle, shaders/lawn_shape.glsl).
    float lean = 0.3f;
    // How much more grass a slope gets: 0 none; 1 makes up for a square seen from above having more ground the steeper
    // it is; more is thicker (lawn_slope_layers).
    float thicken = 6.0f;
    // How far a blade turns about its own length to show the camera its flat side: 0 as it grew, 1 all the way
    // (lawn.vert). Its root and tip stay where they are.
    float face = 0.7f;
    // How many times over the lawn is filled in round the player as the camera zooms out and looks down, with new
    // blades that grow and shrink away again: 0 none (lawn_fill_layers, lawn_fill_view).
    float fill = 3.0f;
    // The look before all four, and before the patches' colours were blended (FloraInstance::own_color), for comparing.
    bool before = false;
    float shown_lean() const { return before ? 0.0f : lean; }
    float shown_thicken() const { return before ? 0.0f : thicken; }
    float shown_face() const { return before ? 0.0f : face; }
    float shown_fill() const { return before ? 0.0f : fill; }
    bool operator==(const LawnLook&) const = default;
};
inline constexpr float kMaxLawnLean = 3.0f, kMaxLawnThicken = 10.0f, kMaxLawnFill = 7.0f;
// /debug_flora_look's words over `now`: `before`, `after`, `reset` (to `saved`), `lean <percent>`, `thick <percent>`,
// `face <percent>` and `fill <percent>` (the last four show the new look), any of them together; nullopt for none or anything else.
std::optional<LawnLook> parse_lawn_look(std::string_view args, const LawnLook& now, const LawnLook& saved = {});
// The part of `look` a display option (without its "display.") sets, and the most it takes; null for another name.
struct LawnLookOption {
    float* share = nullptr;
    float most = 0.0f;
};
LawnLookOption lawn_look_option(std::string_view name, LawnLook& look);
inline constexpr std::array<std::string_view, 4> kLawnLookOptions = {"grass_lean", "grass_slope_thickness", "grass_face",
                                                                     "grass_fill"};
// How many times over a patch on ground of `slope` (dz/dx, dz/dy) is drawn besides the first, each time with blades of
// its own: 0 on ground up to 45 degrees (what Slope Limit grows without being raised), so only what is steeper costs
// more; growing to all of them at 50, at most kMaxLawnLayers. The fraction is the last one's share of its blades.
inline constexpr float kThickenWhole = 1.1917536f; // the rise of 50 degrees
inline constexpr std::uint32_t kMaxLawnLayers = 7; // three bits of FloraPlant::flags
float lawn_slope_layers(glm::vec2 slope, float thicken);
// How many filling layers a patch `off` units from the player has with the camera zoomed `zoom` units out, at most
// kMaxLawnFill: none in first person (0), then `fill` in a circle round the player that widens with the zoom to
// kFillPerZoom times it, thinning over its outer half. By kFillZoom units out it has all of `fill`.
inline constexpr float kFillPerZoom = 1.5f, kFillZoom = 16.0f;
float lawn_fill_layers(float off, float zoom, float fill);
// The share of `fill` for a camera that looks down by `radians` (0 level): none to `start` degrees (Fill From Above Start
// Angle, display.grass_fill_angle), then all of it at 85, about as far down as the camera turns.
inline constexpr int kFillStartAngle = 45, kMaxFillStartAngle = 80;
inline int fill_start_angle(int degrees) {
    return degrees < 0 ? 0 : degrees > kMaxFillStartAngle ? kMaxFillStartAngle : degrees;
}
float lawn_fill_view(float radians, int start = kFillStartAngle);
// The share of a further layer's blades that stand where `cover` of the patch's do (FloraInstance::cover): an edge
// frays the first layer, and takes a quarter as much from the ones that make a slope look covered.
float lawn_layer_cover(float cover);
// The height share of those further layers at distance `d`: whole to `start`, then they shrink away over kLayerFadeBand.
// Slope Fade Distance (display.grass_slope_fade, units) is `start` for the tufts' on a slope; at kSlopeFadeDistance they are gone by
// kLawnMid, where the blades are wide enough to cover level ground.
inline constexpr float kLayerFadeBand = 120.0f;
inline constexpr int kSlopeFadeDistance = 130, kMaxSlopeFadeDistance = 1000;
inline int slope_fade_distance(int units) {
    return units < 0 ? 0 : units > kMaxSlopeFadeDistance ? kMaxSlopeFadeDistance : units;
}
float lawn_layer_fade(float d, float start = static_cast<float>(kSlopeFadeDistance));

// How the plants shrink into the ground at the edge of the reach: Hailstone's Fade Out Amount
// (display.grass_fade_amount, percent: how much of their height is gone there, and of the tufts' layers on a slope past
// Slope Fade Distance; at 0 nothing fades) and Fade Out Length (display.grass_fade_length, percent of Flora Distance:
// how far before the edge it starts).
struct GrassFade {
    float amount = 1.0f, length = 0.2f;
};
inline constexpr int kGrassFadeAmount = 100, kGrassFadeLength = 20;
inline int grass_fade_percent(int percent) { return percent < 0 ? 0 : percent > 100 ? 100 : percent; }
// A plant's height share at distance `d` of `reach`.
float flora_edge_fade(float d, float reach, const GrassFade& fade = {});

// Bounds of all blades a patch can draw, including wind, footsteps and the lean on slopes (shaders/lawn.vert).
// `width` is the widest level's lawn_blade_width, before scaling by the patch's side.
Box lawn_patch_bounds(const assets::FloraInstance& patch, float side, float width);

} // namespace hailstone::render
