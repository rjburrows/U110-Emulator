#pragma once
#include <cstdint>

namespace u110 {
// Service notes: PDF p.13 IC5 HC74, p.16 switch-board D1/D2.
// Only D0/D1 are wired into the two flip-flops. The switch inputs are separate from the LED cathode wiring.
struct PanelLeds {
    bool initialized=false;
    std::uint8_t latch=0;
    std::uint64_t writes=0;
    bool write(std::uint16_t address,std::uint8_t value) {
        if (address<0x1200 || address>0x12ff) return false;
        latch=value&3;initialized=true;++writes;
        return true;
    }
    bool partOn() const {return initialized && !(latch&1);}
    bool editOn() const {return initialized && !(latch&2);}
};
}
