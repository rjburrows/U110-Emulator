#pragma once
#include <cstdint>
namespace u110 {
// Corrected service-note mapping: P1.0..3 -> card SENS via HC04; P1.4 -> ALL MUTE,
// P1.5..7 unconnected. Intel 8096BH overview 10.2: Port 1 weak pull-ups.
// ALL MUTE also drives the analog network. Admit an immediate AND/OR only
// when either sensed level gives the same complete written byte and flags.
inline bool port1RmwIndependent(std::uint8_t opcode,std::uint8_t immediate,std::uint8_t latch) {
    if (opcode!=0x71 && opcode!=0x91) return false;
    const auto low=std::uint8_t(latch&0xef),high=latch;
    const auto apply=[&](std::uint8_t value) {return std::uint8_t(opcode==0x71?value&immediate:value|immediate);};
    return apply(low)==apply(high);
}
}
