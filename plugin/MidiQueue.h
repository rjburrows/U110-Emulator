#pragma once
#include <array>
#include <atomic>

// One producer and one consumer. Only the consumer may discard queued data.
template <class T, unsigned Capacity> class FixedQueue {
    static_assert(std::atomic<unsigned>::is_always_lock_free, "MIDI counters must be lock-free");
    std::array<T, Capacity> slots{};
    std::atomic<unsigned> read{0}, write{0};

  public:
    bool push(const T& value) noexcept {
        const auto w = write.load(std::memory_order_relaxed);
        if (w - read.load(std::memory_order_acquire) >= Capacity)
            return false;
        slots[w % Capacity] = value;
        write.store(w + 1, std::memory_order_release);
        return true;
    }
    bool pop(T& value) noexcept {
        const auto r = read.load(std::memory_order_relaxed);
        if (r == write.load(std::memory_order_acquire))
            return false;
        value = slots[r % Capacity];
        read.store(r + 1, std::memory_order_release);
        return true;
    }
    bool empty() const noexcept {
        return write.load(std::memory_order_acquire) == read.load(std::memory_order_acquire);
    }
    void discardPending() noexcept {
        read.store(write.load(std::memory_order_acquire), std::memory_order_release);
    }
};
