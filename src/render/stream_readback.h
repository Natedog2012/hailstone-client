#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace hailstone::render {

// Tightly packed, top row first. Only the call itself borrows the slot's mapped memory.
using StreamConsumer = std::function<void(std::span<const std::byte> pixels, std::uint32_t width,
                                          std::uint32_t height, bool bgra, std::uint64_t epoch)>;

// A reusable buffer can hold old pixels even after its slot's fence signals. Publish only a copy that was
// recorded before the overlay and submitted in the same stream session. Zero is reserved for capture off.
class StreamSlot {
public:
    void acquired() {
        if (state_ != State::Submitted) epoch_ = 0;
        state_ = State::Open;
    }
    bool open() const { return state_ == State::Open; }
    // Called once in the open slot. Whether the previous frame can be consumed now.
    bool request(bool capture, std::uint64_t epoch) {
        const bool ready = epoch && epoch == epoch_;
        epoch_ = capture ? epoch : 0;
        state_ = epoch_ ? State::Requested : State::Closed;
        return ready;
    }
    bool requested() const { return state_ == State::Requested; }
    void copied() { state_ = State::Copied; }
    void submitted() { state_ = state_ == State::Copied ? State::Submitted : State::Closed; }

private:
    enum class State { Closed, Open, Requested, Copied, Submitted };
    State state_ = State::Closed;
    std::uint64_t epoch_ = 0;
};

} // namespace hailstone::render
