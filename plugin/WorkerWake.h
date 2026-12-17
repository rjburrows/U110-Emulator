#pragma once
#include <atomic>
#ifdef __APPLE__
#include <dispatch/dispatch.h>
#elif !defined(_WIN32)
#include <condition_variable>
#include <mutex>
#include <chrono>
#endif

// A pending signal survives the interval between checking work and sleeping.
// On macOS producers (including the audio callback) never take a user mutex.
class WorkerWake {
  public:
#ifdef __APPLE__
    WorkerWake() = default;
    ~WorkerWake() { dispatch_release(event); }
    void signal() noexcept {
        if (!pending.exchange(true))
            dispatch_semaphore_signal(event);
    }
    void wait(int milliseconds = -1) {
        const auto deadline =
            milliseconds < 0
                ? DISPATCH_TIME_FOREVER
                : dispatch_time(DISPATCH_TIME_NOW, int64_t(milliseconds) * int64_t(NSEC_PER_MSEC));
        if (dispatch_semaphore_wait(event, deadline) == 0)
            pending.store(false);
    }

  private:
    dispatch_semaphore_t event = dispatch_semaphore_create(0);
    std::atomic<bool> pending{false};
#elif defined(_WIN32)
    WorkerWake();
    ~WorkerWake();
    WorkerWake(const WorkerWake&) = delete;
    WorkerWake& operator=(const WorkerWake&) = delete;
    void signal() noexcept;
    void wait(int milliseconds = -1) noexcept;

  private:
    void* event;
#else
    void signal() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            pending = true;
        }
        event.notify_one();
    }
    void wait(int milliseconds = -1) {
        std::unique_lock<std::mutex> lock(mutex);
        if (milliseconds < 0)
            event.wait(lock, [&] { return pending; });
        else
            event.wait_for(lock, std::chrono::milliseconds(milliseconds), [&] { return pending; });
        pending = false;
    }

  private:
    std::mutex mutex;
    std::condition_variable event;
    bool pending = false;
#endif
};
