#pragma once

#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "app/hotbutton_diagnostics.h"
#include "game/keymap.h"

namespace hailstone::app {

class ActionsUi;

// Rows and choices are indexed by the UI, but only native code supplies commands, key values and hotbutton links.
struct KeyDiagnosticChoice {
    std::string label, detail, primary, alternate, action, hint;
    int gem = 0;
    int command = -1, bank = -1;
    game::KeyCombo key;
};

struct KeyDiagnosticRow {
    std::string kind, id, title, reason, key;
    int key_code = 0, staged = -1;
    std::vector<KeyDiagnosticChoice> choices;
    HotbuttonDiagnostic link{};
};

struct KeyDiagnosticView {
    std::string character;
    std::vector<KeyDiagnosticRow> rows;
    std::int64_t revision = 0;
    int pending = 0, selected = 0;
};

class KeyDiagnostics {
public:
    const KeyDiagnosticView& view(UiHost& host);
    std::string action(UiHost& host, std::string_view op, int row = 0, int choice = 0, std::int64_t revision = 0);
    void close();

private:
    KeyDiagnosticView view_;
    ActionsUi* owner_ = nullptr;
    std::filesystem::path character_path_;
    std::set<std::string> kept_;
    game::KeyMap before_;
    HotbuttonDiagnosticsRevision links_;
    bool valid_ = false;
    void scan(UiHost& host);
    std::string apply(UiHost& host);
};

} // namespace hailstone::app
