// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Fryguy
#include "app/nameplate_manager_render.h"

#include <algorithm>
#include <chrono>
#include <numeric>
#include <span>
#include <tuple>
#include <utility>

#include "app/nameplate_manager_settings.h"

namespace hailstone::app::nameplates {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr auto kGeometryBudget = 12ms;
constexpr auto kStackingBudget = 18ms;
constexpr double kFadeRetentionMs = 60000;

} // namespace

FadeSettings::FadeSettings(const Settings& s, bool combat, bool target, bool pet)
    : hover(s.boolean("fade_hover")), change(s.boolean("fade_change")),
      held((combat && s.boolean("fade_combat")) || (target && s.boolean("fade_target")) ||
           (pet && s.boolean("fade_pet"))),
      opacity(static_cast<float>(s.number("fade_opacity") / 100)),
      delay(s.number("fade_delay")), duration(s.number("fade_duration")) {}

float IdleFade::step(const FadeSettings& s, double now, bool over, const FadeContent& next)
{
    const bool active = s.held || (s.hover && over);
    const bool reveal = !started || (s.change && next != content) || active || held;
    content = next;
    held = active;
    started = true;
    const float progress = s.duration > 0 ? static_cast<float>(std::clamp((now - since) / s.duration, 0.0, 1.0)) : 1;
    const float alpha = from + (to - from) * progress;
    const float goal = reveal || now < until ? 1.0f : s.opacity;
    if (goal != to) {
        from = alpha;
        to = goal;
        since = now;
    }
    if (reveal) until = std::max(now, from != to ? since + s.duration : now) + s.delay;
    return s.duration > 0 ? alpha : to;
}

std::optional<std::vector<game::NameplateCanvasModel>> Renderer::draw(
    game::NameplateCanvasRegistry& registry, const game::NameplateCanvasFrame& frame, const Settings& settings,
    bool combat, const ObservePlate& observe, bool full_names)
{
    return build(registry, frame, settings, combat, observe, std::nullopt, full_names, {});
}

std::optional<std::vector<game::NameplateCanvasModel>> Renderer::draw_frame(
    game::NameplateCanvasRegistry& registry, const game::NameplateCanvasFrame& frame, const Settings& settings,
    bool combat, std::uint32_t font_revision, const ObservePlate& observe, bool full_names, FadeInput input)
{
    return build(registry, frame, settings, combat, observe, font_revision, full_names, input);
}

