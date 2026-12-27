#pragma once

#include <filesystem>
#include <span>
#include <utility>

#include "app/settings_profiles_ui.h"

namespace hailstone::app {

struct ProfileLocation {
    std::filesystem::path data;
    std::filesystem::path character;
    std::string pack;
    bool valid() const;
    std::filesystem::path library() const;
    std::filesystem::path preferences() const;
    std::filesystem::path backups() const;
};

// First observation in a zone establishes membership. Only a character change arms login again.
class ProfileEvents {
public:
    std::vector<ProfileEvent> observe(bool grouped, bool raiding);
    void leave_zone() { initialized_ = false; }
private:
    bool login_ = true, initialized_ = false, grouped_ = false, raiding_ = false;
};

// All selection and persistence checks live here, independently of ImGui. The file jobs own their
// session while in flight. They never capture the connection, character's live state or UI.
class SettingsProfileSession {
public:
    using Request = SettingsProfilesUi::Request;
    using View = SettingsProfilesUi::View;

    explicit SettingsProfileSession(ProfileLocation location) : location_(std::move(location)) {}
    const ProfileLocation& location() const { return location_; }
    const View& view() const { return view_; }
    const std::vector<ProfileField>& automatic() const { return automatic_; }
    const std::vector<std::string>& changed() const { return changed_; }

    // False with an empty message means that there is no active trigger for this event.
    bool start(std::optional<ProfileEvent> event = {}, std::string inherited_layout = {});
    bool handle(const Request& request, std::string inherited_layout = {});
    bool commit_automatic();
    bool involves_actions(const Request& request) const;
    bool fail(std::string message);

private:
    using Source = SettingsProfilesUi::Source;
    ProfileLocation location_;
    View view_;
    SettingsProfile source_;
    std::vector<ProfileField> current_, automatic_;
    std::vector<std::string> changed_;
    std::vector<std::filesystem::path> characters_;
    std::string layout_;
    std::optional<ProfileRule> pending_rule_;

    void rebuild(const ProfileSelection* selection = nullptr);
    bool inspect(SettingsProfile profile, Source source, const ProfileSelection* selection = nullptr);
    bool check_source();
    bool change_preferences(const Request& request);
    bool apply(std::span<const ProfileField> fields);
    bool refresh();
};

} // namespace hailstone::app
