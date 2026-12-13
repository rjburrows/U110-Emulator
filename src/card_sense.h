#pragma once
#include <cstdint>
namespace u110 {
// Service notes p.13: CN5 SENS1/3/2/4 -> RA12 10k pulldowns ->
// IC12 HC04 g/f/e/d -> CPU P1.0/1/2/3. Empty sockets read high.
// Presence is electrical input state only; mounting/emulating PCM cards is separate.
struct CardSense {
    // The original firmware reads PCM banks in SENS pin order.
    static constexpr unsigned waveBankForSlot(unsigned slot) {
        constexpr unsigned banks[]={0,2,1,3};
        return banks[slot];
    }
    std::uint8_t presentSlots=0;
    std::uint64_t reads=0;
    std::uint8_t externalLevels() const {
        unsigned value=0xff;
        for (unsigned slot=0;slot<4;++slot) if (presentSlots&(1u<<slot)) value&=~(1u<<waveBankForSlot(slot));
        return std::uint8_t(value); // released mute and NC upper pins use powered-board pullups
    }
    std::uint8_t read() {++reads;return externalLevels();}
};
}
