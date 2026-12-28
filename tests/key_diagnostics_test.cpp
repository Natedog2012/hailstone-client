#include <doctest/doctest.h>

#include <memory>

#include "app/actions_ui.h"
#include "app/lua_ui.h"
#include "core/config.h"
#include "scratch_dir.h"

using namespace hailstone;

namespace {

constexpr int jump = static_cast<int>(game::KeyCommand::JUMP);
constexpr int forward = static_cast<int>(game::KeyCommand::FORWARD);
constexpr int inventory = static_cast<int>(game::KeyCommand::INVENTORY);
constexpr int target = static_cast<int>(game::KeyCommand::TARGETNPC);
constexpr game::KeyCombo w{0x11}, space{0x39};

struct Editor {
    test::ScratchDir files{"key_diagnostics"};
    const std::filesystem::path path = files.path() / "hailstone.ini";
    Config config;
    std::unique_ptr<app::ActionsUi> actions = std::make_unique<app::ActionsUi>(config, path);
    game::KeyMap& map = actions->keymap();
    app::UiHost host;
    app::KeyDiagnostics& diag = host.key_diagnostics;

    Editor() {
        host.actions = actions.get();
        host.in_game = host.ui_ready = true;
        actions->enter_zone(files.path() / "hotbuttons.ini");
        host.hot_buttons = &actions->hot_buttons();
    }
    const app::KeyDiagnosticView& view() { return diag.view(host); }
    int find(std::string_view kind, int code = 0) {
        const auto& rows = view().rows;
        for (std::size_t i = 0; i < rows.size(); ++i)
            if (rows[i].kind == kind && rows[i].key_code == code) return static_cast<int>(i + 1);
        return 0;
    }
    void stage(int index, int choice) {
        REQUIRE(index > 0);
        const auto error = diag.action(host, "stage", index, choice, view().revision);
        REQUIRE(error.empty());
    }
    void save() {
        map.save(config);
        config.set_int("OtherSetting", 42);
        REQUIRE(config.save_now(path));
    }
};

} // namespace

TEST_CASE("Keybinding diagnostics: distinct owners across both banks and exact modifier chords") {
    Editor f;
    const auto initial = f.view().rows.size();
    const game::KeyCombo chord{0x43, true, true, true};
    REQUIRE(f.map.bind(jump, 0, chord));
    REQUIRE(f.map.bind(jump, 1, chord));
    REQUIRE(f.map.bind(inventory, 1, {0x43, true}));
    CHECK(f.view().rows.size() == initial);
    REQUIRE(f.map.bind(inventory, 1, chord));
    REQUIRE(f.map.bind(forward, 1, chord));
    const auto i = f.find("conflict", chord.code);
    REQUIRE(i > 0);
    const auto& options = f.view().rows.at(static_cast<std::size_t>(i - 1)).choices;
    REQUIRE(options.size() == 3);
    int choice = 0;
    for (const auto& option : options) {
        ++choice;
        if (option.command == inventory) break;
    }
    f.save();
    const auto old = f.view().revision;
    f.stage(i, choice);
    CHECK_FALSE(f.diag.action(f.host, "stage", i, 0, old).empty());
    CHECK(f.view().pending == 1);
    CHECK_FALSE(f.diag.action(f.host, "rescan").empty());
    CHECK(f.map.binding(jump, 0) == chord);
    REQUIRE(f.diag.action(f.host, "apply").empty());
    CHECK_FALSE(f.map.binding(jump, 0).bound());
    CHECK_FALSE(f.map.binding(jump, 1).bound());
    CHECK_FALSE(f.map.binding(forward, 1).bound());
    CHECK(f.map.binding(forward, 0) == w);
    CHECK(f.map.binding(inventory, 1) == chord);
    CHECK(f.view().rows.size() == initial);
    Config saved;
    REQUIRE(saved.load(f.path));
    CHECK(saved.get_int("OtherSetting", 0) == 42);
    game::KeyMap disk;
    disk.load(saved);
    CHECK(disk.same_bindings(f.map));
}

