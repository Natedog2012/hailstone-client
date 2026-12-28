#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace hailstone::net {

// Hailstone extension, provisional client allocation only. No hello advertises the bit and no
// zone handler consumes this opcode. Confirm both with the server before enabling a relay.
inline constexpr std::uint16_t kOpHailstonePing = 0x1447;
inline constexpr std::uint32_t kCapHailstonePing = 1u << 5;

// Beacon 0.2.3 peers use the same v1 body. A future relay must supply a server-attributed
// sender and the body to poll_ping(), just as the selected UCS room does today.
inline constexpr std::string_view kPingTopic = "beacon.ping";
inline constexpr std::size_t kPingMaxPayload = 180;

} // namespace hailstone::net
