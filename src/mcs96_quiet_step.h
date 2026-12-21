#pragma once
#include "mcs96_cpu.h"
#if defined(_MSC_VER)
#include <intrin.h>
#endif

namespace u110 {
// Before run(1), any future integer deadline is outside the one-tick
// scheduling window. Check live registers every time, including writes by
// the preceding instruction. Never cache a deadline across a timer reset.
inline bool peripheralsQuiet(const Mcs96Cpu& cpu) noexcept {
    const auto now = cpu.totalCycles();
    if ((cpu.ios0 & 0x80) || (cpu.timer1_overflow_at && cpu.timer1_overflow_at <= now) ||
        (cpu.ad_done && cpu.ad_done <= now) || (cpu.serial_send_timer && cpu.serial_send_timer <= now))
        return false;
    for (unsigned active = cpu.hso_active; active; active &= active - 1) {
#if defined(_MSC_VER)
        unsigned long slot;
        _BitScanForward(&slot, active);
#else
        const auto slot = __builtin_ctz(active);
#endif
        if (cpu.hso_info[slot].fire_at <= now)
            return false;
    }
    return true;
}
} // namespace u110
