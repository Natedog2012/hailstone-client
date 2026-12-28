#pragma once

#include "game/chat_speech_message.h"

#include <optional>

namespace hailstone::net {
struct ChatEvent;
class GameConnection;
}

namespace hailstone::app {

// Call once after shared text filters and before moving the line into the chat windows.
std::optional<game::SpeechMessage> incoming_chat_speech(const net::ChatEvent& event, const net::GameConnection& conn);

} // namespace hailstone::app
