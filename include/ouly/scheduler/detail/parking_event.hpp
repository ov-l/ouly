// SPDX-License-Identifier: MIT
#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace ouly::detail
{

/**
 * @brief Counting wake token whose waiter sleeps in the kernel at once.
 *
 * std::counting_semaphore::acquire and std::atomic::wait poll and yield for tens of microseconds
 * (up to ~64us in libc++) before they block, which a worker pays on every idle transition. The
 * scheduler scans for work before it decides to sleep, so this primitive does not spin at all.
 * Tokens count: a release that finds no sleeper is consumed by the next acquire.
 */
class parking_event
{
public:
  void release() noexcept
  {
    {
      std::scoped_lock lock(mutex_);
      ++tokens_;
    }
    signal_.notify_one();
  }

  void acquire() noexcept
  {
    std::unique_lock lock(mutex_);
    signal_.wait(lock,
                 [this]() -> bool
                 {
                   return tokens_ != 0;
                 });
    --tokens_;
  }

private:
  std::mutex              mutex_;
  std::condition_variable signal_;
  uint32_t                tokens_ = 0;
};

} // namespace ouly::detail
