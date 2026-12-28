#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>

#include "app/group_indicator_options.h"
#include "app/group_indicators.h"
#include "app/lua_ui.h"
#include "game/server_ext.h"
#include "mq/map_filter.h"
#include "mq_test_world.h"

namespace {
using namespace hailstone;
using Access = net::GameConnectionTestAccess;

struct IndicatorFilter final : game::ServerExtension {
    bool deny = false;
    mutable int calls = 0;
    std::function<void()> on_marker;
    bool map_visible(const net::GameConnection&, const game::Spawn& s, std::uint32_t purpose) const override {
        CHECK(purpose == 0);
        CHECK(s.id == 12);
        ++calls;
        if (on_marker) on_marker();
        return !deny;
    }
};

struct IndicatorScene {
    std::shared_ptr<IndicatorFilter> filter = std::make_shared<IndicatorFilter>();
    mq_test::World world;
    app::UiHost host;
    mq::MapFilters filters;
    glm::mat4 vp{0.0f};
    IndicatorScene() : world("group_indicators", options()) {
        host.conn = world.conn.get();
        host.map_filters = &filters;
        host.in_game = true;
        host.group_indicator_pins.set("gRoUpie", true);
        // Camera looks down +X, -Y is to the right. Reverse Z, near 1.
        vp[0][3] = 1;
        vp[1][0] = -1;
        vp[2][1] = 2;
        vp[3][2] = 1;
        actor().heights.avatar_height = 4;
        actor().heights.view_height = 7;
    }
    net::ConnectionOptions options() const {
        net::ConnectionOptions opts;
        opts.plugins = filter;
        return opts;
    }
    game::Spawn& actor() { return Access::world(*world.conn).spawns.at(12); }
    app::GroupIndicators collect() const { return app::group_indicators(host, vp, {0, 0, 5}, 0, {}); }
};

TEST_CASE("Group indicators: camera bearing, member feet, frame edges and reordering") {
    IndicatorScene scene;
    auto& s = scene.actor();
    s.position = {50, -70, 27};
    auto marks = scene.collect();
    REQUIRE(marks.count == 1);
    CHECK(marks.members[0].key == 2);
    CHECK(marks.members[0].name == "Groupie");
    CHECK(marks.members[0].direction.x > 0);
    CHECK(marks.members[0].elevation == 18);
    CHECK_FALSE(marks.members[0].behind);
    s.display_valid = true;
    s.display_position = {50, 50, 0};
    CHECK(scene.collect().count == 0);
    s.display_position = {50, 0, 26}; // lower body is in view
    CHECK(scene.collect().count == 0);
    s.display_position = {50, 0, 30};
    marks = scene.collect();
    REQUIRE(marks.count == 1);
    CHECK(marks.members[0].direction.y < 0);
    s.display_position = {50, 90, -3};
    marks = scene.collect();
    REQUIRE(marks.count == 1);
    CHECK(marks.members[0].direction.x < 0);
    CHECK(marks.members[0].elevation == -12);
    s.display_position = {-50, -10, 9};
    marks = scene.collect();
    REQUIRE(marks.count == 1);
    CHECK(marks.members[0].behind);
    CHECK(marks.members[0].direction.x > 0);
    CHECK(marks.members[0].direction.y > 0);
    CHECK(marks.members[0].elevation == 0);
    auto& group = Access::group(*scene.world.conn);
    std::swap(group.slots[0], group.slots[3]);
    group.slots[0].name = "Newmember";
    s.display_position.y = 0;
    marks = scene.collect();
    REQUIRE(marks.count == 1);
    CHECK(marks.members[0].key == 3);
    CHECK(marks.members[0].direction.y == doctest::Approx(1.0));
    s.display_position.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(scene.collect().count == 0);
}

TEST_CASE("Group indicators: membership, visibility, zoning and map permission gate the overlay") {
    IndicatorScene scene;
    REQUIRE(scene.collect().count == 1);
    scene.filter->deny = true;
    CHECK(scene.collect().count == 0);
    scene.filter->deny = false;
    scene.filter->calls = 0;
    scene.filters.set_vanilla_enabled(true);
    CHECK(scene.collect().count == 0);
    scene.filters.set_vanilla_enabled(false);
    CHECK(app::group_indicators(scene.host, scene.vp, {}, 12, {}).count == 0);
    CHECK(app::group_indicators(scene.host, scene.vp, {}, 0, {12}).count == 0);
    auto& member = Access::group(*scene.world.conn).slots[0];
    member.offline = true;
    CHECK(scene.collect().count == 0);
    member.offline = false;
    auto& actor = scene.actor();
    actor.is_corpse = true;
    CHECK(scene.collect().count == 0);
    actor.is_corpse = false;
    actor.linkdead = true;
    CHECK(scene.collect().count == 0);
    actor.linkdead = false;
    scene.host.group_indicator_pins.set("Groupie", false);
    CHECK(scene.collect().count == 0);
    scene.host.group_indicator_pins.set("Groupie", true);
    Access::state(*scene.world.conn) = net::ConnectionState::Zoning;
    CHECK(scene.collect().count == 0);
    CHECK(scene.filter->calls == 0);
}

TEST_CASE("Group indicators: a stationary member still has a bearing until the actor leaves the zone") {
    IndicatorScene scene;
    scene.actor().stalled = true;
    CHECK(scene.collect().count == 1);
    Access::world(*scene.world.conn).spawns.erase(12);
    CHECK(scene.collect().count == 0);
}

TEST_CASE("Group indicators: a visibility callback cannot authorize a replacement actor or roster") {
    IndicatorScene scene;
    scene.filter->on_marker = [&] { ++scene.actor().incarnation; };
    CHECK(scene.collect().count == 0);
    scene.filter->on_marker = [&] { scene.host.in_game = false; };
    CHECK(scene.collect().count == 0);
    scene.host.in_game = true;
    scene.filter->on_marker = [&] { Access::group(*scene.world.conn).slots[0].name = "Other"; };
    CHECK(scene.collect().count == 0);
    CHECK(scene.filter->calls == 3);
}

TEST_CASE("Group indicators: the live draw respects viewport, HUD space, stacked members and height band") {
    std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> ctx(ImGui::CreateContext(), ImGui::DestroyContext);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1100, 720};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({80, 220});
    ImGui::SetNextWindowSize({180, 180});
    ImGui::Begin("Group");
    ImGui::End();
    auto& list = *ImGui::GetBackgroundDrawList();
    app::GroupIndicators sample;
    sample.members[0] = {"Torren", 2, {-1, 0}, 18, false};
    sample.members[1] = {"Liora", 3, {-1, 0}, -12, false};
    sample.members[2] = {"Kest", 4, {0, 1}, 4, true};
    sample.count = 3;
    app::GroupIndicatorOptions options;
    const auto paint = [&] { app::paint_group_indicators(list, sample, options, {80, 30, 900, 560}, 1); };
    paint();
    CHECK(list.VtxBuffer.empty());
    options.enabled = true;
    paint();
    REQUIRE_FALSE(list.VtxBuffer.empty());
    const std::array<ImU32, 3> colors = {IM_COL32(130, 210, 255, 255), IM_COL32(255, 189, 133, 255),
                                         IM_COL32(177, 239, 216, 255)};
    std::array<float, 3> top{720, 720, 720};
    bool contained = true, clear = true;
    for (const auto& v : list.VtxBuffer) {
        if (v.pos.x < 80 || v.pos.x > 980 || v.pos.y < 30 || v.pos.y > 590) contained = false;
        if (v.pos.x < 260 && v.pos.y > 220 && v.pos.y < 400) clear = false;
        for (std::size_t i = 0; i < colors.size(); ++i)
            if (v.col == colors[i]) top[i] = std::min(top[i], v.pos.y);
    }
    CHECK(contained);
    CHECK(clear);
    CHECK(top[0] < 720);
    CHECK(top[1] < 720);
    CHECK(std::abs(top[1] - top[0]) > 35);
    CHECK(top[2] > 490);
    CHECK(top[2] < 590);
    ImGui::EndFrame();
}
} // namespace
