#pragma once
#include "machine.h"
#include <atomic>
#include <array>
struct NativeState {
    u110::PanelFrame panel;
    u110::BatteryImage memory;
    std::uint64_t generation = 0;
};
// One audio writer, multiple readers. Bounded attempts; no reader can overlap a
// claimed write buffer. No heap allocation, locks, waiting or object reclamation.
template <class State> class NativeStateMailbox {
    static_assert(std::atomic<int>::is_always_lock_free,
                  "Native state exchange requires lock-free integer atomics");
    struct Slot {
        State value;
        mutable std::atomic<int> readers{0};
    };
    std::array<Slot, 3> slots;
    std::atomic<int> published{-1};

  public:
    bool publish(const State& value) noexcept {
        return publishWith([&](State& slot) noexcept { slot = value; });
    }
    template <class Write> bool publishWith(Write write) noexcept {
        static_assert(noexcept(write(slots[0].value)), "A claimed slot must always be released");
        const int previous = published.load(std::memory_order_seq_cst);
        for (int i = 0; i < 3; ++i)
            if (i != previous) {
                int empty = 0;
                if (!slots[std::size_t(i)].readers.compare_exchange_strong(empty, -1,
                                                                           std::memory_order_seq_cst))
                    continue;
                write(slots[std::size_t(i)].value);
                published.store(i, std::memory_order_seq_cst);
                slots[std::size_t(i)].readers.store(0, std::memory_order_seq_cst);
                return true;
            }
        return false;
    }
    bool read(State& out) const noexcept {
        for (unsigned attempt = 0; attempt < 6; ++attempt) {
            const int i = published.load(std::memory_order_seq_cst);
            if (i < 0)
                return false;
            auto& count = slots[std::size_t(i)].readers;
            int n = count.load(std::memory_order_seq_cst);
            if (n < 0 || n >= 64 || !count.compare_exchange_strong(n, n + 1, std::memory_order_seq_cst))
                continue;
            if (i != published.load(std::memory_order_seq_cst)) {
                count.fetch_sub(1, std::memory_order_seq_cst);
                continue;
            }
            out = slots[std::size_t(i)].value;
            count.fetch_sub(1, std::memory_order_seq_cst);
            return true;
        }
        return false;
    }
};
