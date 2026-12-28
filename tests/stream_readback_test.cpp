#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <utility>
#include <vector>

#include "platform/window.h"
#include "render/stream_readback.h"
#include "render/vk_context.h"

using namespace hailstone;

TEST_CASE("Stream readback: only submitted scene copies in the current session can be delivered") {
    render::StreamSlot slot;
    slot.acquired();
    CHECK_FALSE(slot.request(true, 1));
    CHECK(slot.requested());
    SUBCASE("submitted and drained on a frame that skips capture") {
        slot.copied();
        slot.submitted();
        slot.acquired();
        CHECK(slot.request(false, 1));
        CHECK_FALSE(slot.requested());
        slot.submitted();
        slot.acquired();
        CHECK_FALSE(slot.request(true, 1));
    }
    SUBCASE("abandoned before submit") {
        slot.copied();
        slot.acquired();
        CHECK_FALSE(slot.request(true, 1));
    }
    SUBCASE("submitted without copying") {
        slot.submitted();
        slot.acquired();
        CHECK_FALSE(slot.request(true, 1));
    }
    SUBCASE("new session") {
        slot.copied();
        slot.submitted();
        slot.acquired();
        CHECK_FALSE(slot.request(true, 2));
    }
    SUBCASE("off") {
        slot.copied();
        slot.submitted();
        slot.acquired();
        CHECK_FALSE(slot.request(true, 0));
        CHECK_FALSE(slot.requested());
    }
}

// No game folder or server. The private overlay paints half the red scene blue. A separate, ordinary
// screenshot confirms the overlay really drew, and that the second rendering loaded the rest of the scene.
TEST_CASE("Vulkan renderer: stream output copies before the overlay and reuses the fenced buffers"
          * doctest::skip(!std::getenv("HAILSTONE_TEST_SHADER_DIR"))) {
    platform::WindowDesc desc;
    desc.hidden = true;
    desc.width = 320;
    desc.height = 240;
    platform::Window window(desc);
    render::VkContext vk(window, true, {}, {}, {});
    render::SceneOptions options;
    options.dither = false;
    options.msaa = 1;
    options.shadow_size = 512;
    options.light_shadows = 0;
    vk.set_scene_options(options, std::filesystem::path(std::getenv("HAILSTONE_TEST_SHADER_DIR")));
    REQUIRE(vk.stream_supported());
    constexpr auto slots = render::VkContext::kFramesInFlight;
    std::array<const std::byte*, slots> first{};
    std::uint32_t delivered = 0;
    for (std::uint32_t i = 0; i < slots * 5; ++i) {
        REQUIRE(window.poll_events());
        auto frame = vk.begin_frame_commands();
        REQUIRE(frame);
        const VkExtent2D size = vk.swapchain_extent();
        const bool capture = i < slots * 2 || i >= slots * 3;
        const std::uint64_t epoch = i < slots * 4 ? 1 : 2;
        REQUIRE(vk.stream_frame(*frame, capture, epoch, [&](std::span<const std::byte> pixels,
                                                           std::uint32_t w, std::uint32_t h, bool bgra,
                                                           std::uint64_t received) {
            CHECK(received == 1);
            CHECK(w == size.width);
            CHECK(h == size.height);
            REQUIRE(pixels.size() == std::size_t{w} * h * 4);
            const auto red = bgra ? 2u : 0u;
            const auto blue = bgra ? 0u : 2u;
            CHECK(pixels[red] > pixels[blue]);
            CHECK(pixels[pixels.size() - 4 + red] > pixels[pixels.size() - 4 + blue]);
            auto& previous = first.at(frame->frame_slot);
            if (previous) CHECK(pixels.data() == previous);
            previous = pixels.data();
            ++delivered;
        }));
        CHECK(delivered == (i < slots ? 0u : std::min(i + 1 - slots, slots * 2)));
        vk.begin_scene(*frame, glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
        // Direct HUD, then painting a cache, then reusing that cache without a new HUD draw.
        if (i != 2) {
            if (i == 1) REQUIRE(vk.begin_hud_cache(*frame));
            else vk.begin_overlay(*frame);
            VkClearAttachment overlay{};
            overlay.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            overlay.clearValue.color.float32[2] = 1.0f;
            overlay.clearValue.color.float32[3] = 1.0f;
            const VkClearRect left{{{0, 0}, {size.width / 2, size.height}}, 0, 1};
            vkCmdClearAttachments(frame->cmd, 1, &overlay, 1, &left);
            if (i == 1) vk.end_hud_cache(*frame);
        }
        if (i == 1 || i == 2) vk.composite_hud_cache(*frame);
        CHECK_FALSE(vk.stream_frame(*frame, true, epoch, {}));
        std::vector<std::byte> screen;
        if (i <= 2)
            REQUIRE(vk.request_frame([&](std::vector<std::byte> rgba, std::uint32_t, std::uint32_t) {
                screen = std::move(rgba);
            }));
        REQUIRE(vk.end_frame(*frame).submitted);
        if (i <= 2) {
            REQUIRE(screen.size() == std::size_t{size.width} * size.height * 4);
            CHECK(screen[2] > screen[0]);
            CHECK(screen[screen.size() - 4] > screen[screen.size() - 2]);
        }
    }
    CHECK(delivered == slots * 2);

    // Each slot still holds a red frame. Replace the swapchain without changing the session. Even the
    // first frame we get back must come from the new chain, including the cleared border of the inset view.
    const VkExtent2D size = vk.swapchain_extent();
    REQUIRE(size.width >= 8);
    REQUIRE(size.height >= 8);
    vk.set_scene_rect({{2, 2}, {size.width - 4, size.height - 4}});
    vk.set_vsync(vk.vsync() == render::VkContext::Vsync::Off ? render::VkContext::Vsync::On
                                                             : render::VkContext::Vsync::Off);
    delivered = 0;
    for (std::uint32_t i = 0; i <= slots; ++i) {
        REQUIRE(window.poll_events());
        auto frame = vk.begin_frame_commands();
        REQUIRE(frame);
        REQUIRE(vk.active_scene_rect().offset.x == 2);
        REQUIRE(vk.active_scene_rect().offset.y == 2);
        REQUIRE(vk.stream_frame(*frame, true, 2, [&](std::span<const std::byte> pixels, std::uint32_t w,
                                                    std::uint32_t h, bool, std::uint64_t) {
            CHECK(w == size.width);
            CHECK(h == size.height);
            REQUIRE(pixels.size() == std::size_t{w} * h * 4);
            const std::size_t middle = (std::size_t{h / 2} * w + w / 2) * 4;
            CHECK(pixels[middle + 1] > pixels[middle]);
            CHECK(pixels[middle + 1] > pixels[middle + 2]);
            CHECK(pixels[0] == std::byte{0});
            CHECK(pixels[1] == std::byte{0});
            CHECK(pixels[2] == std::byte{0});
            ++delivered;
        }));
        CHECK(delivered == (i == slots ? 1u : 0u));
        vk.begin_scene(*frame, glm::vec4(0.0f, 1.0f, 0.0f, 1.0f));
        vk.begin_overlay(*frame);
        REQUIRE(vk.end_frame(*frame).submitted);
    }
    CHECK_FALSE(vk.device_lost());
}