std::optional<std::vector<game::NameplateCanvasModel>> Renderer::build(
    game::NameplateCanvasRegistry& registry, const game::NameplateCanvasFrame& frame, const Settings& settings,
    bool combat, const ObservePlate& observe, std::optional<std::uint32_t> font_revision, bool full_names, FadeInput input)
{
    if (!settings.boolean("enabled") || frame.candidates.size() > game::kCanvasMaxCandidates) {
        fades_.clear();
        return std::nullopt;
    }
    // A turn can take the whole crowd off screen. Keep its fade state for a minute,
    // trimming unseen entries earlier if a busy zone fills the cache.
    if (!input.settings || frame.now_ms < last_prune_ms_) fades_.clear();
    if (frame.now_ms < last_prune_ms_ || frame.now_ms - last_prune_ms_ >= 2000) {
        std::erase_if(fades_, [&](const auto& entry) { return frame.now_ms - entry.second.seen_ms > kFadeRetentionMs; });
        last_prune_ms_ = frame.now_ms;
    }
    if (frame.candidates.empty()) return std::nullopt;

    const auto started = Clock::now();
    const auto count = frame.candidates.size();
    const bool through_walls = settings.boolean("through_walls");
    const bool has_target = std::any_of(frame.candidates.begin(), frame.candidates.end(),
                                       [](const auto& candidate) { return candidate.context.target; });
    drawing_.begin(font_revision);
    presentation_.begin_frame(frame.now_ms);
    plates_.assign(count, std::nullopt);
    layout_.assign(count, {});
    order_.resize(count);
    std::iota(order_.begin(), order_.end(), std::size_t{0});
    const auto priority = [&](std::size_t i) {
        const auto& candidate = frame.candidates[i];
        return std::tuple(!candidate.context.target, candidate.depth, candidate.spawn.id);
    };
    // Prioritize the selected plate, then the nearest plates, when the drawing budget is exhausted.
    if (!std::is_sorted(order_.begin(), order_.end(), [&](auto a, auto b) { return priority(a) < priority(b); }))
        std::sort(order_.begin(), order_.end(), [&](auto a, auto b) { return priority(a) < priority(b); });

    auto commands_left = game::kCanvasMaxFrameCommands;
    auto vertices_left = game::kCanvasMaxFrameVertices;
    for (const auto index : order_) {
        const auto& actor = frame.candidates[index];
        auto& item = layout_[index];
        if (frame.already_claimed.test(index)) {
            item.hide = true;
            continue;
        }
        item.x = actor.x;
        item.y = actor.y;
        item.depth = actor.depth;
        item.id = actor.spawn.id;
        item.target = actor.context.target;
        const bool exhausted = !item.target &&
            (Clock::now() - started >= kGeometryBudget || !commands_left || !vertices_left);
        auto& plate = plates_[index];
        if (exhausted || !presentation_.visible(actor, settings, combat)) {
            item.hide = true;
            plate.emplace().hide = true;
            continue;
        }

        auto observation = observe ? observe(actor) : PlateObservations{};
        observation.combat = combat;
        observation.has_target = observation.has_target || has_target;
        plate = presentation_.prepare_visible(frame, actor, settings, observation, registry, drawing_, style_, full_names);
        if (!plate || plate->hide) {
            item.hide = true;
            continue;
        }
        if (plate->command_count > commands_left || plate->vertex_cost > vertices_left) {
            item.hide = true;
            drawing_.discard(*plate);
            continue;
        }
        commands_left -= plate->command_count;
        vertices_left -= plate->vertex_cost;
        const auto& b = plate->bounds;
        item.bounds = {b.x, b.y, b.w, b.h};
        item.stack = plate->stack;
        item.gap = plate->stack_gap;
        item.max_offset = plate->max_stack;
    }

    const auto& view = frame.viewport;
    stack_.place(layout_, {view.x, view.y, view.w, view.h}, [&] { return Clock::now() - started >= kStackingBudget; });

    // Previews stay readable. Hover uses the stacked bounds, including when no pixels are visible.
    std::optional<FadeSettings> fade;
    if (font_revision && input.settings)
        fade.emplace(*input.settings, combat || input.auto_attack, input.target || has_target, input.pet);
    const auto commands = drawing_.commands();
    std::vector<game::NameplateCanvasModel> result;
    result.reserve(count);
    for (const auto index : order_) {
        const auto& item = layout_[index];
        const auto& plate = plates_[index];
        if (!plate) continue;
        game::NameplateCanvasModel model;
        model.token = frame.candidates[index].token;
        model.hide = item.hidden || item.hide || plate->hide;
        if (!model.hide) {
            const auto plate_commands = commands.subspan(plate->first_command, plate->command_count);
            if (font_revision) model.frame_commands = plate_commands;
            else model.commands.assign(plate_commands.begin(), plate_commands.end());
            model.bounds = plate->bounds;
            model.offset_y = static_cast<float>(item.offset_y);
            if (fade) {
                const auto& actor = frame.candidates[index];
                const auto& ctx = actor.context;
                auto& state = fades_[actor.spawn.id];
                if (state.incarnation != actor.spawn.incarnation || frame.now_ms - state.seen_ms > kFadeRetentionMs) {
                    state.fade = {};
                    state.incarnation = actor.spawn.incarnation;
                }
                state.seen_ms = frame.now_ms;
                const float x = actor.x + model.bounds.x, y = actor.y + model.bounds.y + model.offset_y;
                const bool over = input.mouse_x >= x && input.mouse_x < x + model.bounds.w &&
                                  input.mouse_y >= y && input.mouse_y < y + model.bounds.h;
                const auto alpha = state.fade.step(*fade, frame.now_ms, over,
                    {ctx.hp_percent, ctx.mana_percent, ctx.endurance_percent, ctx.casting ? ctx.casting->spell_id : 0,
                     ctx.group_mark, ctx.raid_mark, ctx.target, actor.spawn.corpse});
                if (alpha < 1) for (auto& cmd : plate_commands) {
                    cmd.alpha *= alpha;
                    cmd.alpha2 *= alpha;
                }
            }
            model.clickable = plate->clickable;
            model.through_walls = through_walls || plate->through_walls;
        }
        // Check each model here so one extreme layout can fall back to a stock caption on its own.
        if (game::valid_canvas_model(model)) result.push_back(std::move(model));
    }
    if (fades_.size() > 2 * game::kCanvasMaxCandidates)
        std::erase_if(fades_, [&](const auto& entry) { return entry.second.seen_ms != frame.now_ms; });
    return result;
}

void Renderer::reset()
{
    presentation_.reset();
    fades_.clear();
    last_prune_ms_ = 0;
}

} // namespace hailstone::app::nameplates
