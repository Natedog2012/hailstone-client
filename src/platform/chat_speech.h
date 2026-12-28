#pragma once

// Local text-to-speech for chat. Nothing is opened or spoken on construction. The app owns one instance and
// calls it on the game thread. Discovery, playback and cancellation run on a dedicated worker.

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace hailstone::platform {

class ChatSpeech {
public:
    // A driver is created, used and destroyed on the same thread (COM on Windows). It plays one line at a
    // time and honours cancellation during playback. Tests can substitute a silent driver.
    struct Driver {
        virtual ~Driver() = default;
        virtual std::vector<std::string> voices() = 0;
        virtual void play(const std::string& text, int voice, int speed, int volume,
                          const std::atomic<bool>& cancelled) = 0;
    };
    using Factory = std::function<std::unique_ptr<Driver>()>;

    ChatSpeech();
    explicit ChatSpeech(Factory factory);
    ~ChatSpeech();
    ChatSpeech(const ChatSpeech&) = delete;
    ChatSpeech& operator=(const ChatSpeech&) = delete;

    void start(); // starts discovery once, also called by speak
    // The labels are published once and remain valid for the lifetime of this object. Empty before discovery
    // or if there is no local voice.
    const std::vector<std::string>& voices() const;
    bool available() const;
    bool discovering() const;
    void speak(std::string text, int voice, int speed, int volume); // UTF-8, zero-based voice, 50..200%, 0..100%
    void stop(); // interrupt the current line and discard any waiting

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace hailstone::platform
