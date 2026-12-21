#pragma once
#include <cmath>
#include <cstddef>

namespace u110 {
// Preserve the exact floating-point recurrence, including a ramp that stalls
// one or more ULPs before its target. Never snap the gain to a different value.
inline void applyMixGain(float* left, float* right, std::size_t count, float& current,
                         float target, float smoothing) noexcept {
    auto sample = [&](std::size_t i) {
        const float value = left[i] * current;
        left[i] = right[i] = value == 0.f ? value : std::tanh(value);
    };
    std::size_t i = 0;
    while (i < count) {
        const float next = current + (target - current) * smoothing;
        if (next == current)
            break;
        current = next;
        sample(i++);
    }
    for (; i < count; ++i)
        sample(i);
}
} // namespace u110
