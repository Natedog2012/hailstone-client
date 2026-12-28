#include "app/group_indicators.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <exception>
#include <optional>
#include <tuple>

#include <imgui_internal.h>

#include "app/group_indicator_options.h"
#include "app/lua_ui.h"
#include "core/ascii_case.h"
#include "game/server_ext.h"
#include "game/targeting.h"
#include "mq/map_filter.h"
#include "net/game_connection.h"
#include "ui/text_floor.h"

namespace hailstone::app {
namespace {

// Use the same body samples as targeting. An actor hidden by terrain or a nameplate setting is still
// inside the camera frame. Never mirror a rear bearing by dividing by a negative clip.w.
std::optional<GroupIndicator> project(const game::Spawn& s, const glm::mat4& vp, float player_z,
                                      std::string_view name, int key) {
    const auto pos = s.display_valid ? s.display_position : s.position;
    const float dz = pos.z - s.heights.avatar_height - player_z;
    const auto clip = vp * glm::vec4(pos, 1.0f);
    if (!std::isfinite(dz) || !std::isfinite(clip.x) || !std::isfinite(clip.y) ||
        !std::isfinite(clip.w) || !std::isfinite(clip.z)) return {};
    if (game::npc_in_target_view(s, &vp, {})) return {};
    // Distance clipping alone does not mean the player should turn.
    if (clip.w > 0 && std::abs(clip.x) <= clip.w && std::abs(clip.y) <= clip.w) return {};

    // The first two projection rows carry the perspective scale. Undo it to get directions in the
    // camera plane. Behind us, use depth instead of screen Y so straight back points to the bottom.
    const auto axis = [&](int i) { return glm::length(glm::vec3(vp[0][i], vp[1][i], vp[2][i])); };
    const bool rear = clip.w < 0;
    const glm::vec2 v{clip.x / axis(0), rear ? -clip.w : -clip.y / axis(1)};
    const float length = glm::length(v);
    if (!std::isfinite(length) || length < 0.001f) return {};
    return GroupIndicator{name, key, v / length, dz, rear};
}

} // namespace

GroupIndicators group_indicators(const UiHost& host, const glm::mat4& view_proj, glm::vec3 feet,
                                 std::uint32_t hidden, const std::unordered_set<std::uint32_t>& invisible) {
    const auto& pins = host.group_indicator_pins;
    const auto vanilla = [&] { return host.map_filters && host.map_filters->vanilla_mode(); };
    if (!host.in_game || !host.conn || pins.empty() || vanilla()) return {};
    const auto& c = *host.conn;
    if (!c.in_zone_before_exit() || c.zone_change_pending() || !c.group().active || !c.world().player()) return {};
    const auto context = c.interaction_context();
    const auto current = [&] {
        return host.in_game && host.conn == &c && !c.zone_change_pending() && c.interaction_context() == context;
    };
    const auto visible_member = [&](const game::GroupMember& member) -> const game::Spawn* {
        if (member.offline || !pins.pinned(member.name)) return nullptr;
        const auto* s = c.group_member_spawn(member);
        // A stationary actor can be animation-stalled while its in-zone position is still valid.
        if (!s || s->id == c.world().player_id || s->is_corpse || s->linkdead ||
            s->id == hidden || invisible.contains(s->id) || ((s->is_npc || member.merc) && !s->mercenary))
            return nullptr;
        return s;
    };

    // The map's MARKER permission also governs these bearings. A hook can replace a spawn, the roster,
    // or even another provider. Keep only actor handles across calls, then read all positions at once.
    std::array<std::optional<net::GameConnection::ActorRef>, game::kGroupSlots> allowed{};
    bool hooks = false;
    try {
        hooks = c.server_ext().map_hooks(c);
        if (!current()) return {};
        if (hooks) {
            const auto source = [&] {
                const auto policy = c.server_ext().map_policy(c);
                const auto life = current() ? c.server_ext().lifecycle_revision(c) : 0;
                return std::tuple{policy.revision, policy.flags, life};
            };
            const auto before = source();
            if (!current()) return {};
            for (std::size_t i = 0; i < allowed.size(); ++i) {
                const auto* s = visible_member(c.group().slots[i]);
                if (!s) continue;
                const auto actor = c.captureActorRef(s->id);
                if (!actor) continue;
                const game::Spawn copy = *s;
                if (c.server_ext().map_visible(c, copy, 0)) allowed[i] = actor;
                if (!current()) return {};
            }
            if (source() != before || !current() || vanilla()) return {};
        }
    } catch (const std::exception&) {
        return {}; // A failed provider must never reveal the marker.
    }
    GroupIndicators out;
    const auto* me = c.world().player();
    if (!me || !c.group().active) return {};
    int key = 1;
    for (std::size_t i = 0; i < allowed.size(); ++i) {
        const auto& member = c.group().slots[i];
        if (member.name.empty() || iequals(member.name, me->name)) continue;
        if (++key > game::kGroupSlots) break;
        const auto* s = visible_member(member);
        if (!s || (hooks && (!allowed[i] || allowed[i]->id != s->id || !c.matches(*allowed[i])))) continue;
        if (const auto mark = project(*s, view_proj, feet.z, member.name, key)) out.members[out.count++] = *mark;
    }
    return out;
}

namespace {

// Read the last HUD paint, including when the UI is cached. Ignore the full-screen input and overlay
// surfaces. These rectangles are transient, so dragging a window or resizing /viewport takes effect at once.
struct Room {
    static constexpr std::size_t max_windows = 64;
    std::array<ImRect, max_windows + game::kGroupSlots> used;
    std::size_t count = 0;
    ImRect area;
    float gap;

