#include <doctest/doctest.h>

#include "core/config.h"
#include "game/chat_speech.h"
#include "scratch_dir.h"

using namespace hailstone;
using namespace std::chrono_literals;

TEST_CASE("Chat speech: fresh installs stay silent and presets do not enable reading") {
    game::ChatSpeech speech;
    speech.load(Config{});
    const game::SpeechMessage tell{"Tell", "Lyra", "Ready?", true};
    CHECK_FALSE(speech.enabled);
    CHECK(speech.option("speech_preset") == 1);
    CHECK(speech.choices("speech_preset").size() == 5);
    CHECK(speech.choices("speech_tell").size() == 5);
    for (int preset = 0; preset < 5; ++preset) {
        REQUIRE(speech.set("speech_preset", preset));
        CHECK_FALSE(speech.read(tell, {}));
        CHECK_FALSE(speech.enabled);
    }
    CHECK_FALSE(speech.set("speech_preset", -1));
    CHECK_FALSE(speech.set("speech_preset", 5));
    CHECK_FALSE(speech.set("speech_tell", 5));
    CHECK_FALSE(speech.set("speech_unknown", 1));
    CHECK_FALSE(speech.text("speech_unknown"));
    CHECK_FALSE(speech.option("speech_unknown"));
    CHECK(speech.choices("speech_unknown").empty());
}

TEST_CASE("Chat speech: raid focus uses social and raid membership and a named channel") {
    game::ChatSpeech speech;
    REQUIRE(speech.set("speech_enabled", 1));
    game::SpeechMessage tell{"Tell", "Lyra", "Ready?"};
    CHECK_FALSE(speech.read(tell, {}));
    tell.friend_sender = true;
    CHECK(speech.read(tell, {}) == "Lyra. Ready?");
    game::SpeechMessage raid{"Raid", "Mira", "Stack here"};
    CHECK_FALSE(speech.read(raid, {}));
    raid.raid_leader = true;
    CHECK(speech.read(raid, {}) == "Mira. Stack here");
    raid.raid_leader = false;
    raid.main_assist = true;
    raid.text = "Assist now";
    CHECK(speech.read(raid, {}) == "Mira. Assist now");
    game::SpeechMessage channel{"Healers", "Jori", "CURE group two"};
    CHECK_FALSE(speech.read(channel, {}));
    channel.custom_channel = true;
    CHECK(speech.read(channel, {}) == "Jori. CURE group two");
    channel.text = "Thanks!";
    CHECK_FALSE(speech.read(channel, {}));
    channel.channel = "Raid";
    channel.text = "Heal now";
    channel.raid_leader = true;
    CHECK_FALSE(speech.read(channel, {}));
    REQUIRE(speech.set("speech_preset", 3));
    CHECK(speech.read({"Guild", "Jori", "Hi"}, {}) == "Jori. Hi");
    CHECK_FALSE(speech.read({"Auction", "Jori", "Hi"}, {}));
}

TEST_CASE("Chat speech: exclusions win, exact named players, scoped repeats and output formatting") {
    game::ChatSpeech speech;
    REQUIRE(speech.set("speech_preset", 2));
    REQUIRE(speech.set("speech_group", 4));
    REQUIRE(speech.set_text("speech_group_names", "Ari, LYA, Mira"));
    REQUIRE(speech.set_text("speech_group_include", " Heal,   cure"));
    REQUIRE(speech.set_text("speech_group_exclude", "healed, cured"));
    REQUIRE(speech.set("speech_enabled", 1));
    REQUIRE(speech.set("speech_channel", 1));
    CHECK(speech.option("speech_preset") == 4);
    const game::ChatSpeech::Time now{};
    CHECK_FALSE(speech.read({"Group", "Aria", "Heal"}, now));
    CHECK_FALSE(speech.read({"Group", "Ari", "Healed"}, now));
    CHECK_FALSE(speech.read({"Group", "Ari", "Mana?"}, now));
    const game::SpeechMessage heal{"Group", "Lya", "Heal"};
    CHECK(speech.read(heal, now) == "Group. Lya. Heal");
    CHECK(speech.read({"Group", "Ari", "Heal"}, now) == "Group. Ari. Heal");
    CHECK_FALSE(speech.read(heal, now + 29s));
    CHECK(speech.read(heal, now + 30s) == "Group. Lya. Heal");
    speech.set("speech_sender", 0);
    speech.set("speech_dedupe", 0);
    CHECK(speech.read(heal, now + 31s) == "Group. Heal");
    CHECK(speech.read(heal, now + 31s) == "Group. Heal");
    speech.set("speech_volume", 0);
    CHECK_FALSE(speech.read(heal, now + 32s));
    speech.set("speech_volume", 85);
    speech.set("speech_enabled", 0);
    CHECK_FALSE(speech.read(heal, now + 33s));
}

