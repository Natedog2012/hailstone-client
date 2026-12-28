#include "app/key_diagnostics.h"

#include <algorithm>
#include <format>
#include <utility>

#include "app/actions_ui.h"
#include "app/lua_ui.h"
#include "net/game_connection.h"

namespace hailstone::app {

namespace {

// ClientApp's key dispatch ignores both cycle-reply commands during gameplay. The chat edit box
// handles Tab and Shift+Tab itself. In particular, Tab is also Target nearest NPC by default.
bool chat_only(int cmd) {
    return cmd == static_cast<int>(game::KeyCommand::CYCLEREPLY) ||
           cmd == static_cast<int>(game::KeyCommand::CYCLEREPLY_BACK);
}

std::string label(const UiHost& host, int command) {
    if (auto id = game::command_label_eqstr(command); id && host.conn) {
        auto text = host.conn->strings().format(id, {});
        if (!text.empty()) return text;
    }
    return game::command_name(command);
}

std::string short_label(const KeyDiagnosticChoice& choice) {
    if (choice.command == static_cast<int>(game::KeyCommand::INVENTORY)) return "Inventory";
    return choice.label;
}

std::string shortcut(game::KeyCombo key) {
    return key.bound() ? game::key_text(key) : std::string{};
}

void show_key(KeyDiagnosticRow& row, game::KeyCombo key) {
    row.key = shortcut(key);
    row.key_code = key.code;
}

KeyDiagnosticRow conflict(const UiHost& host, const game::KeyMap& map, game::KeyCombo key) {
    KeyDiagnosticRow row;
    row.kind = "conflict";
    row.id = std::format("c{}", key.to_int());
    show_key(row, key);
    for (int cmd : game::listed_commands()) {
        if (chat_only(cmd)) continue;
        const auto primary = map.binding(cmd, 0), alternate = map.binding(cmd, 1);
        if (primary != key && alternate != key) continue;
        row.id += std::format("/{}", cmd);
        auto& option = row.choices.emplace_back();
        option.command = cmd;
        option.key = key;
        option.label = label(host, cmd);
        option.primary = shortcut(primary);
        option.alternate = shortcut(alternate);
    }
    const auto count = row.choices.size();
    if (count < 2) return row;
    row.title = short_label(row.choices[0]) + " + " + short_label(row.choices[1]);
    if (count > 2) row.title += std::format(" + {}", count - 2);
    row.reason = count == 2 ? "This shortcut runs both actions." : std::format("This shortcut runs {} actions.", count);
    for (auto& choice : row.choices) {
        if (count > 2) {
            choice.action = "Keep " + row.key + " here";
            choice.hint = std::format("Remove {} from the other {} actions.", row.key, count - 1);
            continue;
        }
        const auto& other = row.choices[choice.command == row.choices[0].command ? 1 : 0];
        const auto& retained = other.primary == row.key ? other.alternate : other.primary;
        choice.action = "Remove " + row.key + " from " + short_label(other);
        choice.hint = short_label(other) + (retained.empty() || retained == row.key ? " will be unbound." : " stays on " + retained + ".");
    }
    return row;
}

bool occupied(const game::KeyMap& map, game::KeyCombo key) {
    for (int cmd = 0; cmd < game::kKeyCommands; ++cmd)
        if (!chat_only(cmd) && (map.binding(cmd, 0) == key || map.binding(cmd, 1) == key)) return true;
    return false;
}

// A command that ships without a shortcut is optional. Offer only free defaults from the active key layout.
KeyDiagnosticRow missing(const UiHost& host, const game::KeyMap& map, int cmd) {
    KeyDiagnosticRow row;
    row.kind = "missing";
    row.id = std::format("m{}", cmd);
    row.title = label(host, cmd);
    for (int bank = 0; bank < 2; ++bank) {
        const auto key = map.default_binding(cmd, bank);
        if (!key.bound() || (bank && key == map.default_binding(cmd, 0))) continue;
        row.id += std::format("/{}", key.to_int());
        if (game::is_reserved_key(key) || occupied(map, key)) continue;
        auto& option = row.choices.emplace_back();
        option.command = cmd;
        option.bank = bank;
        option.key = key;
        option.label = shortcut(key);
        option.detail = bank ? "Default alternate" : "Default primary";
        option.action = "Assign " + option.label;
        option.hint = "No other action uses " + option.label + ".";
    }
    if (!row.choices.empty()) show_key(row, row.choices.front().key);
    row.reason = row.choices.empty() ? "No default shortcut is free." : "Neither key slot is assigned.";
    return row;
}

KeyDiagnosticRow broken(const game::KeyMap& map, HotbuttonDiagnostic link) {
    KeyDiagnosticRow row;
    row.kind = "broken";
    row.id = std::format("b{}/{}/{}", link.bar, link.page, link.slot);
    row.title = std::move(link.title);
    row.reason = std::move(link.reason);
    int cmd = static_cast<int>(game::KeyCommand::HOT1_1) + link.bar * game::kHotButtons + link.slot;
    auto key = map.binding(cmd, 0);
    show_key(row, key.bound() ? key : map.binding(cmd, 1));
    for (const auto& replacement : link.choices) {
        auto& option = row.choices.emplace_back();
        option.label = replacement.label;
        option.detail = replacement.detail;
        if (replacement.button.type == game::HotButtonType::SpellGem) option.gem = replacement.button.slot + 1;
        option.action = replacement.button.empty() ? "Clear hotbutton" : "Link to " + option.label;
        option.hint = option.detail;
    }
    row.link = std::move(link);
    return row;
}

const std::string& identity(const KeyDiagnosticRow& row) {
    return row.kind == "broken" ? row.link.identity : row.id;
}

} // namespace

void KeyDiagnostics::close() {
    valid_ = false;
    view_.rows.clear();
    view_.selected = view_.pending = 0;
    ++view_.revision;
}

const KeyDiagnosticView& KeyDiagnostics::view(UiHost& host) {
    const std::string_view character = host.conn ? std::string_view(host.conn->character_name()) : std::string_view{};
    if (owner_ != host.actions || character != view_.character ||
        (host.actions && character_path_ != host.actions->char_ini_path())) {
        close();
        owner_ = host.actions;
        character_path_ = owner_ ? owner_->char_ini_path() : std::filesystem::path{};
        view_.character = character;
        kept_.clear();
    }
    // Keep indices stable while reviewing. Apply revalidates against both the live state and the saved files.
    if (!valid_ || (owner_ && !view_.pending && (!before_.same_bindings(owner_->keymap()) ||
                                               links_ != hotbutton_diagnostics_revision(host)))) scan(host);
    return view_;
}

void KeyDiagnostics::scan(UiHost& host) {
    std::string selected;
    if (view_.selected) selected = view_.rows[static_cast<std::size_t>(view_.selected - 1)].id;
    close();
    valid_ = true;
    if (!owner_) return;
    before_ = owner_->keymap();
    links_ = hotbutton_diagnostics_revision(host);
    auto add = [&](KeyDiagnosticRow row) {
        if (kept_.contains(identity(row))) return;
        if (row.id == selected) view_.selected = static_cast<int>(view_.rows.size()) + 1;
        view_.rows.push_back(std::move(row));
    };
    for (auto code : before_.shared_combos()) {
        auto row = conflict(host, before_, game::KeyCombo::from_int(code));
        if (row.choices.size() >= 2) add(std::move(row));
    }
    for (int cmd : game::listed_commands()) {
        if (chat_only(cmd)) continue;
        if (before_.binding(cmd, 0).bound() || before_.binding(cmd, 1).bound()) continue;
        if (before_.default_binding(cmd, 0).bound() || before_.default_binding(cmd, 1).bound())
            add(missing(host, before_, cmd));
    }
    for (auto& link : scan_hotbuttons(host)) add(broken(before_, std::move(link)));
    if (!view_.selected && !view_.rows.empty()) view_.selected = 1;
}

std::string KeyDiagnostics::action(UiHost& host, std::string_view op, int row, int choice, std::int64_t revision) {
    if (!host.trusted_ui || !host.in_game || !host.actions) return "Keybinding diagnostics are unavailable.";
    view(host);
    if (op == "revert" || op == "rescan") {
        if (op == "rescan") {
            if (view_.pending) return "Apply or revert pending changes before rescanning.";
            kept_.clear();
        }
        scan(host);
        return {};
    }
    if (op == "apply") return view_.pending ? apply(host) : std::string{};
    if (revision != view_.revision || row <= 0 || row > static_cast<int>(view_.rows.size()))
        return "The list changed. Select the issue again.";
    auto& item = view_.rows[static_cast<std::size_t>(row - 1)];
    if (op == "stage") {
        if (choice < -1 || choice > static_cast<int>(item.choices.size())) return "Invalid repair.";
        view_.pending += static_cast<int>(choice >= 0) - static_cast<int>(item.staged >= 0);
        item.staged = choice;
    } else if (op != "select") return "Unknown diagnostic action.";
    view_.selected = row;
    ++view_.revision;
    return {};
}

std::string KeyDiagnostics::apply(UiHost& host) {
    auto draft = before_;
    std::vector<HotbuttonRepair> repairs;
    for (const auto& row : view_.rows) {
        if (row.staged <= 0) continue;
        auto i = static_cast<std::size_t>(row.staged - 1);
        const auto& choice = row.choices[i];
        if (row.kind == "broken") {
            const auto& link = row.link;
            const auto& replacement = link.choices[i];
            repairs.push_back({link.bar, link.page, link.slot, link.identity, replacement.button, replacement.target});
        } else if (row.kind == "conflict") {
            for (const auto& other : row.choices)
                if (other.command != choice.command)
                    for (int bank = 0; bank < 2; ++bank)
                        if (draft.binding(other.command, bank) == choice.key) draft.bind(other.command, bank, {});
        } else if (occupied(draft, choice.key) || !draft.bind(choice.command, choice.bank, choice.key)) {
            return "Two repairs use the same shortcut. Review your choices.";
        }
    }
    const bool keys = !before_.same_bindings(draft);
    if (keys && !before_.same_bindings(owner_->keymap())) return "Bindings changed. Revert and review them again.";
    std::string error;
    if (keys && !apply_hotbutton_repairs(host, repairs, true, error)) return error;
    if (keys && !owner_->apply_diagnostic_bindings(before_, draft, error)) return error;
    if (!apply_hotbutton_repairs(host, repairs, false, error)) {
        // Keys and hotbuttons live in separate files. Restore the edited banks if the second write fails.
        std::string rollback;
        if (keys && !owner_->apply_diagnostic_bindings(draft, before_, rollback)) {
            scan(host);
            return "Keyboard bindings were saved, but hotbuttons were not. " + error;
        }
        return error;
    }
    for (const auto& row : view_.rows)
        if (row.staged == 0) kept_.insert(identity(row));
    scan(host);
    return {};
}

} // namespace hailstone::app
