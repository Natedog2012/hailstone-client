#pragma once

// Extra threads that take jobs from a core::LatestJobs queue while a zone's flora grows: each calls `step`
// (LatestJobs::run_one) outside the lock until it has nothing left or its limit says stop. The threads are made on the
// first limit above zero and then kept, asleep while the limit is 0. Behind the loading screen several help; during
// play one helps only while a large backlog catches up (flora_catching_up), on PCs with 8 or more hardware threads.

#include <algorithm>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "platform/crash_log.h"
#include "platform/process.h"
#include "platform/thread_name.h"

namespace hailstone::render {

// How far from the player the grass counts as nearby, for the loading screen's wait: two tiles
// (assets::kZoneFloraTile is 128), about 25 tiles.
inline constexpr float kFloraCloseReach = 256.0f;

// Whether a square tile of side `size` at `tile_min` lies within kFloraCloseReach of `player` (in the plane).
inline bool flora_tile_close(glm::vec2 player, glm::vec2 tile_min, float size) {
    const glm::vec2 nearest = glm::clamp(player, tile_min, tile_min + glm::vec2(size));
    const glm::vec2 off = nearest - player;
    return glm::dot(off, off) <= kFloraCloseReach * kFloraCloseReach;
}

// How many extra threads may help grow flora behind the loading screen: half the hardware threads less one, at most
// three. None on a PC with three or fewer hardware threads, so the frame and the characters keep theirs.
inline unsigned flora_helper_count(unsigned hardware) {
    return hardware / 2 <= 1 ? 0 : std::min(hardware / 2 - 1, 3u);
}

// How many extra threads may help grow flora during play while a backlog catches up: one, on a PC with 8 or more
// hardware threads (four real cores). On fewer, nice does not keep it off the SMT sibling or another client.
inline constexpr unsigned kFloraPlayHelpers = 1;
inline unsigned flora_play_helper_count(unsigned hardware) { return hardware >= 8 ? kFloraPlayHelpers : 0; }
// Whether play keeps its helper on, with hysteresis so it does not switch on and off at the threshold: a backlog is
// the tiles in reach that are missing or stale and not failed (growing ones count too). 24 starts it (a full refill,
// as after the loading screen or a teleport); it stays on while more than 8 remain (crossing one tile edge adds at
// most ~15 tiles, which from 8 stays under 24).
inline bool flora_catching_up(bool was, std::size_t backlog) { return was ? backlog > 8 : backlog >= 24; }

class FloraHelpers {
public:
    explicit FloraHelpers(std::function<bool()> step) : step_(std::move(step)) {}
    ~FloraHelpers() {
        set_limit(0);
        stop();
    }
    FloraHelpers(const FloraHelpers&) = delete;
    FloraHelpers& operator=(const FloraHelpers&) = delete;

    // Up to `n` helpers work beside the queue's own thread, from the next kick(); 0 lets each one stop after the job it
    // has. Threads are made here the first time one is wanted.
    void set_limit(unsigned n) {
        {
            std::lock_guard lock(mutex_);
            limit_ = n;
            while (threads_.size() < limit_)
                threads_.emplace_back([this, index = static_cast<unsigned>(threads_.size())] { run(index); });
            ++generation_;
        }
        wake_.notify_all();
    }
    // Tells the helpers there may be work to take; a kick while one is at work is not lost.
    void kick() {
        {
            std::lock_guard lock(mutex_);
            ++generation_;
        }
        wake_.notify_all();
    }
    // Ends the threads: one at work finishes its job first.
    void stop() {
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
            ++generation_;
        }
        wake_.notify_all();
        for (auto& thread : threads_)
            if (thread.joinable()) thread.join();
        threads_.clear();
    }

private:
    void run(unsigned index) {
        platform::name_thread("flora helper");
        platform::CrashStack crash_stack;
        platform::lower_current_thread_priority();
        std::unique_lock lock(mutex_);
        std::uint64_t seen = 0; // this helper's own, under the mutex
        for (;;) {
            wake_.wait(lock, [this, index, &seen] { return stop_ || (index < limit_ && generation_ != seen); });
            if (stop_) return;
            seen = generation_;
            for (;;) {
                if (stop_ || index >= limit_) break;
                lock.unlock();
                const bool worked = step_();
                lock.lock();
                if (!worked) break;
            }
        }
    }

    std::function<bool()> step_;
    std::mutex mutex_;
    std::condition_variable wake_;
    unsigned limit_ = 0;
    std::uint64_t generation_ = 0; // bumped by set_limit and kick: a wake between a helper's checks is not lost
    bool stop_ = false;
    std::vector<std::thread> threads_;
};

} // namespace hailstone::render