    Room(ImVec4 view, float pad, float spacing)
        : area(view.x + pad, view.y + pad, view.x + view.z - pad, view.y + view.w - pad), gap(spacing) {
        for (const auto* window : ImGui::GetCurrentContext()->Windows) {
            if (!window->Active || window->Hidden || window->IsFallbackWindow ||
                (window->Flags & ImGuiWindowFlags_ChildWindow)) continue;
            ImRect r = window->OuterRectClipped;
            if (!r.Overlaps(area) || r.Contains(area)) continue;
            used[count++] = r;
            if (count == max_windows) break;
        }
    }

    // Slide the label along its own edge before moving it inside a HUD panel. Consider only the
    // boundaries of obstacles, independent of resolution. A pin must not push another off screen.
    std::optional<ImRect> place(ImVec2 size, glm::vec2 direction, bool side) {
        if (size.x > area.GetWidth() || size.y > area.GetHeight()) return {};
        const int across = side ? 0 : 1;
        const int along = 1 - across;
        const bool high = direction[across] > 0;
        const float edge = high ? area.Max[across] - size[across] : area.Min[across];
        const float mid = area.GetCenter()[along] + direction[along] / std::abs(direction[across]) *
                          area.GetSize()[across] * 0.5f;
        const float start = std::clamp(mid - size[along] * 0.5f, area.Min[along], area.Max[along] - size[along]);
        float best = FLT_MAX;
        std::optional<ImRect> result;
        float depth = edge;
        for (int row = 0; row < 3; ++row) {
            if (depth < area.Min[across] || depth + size[across] > area.Max[across] + 0.01f) break;
            float next = high ? -FLT_MAX : FLT_MAX;
            for (int sign : {-1, 1}) {
                ImVec2 p;
                p[along] = start;
                p[across] = depth;
                for (std::size_t step = 0; step <= count; ++step) {
                    if (p[along] < area.Min[along] || p[along] + size[along] > area.Max[along] + 0.01f) break;
                    const float cost = std::abs(p[along] - start) + std::abs(depth - edge) * 1.25f;
                    if (cost >= best) break;
                    ImRect box(p, {p.x + size.x, p.y + size.y});
                    bool blocked = false;
                    for (std::size_t i = 0; i < count; ++i) {
                        auto r = used[i];
                        r.Expand(gap - 0.5f);
                        if (!r.Overlaps(box)) continue;
                        next = high ? std::max(next, r.Min[across] - size[across] - 0.5f)
                                    : std::min(next, r.Max[across] + 0.5f);
                        p[along] = sign < 0 ? r.Min[along] - size[along] - 0.5f : r.Max[along] + 0.5f;
                        blocked = true;
                        break;
                    }
                    if (!blocked) {
                        result = box;
                        best = cost;
                        break;
                    }
                }
            }
            if (best == 0) break;
            depth = next;
        }
        if (result) used[count++] = *result;
        return result;
    }
};

void arrow(ImDrawList& list, ImVec2 center, glm::vec2 direction, float scale, ImU32 color) {
    const auto point = [&](float x, float y) {
        return ImVec2(center.x + (x * direction.x - y * direction.y) * scale,
                      center.y + (x * direction.y + y * direction.x) * scale);
    };
    const auto tip = point(13, 0), a = point(-11, -12), b = point(-11, 12), notch = point(-6, 0);
    const ImVec2 outline[] = {tip, a, notch, b};
    list.AddPolyline(outline, 4, IM_COL32(8, 17, 28, 245), 4 * scale, ImDrawFlags_Closed);
    list.AddTriangleFilled(tip, notch, a, color);
    list.AddTriangleFilled(tip, b, notch, color);
    list.AddTriangleFilled(tip, notch, a, IM_COL32(255, 255, 255, 70));
}

} // namespace

void paint_group_indicators(ImDrawList& list, const GroupIndicators& group, const GroupIndicatorOptions& options,
                            ImVec4 viewport, float scale) {
    if (!options.enabled || !group.count || scale <= 0 || viewport.z <= 0 || viewport.w <= 0) return;
    Room room(viewport, static_cast<float>(options.inset) * scale, 7 * scale);
    const float text_scale = scale * ui::text_scale();
    const float title_size = ui::floor_text_px(17 * text_scale, ui::text_floor_px());
    const float line_size = ui::floor_text_px(14 * text_scale, ui::text_floor_px());
    ImFont* font = ImGui::GetFont();
    const float pointer = 34 * scale;
    const float height = title_size + line_size + 14 * scale;
    list.PushClipRect({viewport.x, viewport.y}, {viewport.x + viewport.z, viewport.y + viewport.w}, true);
    for (std::size_t i = 0; i < group.count; ++i) {
        const auto& mark = group.members[i];
        const auto d = mark.direction;
        const bool side = std::abs(d.x) * viewport.w >= std::abs(d.y) * viewport.z;
        const bool positive = side ? d.x > 0 : d.y > 0;
        const bool level = std::abs(mark.elevation) <= static_cast<float>(options.height);
        const bool above = mark.elevation > 0;
        const ImU32 tint = level ? IM_COL32(177, 239, 216, 255) :
                           above ? IM_COL32(130, 210, 255, 255) : IM_COL32(255, 189, 133, 255);
        char detail[40];
        if (level) std::snprintf(detail, sizeof(detail), "Level");
        else if (options.numbers)
            std::snprintf(detail, sizeof(detail), "%.0f %s", std::max(1.0f, std::abs(mark.elevation)), above ? "above" : "below");
        else std::snprintf(detail, sizeof(detail), "%s", above ? "Above" : "Below");
        const float detail_width = font->CalcTextSizeA(line_size, FLT_MAX, 0, detail).x + 16 * scale;
        char title[96];
        float title_width = 0;
        std::optional<ImRect> box;
        for (int compact = options.compact ? 1 : 0; compact <= 1 && !box; ++compact) {
            const char* rear = mark.behind ? " \xc2\xb7 Behind" : "";
            if (compact) std::snprintf(title, sizeof(title), "F%d%s", mark.key, rear);
            else {
                if (mark.name.size() > 64) continue;
                std::snprintf(title, sizeof(title), "%.*s%s", static_cast<int>(mark.name.size()), mark.name.data(), rear);
            }
            title_width = font->CalcTextSizeA(title_size, FLT_MAX, 0, title).x;
            if (!compact && title_width > std::min(195 * scale, viewport.z * 0.28f)) continue;
            const float width = std::max(title_width, detail_width) + 20 * scale;
            box = room.place({width + (side ? pointer : 0), height + (side ? 0 : pointer)}, d, side);
        }
        if (!box) continue;
        const int axis = side ? 0 : 1;
        auto center = box->GetCenter();
        if (positive) {
            center[axis] = box->Max[axis] - pointer * 0.5f;
            box->Max[axis] -= pointer;
        } else {
            center[axis] = box->Min[axis] + pointer * 0.5f;
            box->Min[axis] += pointer;
        }
        arrow(list, center, d, scale, tint);
        list.AddRectFilled(box->Min, box->Max, IM_COL32(14, 18, 27, 235), 6 * scale);
        list.AddRect(box->Min, box->Max, IM_COL32(177, 205, 244, 84), 6 * scale);
        const auto left = [&](float w) {
            if (!side) return box->GetCenter().x - w * 0.5f;
            return positive ? box->Max.x - 10 * scale - w : box->Min.x + 10 * scale;
        };
        list.AddText(font, title_size, {left(title_width), box->Min.y + 6 * scale}, IM_COL32(241, 247, 255, 255), title);
        const float x = left(detail_width), y = box->Max.y - 6 * scale - line_size;
        list.AddText(font, line_size, {x + 16 * scale, y}, tint, detail);
        const float cy = y + line_size * 0.5f;
        for (float sign : {-1.0f, 1.0f}) {
            const float a = (level ? sign : above ? 1.0f : -1.0f) * 2 * scale;
            if (level) list.AddLine({x, cy + a}, {x + 10 * scale, cy + a}, tint, 2 * scale);
            else list.AddLine({x + (5 + sign * 5) * scale, cy + a}, {x + 5 * scale, cy - a}, tint, 2.5f * scale);
        }
    }
    list.PopClipRect();
}

} // namespace hailstone::app
