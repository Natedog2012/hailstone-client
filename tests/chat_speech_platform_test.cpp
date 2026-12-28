#include <doctest/doctest.h>

#include "platform/chat_speech.h"

#include <chrono>
#include <future>
#include <string>
#include <utility>
#include <vector>

namespace {

using hailstone::platform::ChatSpeech;
using namespace std::chrono_literals;

struct SpeechTrace {
    struct Line {
        std::string text;
        int voice, speed, volume;
    };
    std::vector<Line> lines;
    std::promise<void> entered, resume, finished;
    bool interrupted = false;
    std::atomic<int> opened{0};
};

struct SilentDriver : ChatSpeech::Driver {
    SpeechTrace& trace;
    explicit SilentDriver(SpeechTrace& t) : trace(t) { ++trace.opened; }
    std::vector<std::string> voices() override { return {"First", "Second"}; }
    void play(const std::string& text, int voice, int speed, int volume, const std::atomic<bool>& cancelled) override {
        trace.lines.push_back({text, voice, speed, volume});
        // Hold the worker at a known line until the caller has filled or cancelled the queue.
        if (text == "hold") {
            trace.entered.set_value();
            trace.resume.get_future().wait_for(5s);
            trace.interrupted = cancelled;
        }
        if (text == "last") trace.finished.set_value();
    }
};

TEST_CASE("Chat speech: silent until requested, interrupt both playback and waiting messages") {
    SpeechTrace trace;
    {
        ChatSpeech speech([&] { return std::make_unique<SilentDriver>(trace); });
        speech.stop();
        speech.speak("muted", 0, 100, 0);
        speech.speak("\n\t", 0, 100, 100);
        CHECK(trace.opened.load() == 0);
        CHECK_FALSE(speech.available());
        CHECK(speech.voices().empty());

        speech.start();
        speech.start();
        speech.speak("hold", 1, 150, 65);
        REQUIRE(trace.entered.get_future().wait_for(5s) == std::future_status::ready);
        CHECK(speech.available());
        CHECK(speech.voices() == std::vector<std::string>{"First", "Second"});
        speech.speak("should be discarded", 0, 100, 100);
        speech.stop();
        speech.speak("last", 99, 500, 180);
        trace.resume.set_value();
        REQUIRE(trace.finished.get_future().wait_for(5s) == std::future_status::ready);
    }
    CHECK(trace.opened.load() == 1);
    CHECK(trace.interrupted);
    REQUIRE(trace.lines.size() == 2);
    CHECK(trace.lines[0].voice == 1);
    CHECK(trace.lines[0].speed == 150);
    CHECK(trace.lines[0].volume == 65);
    CHECK(trace.lines[1].text == "last");
    CHECK(trace.lines[1].voice == 0);
    CHECK(trace.lines[1].speed == 200);
    CHECK(trace.lines[1].volume == 100);
}

TEST_CASE("Chat speech: bound the backlog, reject markup and preserve UTF-8 at the length limit") {
    SpeechTrace trace;
    {
        ChatSpeech speech([&] { return std::make_unique<SilentDriver>(trace); });
        speech.speak("hold", 0, 100, 100);
        REQUIRE(trace.entered.get_future().wait_for(5s) == std::future_status::ready);
        for (int n = 1; n <= 10; ++n) speech.speak(std::to_string(n), 0, 100, 100);
        speech.speak("<tag>\n[[test]]", -1, 0, 30);
        speech.speak(std::string(1023, 'a') + "\xc3\xa9", 0, 100, 90);
        speech.speak("last", 0, 100, 100);
        trace.resume.set_value();
        REQUIRE(trace.finished.get_future().wait_for(5s) == std::future_status::ready);
    }
    CHECK_FALSE(trace.interrupted);
    REQUIRE(trace.lines.size() == 9);
    CHECK(trace.lines[1].text == "6");
    CHECK(trace.lines[5].text == "10");
    CHECK(trace.lines[6].text == " tag    test  ");
    CHECK(trace.lines[6].speed == 50);
    CHECK(trace.lines[7].text == std::string(1023, 'a'));
    CHECK(trace.lines.back().text == "last");
}

TEST_CASE("Chat speech: unavailable output leaves the voice list empty and never plays") {
    struct NoVoice final : SilentDriver {
        using SilentDriver::SilentDriver;
        bool first = true;
        std::vector<std::string> voices() override {
            if (std::exchange(first, false)) trace.entered.set_value();
            return {};
        }
    };
    SpeechTrace trace;
    {
        ChatSpeech speech([&] { return std::make_unique<NoVoice>(trace); });
        speech.speak("no local voice", 0, 100, 100);
        REQUIRE(trace.entered.get_future().wait_for(5s) == std::future_status::ready);
        CHECK_FALSE(speech.available());
        CHECK(speech.voices().empty());
    }
    CHECK(trace.opened.load() == 1);
    CHECK(trace.lines.empty());
}

} // namespace
