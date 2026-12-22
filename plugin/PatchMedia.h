#pragma once
#include "machine.h"
#include "pcm_cards.h"
#include <bitset>

namespace u110 {
// Read-only inspection of stored patches. Firmware still handles tone selection.
using MissingMedia = std::array<std::bitset<64>, 32>;
inline MissingMedia missingMedia(const BatteryImage& memory, const PcmCardSlots& slots) {
    std::bitset<32> available;
    available.set(0);
    for (const auto& slot : slots)
        if (slot.mounted && toneMedia(slot.number) < available.size())
            available.set(toneMedia(slot.number));
    MissingMedia result{};
    for (unsigned patch = 0; patch < 64; ++patch)
        for (unsigned part = 0; part < 6; ++part) {
            const auto media = memory.external[128 * patch + 0x14 + 16 * part] & 31u;
            if (!available[media])
                result[media].set(patch);
        }
    return result;
}
} // namespace u110
