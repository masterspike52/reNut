#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>

namespace renut::game {

// Buttons pressed for a moment, one after another, for input with no release of its own (a wheel
// detent, a menu click). Add on any thread; Now is what is held as the reader polls.
class ButtonPulses {
public:
  using Clock = std::chrono::steady_clock;
  static constexpr auto kHold = std::chrono::milliseconds(50);
  static constexpr auto kGap = std::chrono::milliseconds(20);
  static constexpr size_t kMaxQueued = 8;

  void Add(uint32_t buttons) {
    std::lock_guard lock(mutex_);
    if (buttons && queue_.size() < kMaxQueued)
      queue_.push_back(buttons);
  }

  void Clear() {
    std::lock_guard lock(mutex_);
    queue_.clear();
    held_ = 0;
  }

  // A press or release only changes in a call, so a slow frame still sees each one.
  uint32_t Now(Clock::time_point now = Clock::now()) {
    std::lock_guard lock(mutex_);
    if (now < until_)
      return held_;
    if (held_) {
      held_ = 0;
      until_ = now + kGap;
    } else if (!queue_.empty()) {
      held_ = queue_.front();
      queue_.pop_front();
      until_ = now + kHold;
    }
    return held_;
  }

private:
  std::mutex mutex_;
  std::deque<uint32_t> queue_;
  uint32_t held_ = 0;
  Clock::time_point until_{};
};

} // namespace renut::game