TEST_CASE("Keybinding diagnostics: unbound actions are intentional even when a default exists") {
    Editor f;
    // The edit box uses Tab for cycle reply. It does not compete with gameplay bindings.
    CHECK(f.find("conflict", 0x0f) == 0);
    REQUIRE(f.map.bind(target, 0, {}));
    CHECK(f.view().rows.empty());
    REQUIRE(f.map.bind(target, 1, {}));
    REQUIRE(f.map.bind(jump, 0, {}));
    CHECK(f.view().rows.empty());
    REQUIRE(f.map.bind(inventory, 1, {0x0f}));
    REQUIRE(f.map.bind(forward, 1, space));
    CHECK(f.view().rows.empty());
    f.save();
    f.actions->reload_keymap();
    REQUIRE(f.diag.action(f.host, "rescan").empty());
    CHECK(f.view().rows.empty());
    CHECK(f.view().selected == 0);
    CHECK(f.view().pending == 0);
    CHECK_FALSE(f.map.binding(target, 0).bound());
    CHECK_FALSE(f.map.binding(target, 1).bound());
    CHECK_FALSE(f.map.binding(jump, 0).bound());
    for (int cmd : game::listed_commands())
        for (int bank = 0; bank < 2; ++bank) REQUIRE(f.map.bind(cmd, bank, {}));
    CHECK(f.view().rows.empty());
}

TEST_CASE("Keybinding diagnostics: keep, close, revert and character change do not write bindings") {
    Editor f;
    REQUIRE(f.map.bind(inventory, 1, w));
    const int i = f.find("conflict", w.code);
    REQUIRE(i > 0);
    CHECK_FALSE(f.diag.action(f.host, "stage", i, 3, f.view().revision).empty());
    f.stage(i, 1);
    f.stage(i, -1);
    CHECK(f.view().pending == 0);
    f.stage(i, 1);
    f.diag.close();
    CHECK(f.view().pending == 0);
    f.stage(i, 1);
    REQUIRE(f.diag.action(f.host, "revert").empty());
    CHECK(f.view().pending == 0);
    f.stage(i, 0);
    REQUIRE(f.diag.action(f.host, "apply").empty());
    f.diag.close();
    CHECK(f.find("conflict", w.code) == 0);
    REQUIRE(f.diag.action(f.host, "rescan").empty());
    CHECK(f.find("conflict", w.code) == i);
    f.stage(i, 1);
    f.actions->enter_zone(f.files.path() / "other.ini");
    CHECK(f.view().pending == 0);
    CHECK(f.map.binding(inventory, 1) == w);
    CHECK_FALSE(std::filesystem::exists(f.path));
}

TEST_CASE("Keybinding diagnostics: stale bindings or changed hotbuttons stop a mixed apply") {
    Editor f;
    REQUIRE(f.map.bind(inventory, 1, w));
    auto& button = f.host.hot_buttons->at(9, 5, 2);
    button.type = game::HotButtonType::Social;
    button.slot = 2;
    f.save();
    const int conflict = f.find("conflict", w.code);
    REQUIRE(conflict > 0);
    const auto& choices = f.view().rows.at(static_cast<std::size_t>(conflict - 1)).choices;
    REQUIRE(choices.size() == 2);
    f.stage(conflict, choices.front().command == forward ? 1 : 2);
    f.stage(f.find("broken"), 1); // No populated socials, only Clear.
    button.slot = 3;
    CHECK_FALSE(f.diag.action(f.host, "apply").empty());
    CHECK(f.map.binding(inventory, 1) == w);
    CHECK(button.slot == 3);
    button.slot = 2;
    REQUIRE(f.map.bind(inventory, 1, space));
    CHECK_FALSE(f.diag.action(f.host, "apply").empty());
    REQUIRE(f.map.bind(inventory, 1, w));
    Config external;
    REQUIRE(external.load(f.path));
    external.set_int(game::keymapping_key(inventory, 1), space.to_int());
    REQUIRE(external.save_now(f.path));
    CHECK_FALSE(f.diag.action(f.host, "apply").empty());
    CHECK_FALSE(button.empty());
    CHECK(f.view().pending == 2);
    external.set_int(game::keymapping_key(inventory, 1), w.to_int());
    REQUIRE(external.save_now(f.path));
    REQUIRE(f.diag.action(f.host, "apply").empty());
    CHECK(button.empty());
    CHECK_FALSE(f.map.binding(inventory, 1).bound());
    CHECK(f.map.binding(forward, 0) == w);
    CHECK(f.view().pending == 0);
}