TEST_CASE("Chat speech: named presets and edits survive a settings file restart independently of vision") {
    test::ScratchDir dir("chat_speech");
    const auto file = dir.path() / "hailstone.ini";
    Config config;
    config.set("accessibility.colour_vision", "tritanopia");
    game::ChatSpeech speech;
    speech.set("speech_enabled", 1);
    speech.set("speech_preset", 0);
    speech.set("speech_speed", 250);
    speech.set("speech_volume", 110);
    speech.voice = "Voice B";
    speech.set("speech_custom", 4);
    speech.set_text("speech_channels", "Scout, Healers");
    speech.set_text("speech_custom_names", "Mira");
    speech.set_text("speech_custom_include", "rally");
    REQUIRE(speech.set_text("speech_save", "Calls"));
    CHECK(speech.option("speech_preset") == 5);
    speech.set_text("speech_custom_exclude", "wait");
    CHECK(speech.option("speech_preset") == 4);
    CHECK(speech.set("speech_preset", 5));
    speech.store(config);
    CHECK(Config::is_shared_key("accessibility.speech_enabled"));
    REQUIRE(config.save_now(file));
    Config restart;
    REQUIRE(restart.load(file));
    CHECK(restart.get_string("accessibility.colour_vision") == "tritanopia");
    game::ChatSpeech restored;
    restored.load(restart);
    CHECK(restored.enabled);
    CHECK(restored.speed == 200);
    CHECK(restored.volume == 100);
    CHECK(restored.voice_index({"Voice A", "Voice B"}) == 1);
    CHECK(restored.voice_index({"Voice C"}) == 0);
    CHECK(restored.voice_index({}) == -1);
    CHECK(restored.option("speech_preset") == 5);
    const game::SpeechMessage msg{"Scout", "Mira", "Wait to rally", false, false, false, true};
    CHECK(restored.read(msg, {}) == "Mira. Wait to rally");
    REQUIRE(restored.set("speech_preset", 4));
    CHECK_FALSE(restored.read(msg, {}));
    REQUIRE(restored.set_text("speech_save", "calls"));
    CHECK(restored.choices("speech_preset").size() == 6);
    CHECK_FALSE(restored.read(msg, {}));
    REQUIRE(restored.set("speech_delete", 1));
    CHECK_FALSE(restored.set("speech_delete", 1));
    restored.store(restart);
    CHECK_FALSE(restart.get("accessibility.speech.5.name"));
    CHECK_FALSE(restart.get("accessibility.speech.5.custom_names"));
    restored.load(restart);
    CHECK(restored.choices("speech_preset").size() == 5);
    REQUIRE(restored.set("speech_preset", 0));
    CHECK(restored.option("speech_custom") == 0);
}

TEST_CASE("Chat speech: invalid options cannot open private channels or add ini entries") {
    game::ChatSpeech speech;
    CHECK_FALSE(speech.set_text("speech_save", "   "));
    CHECK_FALSE(speech.set_text("speech_save", "Raid focus"));
    CHECK_FALSE(speech.set_text("speech_save", "Tells##slot"));
    CHECK_FALSE(speech.set_text("speech_tell_include", "a\naccessibility.speech_enabled=1"));
    CHECK_FALSE(speech.set_text("speech_tell_include", std::string(161, 'a')));
    for (int i = 0; i < 8; ++i) REQUIRE(speech.set_text("speech_save", std::to_string(i)));
    CHECK_FALSE(speech.set_text("speech_save", "Ninth"));
    Config config;
    config.set_int("accessibility.speech_preset", 4);
    config.set_bool("accessibility.speech_enabled", true);
    config.set_int("accessibility.speech.4.tell", 1);
    config.set("accessibility.speech.4.tell_exclude", std::string(161, 'x'));
    speech.load(config);
    CHECK_FALSE(speech.read({"Tell", "Ari", "Hello"}, {}));
    config.set_int("accessibility.speech_preset", 99);
    speech.load(config);
    CHECK_FALSE(speech.enabled);
    config.set("accessibility.speech_preset", "broken");
    speech.load(config);
    CHECK_FALSE(speech.enabled);
}
