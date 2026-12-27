#include "render/flora_rules.h"

#include <vector>

#include <algorithm>
#include <cmath>

#include "assets/zone_flora.h"
#include "core/ascii_case.h"
#include "core/float_chars.h"

namespace hailstone::render {

float flora_keep(float d) {
    if (d <= kFloraReach) return 1.0f;
    const float r = kFloraReach / d;
    return r * r;
}

float flora_coverage(float keep, float rank) {
    // Spread each plant's removal over the final fifth of its own retention band.
    const float t = std::clamp((keep - rank) / std::max(0.00001f, 0.2f * (1.0f - rank)), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

namespace {
float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

std::uint32_t lawn_lod_blades(std::size_t k, float density) {
    if (k >= kLawnLods.size()) return 0;
    const float share = std::isnan(density) ? 1.0f : std::clamp(density, kMinGrassDensity, kMaxGrassDensity);
    const float n = static_cast<float>(kLawnLods[k].blades) * share;
    return std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::lround(n)));
}

// lawn.vert's lawn_blades, line for line (the push block's counts are lawn_lod_blades').
float lawn_blades(float d, float density) {
    const auto n0 = static_cast<float>(lawn_lod_blades(0, density)), n1 = static_cast<float>(lawn_lod_blades(1, density)),
               n2 = static_cast<float>(lawn_lod_blades(2, density));
    if (!(d > kLawnFull)) return n0;
    if (d <= kLawnNear) return n0 + (n1 - n0) * smooth(kLawnFull, kLawnNear, d);
    if (d <= kLawnMid) return n1 + (n2 - n1) * smooth(kLawnNear, kLawnMid, d);
    return n2;
}

float lawn_blade_width(float d, float density) {
    return kLawnBladeWidth * std::sqrt(static_cast<float>(lawn_lod_blades(0, density)) / lawn_blades(d, density));
}

std::size_t lawn_lod(float d) { return d < kLawnNear ? 0 : d < kLawnMid ? 1 : 2; }

std::size_t lawn_step(float d) {
    std::size_t step = 0;
    while (step < kLawnSteps.size() && !(d < kLawnSteps[step])) ++step;
    return step;
}

std::span<const std::uint16_t> lawn_tuft_corners() {
    static const std::vector<std::uint16_t> corners = [] {
        constexpr std::array<std::uint16_t, kTuftCorners> kFirst = {0, 1, 2, 0, 2, 5, 5, 2, 8, 9, 10, 11, 12, 13, 14};
        const std::uint32_t tufts = lawn_lod_blades(0, kMaxGrassDensity);
        std::vector<std::uint16_t> out;
        out.reserve(std::size_t{tufts} * kTuftCorners);
        for (std::uint32_t tuft = 0; tuft < tufts; ++tuft)
            for (const std::uint16_t corner : kFirst)
                out.push_back(static_cast<std::uint16_t>(tuft * kTuftCorners + corner));
        return out;
    }();
    return corners;
}

float lawn_step_start(std::size_t step) { return step == 0 ? 0.0f : kLawnSteps[step - 1]; }

std::uint32_t lawn_step_blades(std::size_t step, float density) {
    if (step >= kLawnStepCount) return 0;
    const float start = lawn_step_start(step);
    // A hundredth of a blade to spare: the shader's sum of the same distance may differ in the last bit.
    constexpr float kSpare = 0.01f;
    const auto standing = static_cast<std::uint32_t>(std::ceil(lawn_blades(start, density) + kSpare));
    return std::min(lawn_lod_blades(lawn_lod(start), density), standing);
}

std::uint32_t lawn_draw_blades(std::size_t step, float density, bool same_eye) {
    if (step >= kLawnStepCount) return 0;
    return same_eye ? lawn_step_blades(step, density) : lawn_lod_blades(lawn_lod(lawn_step_start(step)), density);
}

float lawn_patch_fade(std::uint32_t patch_stride, float d) {
    const float gone = patch_stride >= 4 ? -1.0f : patch_stride >= 2 ? kFloraReach * 2.0f : kFloraReach;
    if (gone < 0.0f) return 1.0f;
    return 1.0f - smooth(gone - kLawnStrideBand, gone, d);
}

float lawn_patch_side(std::uint32_t patch_stride, float d) {
    float side = 1.0f;
    if (patch_stride >= 2) side += smooth(kFloraReach - kLawnStrideBand, kFloraReach, d);
    if (patch_stride >= 4) side += 2.0f * smooth(kFloraReach * 2.0f - kLawnStrideBand, kFloraReach * 2.0f, d);
    return side * assets::kLawnCell;
}

std::optional<LawnLook> parse_lawn_look(std::string_view args, const LawnLook& now, const LawnLook& saved) {
    LawnLook look = now;
    const auto next = [&]() -> std::string_view {
        const auto start = args.find_first_not_of(" \t");
        if (start == std::string_view::npos) return args = {};
        const auto end = std::min(args.find_first_of(" \t", start), args.size());
        const std::string_view word = args.substr(start, end - start);
        args = args.substr(end);
        return word;
    };
    bool any = false;
    for (std::string_view word = next(); !word.empty(); word = next()) {
        any = true;
        if (iequals(word, "before")) look.before = true;
        else if (iequals(word, "after")) look.before = false;
        else if (iequals(word, "reset")) look = saved;
        else {
            float* const share = iequals(word, "lean")    ? &look.lean
                                 : iequals(word, "thick") ? &look.thicken
                                 : iequals(word, "face")  ? &look.face
                                 : iequals(word, "fill")  ? &look.fill
                                                          : nullptr;
            if (!share) return std::nullopt;
            const std::string_view value = next();
            float percent = 0.0f;
            const auto r = float_from_chars(value.data(), value.data() + value.size(), percent);
            const float most = 100.0f * (share == &look.lean      ? kMaxLawnLean
                                         : share == &look.thicken ? kMaxLawnThicken
                                         : share == &look.fill    ? kMaxLawnFill
                                                                  : 1.0f);
            if (r.ec != std::errc() || r.ptr != value.data() + value.size() || !(percent >= 0.0f && percent <= most))
                return std::nullopt;
            *share = percent / 100.0f;
            look.before = false;
        }
    }
    if (!any) return std::nullopt;
    return look;
}

LawnLookOption lawn_look_option(std::string_view name, LawnLook& look) {
    if (name == "grass_lean") return {&look.lean, kMaxLawnLean};
    if (name == "grass_slope_thickness") return {&look.thicken, kMaxLawnThicken};
    if (name == "grass_face") return {&look.face, 1.0f};
    if (name == "grass_fill") return {&look.fill, kMaxLawnFill};
    return {};
}

float lawn_ground_share(float d, float start) {
    return smooth(start + kFarGroundTurn, start + kFarGroundTurn + kFarGroundBand, d);
}

std::uint32_t lawn_layer_bits(std::uint32_t n, bool fill) {
    return (n & 7u) << 8 | (fill ? 1u << 11 : 0u) | (n >> 3 & 3u) << 12;
}

LawnLayerMix lawn_layer_mix(float d, float start) {
    if (!(start > 0.0f)) return {0.0f, 1.0f};
    const float half = std::min(start * 0.25f, 10.0f); // each takes half of the way
    return {1.0f - smooth(start + half, start + 2.0f * half, d), smooth(start, start + half, d)};
}

float lawn_slope_layers(glm::vec2 slope, float thicken) {
    // The ground's area over its square's, less 1; a tenth of a layer is left out, so gentle ground costs no draw.
    const float more = std::sqrt(1.0f + glm::dot(slope, slope)) - 1.0f;
    // None to 45 degrees, all of them from 50: no line where a hillside passes it.
    const float steep = smooth(1.0f, kThickenWhole, glm::length(slope));
    const float layers = more * thicken * steep - 0.1f;
    return layers > 0.0f ? std::min(layers, static_cast<float>(kMaxLawnLayers)) : 0.0f;
}

float lawn_fill_layers(float off, float zoom, float fill) {
    if (!(fill > 0.0f) || !(zoom > 0.0f)) return 0.0f;
    const float radius = kFillPerZoom * zoom;
    return std::min(fill, kMaxLawnFill) * smooth(0.0f, kFillZoom, zoom) * (1.0f - smooth(0.5f * radius, radius, off));
}

float lawn_fill_view(float radians, int start) {
    return smooth(glm::radians(static_cast<float>(fill_start_angle(start))), glm::radians(85.0f), radians);
}

float lawn_layer_cover(float cover) { return 1.0f - 0.25f * (1.0f - std::clamp(cover, 0.0f, 1.0f)); }

float flora_edge_fade(float d, float reach, const GrassFade& fade) {
    const float over = reach * fade.length;
    if (!(over > 0.0f)) return 1.0f;
    return 1.0f - fade.amount * (1.0f - std::clamp((reach - d) / over, 0.0f, 1.0f));
}

float lawn_layer_fade(float d, float start) { return 1.0f - smooth(start, start + kLayerFadeBand, d); }

Box lawn_patch_bounds(const assets::FloraInstance& patch, float side, float width) {
    // lawn.vert spreads roots over the square on the ground's plane. A blade grows to 110% of its
    // height and bends by at most that far. Allow its full width at the widest random scale and a
    // little slack for rounding at the edge of the view. Neither distance fade can enlarge a blade.
    // Bent over it is up to 1.08 times as long as it is high, and on a slope it may lie any way (lawn_slope_angle).
    const float height = 1.1f * 1.08f * patch.height;
    const float wide = 1.2f * width * (side / assets::kLawnCell);
    const float xy = 0.5f * side + height + wide + 0.1f;
    const float z = 0.5f * side * (std::abs(patch.slope.x) + std::abs(patch.slope.y)) + height + wide + 0.1f;
    const glm::vec3 extent(xy, xy, z);
    return {patch.position - extent, patch.position + extent};
}

std::uint32_t lawn_stride(float d) {
    if (!(d > kFloraReach)) return 1;
    return d > kFloraReach * 2.0f ? 4 : 2;
}

std::uint32_t lawn_patch_stride(glm::vec2 p) {
    const auto cx = static_cast<std::int64_t>(std::floor(p.x / assets::kLawnCell));
    const auto cy = static_cast<std::int64_t>(std::floor(p.y / assets::kLawnCell));
    if ((cx & 3) == 0 && (cy & 3) == 0) return 4; // two's complement: & 3 is the remainder of 4 for negatives too
    if ((cx & 1) == 0 && (cy & 1) == 0) return 2;
    return 1;
}

} // namespace hailstone::render
